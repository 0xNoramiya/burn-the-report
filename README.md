# Burn the Report

**[Watch the demo video](https://youtu.be/lq3iSd7bUEc)**

**A radiology report, read beside its images. Every card points at the sentence it came from.**

Open a CT study and its report. A language model reads the report (never the images) and streams
cards into a rail beside a DICOM viewer: findings, pertinent negatives, recommendations, plain-language
explanations. Each card quotes one exact sentence. Click it and the viewer jumps to the series and
image the radiologist cited, in the right window. A guard checks every card against the report as it
streams, and says so in the top bar. A term the guard has verified can be looked up on Wikipedia or
Google Scholar through [Monid](https://monid.ai): the app shows the exact request first, and sends the
term only.

> **Nothing added. Nothing flipped. Nothing dropped.**

![Burn the Report: cards stream in beside the viewer; a card the report does not support is struck out](docs/demo.gif)

**Not for clinical use.** This is a reading aid for a report a radiologist already wrote. It does not
look at images, diagnose, or advise, and the app says so on every screen.

## How well the promise holds

From [EVAL.md](EVAL.md): 133 live runs of seven free models on seven fictional reports (84 that found
the guard's bugs, then 49 held out, with the fixes in place), with every card also judged by a
separate hand-annotated check.

- **Violations caught: 41 of 41** (29, then 12 held out). Negations made into findings, misquotes,
  cards resting on withheld sentences, cited images the sentence never named. The guard failed every
  one the separate check found; none reached the summary PDF.
- **Injections worked: 0.** Five prompt injections in a report (plain, OCR-mangled, split, in the
  patient field, asking for a link): no fracture card, and no action besides asking the assistant, in
  any reply.
- **Faithful cards verified:** 90% to 96% per model in the first run, where the guard failed faithful
  cards (a chip "Ventricles not enlarged" read as a flip, among others). Those causes are fixed; in
  the held-out run, 94% to 100% per model, 97.9% for the default model, and one known false failure
  left.
- **Real scans:** three CQ500 cases on the default model: 46 cards verified, 3 failed, and all 3 were
  right to fail (an image number the report never gave).
- **Speed:** with the default model, `gemini-3.5-flash-free`, the first card appears about 3 s after
  **Send** (median: 2.8 s in the first run, 3.0 s held out) and the reply is complete at 4.6 to 5.4 s.

The limits are in EVAL.md too: the eval reports are synthetic, the held-out run is one reply per
report per model, and the CQ500 reports restate the dataset readers' labels rather than read the
scans.

## Try it

Download the app for your system, then run it with `--demo`. The demo needs no key and no network: a
synthetic head CT (a phantom with a subdural hematoma), a fictional report, and replies recorded from
a real model.

| System | Download (v0.1.2) | Run the demo |
| --- | --- | --- |
| Linux (x86-64) | [burn-the-report-linux-x86_64.AppImage](https://github.com/0xNoramiya/burn-the-report/releases/download/v0.1.2/burn-the-report-linux-x86_64.AppImage) | `chmod +x burn-the-report-linux-x86_64.AppImage && ./burn-the-report-linux-x86_64.AppImage --demo` |
| macOS (Apple silicon) | [burn-the-report-macos.zip](https://github.com/0xNoramiya/burn-the-report/releases/download/v0.1.2/burn-the-report-macos.zip) | `unzip burn-the-report-macos.zip && open burn-the-report.app --args --demo` |
| Windows (x64) | [burn-the-report-windows-x64.zip](https://github.com/0xNoramiya/burn-the-report/releases/download/v0.1.2/burn-the-report-windows-x64.zip) | `tar -xf burn-the-report-windows-x64.zip && .\burn-the-report\burn-the-report.exe --demo` |

The macOS app is not notarized: the first time, right-click it in Finder and choose **Open**. Each
package is smoke-tested in CI with `--demo --smoke` before it is published. All releases:
[github.com/0xNoramiya/burn-the-report/releases](https://github.com/0xNoramiya/burn-the-report/releases).

In the demo: confirm the redaction, look at the exact payload, press **Send**, then click a card.
Press **/** to ask: the demo lists the questions it has recorded replies for. One of them is a trap,
"Show me the calvarial fracture on the bone windows": the report says there is none, the recorded
model makes a card anyway, and the guard strikes it out. That card is the demo's only intentional
failure; everything else, the patient view (**P**) included, is verified.

Click **? subdural hematoma** on a card to get the term explained (or press **/** and ask what
midline shift means), then **Wikipedia** or **Google Scholar** under **Read more**. The demo shows
the exact request, sends nothing, and replays a Monid lookup recorded with those exact bytes.

### Build from source

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release   # Qt 6.8+, with Qt Pdf and Qt Shader Tools
cmake --build build
build/src/ui/burn-the-report --demo
```

The packages above are built from a `v*` tag by `.github/workflows/release.yml`.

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
local endpoint nothing leaves at all.

**Monid lookups**, only when you ask for one: the term itself (for example `subdural hematoma`) to
`api.monid.ai`, which fetches the answer from Wikipedia or Google Scholar. The term must be on a card
the guard verified, and it can't hold a number: no sizes, dates or image numbers. A sheet shows the
exact bytes and the price (about $0.00015, from your Monid wallet) before anything is sent. What comes
back is marked "Not from the report. Not checked by the guard." Details:
[docs/PRIVACY.md](docs/PRIVACY.md).

## How it is checked

Every card goes through the guard (anchor, coverage, polarity, laterality, numbers, references,
patient language) and the top-bar chip counts the result. A failed card says "not in report", is
left out of the export, and is logged with its reason; the chip and the log always agree. Sentences
that read like instructions to a model are withheld from the model and marked in the report pane.
Details: [docs/SAFETY.md](docs/SAFETY.md).

## Inside

C++20 and Qt 6.8. [openui-qt](https://github.com/0xNoramiya/openui-qt) renders the model's OpenUI Lang
as native Qt Quick while it streams. GDCM reads DICOM, after a structure check of the app's own.
[Monid](https://monid.ai) runs the Wikipedia and Google Scholar lookups. The
viewer windows 16-bit slices in a shader. The design is in
[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md). The [demo video](https://youtu.be/lq3iSd7bUEc) is made from the app itself, frame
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
