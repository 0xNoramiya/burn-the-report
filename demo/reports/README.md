# Demo reports

Reports for the CQ500 cases in `demo/cases.md` go here, one `.txt` per case, named after the case
(`CQ500-CT-12.txt`).

- **A person decides every sentence.** Nobody here reads the scans clinically, so the findings in
  each report restate the majority labels of CQ500's three radiologists (`reads.csv`): a finding is
  written when at least two of the three marked it, and a negative when none did. Claude Code drafted
  the wording from those labels and from the DICOM headers, and proposed each choice; the repository
  owner looked at the scans and decided each one (which side, which images to cite, what to drop).
  No model read the images, and nothing in a report goes beyond the labels.
- What the labels do not say stays out: no sizes, no "acute", no recommendations. A finding is cited
  to images only where the owner placed it on the scan, so some cards have no image to jump to.
- Use `TEMPLATE.md`. Cite images the way the viewer labels them ("series 3, image 45"), so every
  finding card can jump to its image.
- Keep the obviously fictional header from the template: it gives the redaction step something
  real-looking to catch, and nobody could mistake it for a patient.
- The scans themselves stay outside the repository (see `scripts/fetch_cq500.md`).

The bundled demo does not need any of this: `burn-the-report --demo` uses the synthetic phantom and
its fictional report in `demo/phantom/`.
