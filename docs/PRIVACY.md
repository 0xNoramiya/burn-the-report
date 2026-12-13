# Privacy

Burn the Report sends one thing off the machine: the redacted report text and a short series index, to
the model endpoint you configure, when you press **Send**. Everything else stays local. With a local
endpoint, nothing leaves at all.

## What is sent

The request body is shown in the payload inspector before anything goes out, byte for byte, with its
size and the URL it goes to. `tst_app` checks that the bytes the endpoint receives are the inspector's
bytes. It holds:

1. The system prompt (generated from the component library; the same for every report).
2. The **series index**: for each series, only SeriesNumber, SeriesDescription, Modality,
   BodyPartExamined, the number of instances, the instance number range, SliceThickness,
   ConvolutionKernel and ImageType. Free-text fields are redacted like the report. Nothing else from the
   DICOM headers is read into the payload: no patient, institution, physician, operator, station, UID,
   date, time or private tags (`tst_study::seriesIndexIsAllowListedAndRedacted`).
3. The report's Findings, Impression, Technique, Comparison and History sentences, **after the
   redaction you confirmed**. The header (preamble) and the sign-off are never sent. Sentences that read
   like instructions to a model are replaced by a fixed placeholder (see [SAFETY.md](SAFETY.md)).
4. For a follow-up: the conversation so far (the same redacted text, the model's own replies) and your
   question.

**No pixel data is ever sent.** The model gets text only. Photo transcription by a vision model is
allowed only when the endpoint is local; otherwise photos are read by Tesseract on the machine.

## Redaction

Before the payload exists, the app highlights what it proposes to remove, and you confirm or change
each span. It proposes:

- names after labels and honorifics (Name, Patient, Mr., Mrs., Ms., Dr., ...), carried to every later
  mention of the same name;
- medical record, accession, account and insurance or member numbers after their labels;
- national ID and social-security style numbers;
- any run of 8 or more digits not explained otherwise, flagged for you to decide;
- phone numbers (international and common national formats) and email addresses;
- dates in numeric and month-name formats, dates of birth included;
- addresses after "Address";
- referring and copied physician lines (Referring physician, To:, Attn:, CC:).

The rules come from the language pack (`identifiers` and `months` in `src/lang/packs/en.json`).
`tests/tst_redact.cpp` covers every type in several regional formats, and clinical text that must be
left alone (measurements, series and image numbers, vertebral levels, doses, ratios and times).

## What is stored, and where

| What | Where | Holds identifiers? |
| --- | --- | --- |
| Settings (endpoint, model, theme, presets) | the app's data folder (`QStandardPaths::AppDataLocation`), `settings.ini` | No |
| API key | the system keychain (QtKeychain), or `OPENUI_API_KEY` in the environment | Never written to a file |
| Guard log | `logs/guard.jsonl` in the data folder | No: quotes come from the redacted text |
| Recordings of model exchanges (on by default, can be switched off) | `recordings/` in the data folder | No: made from the redacted payload |
| Pins and reviewed marks | a sidecar file beside the study, or in the data folder for a read-only disc | No: card ids and image numbers |
| PDF export | where you choose | No: verified cards, their quotes and key images; the footer says what it is |

`tst_app::identifiersNeverLeaveOrPersist` runs the bundled report, whose fictional header has a name,
MRN, accession number, date of birth, exam date and referring physician, through a live session
(first reply, follow-ups, patient view, an export) against a loopback endpoint. It then searches every
byte the endpoint received and every file the app wrote, PDF text included, for each of those values.

## Network

- The model client talks to one URL, the configured endpoint. Redirects are refused (`tst_app`).
- The interface (QML) has no network access: a custom network factory refuses every request, counts it
  and logs it. `--smoke` and `tst_app` require the count to be zero.
- There is no telemetry, no update check and no crash reporting.
- `--demo` replays recorded replies and makes no network request at all.

## Local mode

Any OpenAI-compatible endpoint works: Ollama, llama.cpp's server, vLLM or LM Studio on `localhost`. The
top bar then reads "Local" and no API key is needed. In local mode nothing leaves the machine, and a
vision model may transcribe photos of a printed report.
