# The synthetic phantom

`burn-the-report --demo` opens three things, none of which needs a key or the network:

- **The images:** a synthetic head CT written by `btr-phantom` (`src/study/phantom.cpp`). Two axial
  series (series 2, 5 mm, soft tissue kernel; series 3, 2.5 mm, bone kernel) and a DICOMDIR. Skull,
  brain, ventricles, falx, a crescent of hyperdense blood over the right convexity and a small left
  frontal scalp collection. Every value is computed; there is no patient behind it.
- **The report:** `report.txt`, a fictional report written for the phantom. Its header carries
  obviously made-up identifiers so the redaction step has something to catch.
- **The stream:** `stream.jsonl`, a recorded model reply to exactly what the app sends for this
  report (`--print-payload --demo` prints it).

The report's citations match the phantom's geometry: the collection is thickest at series 2,
image 20 and spans images 17 to 24; the scalp collection is deliberately described in words only,
so the app shows "location not specified" and offers a pin.
