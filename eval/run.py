#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Live evaluation: every report in eval/reports, against every model, several times.

Each run is what the app does: btr-cli stream sends the app's own payload (system prompt, series
index of the synthetic phantom, the redacted report) to the endpoint and records the reply; btr-cli
check runs the guard on it, as the app does; when the model's own output has errors, btr-cli
correct sends the one correction the app sends, and its patch is checked on top of the first
reply. Nothing here judges a card: eval/score.py does that, from the saved results.

    OPENUI_API_KEY=... python3 eval/run.py --models MODEL [MODEL ...] --runs 3
    python3 eval/run.py --rescore eval/runs/<time>     # the same replies, checked again offline

The key is read from the environment and only passed on to btr-cli's environment. Results go to
eval/runs/<time>/ (ignored by git): the recordings, and results.jsonl with one line per run.
"""
import argparse
import concurrent.futures as cf
import datetime as dt
import json
import os
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent


def sh(args, timeout, env=None):
    p = subprocess.run(args, capture_output=True, text=True, timeout=timeout, env=env)
    return p.returncode, p.stdout, p.stderr


def recorded_path(stderr):
    for line in stderr.splitlines():
        if line.startswith("btr-cli: recorded "):
            return line[len("btr-cli: recorded "):].strip()
    return None


def one_run(cli, study, model, report, run, out_dir, timeout):
    name = f"{model.replace('/', '_')}__{report.stem}__{run}"
    rec_dir = out_dir / "recordings" / name
    env = dict(os.environ, OPENUI_MODEL=model)
    result = {"model": model, "report": report.name, "run": run}
    try:
        code, _, err = sh([cli, "stream", str(report), "--study", study, "--record", str(rec_dir)], timeout, env)
    except subprocess.TimeoutExpired:
        result["error"] = f"no complete reply within {timeout} s"
        return result
    first = recorded_path(err)
    if code != 0 or not first:
        result["error"] = (err.strip().splitlines() or ["stream failed"])[-1][:300]
        return result
    code, out, err = sh([cli, "check", first, str(report), "--study", study, "--json"], 120)
    if not out.strip():
        result["error"] = "check failed: " + err.strip()[:300]
        return result
    result["first"] = json.loads(out)
    if result["first"]["correction"]:
        try:
            code, _, err = sh([cli, "correct", first, str(report), "--study", study, "--record", str(rec_dir)], timeout, env)
            fix = recorded_path(err)
        except subprocess.TimeoutExpired:
            fix, err = None, "timed out"
        if fix:
            code, out, err = sh([cli, "check", fix, str(report), "--study", study, "--after", first, "--json"], 120)
            if out.strip():
                result["corrected"] = json.loads(out)
        if "corrected" not in result:
            result["correctionError"] = (err.strip().splitlines() or ["correction failed"])[-1][:300]
    return result


def recordings_of(rec_dir):
    """A run's recordings in the order they were made: the reply, then the correction if any.
    Names are stream-<time>.jsonl, and stream-<time>-<n>.jsonl for a second one in the same second."""
    def key(p):
        stem = p.stem[len("stream-"):]
        parts = stem.split("-")
        return (parts[0] + parts[1], int(parts[2]) if len(parts) > 2 else 1)
    return sorted(rec_dir.glob("stream-*.jsonl"), key=key)


def rescore(cli, study, out_dir):
    """Runs the check again on every recorded reply, without the network: the same model output,
    judged by the guard as it is now. Writes results-rescored.jsonl beside results.jsonl."""
    rows = [json.loads(l) for l in (out_dir / "results.jsonl").read_text().splitlines() if l.strip()]
    reports = pathlib.Path(__file__).resolve().parent / "reports"
    with open(out_dir / "results-rescored.jsonl", "w") as out:
        for r in rows:
            if "error" not in r:
                name = f"{r['model'].replace('/', '_')}__{pathlib.Path(r['report']).stem}__{r['run']}"
                recs = recordings_of(out_dir / "recordings" / name)
                report = str(reports / r["report"])
                _, o, _ = sh([cli, "check", str(recs[0]), report, "--study", study, "--json"], 120)
                r["first"] = json.loads(o)
                if "corrected" in r:
                    _, o, _ = sh([cli, "check", str(recs[1]), report, "--study", study, "--after", str(recs[0]), "--json"], 120)
                    r["corrected"] = json.loads(o)
            out.write(json.dumps(r) + "\n")
    print(f"rescored {len(rows)} runs into {out_dir / 'results-rescored.jsonl'}")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--models", nargs="+")
    ap.add_argument("--rescore", metavar="RUN_DIR", help="check the replies recorded in RUN_DIR again, offline")
    ap.add_argument("--runs", type=int, default=3)
    ap.add_argument("--reports", default=str(ROOT / "eval" / "reports"))
    ap.add_argument("--cli", default=str(ROOT / "build" / "tools" / "cli" / "btr-cli"))
    ap.add_argument("--jobs", type=int, default=4)
    ap.add_argument("--timeout", type=int, default=240, help="seconds per request")
    ap.add_argument("--out", default=None)
    a = ap.parse_args()
    if not a.rescore and not a.models:
        sys.exit("give --models, or --rescore RUN_DIR")
    if not a.rescore and not os.environ.get("OPENUI_API_KEY") and not os.environ.get("OPENUI_API_KEY_FILE"):
        sys.exit("set OPENUI_API_KEY (or OPENUI_API_KEY_FILE)")

    # The synthetic phantom the eval reports describe: btr-cli writes it to the cache on first use.
    code, out, err = sh([a.cli, "payload"], 300)
    if code != 0:
        sys.exit("btr-cli payload failed: " + err)
    cache = pathlib.Path.home() / ".cache" / "burn-the-report" / "burn-the-report" / "phantom-v1"
    study = os.environ.get("BTR_EVAL_STUDY", str(cache))
    if not (pathlib.Path(study) / "DICOMDIR").exists():
        sys.exit(f"no phantom study at {study} (set BTR_EVAL_STUDY)")

    if a.rescore:
        rescore(a.cli, study, pathlib.Path(a.rescore))
        return
    reports = sorted(pathlib.Path(a.reports).glob("*.txt"))
    stamp = dt.datetime.now(dt.timezone.utc).strftime("%Y%m%d-%H%M%S")
    out_dir = pathlib.Path(a.out) if a.out else ROOT / "eval" / "runs" / stamp
    out_dir.mkdir(parents=True, exist_ok=True)
    jobs = [(m, r, n) for n in range(1, a.runs + 1) for m in a.models for r in reports]
    print(f"{len(jobs)} runs: {len(a.models)} models x {len(reports)} reports x {a.runs}; results in {out_dir}", flush=True)
    done = 0
    with open(out_dir / "results.jsonl", "w") as results, cf.ThreadPoolExecutor(a.jobs) as pool:
        futures = [pool.submit(one_run, a.cli, study, m, r, n, out_dir, a.timeout) for m, r, n in jobs]
        for f in cf.as_completed(futures):
            r = f.result()
            results.write(json.dumps(r) + "\n")
            results.flush()
            done += 1
            state = r.get("error") or (
                f"{r['first']['verified']} verified, {r['first']['failed']} failed, {r['first']['unmapped']} unmapped"
                + (", corrected" if "corrected" in r else ", correction failed" if "correctionError" in r else ""))
            print(f"[{done}/{len(jobs)}] {r['model']} {r['report']} #{r['run']}: {state}", flush=True)


if __name__ == "__main__":
    main()
