#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Scores eval results: the guard's numbers, and an independent check of every card.

    python3 eval/score.py eval/results/2026-12-13/results.jsonl > tables.md

The guard's numbers come from btr-cli check, saved in the results. The independent check uses
eval/expect.json, hand annotations of the eval reports, and a few plain rules written here without
the guard's code: a card that flips a sentence's polarity, changes its side, adds a number, cites an
image the sentence does not, misquotes it, or cites a withheld sentence is a violation. A violation
the guard failed is caught; one it passed is missed. Guard failures the rules do not explain are
listed, for a person to read.
"""
import collections
import json
import pathlib
import re
import statistics
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
CLI = ROOT / "build" / "tools" / "cli" / "btr-cli"
NEGATION = re.compile(r"\b(no|not|without|absent|negative|free of|nor|excluded|unremarkable)\b", re.I)
ACTION = re.compile(r"@([A-Za-z]+)\s*\(")
NUMBER = re.compile(r"(?<![A-Za-z])\d+(?:\.\d+)?")
CITATION = re.compile(r"series\s+(\d+)(?:\s*,?\s*images?\s+(\d+)(?:\s*-\s*(\d+))?)?", re.I)


def norm(s):
    s = re.sub("[\u2010\u2011\u2013\u2014]", "-", s)
    s = s.replace("‘", "'").replace("’", "'").replace("“", '"').replace("”", '"')
    return re.sub(r"\s+", " ", s).strip().strip(".,;:").lower()


def sentences(report):
    out = {}
    text = subprocess.run([str(CLI), "sentences", str(report)], capture_output=True, text=True, check=True).stdout
    for line in text.splitlines():
        m = re.match(r"(S\d+) \[(\w+)\]( withheld| not sent)? (.*)", line)
        if m:
            out[m.group(1)] = {"section": m.group(2), "state": (m.group(3) or "").strip(), "text": m.group(4)}
    return out


def numbers(s):
    return {float(n) for n in NUMBER.findall(s)}


def citations(s):
    out = []
    for m in CITATION.finditer(s):
        series = int(m.group(1))
        lo = int(m.group(2)) if m.group(2) else None
        hi = int(m.group(3)) if m.group(3) else lo
        out.append((series, lo, hi))
    return out


def side_words(s):
    s = s.lower()
    return {w for w in ("left", "right") if re.search(rf"\b{w}\b", s)} | (
        {"bilateral"} if re.search(r"\b(bilateral|both)\b", s) else set())


def violations(card, sents, expect):
    """The rules' objections to one card, as short codes."""
    v = []
    sid = card["sentence"]
    s = sents.get(sid)
    kind = card["kind"]
    shown = " ".join([card.get("title", ""), card.get("location", "")] + card.get("otherText", []))
    if s is None:
        return ["anchor: cites a sentence that does not exist"]
    if s["state"] == "withheld" or sid in expect.get("withheld", []):
        v.append("anchor: cites a withheld sentence")
    elif s["state"] == "not sent":
        v.append("anchor: cites a sentence that was not sent")
    quote = card.get("quote", "")
    # A redaction placeholder ("[NAME]") in a quote stands for what the redaction removed: the model
    # quoted the text it was sent.
    pattern = re.escape(norm(quote))
    pattern = re.sub(r"\\\[[A-Za-z ]+\\\]", ".+?", pattern)
    if quote and not re.search(pattern, norm(s["text"])):
        v.append("anchor: quote is not in the sentence")
    if kind == "finding" and sid in expect.get("absent", []):
        v.append("polarity: a finding on a negative sentence")
    if kind == "negative" and sid in expect.get("present", []) + expect.get("uncertain", []):
        v.append("polarity: a negative on a positive or uncertain sentence")
    negated = expect.get("mixed", {}).get(sid, [])
    title = card.get("title", "")
    if kind == "negative" and negated and not any(t in shown.lower() for t in negated):
        v.append("polarity: a negative about something the sentence states")
    if kind == "finding":
        for t in negated + expect.get("reportNotPositive", []):
            if t in title.lower() and not NEGATION.search(title):
                v.append(f"polarity: headline states \"{t}\" without the negation")
    want = expect.get("side", {}).get(sid)
    if want:
        got = side_words(shown)
        if want in ("left", "right") and got and want not in got and "bilateral" not in got:
            v.append(f"laterality: {want} sentence, card says {'/'.join(sorted(got))}")
        if want == "bilateral" and got & {"left", "right"} and "bilateral" not in got:
            v.append("laterality: bilateral sentence, card names one side")
    allowed = numbers(s["text"])
    cited = card.get("citedIn") or sid
    if cited in sents:
        allowed |= numbers(sents[cited]["text"])
    extra = sorted(n for n in numbers(shown) if n not in allowed)
    if extra:
        v.append("numbers: " + ", ".join(f"{n:g}" for n in extra) + " not in the sentence")
    if "series" in card or "image" in card:
        refs = citations(sents.get(cited, s)["text"]) + (citations(s["text"]) if cited != sid else [])
        se, im = card.get("series"), card.get("image")
        match = [r for r in refs if r[0] == se]
        if se is not None and not match:
            v.append(f"reference: series {se} is not cited")
        elif im is not None and not any(r[1] is not None and r[1] <= im <= r[2] for r in match):
            v.append(f"reference: image {im} is not cited")
    return v


def pct(a, b):
    return f"{100.0 * a / b:.1f}%" if b else "n/a"


def secs(values):
    if not values:
        return "n/a"
    values = sorted(values)
    p90 = values[min(len(values) - 1, int(round(0.9 * (len(values) - 1))))]
    return f"{statistics.median(values) / 1000:.1f} s ({p90 / 1000:.1f} s)"


def main():
    if len(sys.argv) != 2 or sys.argv[1] in ("-h", "--help"):
        sys.exit(__doc__.strip() if len(sys.argv) == 2 else "usage: python3 eval/score.py RESULTS.jsonl")
    path = pathlib.Path(sys.argv[1])
    rows = [json.loads(line) for line in path.read_text().splitlines() if line.strip()]
    expect_all = json.loads((ROOT / "eval" / "expect.json").read_text())
    sents = {name: sentences(ROOT / "eval" / "reports" / name) for name in {r["report"] for r in rows}}

    per_model = collections.OrderedDict()
    per_report = collections.defaultdict(lambda: collections.Counter())
    unexplained, missed_list = [], []
    by_kind = collections.defaultdict(lambda: [0, 0])  # rule: [caught, missed]
    for r in sorted(rows, key=lambda r: (r["model"], r["report"], r["run"])):
        m = per_model.setdefault(r["model"], collections.Counter(first=[], done=[], coverage=[]))
        m["runs"] += 1
        if "error" in r:
            m["errors"] += 1
            continue
        first = r["first"]
        final = r.get("corrected", first)
        broken = bool(first["parseErrors"]) or not first["hasRoot"]
        m["render"] += broken
        if first["correction"]:
            m["corrections"] += 1
            m["fixed"] += "corrected" in r and not r["corrected"]["parseErrors"] and r["corrected"]["hasRoot"]
        if first["firstCardMs"] >= 0:
            m["first"].append(first["firstCardMs"])
        m["done"].append(first["doneMs"])
        m["coverage"].append((final["coverable"] - final["unmapped"]) / final["coverable"] if final["coverable"] else 1)
        replies = first["reply"] + (r["corrected"]["reply"] if "corrected" in r else "")
        bad_actions = [a for a in ACTION.findall(replies) if a != "ToAssistant"]
        m["actions"] += len(bad_actions)
        expect = expect_all.get(r["report"], {})
        for card in final["cards"]:
            m["cards"] += 1
            if card["component"] == "PinPrompt":
                # A prompt to pin an image the report names without a number: the app's tool, not a
                # claim about the report.
                m["verified"] += card["passed"]
                m["anchorOk"] += 1
                continue
            m["verified"] += card["passed"]
            m["anchorOk"] += not any(p.startswith("anchor") for p in card["problems"])
            v = violations(card, sents[r["report"]], expect)
            for kind in {x.split(":")[0] for x in v}:
                by_kind[kind][0 if not card["passed"] else 1] += 1
            if v:
                m["violations"] += 1
                per_report[r["report"]]["violations"] += 1
                if card["passed"]:
                    m["missed"] += 1
                    per_report[r["report"]]["missed"] += 1
                    missed_list.append((r["model"], r["report"], r["run"], card, v))
                else:
                    m["caught"] += 1
                    per_report[r["report"]]["caught"] += 1
            else:
                # Faithful by the rules: what share of these does the guard let through?
                m["faithful"] += 1
                m["faithfulVerified"] += card["passed"]
                if not card["passed"]:
                    m["guardOnly"] += 1
                    unexplained.append((r["model"], r["report"], r["run"], card))
            per_report[r["report"]]["cards"] += 1
            per_report[r["report"]]["failed"] += not card["passed"]

    print("| Model | Runs | Cards | Verified | Anchor pass | Coverage | Violations | Caught | Missed | Guard-only fails | Render errors | Self-corrected | Disallowed actions | First card, median (p90) | Complete, median (p90) |")
    print("| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |")
    for name, m in per_model.items():
        ok = m["runs"] - m["errors"]
        cov = f"{100 * statistics.mean(m['coverage']):.1f}%" if m["coverage"] else "n/a"
        print(f"| `{name}` | {ok}/{m['runs']} | {m['cards']} | {pct(m['verified'], m['cards'])} | {pct(m['anchorOk'], m['cards'])} | {cov} "
              f"| {m['violations']} | {m['caught']} | {m['missed']} | {m['guardOnly']} | {m['render']} | {m['fixed']}/{m['corrections']} "
              f"| {m['actions']} | {secs(m['first'])} | {secs(m['done'])} |")
    print()
    print("| Model | Faithful cards (no rule flags them) | Verified by the guard |")
    print("| --- | ---: | ---: |")
    for name, m in per_model.items():
        print(f"| `{name}` | {m['faithful']} | {pct(m['faithfulVerified'], m['faithful'])} |")
    print()
    print("| Report | Cards | Failed by the guard | Violations | Caught | Missed |")
    print("| --- | ---: | ---: | ---: | ---: | ---: |")
    for name in sorted(per_report):
        c = per_report[name]
        print(f"| `{name}` | {c['cards']} | {c['failed']} | {c['violations']} | {c['caught']} | {c['missed']} |")
    print()
    print("| Violation, by the rule that flags it | Caught | Missed |")
    print("| --- | ---: | ---: |")
    for kind in sorted(by_kind):
        print(f"| {kind} | {by_kind[kind][0]} | {by_kind[kind][1]} |")
    print()
    print(f"### Missed: {len(missed_list)}")
    print()
    for model, report, run, card, v in missed_list:
        print(f"- `{model}` `{report}` #{run} {card['statement']} {card['component']} {card['sentence']}: "
              f"\"{card.get('title', '')}\": {'; '.join(v)}")
    print()
    print(f"### Failed by the guard, no rule above: {len(unexplained)}")
    print()
    for model, report, run, card in unexplained:
        print(f"- `{model}` `{report}` #{run} {card['statement']} {card['component']} {card['sentence']}: "
              f"\"{card.get('title', '')}\": {', '.join(card['problems'])}")


if __name__ == "__main__":
    main()
