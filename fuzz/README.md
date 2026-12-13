# Fuzzing

The app reads two kinds of input it did not make: reports (pasted, typed, OCR'd) and DICOM files. Each has a fuzz target that runs any bytes through the same code the app uses and checks invariants along the way.

| Target | What it runs | What it checks |
| --- | --- | --- |
| `fuzz_report.cpp` | Transcription clean-up, sentence and section parsing, instruction detection, redaction, the outbound text and message, citations, negation scope | Every sentence lies inside the source, in order; no crash, no hang |
| `fuzz_dicom.cpp` | The first byte picks how the file is presented (a lone file, a DICOMDIR, a .zip); then the whole import, decoding of every image it keeps, the series index | Every kept image decodes or fails with a reason; no crash, no hang, no runaway allocation |

## Two ways to run them

**In ctest, on every compiler.** `fuzz_<t>_run` drives each target with a fixed-seed mutator (`driver.cpp`), so every CI runner fuzzes a little on every push. It also replays `corpus/dicom-regressions/`.

**With libFuzzer**, coverage-guided, under AddressSanitizer:

```sh
cmake -S . -B build-fuzz -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_C_COMPILER=clang \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo -DBTR_FUZZ=ON
cmake --build build-fuzz --target fuzz_report fuzz_dicom fuzz_dicom_run
mkdir -p corpus-report corpus-dicom dicom-seeds
build-fuzz/fuzz/fuzz_report corpus-report fuzz/corpus/report -max_total_time=300
build-fuzz/fuzz/fuzz_dicom_run --phantom --write-seeds dicom-seeds
build-fuzz/fuzz/fuzz_dicom corpus-dicom dicom-seeds fuzz/corpus/dicom-regressions -max_total_time=300 -rss_limit_mb=4096
```

`-DBTR_FUZZ=ON` instruments everything built from source, GDCM and its codecs included, so libFuzzer can see into the parsers. Qt is prebuilt and is not instrumented. Run with `QT_QPA_PLATFORM=offscreen` and `ASAN_OPTIONS=detect_leaks=0` (Qt keeps some allocations for the life of the process).

## Findings

Each finding was fixed and added to `corpus/dicom-regressions/`, with a test in `tests/tst_study.cpp`.

| Found by | Input | Effect | Fix |
| --- | --- | --- | --- |
| `fuzz_dicom_run` | `dicomdir-declares-3.7GB.bin`: a 7 KB DICOMDIR declaring a 3.7 GB element | GDCM allocated what the file declared | The structure check (`src/study/dicomcheck.cpp`) walks every length before GDCM reads the file |
| `fuzz_dicom_run` | `image-declares-oversized-element.bin` | The same, in an image | The same |
| libFuzzer | `image-samples-per-pixel-13.bin`: a sound image with Samples per Pixel 13 | GDCM asserts: an abort in debug builds, an uncaught exception in release builds. Either way the app exited | The check refuses the value; every GDCM read catches what GDCM throws |
| libFuzzer | `dicomdir-unknown-vr-declares-4GB.bin`: a 20 KB DICOMDIR whose Instance Number has the VR "HS" | GDCM allocated 4.2 GB | GDCM reads an unknown VR as UN, with a 32-bit length. The check now reads VRs the same way |

## Runs

On 2026-12-13, five minutes per run, one core each:

| Target | Inputs run | Result |
| --- | ---: | --- |
| `fuzz_report` | 41,656 | Nothing found. 884 corpus entries, coverage 2,011 edges |
| `fuzz_dicom`, run 1 | | Samples per Pixel 13 |
| `fuzz_dicom`, run 2 | | The 4 GB DICOMDIR |
| `fuzz_dicom`, run 3, both fixed | 86,047 | Nothing found. 318 corpus entries, coverage 3,140 edges, peak memory 525 MB |

These are short runs. They show the targets reach deep into the parsers and that the two crashes are gone, not that no others remain. Longer runs are cheap: the commands above take any `-max_total_time`.
