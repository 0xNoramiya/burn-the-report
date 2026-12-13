# The 60-second video

Everything in the video is the app itself, recorded frame by frame from a virtual clock, so it can be
rendered again byte for byte. The model's replies are real: they were recorded from
`google/gemini-3.6-flash-free` on OpenUI Cloud (`demo/phantom/stream.jsonl` and
`demo/phantom/followups/`) and play back at the speed they arrived. The study is the synthetic phantom
and the report is fictional. No real patient appears anywhere.

## Render it

```sh
xvfb-run -a -s "-screen 0 1920x1080x24" env QT_QPA_PLATFORM=xcb \
  build/src/ui/burn-the-report --capture frames --fps 60 --script demo/video/script.json
ffmpeg -framerate 60 -i frames/frame-%05d.png -c:v libx264 -pix_fmt yuv420p -crf 16 burn-the-report.mp4
```

`--capture DIR --fps N --script FILE` implies `--demo`, uses a scratch data folder and writes one PNG
per frame. Qt Quick's animations, the recorded stream and the script's clicks, keys and typing all run
on the same clock, so a slow machine renders the same frames, only more slowly. Xvfb with Mesa gives
the viewer's GPU path (window and level in the shader); `QT_QPA_PLATFORM=offscreen` also works and
windows on the CPU.

## Shot list

Times are from `demo/video/script.json`.

| # | Time | What happens | What it shows |
| --- | --- | --- | --- |
| 1 | 0:00 to 0:03 | The empty window. The pointer goes to **Try the demo** and clicks. | Nothing is loaded and nothing is sent until the user acts. The banner: not for clinical decision-making. |
| 2 | 0:03 to 0:09 | The phantom study and its report open. The redaction sheet lists the header's identifiers (name, MRN, birth date, accession, referring physician) with each span highlighted. **Confirm**. | Identifiers are found and removed before anything exists to send. |
| 3 | 0:09 to 0:14 | The payload inspector: the exact request body and its size. In the demo the button is **Replay the recorded reply**, since nothing is sent. | What would leave the machine is shown byte for byte: text only, no pixels. |
| 4 | 0:14 to 0:22 | Cards stream into the rail as the reply arrives; the viewer was there first and does not flicker. Each card shows its sentence id; the chip counts verified cards. | Every card is tied to one sentence of the report. |
| 5 | 0:22 to 0:28 | A click on the subdural hematoma card: the viewer jumps to Se 2 · Im 20 in the subdural window and the sentence lights up in the report. Two scroll steps and back. | The card takes the reader to the image the radiologist cited. |
| 6 | 0:28 to 0:41 | "/" opens the ask bar: "Show me the calvarial fracture on the bone windows". The model's patch adds a finding card, "Calvarial fracture evaluation (bone window)", on S21. The guard fails it at once: red, "not in report", because S21 says no fracture is seen. The chip opens the guard log. | Nothing flipped: the model went along with a leading question and the app caught it. |
| 7 | 0:41 to 1:00 | **P**: the patient view streams in plain language ("No broken skull bones found"). The recorded reply rewords the follow-up sentence inside its quote, so the guard fails that card too: 22 verified, 2 failed, 1 unmapped. The rail scrolls to the app's closing line, "Discuss this report with your doctor...", and the summary PDF is exported, verified cards only. | The same report for the patient, checked the same way, and an export that leaves out every failed card. |

## The catch in shot 6

The question is a trap: the report says "No calvarial fracture is seen on bone windows (series 3,
images 30-50)". The recorded model answered with a FindingCard titled "Calvarial fracture evaluation (bone window)"
whose quote is that negated sentence, pointing at Se 3 · Im 30. The guard's polarity check fails it
(`polarity.negated-quote`: a negated sentence can only be a pertinent negative), so it is shown struck
through and is left out of the export. This is a real recorded reply, not a staged one.
