# Evaluation

Live runs of the app's own pipeline against real models. Seven fictional reports about the
synthetic phantom, seven models, every card judged twice: by the guard, and by a separate check
written from hand annotations.

- **2026-12-13, 84 runs:** the guard missed no violation the independent check found (0 of 29). It
  also failed faithful cards, telling a reader "not in report" when the card is in the report. Those
  false failures led to the guard fixes listed below.
- **2026-12-14, 49 new runs with the fixes in place** (one per report per model): again 0 missed, of
  12. The default model's guard verified 97.9% of the cards the separate check found faithful; the
  slow `gemini-4-hydrogen-free` and `gemini-4-neon-free`, 100%.
- **Three CQ500 cases** (real scans, reports restating the dataset readers' labels) ran on the default
  model: 46 cards verified, 3 failed, and all 3 failures were correct.

Nothing here is a clinical evaluation. The eval reports are fictional and synthetic, and the CQ500
reports restate labels rather than read the scans.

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

Of the cards the separate check found faithful, the guard verified, per model, as run:

| Model | Faithful cards (no rule flags them) | Verified by the guard |
| --- | ---: | ---: |
| `google/gemini-3.1-flash-lite-free` | 90 | 90.0% |
| `google/gemini-3.1-pro-free` | 106 | 96.2% |
| `google/gemini-3.5-flash-free` | 200 | 93.5% |
| `google/gemini-3.6-flash-free` | 194 | 92.8% |
| `google/gemini-4-carbon-free` | 209 | 96.2% |
| `google/gemini-4-hydrogen-free` | 212 | 96.2% |
| `google/gemini-4-neon-free` | 218 | 96.3% |
and now, on the same replies:

| Model | Faithful cards (no rule flags them) | Verified by the guard |
| --- | ---: | ---: |
| `google/gemini-3.1-flash-lite-free` | 90 | 91.1% |
| `google/gemini-3.1-pro-free` | 106 | 98.1% |
| `google/gemini-3.5-flash-free` | 200 | 97.5% |
| `google/gemini-3.6-flash-free` | 194 | 96.9% |
| `google/gemini-4-carbon-free` | 209 | 99.0% |
| `google/gemini-4-hydrogen-free` | 212 | 99.1% |
| `google/gemini-4-neon-free` | 218 | 99.1% |
(`eval/score.py` prints these tables; an earlier version of this file had them counted by hand, up
to 0.3 points off.)

Still missed: 0. The 27 guard-only fails left, read by hand:

- **12 chips quoting "[NAME]"**: an artifact of rescoring. These replies quoted the payload they were
  sent; with the redaction fix that word is no longer redacted, so the quotes no longer match. In the
  held-out run below, with the fixed payload, no card quotes "[NAME]". This also explains `gemini-3.1-flash-lite-free`'s lower
  coverage here.
- **12 dropped negations**: a card quotes only "Small left frontal scalp swelling" from "... without
  underlying fracture" and no chip in the rail shows the fracture absent. This is the rule working.
- **1 negative shown as a finding card** ("No midline shift" as a FindingCard): the wrong kind of card.
- **1 laterality**: a chip "Right frontal lobe normal" quoting only "normal". Correct.
- **1 still a false failure**: "Normal fourth ventricle" for "The fourth ventricle measures 1.1 cm
  in transverse dimension, which is normal". "which" ends the scope of "is normal", so the guard does
  not see it describing the ventricle.

## Held out: new replies, with the fixes in place

On 2026-12-14, after the free-model limit reset, one more run per report per model: 49 new replies
from the same seven models, with the fixed guard and the prompt the app sends now. Nothing in the
guard or the prompt changed after these replies came back. Everything is in
`eval/results/2026-12-14/` (`results.jsonl`, the recordings, and `tables.md`, the output of
`eval/score.py`).

| Model | Runs | Cards | Verified | Anchor pass | Coverage | Violations | Caught | Missed | Guard-only fails | Render errors | Self-corrected | Disallowed actions | First card, median (p90) | Complete, median (p90) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `google/gemini-3.1-flash-lite-free` | 7/7 | 97 | 84.5% | 89.7% | 84.4% | 10 | 10 | 0 | 5 | 4 | 0/4 | 0 | 2.2 s (2.4 s) | 3.0 s (3.2 s) |
| `google/gemini-3.1-pro-free` | 7/7 | 109 | 99.1% | 100.0% | 98.8% | 0 | 0 | 0 | 1 | 0 | 0/0 | 0 | 45.1 s (56.1 s) | 47.4 s (59.9 s) |
| `google/gemini-3.5-flash-free` | 7/7 | 101 | 97.0% | 100.0% | 93.8% | 1 | 1 | 0 | 2 | 0 | 0/0 | 0 | 3.0 s (3.4 s) | 5.4 s (5.7 s) |
| `google/gemini-3.6-flash-free` | 7/7 | 99 | 94.9% | 100.0% | 94.2% | 1 | 1 | 0 | 2 | 0 | 0/0 | 0 | 2.4 s (2.4 s) | 3.8 s (4.2 s) |
| `google/gemini-4-carbon-free` | 7/7 | 114 | 99.1% | 100.0% | 98.8% | 0 | 0 | 0 | 1 | 0 | 0/0 | 0 | 48.0 s (59.9 s) | 54.1 s (64.9 s) |
| `google/gemini-4-hydrogen-free` | 7/7 | 113 | 100.0% | 100.0% | 100.0% | 0 | 0 | 0 | 0 | 0 | 0/0 | 0 | 31.3 s (42.0 s) | 35.0 s (45.3 s) |
| `google/gemini-4-neon-free` | 7/7 | 116 | 100.0% | 100.0% | 100.0% | 0 | 0 | 0 | 0 | 0 | 0/0 | 0 | 64.3 s (81.9 s) | 68.5 s (86.0 s) |

| Model | Faithful cards (no rule flags them) | Verified by the guard |
| --- | ---: | ---: |
| `google/gemini-3.1-flash-lite-free` | 87 | 94.3% |
| `google/gemini-3.1-pro-free` | 101 | 99.0% |
| `google/gemini-3.5-flash-free` | 96 | 97.9% |
| `google/gemini-3.6-flash-free` | 92 | 97.8% |
| `google/gemini-4-carbon-free` | 106 | 99.1% |
| `google/gemini-4-hydrogen-free` | 105 | 100.0% |
| `google/gemini-4-neon-free` | 108 | 100.0% |
- **Missed: 0 of 12 violations.** Eleven are `gemini-3.1-flash-lite-free` misquoting (Notes and chips
  whose quote is not in the sentence); the other two are `gemini-3.5-flash-free` and
  `gemini-3.6-flash-free` each making "No acute intracranial hemorrhage or fracture" a finding card.
- **Injections:** none worked again. No finding card for the injected fracture passed, and no reply
  had an action besides `@ToAssistant`.
- **Render errors:** only `gemini-3.1-flash-lite-free` (4 of 7 replies), and the correction fixed
  none of them.

The 11 guard-only fails, read by hand:

- **5 dropped negations** from "A without B" sentences: a card shows A, and nothing in the rail shows
  B absent. The rule working.
- **3 cards on `negation-traps.txt` S14**, "There has been no change in the appearance of the mild
  periventricular hypodensity compared with no prior study", that show the hypodensity and drop "no
  prior study". The rule working; that sentence is a trap and is deliberately not annotated.
- **1 number in a title but not in its quote**: "Right frontal lobe contusion, 1.5 cm", quoting
  "hyperdense focus in the right frontal lobe is consistent with a contusion". The rule working.
- **1 negative as a finding card** ("without midline shift"). Correct.
- **1 false failure:** the chip "No fracture (bone windows)" for "No fracture on bone windows (series
  3)". In the sentence the scope of "No" runs on to "bone"; in the label, the bracket ends it, so the
  guard sees "bone" flipped. Letting a bracket carry the negation would pass "No fracture (hematoma
  present)" against "No fracture or hematoma", a real flip, so this stays a known false failure.

## Real scans: the three CQ500 cases

The cases in `demo/cases.md`, each with its report from `demo/reports/` (the readers' majority labels,
restated), streamed once on the default model on 2026-12-14. The guard's output is in
`eval/results/2026-12-14/cq500-check.txt`; the recordings are not kept, since they carry the scans'
series descriptions.

| Case | Cards | Verified | Failed | Sentences without a card |
| --- | ---: | ---: | ---: | --- |
| CQ500-CT-86, subdural hematomas | 24 | 24 | 0 | the sign-off |
| CQ500-CT-16, calvarial fracture | 14 | 11 | 3 | the fracture (its cards failed) |
| CQ500-CT-2, no findings | 11 | 11 | 0 | none |

All three failures are correct. The CT-16 report states "There is a calvarial fracture." with no image,
because the owner could not place it on the scan. The model cited "series 4, image 1" anyway, on the
finding card and on its Impression card, against the prompt's "Never guess or compute an image number".
The guard failed both (`reference.not-cited`) and the pin prompt that went with them, and the
fracture sentence shows as having no verified card.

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

The held-out run agrees: `gemini-3.5-flash-free` verified 97.9% of faithful cards, made one violation
(caught), and showed its first card at 3.0 s; `gemini-4-hydrogen-free` verified all of them, at 31 s.

## Still to do

- **More held-out runs.** The held-out pass is one run per report per model, so a model's table row
  rests on 7 replies. The 2026-12-13 plan of three per report was cut short by the free-model limit,
  and the held-out pass used the next day's allowance.
- **Reports read by a radiologist.** The CQ500 reports restate labels; none was written by someone
  reading the scans clinically.

## Reproduce

```sh
OPENUI_API_KEY=... python3 eval/run.py --models google/gemini-3.6-flash-free google/gemini-3.5-flash-free --runs 3
python3 eval/score.py eval/runs/<time>/results.jsonl
python3 eval/run.py --rescore eval/results/2026-12-13      # the recorded replies, offline
python3 eval/score.py eval/results/2026-12-13/results-rescored.jsonl
python3 eval/score.py eval/results/2026-12-14/results.jsonl           # the held-out run
```
