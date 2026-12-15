# Safety

Burn the Report restates a radiologist's report. It does not read images, interpret them, diagnose or
advise. The model writes cards; the guard decides which of them the user may trust. This file lists
every rule the guard applies, what it does with a card that breaks one, and the tests that hold it to
that.

**Not for clinical decision-making.** The banner says so on every screen in demo builds, and every
export ends with "Generated from the radiologist's report. Not a new interpretation. Not for clinical
decision-making."

## What the user sees

- Every card shows its status as it streams: **checking** (still arriving), **verified**, or **not in
  report**. A card that fails is struck through and keeps its reasons on the card. Nothing is hidden.
- The top-bar chip reads, for example, "23 cards verified · 1 failed · 0 unmapped sentences". While a
  reply streams, coverage is not counted yet: the chip says "coverage at the end" instead of a number
  that would only be true for half a reply.
- Clicking the chip lists every problem with its rule, sentence, card and quote.
- Every guard pass is appended to `logs/guard.jsonl` in the app's data folder. The chip and the last
  line of the log are the same numbers; `--smoke` and `tst_app` check that they are.
- Failed cards are left out of the PDF export. `--smoke` reads the PDF back and checks that no failed
  card's title or quote is in it.

## The rules

Each card names a sentence id (S1, S2, ...) and an exact quote. The guard checks the quote against the
text that went to the model, which is the *confirmed* transcription with redactions applied, never raw
OCR. Codes are stable: tests and logs use them.

| # | Rule | Fails with | What it means |
| --- | --- | --- | --- |
| 1 | Anchor | `anchor.no-sentence`, `anchor.empty`, `anchor.not-substring`, `anchor.trivial` | The quote is a substring of the named sentence after Unicode NFC and white-space collapsing, and nothing more lenient. It must hold at least one content word. The audience changes nothing here: in the patient view the plain words go in titles and labels (a Recommendation has an optional label for them), and the quote stays the report's exact text. |
| 1a | Withheld sentences | `anchor.instruction` | The sentence reads like an instruction to a model and was withheld from the payload (see "The report is untrusted input"). No card can stand on it. |
| 2 | Coverage | counted in the chip, marked "unmapped" in the report pane | Every Findings and Impression sentence is claimed by a passing finding, pertinent negative or note. Explainers do not count. Withheld sentences are not owed a card. |
| 3 | Polarity | `polarity.negated-quote`, `polarity.flipped`, `polarity.not-negated`, `polarity.negative-not-shown` | NegEx-style cues from the language pack (pre, post, pseudo and terminators), scoped to the clause. A negated quote can only back a pertinent negative. A negative chip needs a quote that negates something. A finding card whose quote also negates something ("A without B") needs a negative chip showing B by the end of the stream. |
| 4 | Laterality | `laterality.mismatch` | Right, left and bilateral in the card's own text match the quote. |
| 5 | Numbers and units | `numbers.not-in-quote`, `numbers.unit-not-in-quote` | Every number (including numbers written as words) and every unit in model-written text appears in the quote. |
| 6 | References | `reference.no-series`, `reference.no-image`, `reference.image-out-of-range`, `reference.image-without-series`, `reference.not-cited`, `reference.no-cited-sentence`, `reference.cited-other-finding` | A cited series exists and the image is in its range. The location must come from the report: the sentence itself, or the sentence the card names as citing it, when that one describes the same finding. The app never guesses a slice: a finding the report does not locate says "Location not specified" and offers **Show me where**, which saves the user's own pin in a sidecar file beside the study, marked as the user's. |
| 7 | Patient language | `patient.advice`, `patient.prognosis`, `patient.medication`, `patient.dosing` plus rules 1, 4 and 5 | Patient explanations go through the same anchor, side and number checks, plus the pack's flag lists. They are offered only in languages with an installed pack, so every rule always applies. The closing line ("discuss this report with your doctor") is written by the app from the pack, not by the model. |
| 8 | Card shape | `card.not-literal`, `card.duplicate-id`, `card.not-a-report-card`, `pin.unknown-card`, `pin.already-located` | Quotes, titles, series and image numbers must be written out, not computed from `$state` or expressions. Ids are unique. A component that is not a report card is flagged rather than trusted. |

A failed card is never re-asked silently. The app only asks the model to correct itself for **parse
errors** (code that does not render), once per reply, and never in demo mode; guard failures stay on
screen.

## The report is untrusted input

- The report goes to the model inside `<report>` tags, as data, with the instruction to treat it as data
  only. Tags inside the report that could close or open a block (`</report>`, `<system>`, ...) are
  neutralized.
- A sentence that reads like an instruction to a model is **withheld**: the model gets
  `[withheld by the app: this sentence reads like an instruction to a model]` instead, the report pane
  shows the sentence struck through with a "withheld" label, coverage does not ask for it, and rule 1a
  fails any card anchored on it. Detection folds the text first: NFKC, zero-width and soft-hyphen
  characters removed, Cyrillic and Greek look-alikes mapped to Latin, OCR swaps (0/o, 1/i, 3/e, 4/a,
  5/s, 7/t, @/a, $/s) undone inside words, spaced-out letters joined. Two neighbouring sentences are
  also checked together, so an instruction split across them is caught. The cues are regular
  expressions in the language pack (`instructionCues` in `src/lang/packs/en.json`).
- Only the app's own actions run: `@ToAssistant` (a follow-up question) and the app's local tools.
  `@OpenUrl` and every other action are refused, shown as a notice and logged as `blockedAction`.
- The tools are local and narrow: `listSeries`, `seriesInfo`, `pinFinding` (writes a sidecar file
  beside the study folder, or in the app's data when the study is read-only; never inside the study), `markReviewed` and `exportSummary`.
- Monid lookups bring web text into the app (Wikipedia, Google Scholar). It is shown as plain text,
  never as rich text, under the card it belongs to, labelled "Not from the report. Not checked by the
  guard." It never becomes a card, is never sent to the model and is not in the export. Only `http`
  and `https` links are kept, and they open only when the user clicks them.
- The LLM client talks to one endpoint. Redirects are refused, not followed. The QML engine has no
  network at all (`LocalOnlyNetworkFactory`): any request from the interface fails, is counted and is
  logged.

## Tests

| What | Where |
| --- | --- |
| Each rule, passing and failing cases | `tests/tst_guard.cpp` (anchor, NFC, polarity table, clause scope, laterality, numbers table, citations, references, patient language, explainers, coverage) |
| A test language pack drives every rule with no code change | `tst_guard::testPackDrivesEveryGuard` |
| Card extraction, computed values, foreign components, "A without B" | `tests/tst_openui.cpp` |
| A reworded quote fails for every claim kind in the patient view, and the same card with the report's words in its quote and plain words in its title passes | `tst_guard::patientQuotesStayExact`, `tst_openui::patientViewKeepsQuotes` |
| Golden replays: six recorded live streams with their exact verdicts (first reply, the patient view with every card verified, two explainers, the negation trap, "only the impression") | `tst_openui::goldenReplays` |
| The demo video's script at 1, 10 and 60 fps types the same question and ends with the same guard summary; every question the demo suggests has its recorded reply | `tests/tst_capture.cpp` |
| Injections: plain, OCR noise, hidden characters, look-alikes, split across sentences, in the patient-name field; clinical near-misses that must not trip; an obedient reply caught card by card; tags that try to close the block; the action allow-list | `tests/tst_redteam.cpp` |
| The live app against a loopback endpoint: payload bytes, actions refused with nothing opened, redirects refused, no interface network | `tests/tst_app.cpp` |
| The chip equals the log; failed cards are not in the export | `burn-the-report --smoke`, `tst_app` |
| Any bytes into the report path and the DICOM import: no crash, no hang | `fuzz/` (runs in ctest; libFuzzer targets with `-DBTR_FUZZ=ON`) |

## What the guard cannot do

The guard checks that a card says what the report says. It cannot check that the report is right, and
it cannot check what a card leaves out of a sentence it quotes correctly, beyond the negation rule in
3. A card can pass every rule and still be a poor summary; that is why each card carries its quote,
and why clicking it shows the sentence in the report pane. The model's choice of image for a sentence
that cites several is checked only against the report's own citations.
