# Privacy

Burn the Report sends one thing off the machine: the redacted report text and a short series index, to
the model endpoint you configure, when you press **Send**. With a local endpoint, nothing of the report
leaves at all. The one other request is a **Monid lookup**, and only when you ask for one: a single
term, shown byte for byte first (below). Everything else stays local.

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
| Monid key | the system keychain, or `MONID_API_KEY` in the environment | Never written to a file |
| Monid lookups | memory only, until the report is closed | No: a term and what Wikipedia or Google Scholar said about it |
| Guard log | `logs/guard.jsonl` in the data folder | No: quotes come from the redacted text |
| Recordings of model exchanges (on by default, can be switched off) | `recordings/` in the data folder | No: made from the redacted payload |
| Pins and reviewed marks | a sidecar file beside the study, or in the data folder for a read-only disc | No: card ids and image numbers |
| PDF export | where you choose | No: verified cards, their quotes and key images; the footer says what it is |

`tst_app::identifiersNeverLeaveOrPersist` runs the bundled report, whose fictional header has a name,
MRN, accession number, date of birth, exam date and referring physician, through a live session
(first reply, follow-ups, patient view, an export) against a loopback endpoint. It then searches every
byte the endpoint received and every file the app wrote, PDF text included, for each of those values.

## Monid lookups

Under a verified Explainer card, **Read more** offers Wikipedia and Google Scholar. They run through
[Monid](https://monid.ai), which charges a prepaid wallet per call (about $0.00015 a lookup, from Monid's
provider Litescrape). What a lookup sends:

```
POST https://api.monid.ai/v1/run
{"endpoint":"/wikipedia/article","input":{"queryParams":{"language":"en","title":"subdural hematoma"}},"maxCost":0.001,"provider":"litescrape","tag":"burn-the-report"}
```

- **The term only.** It must be the term of a Term or Explainer card the guard verified, which means
  it is, word for word, in a redacted sentence of the report. It may hold only letters, spaces,
  hyphens and apostrophes, at most 60 characters and six words: no digits, so no sizes, dates, image
  or record numbers (`monid::termAllowed`). The sentence around it is never sent.
- **Shown first.** A sheet shows the URL, the exact bytes and the price. Nothing is sent until you
  confirm. `tst_app::monidLookupSendsOnlyTheTerm` checks that the bytes Monid receives are the bytes
  the sheet showed, and that the query holds the term and nothing else.
- **Capped.** Each run carries `maxCost` ($0.001): Monid refuses a run estimated above it. An
  idempotency key makes sure a retry is never charged twice.
- **Marked.** What comes back is shown under the card as plain text, labelled "Not from the report.
  Not checked by the guard." It is not in the PDF export. Its links open in your browser only when
  you click them, and only `http` and `https` links are kept.
- **Who sees the term.** Monid, its provider Litescrape, and Wikipedia or Google Scholar. Monid's
  terms and privacy policy apply to them. If even a term from your report should not leave, don't
  press **Read more**.
- **The demo** replays lookups recorded from Monid with the same bytes, and sends nothing.

## Network

- The model client talks to one URL, the configured endpoint. Redirects are refused (`tst_app`).
- The Monid client talks to `api.monid.ai` only, when you confirm a lookup. Redirects are refused
  (`tst_monid`).
- The interface (QML) has no network access: a custom network factory refuses every request, counts it
  and logs it. `--smoke` and `tst_app` require the count to be zero.
- There is no telemetry, no update check and no crash reporting.
- `--demo` replays recorded replies and makes no network request at all.

## Local mode

Any OpenAI-compatible endpoint works: Ollama, llama.cpp's server, vLLM or LM Studio on `localhost`. The
top bar then reads "Local" and no API key is needed. In local mode nothing leaves the machine, and a
vision model may transcribe photos of a printed report.
