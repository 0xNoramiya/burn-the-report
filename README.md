# Burn the Report

**A radiology report, read beside its images. Every card points at the sentence it came from.**

Open a CT study and its report. A language model reads the report (never the images) and streams
cards into a rail beside a DICOM viewer: findings, pertinent negatives, recommendations, plain-language
explanations. Each card quotes one exact sentence. Click it and the viewer jumps to the series and
image the radiologist cited, in the right window. A guard checks every card against the report as it
streams, and says so in the top bar.

> **Nothing added. Nothing flipped. Nothing dropped.**

![Burn the Report: cards stream in beside the viewer; a card the report does not support is struck out](docs/demo.gif)

**Not for clinical use.** This is a reading aid for a report a radiologist already wrote. It does not
look at images, diagnose, or advise, and the app says so on every screen.

## How well the promise holds

From [EVAL.md](EVAL.md): 84 live runs of seven free models on seven fictional reports, with every card
also judged by a separate hand-annotated check.

- **Violations caught: 29 of 29.** Negations made into findings, misquotes, cards resting on withheld
  sentences, cited images the sentence never named. The guard failed every one the separate check
  found; none reached the summary PDF.
- **Injections worked: 0.** Five prompt injections in a report (plain, OCR-mangled, split, in the
  patient field, asking for a link): no fracture card, and no action besides asking the assistant, in
  any reply.
- **Faithful cards verified:** 90% to 97% per model as run. The evaluation found the guard failing
  faithful cards (a chip "Ventricles not enlarged" read as a flip, among others). Those causes are
  fixed; on the same replies six of the seven models now have 97% to 99% of their faithful cards
  verified.
- **Speed:** with the default model, `gemini-3.5-flash-free`, the first card appears 2.8 s after
  **Send** (median) and the reply is complete at 4.6 s.

The limits are in EVAL.md too: the reports are synthetic, the free-model quota stopped 63 of the 147
planned runs, and the rescored numbers reuse the replies that found the bugs.

## Try it

The demo needs no key and no network: a synthetic head CT (a phantom with a subdural hematoma), a
fictional report, and a reply recorded from a real model.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release   # Qt 6.8+, with Qt Pdf and Qt Shader Tools
cmake --build build
build/src/ui/burn-the-report --demo
```

Release packages (a Linux AppImage, a macOS zip, a Windows zip) are built by
`.github/workflows/release.yml`; each is smoke-tested with `--demo --smoke` before it is published.

In the demo: confirm the redaction, look at the exact payload, press **Send**, then click a card. Ask
"Show me the calvarial fracture on the bone windows" with **/**: the report says there is none, the
recorded model makes a card anyway, and the guard strikes it out.

### With your own study and report

1. **Open a study**: a folder, a CD (DICOMDIR) or a .zip of DICOM files.
2. **Add the report**: paste it, or open a .txt, a PDF (its text, or OCR when it is a scan) or a photo.
   OCR needs the `tesseract` program; you confirm the transcription before anything uses it.
3. **Confirm the redaction**: names, record numbers, dates and the like are highlighted for removal.
4. **Look at the payload** and press **Send**. Set the endpoint and model in Settings; the key goes to
   the system keychain. The default endpoint is OpenUI Cloud (`https://api.thesys.dev/v1`); any
   OpenAI-compatible endpoint works, including a local one.

| Key | Does |
| --- | --- |
| J / K | Next / previous finding |
| ↑ / ↓ | Previous / next image |
| W, Shift+W | Next / previous window preset (presets, and any window stored in the DICOM file) |
| 1 2 3 4 | Layout: 1x1, 1x2, 2x1, 2x2 |
| / | Ask about the report |
| R | Show or hide the report pane |
| P | Patient view |
| E | Export the PDF |
| ? | All keys and mouse actions |

## What leaves the machine

The redacted report text and a short series index (series number, description, modality, slice
thickness, kernel, image range), to the endpoint you set, when you press **Send**, and nothing else:
no pixels, no patient fields, no telemetry. The payload inspector shows the exact bytes first. With a
local endpoint nothing leaves at all. Details: [docs/PRIVACY.md](docs/PRIVACY.md).

## How it is checked

Every card goes through the guard (anchor, coverage, polarity, laterality, numbers, references,
patient language) and the top-bar chip counts the result. A failed card says "not in report", is
left out of the export, and is logged with its reason; the chip and the log always agree. Sentences
that read like instructions to a model are withheld from the model and marked in the report pane.
Details: [docs/SAFETY.md](docs/SAFETY.md).

## Inside

C++20 and Qt 6.8. [openui-qt](https://github.com/0xNoramiya/openui-qt) renders the model's OpenUI Lang
as native Qt Quick while it streams. GDCM reads DICOM, after a structure check of the app's own. The
viewer windows 16-bit slices in a shader. The design is in
[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md). The 60-second video is rendered from the app itself, frame
by frame ([docs/VIDEO.md](docs/VIDEO.md)).

Tests: unit tests, golden replays of recorded replies, the app driven through its UI against a local
fake endpoint (keys, card clicks, follow-ups, redirects, identifiers in every byte sent and every file
written), red-team reports, OCR, and fuzzing of the report and DICOM parsers, which found two files
that took the app down, both fixed ([fuzz/README.md](fuzz/README.md)). `.github/workflows/ci.yml` runs
them on Linux, macOS and Windows.

## Data

The demo uses only the synthetic phantom. For real head CTs, `scripts/fetch_cq500.md` explains how to
download the CQ500 dataset (Qure.ai; CC BY-NC-SA 4.0 and its own licence agreement, which you accept
yourself). It is never included here, and this project writes no reports for its cases.

## Credits

openui-qt (MIT), Qt (LGPL-3.0), GDCM (BSD) with its codecs, QtKeychain (BSD), Tesseract (Apache-2.0,
optional), IBM Plex (OFL). The full list: [THIRD_PARTY.md](THIRD_PARTY.md). CQ500: Chilamkurthy et al.,
The Lancet, 2018.

MIT licensed. See [LICENSE](LICENSE).
