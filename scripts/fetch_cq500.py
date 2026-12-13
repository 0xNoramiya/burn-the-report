#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Downloads CQ500 files you are entitled to, after you have accepted the dataset's EULA yourself.

    python3 scripts/fetch_cq500.py --i-accept-the-cq500-eula --base-url URL --dest DIR [CASE ...]

--base-url is the folder URL the dataset owners give you after you accept their terms (the files are
named reads.csv and CQ500-CT-<n>.zip there). With no CASE, only reads.csv is fetched; name the cases
from demo/cases.md to fetch their scans. --dest must be outside this repository: the data is not to
be committed or redistributed. Each zip is checked and unpacked into DEST/<case>/.
"""
import argparse
import shutil
import sys
import urllib.request
import zipfile
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent


def fetch(url, to):
    tmp = to.with_suffix(to.suffix + ".part")
    with urllib.request.urlopen(url, timeout=120) as r, open(tmp, "wb") as f:
        shutil.copyfileobj(r, f, 1 << 20)
    tmp.replace(to)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--i-accept-the-cq500-eula", dest="accepted", action="store_true",
                    help="say that you, not this script, read and accepted the CQ500 EULA")
    ap.add_argument("--base-url", required=True)
    ap.add_argument("--dest", required=True)
    ap.add_argument("cases", nargs="*")
    a = ap.parse_args()
    if not a.accepted:
        sys.exit("Read and accept the CQ500 terms first (see scripts/fetch_cq500.md), then pass "
                 "--i-accept-the-cq500-eula. This script does not accept them for you.")
    dest = Path(a.dest).resolve()
    if dest == REPO or REPO in dest.parents:
        sys.exit(f"{dest} is inside the repository. Keep CQ500 outside it.")
    dest.mkdir(parents=True, exist_ok=True)
    base = a.base_url.rstrip("/") + "/"
    reads = dest / "reads.csv"
    if not reads.exists():
        print("reads.csv")
        fetch(base + "reads.csv", reads)
    for case in a.cases:
        if not case.startswith("CQ500-CT-") or not case[9:].isdigit():
            sys.exit(f"{case}: expected a name like CQ500-CT-12")
        z = dest / f"{case}.zip"
        if not z.exists():
            print(f"{case}.zip")
            fetch(base + f"{case}.zip", z)
        with zipfile.ZipFile(z) as zf:
            bad = zf.testzip()
            if bad:
                sys.exit(f"{z}: {bad} is damaged")
            out = dest / case
            for m in zf.infolist():
                target = (out / m.filename).resolve()
                if out.resolve() not in target.parents and target != out.resolve():
                    sys.exit(f"{z}: {m.filename} points outside the folder")
            zf.extractall(out)
    print(f"done: {dest}")


if __name__ == "__main__":
    main()
