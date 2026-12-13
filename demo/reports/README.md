# Demo reports

Reports for the CQ500 cases in `demo/cases.md` go here, one `.txt` per case, named after the case
(`CQ500-CT-12.txt`).

- **A person writes them**, after looking at the scan in the app. This repository never contains a
  model-written or tool-written report for a real dataset case.
- Use `TEMPLATE.md`. Cite images the way the viewer labels them ("series 3, image 45"), so every
  finding card can jump to its image.
- Keep the obviously fictional header from the template: it gives the redaction step something
  real-looking to catch, and nobody could mistake it for a patient.
- The scans themselves stay outside the repository (see `scripts/fetch_cq500.md`).

The bundled demo does not need any of this: `burn-the-report --demo` uses the synthetic phantom and
its fictional report in `demo/phantom/`.
