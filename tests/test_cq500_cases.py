# SPDX-License-Identifier: MIT
# scripts/cq500_cases.py on a synthetic reads CSV (invented case names, no dataset content).
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


class Shortlist(unittest.TestCase):
    def run_script(self):
        out = Path(tempfile.mkdtemp()) / "cases.md"
        subprocess.run([sys.executable, "-I", str(ROOT / "scripts/cq500_cases.py"),
                        "--reads", str(ROOT / "tests/data/reads-synthetic.csv"), "--out", str(out)], check=True,
                       capture_output=True)
        return out.read_text(encoding="utf-8")

    def test_picks_by_majority_and_agreement(self):
        text = self.run_script()
        sections = text.split("## ")[1:]
        self.assertEqual(len(sections), 3)
        # SDH by all three readers beats SDH by two; one reader is not a majority. SYNTH-1 has a
        # unanimous SDH too, and a lower number, but also a unanimous fracture: passed over for both.
        self.assertIn("Case: `SYNTH-3`", sections[0])
        # A unanimous fracture beats a two-reader one.
        self.assertIn("Case: `SYNTH-9`", sections[1])
        # Normal: nobody marked anything; the lowest number wins the tie. SYNTH-6 had one fracture mark.
        self.assertIn("Case: `SYNTH-2`", sections[2])
        self.assertIn("| SDH | 3 of 3 |", sections[0])

    def test_writes_no_report(self):
        text = self.run_script()
        for word in ("FINDINGS", "IMPRESSION", "hematoma"):
            self.assertNotIn(word, text)

    def test_same_csv_same_shortlist(self):
        self.assertEqual(self.run_script(), self.run_script())


if __name__ == "__main__":
    unittest.main()
