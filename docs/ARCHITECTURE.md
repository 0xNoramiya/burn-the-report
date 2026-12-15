# Architecture

Burn the Report is a Qt 6 desktop app. A study and its radiology report go in. The model reads the report
(never the images) and streams OpenUI Lang. openui-qt renders that as cards in a rail beside a DICOM
viewer, and a guard checks every card against the report while it streams.

```
   report: paste, .txt, .pdf (text layer, else OCR), photo (OCR)     study: folder, CD/DICOMDIR, .zip
                 │                                                        │
   report/ingest │ transcription; the user confirms it when OCR made it   │ study/   structure check, then GDCM
   report/report │ sections and sentences S1..Sn with source offsets      │          scan or DICOMDIR, group, sort
   report/       │ instruction detection (sentences withheld)             │ imaging/ decode to HU, MONOCHROME1
   deid/         │ redaction spans; the user confirms them                │ study/   series index (allow-listed)
                 └──────────────────────────► llm/ ◄─────────────────────┘
                              payload: system prompt + series index + redacted sentences
                              (the inspector shows these bytes; the client sends exactly them)
                                               │  server-sent events
                                               ▼
   openui/   library (domain components on openui-qt's default library), tools, $state, edit-mode merge
                                               │  each card as it parses, then the whole reply
                                               ▼
   guard/    anchor, coverage, polarity, laterality, numbers, references, patient language
                                               │  verdicts by statement id
                                               ▼
   ui/       QML: top bar + guard chip, StudyViewport (viewer/), the rail, the report pane, sheets
   export/   PDF of verified cards and their key images
```

## Modules

| Directory | Library | What it is | Depends on |
| --- | --- | --- | --- |
| `src/common` | `btr_core` | Text helpers: NFC and white space, tokens, phrases, numbers, a per-thread regex cache | Qt Core |
| `src/lang` | `btr_core` | Language packs (JSON): section headers, abbreviations, negation cues, laterality, units, identifier labels, patient flag lists, instruction cues | Qt Core |
| `src/report` | `btr_core` | The report model: sections, sentences, offsets; instruction detection | `lang` |
| `src/deid` | `btr_core` | Text redaction spans | `lang` |
| `src/guard` | `btr_core` | The rules in [SAFETY.md](SAFETY.md). No Qt GUI | `lang`, `report` |
| `src/report/ingest.*` | `btr_ingest` | .txt, .pdf (Qt Pdf), OCR (the `tesseract` program) | Qt Pdf |
| `src/study`, `src/imaging` | `btr_dicom` | Structure check, import, sorting, decode, presets, the series index, the phantom writer | GDCM |
| `src/viewer` | `btr_viewer` (QML module `BurnTheReport.Viewer`) | `StudyViewport`, `SlicePane`, slice cache, thumbnails, orientation | Qt Quick, `imaging` |
| `src/llm` | `btr_llm` | The payload, the streaming client, recordings and replay | Qt Network |
| `src/monid` | `btr_monid` | Term lookups through Monid: the term check, the exact request, the client (async runs, errors, no redirects), replay of recorded runs | Qt Network |
| `src/openui` | `btr_openui` | The component library and its schemas, the system prompt, card extraction, the `Session` | openui-qt v0.1.2 |
| `src/export` | `btr_export` | The PDF summary (`QPdfWriter`) | Qt Gui |
| `src/app`, `src/ui` | `btr_app` (QML module `BurnTheReport`), `burn-the-report` | The controller, settings, the network guard, QML shell and delegates, `--capture`, `--bench`, `--smoke` | everything above |
| `tools/cli` | `btr-cli` | The model pipeline without the UI: prompt, payload, stream, follow-up, check, series | `btr_openui` |
| `tools/phantom` | `btr-phantom` | Writes the synthetic study | `btr_dicom` |
| `fuzz/` | `fuzz_*_run`, `fuzz_*` | Fuzz targets and their driver | `btr_llm`, `btr_ingest`, `btr_dicom` |

`btr_core` has no GUI dependency, so the guard runs anywhere: in the app, in `btr-cli check` and in the
tests.

## The flow, step by step

1. **Study.** `loadStudy` uses the DICOMDIR when there is one, else scans the folder (or the zip, read
   in memory). Every file passes `dicom::structureFits` before GDCM reads it (below). Images are grouped
   by series (and split when two series share a number) and sorted by image position along the slice
   normal, falling back to instance number. Pixels are not decoded yet.
2. **Report.** Text comes from a paste, a .txt, a PDF's text layer, or OCR (a PDF without text, or a
   photo). OCR output is shown for the user to confirm before anything else. `Report::parse` finds the
   sections (with or without headers), splits sentences without breaking on abbreviations, numbers, list
   markers or wrapped lines, and keeps each sentence's offsets in the source, so the report pane can
   highlight it. Sentences that read like instructions to a model are marked here.
3. **Redaction.** `deid::find` proposes spans; the user confirms them on the redaction sheet, line by
   line. The confirmed spans produce each sentence's `outbound` text, which is what the model sees and
   what the guard checks quotes against.
4. **Payload.** System prompt (generated by openui-qt from the library, plus the domain rules), the
   series index, the redacted sentences in `<report>` tags. The payload sheet shows it byte for byte and
   where it will go. Nothing is sent before **Send**.
5. **Stream.** The client reads server-sent events and appends text to the response. The QML `Renderer`
   re-parses the growing program and updates the scene in place: statements are keyed, so a card that
   has arrived is never recreated when more arrive, and the viewport is created once, by the base
   program, before the first token (`tst_app` checks the viewport item survives the stream and every
   follow-up).
6. **Guard.** On each chunk (throttled to one pass per 60 ms; on every chunk under the capture clock) the
   controller completes the partial program, extracts the cards (`cards::assess`) and runs the guard.
   Cards still streaming show "checking". At the end a final pass adds the checks across cards
   (coverage, "A without B"). Verdicts are published by statement id; each card's delegate looks its
   verdict up. The summary goes to the chip and a line to `logs/guard.jsonl`.
7. **Follow-ups.** A question (typed, a suggestion, or a `Term` chip's `@ToAssistant`) goes out with
   the conversation and the current program; the model answers with an edit-mode patch (only the
   statements that change), which openui-qt merges into the program. The patient view is a follow-up
   too, with the patient-language rules on. After a follow-up the rail scrolls to the first card it
   broke, or else the first it added.
8. **Export.** Verified cards only, grouped as in the rail, with key images windowed on the CPU and the
   fixed footer.

## OpenUI layer

- **Components** (`src/openui/library.cpp`): `Workspace` (the root: viewer, report pane, series strip,
  rail), `StudyViewport`, `ReportPane`, `SeriesStrip`, `Impression`, `Findings`, `Negatives`,
  `FindingCard`, `NegativeChip`, `Recommendation`, `Note`, `Term`, `Explainer`, `PinPrompt`. Their
  schemas say which props must be literal (quotes, ids, image numbers), so a computed quote is a schema
  error before the guard even sees it.
- **State:** `$series`, `$image`, `$window`, `$layout`, `$activeSentence`, `$audience`, `$lang`. The
  viewer is two-way bound: scrolling or dragging the window changes the state; a card click sets it.
- **Tools** (local, through openui-qt's tool provider): `listSeries`, `seriesInfo`, `pinFinding`,
  `markReviewed`, `exportSummary`.
- **Actions:** the renderer's `action` signal goes to `AppController::handleAction`, which runs
  `continue_conversation` (`@ToAssistant`) and refuses everything else.

## Viewer

- `SlicePane` uploads each slice once as a single-channel float texture: **R16F** where the GPU offers
  it (enough for HU, half the memory), R32F otherwise. Window and level are applied in the fragment
  shader (`src/viewer/shaders/slice.frag`), so dragging the window costs no upload. MONOCHROME1 is a
  shader flag. Under the software scene graph the slice is windowed on the CPU.
- `SliceSource` decodes on a thread pool into a memory-bounded cache and prefetches around the image
  on screen, nearest first.
- `StudyViewport` holds 1, 2 (side by side or stacked) or 4 panes. Each pane prints "Se 3 · Im 45"
  the way reports cite images, the window, orientation letters on every edge (from Image Orientation
  Patient), the value under the pointer and a ruler that measures in millimetres from Pixel Spacing.
- `burn-the-report --bench` scrolls 512² and 1024² synthetic series one image per frame for 600 frames.
  On Mesa llvmpipe (software OpenGL, no GPU) under Xvfb it measured 90.4 fps at 512² (p95 12.0 ms) and
  81.5 fps at 1024² (p95 13.5 ms), with no frame over 25 ms; the bench fails under 55 fps. On GitHub's
  ubuntu-24.04 runner, also llvmpipe, CI measured 70.3 fps at 512² (p95 19.4 ms) and 66.9 fps at 1024²
  (p95 16.1 ms), again with no frame over 25 ms.

## Why GDCM

The brief asks for a justified DICOM library. GDCM, over DCMTK and over writing a reader:

- **Codecs in the box.** GDCM ships IJG JPEG (8, 12 and 16 bit, lossless included), JPEG-LS (CharLS),
  JPEG 2000 (OpenJPEG) and RLE, and builds them from its own tree. DCMTK's free edition has no JPEG
  2000 decoder. CDs from real scanners use all of these, and
  `tst_study::transferSyntaxes` round-trips eight transfer syntaxes exactly.
- **One FetchContent away, on three platforms.** GDCM configures with CMake and needs nothing from the
  system (`GDCM_USE_SYSTEM_*` off), so Linux, macOS and Windows decode the same syntaxes from the same
  source.
- **License.** BSD-3-Clause for GDCM and permissive licenses for everything it bundles, compatible
  with an MIT app.
- **What we do not use.** GDCM's networking and its own viewer pieces are left out of the build.
- **Its weakness, handled.** GDCM trusts the lengths a file declares: a 7 KB file declaring a 3.7 GB
  element makes it allocate 3.7 GB (found by `fuzz_dicom`). `src/study/dicomcheck.cpp` walks every file's
  structure first, refusing lengths that overrun their container, nesting past 24 levels and deflated
  data sets that inflate past a bound. A file that fails is listed as skipped, with the reason.

## Threads

The UI thread runs QML, the controller, the guard and the network client (Qt Network is asynchronous).
Study import runs in `QtConcurrent` with progress and cancellation. Slice decoding runs on
`SliceSource`'s pool; thumbnails have their own decoder. OCR and PDF reading run in `QtConcurrent`.

## Capture and replay

`--capture DIR --fps N --script FILE` drives the app from a virtual clock: Qt Quick's animation driver,
the recorded stream's replay and the script's clicks, keys, typing, drags and calls all advance by
exactly one frame per frame, and each frame is written as a PNG. The demo video is made this way, from
the real app and a real recorded reply.

## Translation

Every string on screen goes through `qsTr`, `tr` or `QCoreApplication::translate`; messages written
for the model stay English. `i18n/burn-the-report_en.ts` is generated by `update_translations`, and
compiled translations are loaded from `:/i18n` for the user's locale. Report-language rules (negation,
units, identifiers) are language packs, not translations: adding a report language means adding a JSON
file, and `tst_guard::testPackDrivesEveryGuard` proves a new pack needs no code.
