# Third-party software and data

Burn the Report is MIT licensed (see `LICENSE`). It builds on the following. Versions are the ones the
build fetches or expects.

| Component | Version | License | How it is used |
| --- | --- | --- | --- |
| [Qt](https://www.qt.io) (Core, Gui, Qml, Quick, Quick Controls 2, Network, Pdf, Concurrent, ShaderTools, LinguistTools, Test) | 6.8 or later | LGPL-3.0 (open-source edition) | Linked dynamically; release packages ship the Qt libraries unmodified with Qt's own license files. |
| [openui-qt](https://github.com/0xNoramiya/openui-qt) | v0.1.2 | MIT | Fetched by CMake (`cmake/Deps.cmake`), linked statically. The OpenUI Lang parser, streaming renderer and component library. |
| [GDCM](https://github.com/malaterre/GDCM) (Grassroots DICOM) | 3.2.11 | BSD-3-Clause | Fetched by CMake (`cmake/Gdcm.cmake`), linked statically, with the libraries it bundles (next rows). |
| IJG libjpeg (in GDCM, 8, 12 and 16 bit) | as bundled | IJG License | JPEG baseline and lossless decoding. "This software is based in part on the work of the Independent JPEG Group." |
| CharLS (in GDCM) | as bundled | BSD-3-Clause | JPEG-LS decoding. |
| OpenJPEG (in GDCM) | as bundled | BSD-2-Clause | JPEG 2000 decoding. |
| zlib (in GDCM) | as bundled | zlib License | Deflated transfer syntax; the deflate-bomb check in `src/study/dicomcheck.cpp`. |
| Expat (in GDCM) | as bundled | MIT | GDCM's XML support. |
| [QtKeychain](https://github.com/frankosterfeld/qtkeychain) | 0.18.0 | BSD-3-Clause | Fetched by CMake, linked statically. Stores the API key in the system keychain. |
| [Tesseract OCR](https://github.com/tesseract-ocr/tesseract) | any 4.x or 5.x on PATH | Apache-2.0 | Optional. Run as a separate program for photo transcription; not linked and not shipped. |
| [IBM Plex Sans and IBM Plex Mono](https://github.com/IBM/plex) | from IBM/plex | SIL Open Font License 1.1 | Bundled in `fonts/` with `fonts/OFL.txt`. |

## Data

| Data | License | In this repository? |
| --- | --- | --- |
| The synthetic head CT phantom (`src/study/phantom.cpp`) and its fictional report (`demo/phantom/`) | MIT, part of this project | Generated at run time; the report and recorded replies are included. No real patient. |
| Recorded Monid lookups for the demo (`demo/phantom/lookups/`): the Wikipedia articles "Subdural hematoma" and "Midline shift", and Google Scholar result lists | Wikipedia text: CC BY-SA 4.0, by Wikipedia contributors. Scholar lists: titles, authors and citation counts as Google Scholar returned them | Yes, as recorded on 2026-12-15. The app shows the article title and a link to it. |
| CQ500 head CT dataset, Qure.ai | CC BY-NC-SA 4.0 with an end-user licence agreement | **No.** `scripts/fetch_cq500.md` explains how to get it after accepting the terms yourself. |

CQ500 attribution: Chilamkurthy S, Ghosh R, Tanamala S, et al. Deep learning algorithms for detection
of critical findings in head CT scans: a retrospective study. The Lancet 2018;392(10162):2388-2396.

## Services

The default model endpoint is OpenUI Cloud (`https://api.thesys.dev/v1`), used under its own terms
with your own API key. Any OpenAI-compatible endpoint can replace it, including local ones.

Term lookups use [Monid](https://monid.ai) (`https://api.monid.ai`) under its own terms, with your own
Monid key and wallet. Monid gets the answers from its provider Litescrape, which reads Wikipedia and
Google Scholar.
