# Getting CQ500 for the demo

CQ500 is a set of 491 de-identified head CT scans from Qure.ai, each read by three radiologists. It is
published under **CC BY-NC-SA 4.0 together with an end-user licence agreement**. Burn the Report does
not include it, and nothing in this repository downloads it until you say you have accepted the terms.

1. Go to the dataset page, <http://headctstudy.qure.ai/dataset>. On 2026-12-13 that host did not resolve
   from our network; the dataset is also listed by V7 Labs at <https://www.v7labs.com/open-datasets/cq500>.
   Read the licence and the EULA there and accept them yourself. Use the data only as they allow:
   non-commercial, with attribution, never redistributed.
2. Note the folder URL you are given for the files (`reads.csv` and `CQ500-CT-<n>.zip`).
3. Fetch the reads and pick the cases:

   ```sh
   python3 scripts/fetch_cq500.py --i-accept-the-cq500-eula --base-url URL --dest ~/data/cq500
   python3 scripts/cq500_cases.py --reads ~/data/cq500/reads.csv
   ```

   `demo/cases.md` now names three cases: a subdural or epidural hemorrhage, a calvarial fracture
   and a normal scan, each with the readers' labels.
4. Fetch those three scans and list their series into the shortlist:

   ```sh
   python3 scripts/fetch_cq500.py --i-accept-the-cq500-eula --base-url URL --dest ~/data/cq500 CQ500-CT-a CQ500-CT-b CQ500-CT-c
   cmake --build build --target btr-cli
   python3 scripts/cq500_cases.py --reads ~/data/cq500/reads.csv --dicom-root ~/data/cq500
   ```

5. Open each scan in the app (`burn-the-report ~/data/cq500/CQ500-CT-a`), look at it, and write its
   report from `demo/reports/TEMPLATE.md`. A person decides every sentence; `demo/reports/README.md`
   says how the bundled three were written. No model ever reads the images.

`--dest` must be outside the repository; the fetch script refuses otherwise, and `.gitignore` keeps
`data/` out as well.

## Attribution

> Chilamkurthy S, Ghosh R, Tanamala S, et al. Deep learning algorithms for detection of critical
> findings in head CT scans: a retrospective study. The Lancet 2018;392(10162):2388-2396.
> CQ500 dataset by Qure.ai, CC BY-NC-SA 4.0.

The README and the app's About dialog carry the same attribution.
