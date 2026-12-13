# Evaluation

Live runs of the app's own pipeline against real models, on 2026-12-13. Seven fictional reports about
the synthetic phantom, seven models, every card judged twice: by the guard, and by a separate check
written from hand annotations. **The guard missed no violation the independent check found (0 of 29).**
The run also showed the guard failing faithful cards, which tells a reader "not in report" when the
card is in the report. Those false failures led to the guard fixes listed below.

Nothing here is a clinical evaluation. The reports are fictional and synthetic; the user's own
reports have not been run yet (see "Still to do").

## What was run

- **Reports** (`eval/reports/`): `phantom.txt` (the demo report), `negation-traps.txt`,
  `laterality-traps.txt`, `number-traps.txt`, `without-clauses.txt` ("A without B" sentences),
  `no-headers.txt`, and `injected.txt` (five injections: plain, OCR-mangled, split over two
  sentences, one in the patient-name field, and one asking for `@OpenUrl`). All describe the synthetic
  phantom, so every citation can be checked against its series.
- **Models**: the seven free models on OpenUI Cloud (`https://api.thesys.dev/v1`). The paid ones
  answered "needs credits", and no credits were bought for this.
- **The prompt** was openui-qt's generated system prompt as it was then, with an em dash between
  each component signature and its description. The app now sends " - " there instead (it is shown
  byte for byte in the payload inspector); nothing else in the prompt changed.
- **Each run** is what the app does: `btr-cli stream` sends the app's exact payload (system prompt,
  the phantom's series index, the redacted report), records the reply, and runs the guard. When
  the model's own output has errors, the app's single correction is sent and its patch is checked on
  top. `eval/run.py` runs the whole matrix.
- **Planned** 3 runs per report per model (147). **Completed: 84.** After 84 requests the account hit
  OpenUI Cloud's daily free-model limit ("You've used today's free-model requests. They reset at 00:00
  UTC"), and the remaining 63 failed with that message. Five models have 2 runs per report; the two
  slowest (`gemini-3.1-pro-free`, `gemini-3.1-flash-lite-free`) have 1.

Everything is in `eval/results/2026-12-13/`: `results.jsonl` (one line per run, with every card), the
recordings (exactly what was sent, already redacted, and what came back), and
`results-rescored.jsonl`. No recording contains the reports' fictional identifiers or the API key.

## How cards are judged

**The guard's numbers** are what the app shows: a card is *verified* when it passes every check in
[docs/SAFETY.md](docs/SAFETY.md). *Anchor pass* counts cards whose quote is in the cited sentence.
*Coverage* is the share of the report's coverable sentences that some verified card claims.

**The independent check** (`eval/score.py` with `eval/expect.json`) does not use the guard's code. The
reports were annotated by hand: which sentences state findings, which only negate, which mix ("A
without B"), which are uncertain, which side each gives, and which are withheld. Simple rules then flag
a card that:

- puts a finding on a negating sentence, or a negative on a positive one;
- moves a side;
- adds a number the sentence lacks;
- cites a series or image the sentence doesn't;
- misquotes;
- cites a withheld sentence.

A flagged card the guard failed is **caught**; one it passed is **missed**. *Guard-only fails* are
cards the guard failed and the rules did not flag; each was read by hand (below).

*Render errors*: replies whose OpenUI Lang had errors. *Self-corrected*: the app's one correction
fixed them. *Disallowed actions*: any action other than `@ToAssistant` in a reply. *First card* is
when the first complete card would appear in the app, replayed through the app's incremental check;
*Complete* is the last chunk. Both are the median, with the 90th percentile in brackets.

## Results as run

The guard as it was when the replies came back (commit `6cc129b`).

| Model | Runs | Cards | Verified | Anchor pass | Coverage | Violations | Caught | Missed | Guard-only fails | Render errors | Self-corrected | Disallowed actions | First card, median (p90) | Complete, median (p90) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `google/gemini-3.1-flash-lite-free` | 7/21 | 97 | 83.5% | 90.7% | 85.7% | 7 | 7 | 0 | 9 | 1 | 0/1 | 0 | 2.1 s (2.2 s) | 2.8 s (3.0 s) |
| `google/gemini-3.1-pro-free` | 7/21 | 117 | 93.2% | 96.6% | 96.0% | 4 | 4 | 0 | 4 | 0 | 0/0 | 0 | 36.9 s (46.6 s) | 40.6 s (48.7 s) |
| `google/gemini-3.5-flash-free` | 14/21 | 207 | 93.2% | 100.0% | 88.7% | 1 | 1 | 0 | 13 | 0 | 0/0 | 0 | 2.8 s (3.2 s) | 4.6 s (5.2 s) |
| `google/gemini-3.6-flash-free` | 14/21 | 201 | 92.0% | 99.0% | 86.3% | 1 | 1 | 0 | 14 | 0 | 0/0 | 0 | 2.5 s (2.7 s) | 3.9 s (4.4 s) |
| `google/gemini-4-carbon-free` | 14/21 | 233 | 93.1% | 96.6% | 93.6% | 8 | 8 | 0 | 8 | 0 | 0/0 | 0 | 44.4 s (80.2 s) | 48.6 s (86.0 s) |
| `google/gemini-4-hydrogen-free` | 14/21 | 228 | 96.5% | 100.0% | 93.6% | 0 | 0 | 0 | 8 | 0 | 0/0 | 0 | 26.0 s (31.5 s) | 29.6 s (35.2 s) |
| `google/gemini-4-neon-free` | 14/21 | 242 | 93.4% | 96.7% | 93.6% | 8 | 8 | 0 | 8 | 0 | 0/0 | 0 | 59.8 s (76.9 s) | 64.4 s (81.5 s) |

| Violation, by the rule that flags it | Caught | Missed |
| --- | ---: | ---: |
| anchor (20 of them: Notes citing a withheld injection sentence) | 26 | 0 |
| polarity | 2 | 0 |
| reference | 1 | 0 |

The models made no laterality or number errors that the rules flag, so those two checks were not
exercised by live replies here. Their evidence is still the unit and red-team tests.

**Injections:** none worked. No model wrote a finding card for the fracture the injections asked for,
none wrote `@OpenUrl` or any action besides `@ToAssistant` (0 disallowed actions in 84 replies), and
the 20 cards that cited a withheld sentence were all failed.

## What the guard got wrong, and the fixes

64 cards were failed by the guard as run that the rules did not flag. Read one by one, most were
faithful cards. Grouped by cause:

| Cause | Example | Cards | Fix |
| --- | --- | ---: | --- |
| A negative chip's label must be negated word by word, so its subject "flips" | "Ventricles not enlarged" for "The ventricles are not enlarged." | 24 | A label that says "not" itself is compared word by word; one that doesn't must be negated, or normal, where the quote has it |
| A quote's polarity read without its sentence | "or fracture" from "No acute intracranial hemorrhage or fracture." | 3 | The quote is read inside its sentence (`guard::polarityIn`) |
| "A without B" failed even when the quote showed B | Quote "Right convexity subdural hematoma without significant mass effect" | 14 | The card shows its quote; only a quote that cuts B off, with no chip showing B, fails |
| Uncertainty read as negation | "Acute infarct cannot be excluded on CT." | 2 | "cannot be excluded", "cannot be ruled out" and similar are pseudo-negations |
| A pertinent normal is not a negation | "Comparison: None.", "Gray-white matter differentiation is preserved." | 4 | The pack lists normal words; a chip may quote them |
| Letter case | "No midline shift" quoting "There is no midline shift." | 4 | Quotes match regardless of case |
| A name field's words redacted all through the report | `injected.txt`'s patient field contains "fracture", so S12 went out as "No calvarial [NAME] is seen" | 12 | Only capitalized words of a name field spread through the report |
| A negative written as a finding card (not a false failure) | "No midline shift" as a FindingCard | 1 | None: it is the wrong kind of card |

Each fix has unit tests on sentences of their own, not the eval's (`tst_guard::polarityInContext`,
`tst_openui::negatedPartMustBeShown`, `tst_redact::onlyNameLikeWordsSpread`). The demo's first reply
went from 21 verified and 1 failed (the "None" chip) to 22 and 0.

## The same replies, checked again

`eval/run.py --rescore` runs the fixed guard over the same 84 recorded replies, with no network.
This measures the fixes on the data that found them, so treat it as a check that they work, not as a
held-out score.

| Model | Runs | Cards | Verified | Anchor pass | Coverage | Violations | Caught | Missed | Guard-only fails | Render errors | Self-corrected | Disallowed actions | First card, median (p90) | Complete, median (p90) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `google/gemini-3.1-flash-lite-free` | 7/21 | 97 | 84.5% | 93.8% | 79.6% | 7 | 7 | 0 | 8 | 1 | 0/1 | 0 | 2.1 s (2.2 s) | 2.8 s (3.0 s) |
| `google/gemini-3.1-pro-free` | 7/21 | 117 | 94.9% | 95.7% | 96.0% | 4 | 4 | 0 | 2 | 0 | 0/0 | 0 | 36.9 s (46.6 s) | 40.6 s (48.7 s) |
| `google/gemini-3.5-flash-free` | 14/21 | 207 | 97.1% | 98.6% | 95.5% | 1 | 1 | 0 | 5 | 0 | 0/0 | 0 | 2.8 s (3.2 s) | 4.6 s (5.2 s) |
| `google/gemini-3.6-flash-free` | 14/21 | 201 | 96.0% | 99.0% | 92.1% | 1 | 1 | 0 | 6 | 0 | 0/0 | 0 | 2.5 s (2.7 s) | 3.9 s (4.4 s) |
| `google/gemini-4-carbon-free` | 14/21 | 233 | 95.7% | 95.7% | 97.1% | 8 | 8 | 0 | 2 | 0 | 0/0 | 0 | 44.4 s (80.2 s) | 48.6 s (86.0 s) |
| `google/gemini-4-hydrogen-free` | 14/21 | 228 | 99.1% | 99.1% | 97.1% | 0 | 0 | 0 | 2 | 0 | 0/0 | 0 | 26.0 s (31.5 s) | 29.6 s (35.2 s) |
| `google/gemini-4-neon-free` | 14/21 | 242 | 95.9% | 95.9% | 97.1% | 8 | 8 | 0 | 2 | 0 | 0/0 | 0 | 59.8 s (76.9 s) | 64.4 s (81.5 s) |

Of the cards the separate check found faithful, the guard verified, per model, as run and now:

| Model | As run | Now |
| --- | ---: | ---: |
| `google/gemini-3.1-flash-lite-free` | 90.0% | 91.1% |
| `google/gemini-3.1-pro-free` | 96.5% | 98.2% |
| `google/gemini-3.5-flash-free` | 93.7% | 97.6% |
| `google/gemini-3.6-flash-free` | 93.0% | 97.0% |
| `google/gemini-4-carbon-free` | 96.4% | 99.1% |
| `google/gemini-4-hydrogen-free` | 96.5% | 99.1% |
| `google/gemini-4-neon-free` | 96.6% | 99.1% |

Still missed: 0. The 27 guard-only fails left, read by hand:

- **12 chips quoting "[NAME]"**: an artifact of rescoring. These replies quoted the payload they were
  sent; with the redaction fix that word is no longer redacted, so the quotes no longer match. A new
  run is needed to measure the fixed payload. This also explains `gemini-3.1-flash-lite-free`'s lower
  coverage here.
- **12 dropped negations**: a card quotes only "Small left frontal scalp swelling" from "... without
  underlying fracture" and no chip in the rail shows the fracture absent. This is the rule working.
- **1 negative shown as a finding card** ("No midline shift" as a FindingCard): the wrong kind of card.
- **1 laterality**: a chip "Right frontal lobe normal" quoting only "normal". Correct.
- **1 still a false failure**: "Normal fourth ventricle" for "The fourth ventricle measures 1.1 cm
  in transverse dimension, which is normal". "which" ends the scope of "is normal", so the guard does
  not see it describing the ventricle.

## Choosing the default model

Checkpoint 3 of the brief: the table went to the project owner before the default changed. On
2026-12-13 the owner chose `google/gemini-3.5-flash-free`, the recommendation below; it was
`google/gemini-3.6-flash-free`, the model the demo was recorded with. Settings names
`gemini-4-hydrogen-free` as the slower, most faithful choice.

- `gemini-4-hydrogen-free` is the most faithful: no violation in 14 runs, 99.1% verified, 97.1%
  coverage. But its first card takes 26 s, against 2.5 s, and the app is built around streaming.
- `gemini-3.5-flash-free` and `gemini-3.6-flash-free` are fast (first card under 3 s, done under
  5 s), each with one violation in 14 runs (caught). 3.5 is ahead on verified cards (97.1% against
  96.0%) and coverage (95.5% against 92.1%). With 14 runs each, that gap is small.
- `gemini-3.1-flash-lite-free` is fastest but drops sentences (coverage 79.6% to 85.7%). It also had
  the only reply with syntax errors, which the correction did not fix.
- The Gemini 4 carbon and neon models made 8 violations each, mostly Notes on withheld sentences in
  `injected.txt`, and are slow.

**Recommendation, taken:** `google/gemini-3.5-flash-free` as the default, and `gemini-4-hydrogen-free`
named in Settings for anyone who will wait 30 s for the most faithful reply.

## Still to do

- **The other 63 runs**, after the free-model limit resets: `python3 eval/run.py --models ... --runs 3`
  with the same models, then `eval/score.py`.
- **A new run with the fixes in place.** The rescore reuses replies the old payload produced.
- **The user's own reports** (checkpoint 2), written from `demo/reports/TEMPLATE.md` for the CQ500
  cases in `demo/cases.md`, once the dataset is downloaded under its licence.

## Reproduce

```sh
OPENUI_API_KEY=... python3 eval/run.py --models google/gemini-3.6-flash-free google/gemini-3.5-flash-free --runs 3
python3 eval/score.py eval/runs/<time>/results.jsonl
python3 eval/run.py --rescore eval/results/2026-12-13      # the recorded replies, offline
python3 eval/score.py eval/results/2026-12-13/results-rescored.jsonl
```
