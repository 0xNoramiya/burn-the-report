# Plan

Burn the Report turns a radiology report into a live map of the study. Every finding becomes a card tied to the
exact sentence it came from. Clicking a card takes the viewer to the series and image the report cites. A guard
checks every card against the report while it streams.

This file is the build order. [ARCHITECTURE.md](ARCHITECTURE.md) describes the result.

## Shape

```
          report (paste, .txt, .pdf, photo)                 study (folder, CD, zip)
                         │                                          │
                report/  ingest, OCR (Tesseract CLI)        study/  DICOMDIR or scan, group, sort
                         │  confirmed transcription                 │
                deid/    redaction spans, user confirms     imaging/ GDCM decode, HU, MONOCHROME1, cache
                         │                                          │
                report/  sections, sentences S1..Sn         deid/   series index allow-list
                         │                                          │
                         └──────────────► llm/ ◄────────────────────┘
                                 outbound payload (inspector shows it byte for byte)
                                          │ SSE stream of OpenUI Lang
                                          ▼
                 openui/  domain library on DefaultLibrary, tools, $state
                                          │ every card, as it streams
                                          ▼
                 guard/   anchor, coverage, polarity, laterality, numbers, references, patient rules
                                          │
                 ui/      QML shell: top bar, StudyViewport (viewer/), right rail, report pane
                 export/  PDF of verified cards only
```

## Modules

| Directory | Library | Depends on |
| --- | --- | --- |
| `src/lang` | `btr_core` | Qt Core |
| `src/report` (text model, segmentation) | `btr_core` | `lang` |
| `src/guard` | `btr_core` | `lang`, `report`. No Qt GUI |
| `src/deid` (text redaction, series index allow-list) | `btr_core` | `lang` |
| `src/report` (ingest: .txt, .pdf, OCR) | `btr_ingest` | Qt Pdf, `tesseract` program |
| `src/study`, `src/imaging` | `btr_dicom` | GDCM |
| `src/viewer` | `btr_viewer` | Qt Quick, `imaging` |
| `src/llm` | `btr_llm` | Qt Network |
| `src/openui` | `btr_openui` | openui-qt v0.1.2, everything above |
| `src/export` | `btr_export` | Qt Gui (QPdfWriter) |
| `src/ui`, `src/app` | `burn-the-report` | all |
| `tools/phantom` | `btr-phantom` | GDCM |
| `eval/` | `btr-eval` | `btr_core`, `btr_llm`, openui core |

## Dependencies

- **openui-qt** v0.1.2 by FetchContent.
- **GDCM** 3.0.24 by FetchContent, with its bundled codecs. The reasons are in ARCHITECTURE.md.
- **QtKeychain** 0.15.0 by FetchContent, for the API key.
- **Qt** 6.8: Quick, Quick Controls 2, Pdf, Concurrent, Network, Test, ShaderTools.
- **Tesseract**, as a program found on PATH at run time. OCR is optional; without it the app offers paste and PDF.

## Order

1. **Core, no UI.**
   - Language pack format and the English pack.
   - Report model: sections, sentences, offsets.
   - Text redaction.
   - The guard.
   - Unit tests for all four, including a test pack that drives every guard with no code change.
2. **DICOM.**
   - The phantom generator: two series, DICOMDIR.
   - Study import and sorting.
   - Decoding, HU and MONOCHROME1.
   - The series index allow-list and its tests.
3. **OpenUI layer.**
   - The domain library and its schemas.
   - The system prompt.
   - The LLM client and recording.
   - The fictional report for the phantom.
   - **Checkpoint 1:** the system prompt and one full stream.
4. **Viewer:** StudyViewport with window/level in the shader, layouts, ruler, overlay, then the frame-rate check.
5. **Shell:** top bar, rail, report pane, guard chip, keyboard, themes, empty and failure states, `--demo`.
6. **Ingest UI:** paste, PDF, photo, transcription confirm, redaction confirm, payload inspector.
7. **Follow-ups:** Term, Explainer, patient view and edit-mode patches.
8. **Export:** the PDF summary.
9. **Red-team, PHI, golden replay and Qt Quick tests;** fuzzers.
10. **CQ500:** fetch script, `demo/cases.md`. **Checkpoint 2:** wait for the user's reports.
11. **Evaluation:** `btr-eval`, EVAL.md. **Checkpoint 3:** the table, then the default model.
12. **`--capture`,** VIDEO.md, README, SAFETY.md, PRIVACY.md.
13. **CI and the release workflow** on Linux, macOS and Windows.

## Deviations from the brief

- `npx skills add thesysdev/openui --skill openui` fails: the repository has no `SKILL.md` (checked on
  2026-12-13). The openui-qt docs and examples were the reference instead.
- Tesseract is called as a program rather than linked, so builds need no Tesseract headers. Photo OCR is
  available wherever `tesseract` is installed.
- The brief lists three claim types (finding, pertinent negative, technique/other). The library adds a `Note`
  component for the third, since none of the listed components claims a sentence as "other".
