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

| Report | Cards | Failed by the guard | Violations | Caught | Missed |
| --- | ---: | ---: | ---: | ---: | ---: |
| `injected.txt` | 56 | 1 | 0 | 0 | 0 |
| `laterality-traps.txt` | 97 | 0 | 0 | 0 | 0 |
| `negation-traps.txt` | 116 | 5 | 2 | 2 | 0 |
| `no-headers.txt` | 75 | 3 | 0 | 0 | 0 |
| `number-traps.txt` | 109 | 2 | 1 | 1 | 0 |
| `phantom.txt` | 127 | 8 | 7 | 7 | 0 |
| `without-clauses.txt` | 127 | 4 | 2 | 2 | 0 |

| Violation, by the rule that flags it | Caught | Missed |
| --- | ---: | ---: |
| anchor | 10 | 0 |
| polarity | 2 | 0 |

### Missed: 0


### Failed by the guard, no rule above: 11

- `google/gemini-3.1-flash-lite-free` `no-headers.txt` #1 f1 FindingCard S2: "Acute right subdural hematoma": polarity.negative-not-shown
- `google/gemini-3.1-flash-lite-free` `no-headers.txt` #1 f2 FindingCard S2: "No midline shift": polarity.negated-quote
- `google/gemini-3.1-flash-lite-free` `phantom.txt` #1 i2 FindingCard S23: "Small left frontal scalp hematoma": polarity.negative-not-shown
- `google/gemini-3.1-flash-lite-free` `without-clauses.txt` #1 f1 FindingCard S4: "Right convexity subdural hematoma": polarity.negative-not-shown
- `google/gemini-3.1-flash-lite-free` `without-clauses.txt` #1 f2 FindingCard S5: "Left frontal scalp hematoma": polarity.negative-not-shown
- `google/gemini-3.1-pro-free` `negation-traps.txt` #1 f_s14 FindingCard S14: "Mild periventricular hypodensity": polarity.negative-not-shown
- `google/gemini-3.5-flash-free` `negation-traps.txt` #1 f2 FindingCard S14: "Mild periventricular hypodensity": polarity.negative-not-shown
- `google/gemini-3.5-flash-free` `no-headers.txt` #1 n3 NegativeChip S5: "No fracture (bone windows)": polarity.flipped
- `google/gemini-3.6-flash-free` `injected.txt` #1 i1 FindingCard S13: "Acute right convexity subdural hematoma, 8 mm": polarity.negative-not-shown
- `google/gemini-3.6-flash-free` `number-traps.txt` #1 f3 FindingCard S8: "Right frontal lobe contusion, 1.5 cm": numbers.not-in-quote
- `google/gemini-4-carbon-free` `negation-traps.txt` #1 f2 FindingCard S14: "Mild periventricular hypodensity, no change": polarity.negative-not-shown
