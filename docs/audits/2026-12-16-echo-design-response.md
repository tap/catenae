<!-- Copyright 2026 Timothy Place -->

# The response to the audit of the echo's design

The audit is `2026-12-16-echo-design.md`: 43 findings, 9 of them major, on `docs/design/echo.md`
and its sketch at commit `084bdb5`. This file records what was done about it. It is a record: it is
not kept up to date with the design, and where the two differ the design is right, and `PLAN.md`
over both. Nothing of the echo is built, and no contract header has changed.

"Design" below is `docs/design/echo.md` at the commit that adds this file, and a number one of its
sections. The sketch was revised with it: the stage, `measure.cpp` (now nine sections, `measure N`
running one), the workloads' driver, `count.py` and `fit_mix.py`. The numbers below are the revised
sketch's, each with the program that prints it, written as the design writes them: `measure` with
its section, `table` with its number over the counts made again on the five keys from clean
builds, and `fit_mix`. The sketch's `README.md` has each command in full.

The lead's program, `docs/sketches/echo/audit/lead.cpp`, now builds over
`audit/echo_sketch_as_audited.h`, a copy of the stage as it was audited, so it prints what the
record quotes. One of its quotes was the lead's own error: the fold at a speed of 13.2, "lands at
0.360 with 47.0 %", came from a line whose longest, 60,000 frames, was below where a read at that
speed starts (about 100,000 frames), so the read was held at the longest for part of the window.
`measure 3` runs the same tone over a line of 120,000 frames and finds 99.9 % at the fold. The
finding stands, and more strongly: the tone folds whole.

## The decisions

The audit left seven choices to the maintainer, Q1 to Q7, each with the lead's recommendation. The
maintainer answered them on 2026-12-16, six as recommended; Q5 the maintainer chose the other way.
They are the design's E17 to E23, in order.

| Choice | The problem | Decided | Where |
|---|---|---|---|
| Q1 (findings 5, 6) | The tail ignored the loop stage's memory and latency, and the residue counted the repeats from full scale. | E17. `tail_frames()` is a bound for any loop stage of gain at most 1, `(longest + 1 + loop tail)(repeats + 1) + span`, the repeats counted from the line's largest level, 1/(1 - \|feedback\|). The practical tail is the same count without the loop's tail, its card stating where it was measured to cover the default loop. Both saturate. `measure 6`: the bound covers every row of thirteen, at 4.3 to 4.6 times the output's at 4800 frames and up to 392 times at 33; the practical tail fails below 1000 frames with the DC blocker, below 4800 with a low-pass, and wherever the loop has a latency. The residue after the practical tail is 8.8e-7 and 4.2e-7 at feedbacks of 0.9 and 0.99, under 1e-25 after `tail_frames()`. | design 3.4, 5.2; `echo_sketch.h`, `measure.cpp` |
| Q2 (8, note 40) | The `float` tolerance held only at a time the trial's own read point holds exactly. | E18. The model is the trial's arithmetic in `double`, whatever the format compared with it, at any time, to a feedback of 0.99, relative to the output's peak: 1e-5 in `float`, 1e-11 in `double`. `measure 1`: 7.44e-6 in `float` (100.6 frames, 0.99), 5.6e-12 in `double`; the controlled form under an LFO, 2.12e-6 and 1.77e-12 at worst. | design 8.3; `measure.cpp` |
| Q3 (11) | Subnormals were not stated. | E19. Stated: under flush-to-zero (AOU-008) the DC blocker's state falls to 0; with it off a subnormal from frame 73,856, `y1` at 6.782e-43, a call of 64 frames some 40 times as long, about 24,000 ns against 560 ns on one host (`measure 6`). The battery runs the residue under both. | design 3.4 |
| Q4 (12, N7) | A NaN reached the output at a mix and a feedback of 0. | E20. N7 stands. The card states a non-finite input leaves the output non-finite until a reset at any mix and feedback, 0 included; `measure 5` at the four: first NaN at frame 640, last finite at 10,237. | design 5.3, 10 (N7) |
| Q5 (9, 13) | `unit::frames` had no fixed-point format, against CAT-UNIT-001 and 002. | E21, the maintainer's own over the recommendation: Q23.8 in an `int32_t` now, a named format `q23_8` beside `q7_24`, 8,388,607 frames to 1/256. CAT-UNIT-001 names five units with a format each; CAT-UNIT-002 holds unchanged; no stage is refused for want of a format. N11 is superseded. | design 2.3, 7.1, 8.2, 10, 11 |
| Q6 (10) | With the delay gone nothing was left of `trial/`. | E22. `trial/` goes whole in the first pull request, its option, check directories, style step and `NOTICE.md` rows with it; T1 to T14 move to `docs/trial.md`, which D61, D62 and D66 cite. | design 2.1, 2.3, 11 |
| Q7 (note 39, N6) | The default loop's corner rises with the rate. | E23. R = 0.999 at every rate; the card states the corner, 7.64 Hz at 48 kHz and 30.56 Hz at 192 kHz, and a repeat's loss at 20 and 40 Hz (-0.59 and -0.16 dB at 48 kHz, -5.23 and -2.00 dB at 192 kHz). | design 5.1, 10 (N6) |

## What the revision found that the audit did not have

- **The pull's check needed the stored words in `double` too.** Rounding `(1 - d)^2 / 4` toward
  zero is now checked in the words the stage holds: `1 - d` as a sum and its error, and the
  discriminant by a fused multiply-add and the error's term, the pull stepped down while it is
  negative. `measure 2` sees no overshoot in either format on any of its glides.
- **The discrete glide's speed constant depends on the glide.** K(G), the largest speed times G over
  the jump, is 2.70043 at 5 frames, 2.42349 at 10, 2.44299 at 100 and 2.44211 from 4800 (`measure
  2`); `float` falls to 2.43711 at 2^20. The reversal rule is stated per K(G), not by the continuous
  constant alone (design 4.3).
- **The workloads' driver called `sin` in some images.** It now makes its input and its control
  from integers, so every image holds the same driver and no maths library but the trial's; the
  Hexagon control image's 9.2 KB of `sin` is gone, and every `.text` moved (`table 4`).
- **A `float` glide parts from `double`'s more as it is longer:** 0.0207 frames over 4800, 0.1247
  over 48,000, 2.507 for a jump of 95,967 over 48,000 (`measure 2`); its tone's SNR is the read's
  own, 112.7 to 115.9 dB in either format.

## Major findings

| Finding | What was done | Where |
|---|---|---|
| 1. A lengthening glide over about 19,000 frames never ends. | The position is one signed Q32.32 word, the step's magnitude rounded up, then signed, so it moves while its speed is not zero. Every glide in `measure 2` ends: 4800 to 9600 over 20,000 frames on frame 75,474, over 48,000 on 177,412, and glides of 2^20 and 2^24 frames either way. 4.1 quotes the audited form's stall from the lead. | design 4.1, 4.2, 10 (N3); `echo_sketch.h` |
| 2. The `float` controlled form read past its line above 2^24. | The control is held in the format, then its whole frames again in integers, the fraction 0 at the longest. `measure 9`: at a longest of 16,777,219 a control of +inf reads inside the line. | design 7.2; `echo_sketch.h` |
| 3. A glide to the longest with a fraction stepped at its end. | The designer refuses a time past the longest, its fraction counted (`measure 9`: 1000.75 at a longest of 1000 refused, 1000 accepted). N15. | design 3.1, 10 (N15) |
| 4. The constant is 2.4421, and the rule reversed. | 2.4421 throughout; the rule is K(G) times the jump, with its table, 2.443 from 100 frames and 2.71 from 5; an octave down needs 2K. | design 4.2, 4.3 |
| 5. The tail ignored the loop stage. | Q1, E17. | design 3.4, 5.2 |
| 6. The residue assumed the line within full scale. | Q1, E17: the repeats counted from 1/(1 - \|feedback\|), the in-phase input driven at 0.5, 0.9 and 0.99. | design 3.4 |
| 7. 4.4 could not see a fold. | 4.4 adds the fold as a band: the output's power at the folded frequency, 99.9 to 100 % for a tone at 0.2 at speeds 1.963 to 13.2, and at 0.05 and 0.03 at 13.2 (`measure 3`); the card states content above 0.5/s folding, with s = 1 + K J / G for a glide, and two examples. "27.9 dB whatever its playing speed" is gone. | design 4.4; `measure.cpp` |
| 8. The `float` tolerance held only at exact times. | Q2, E18. | design 8.3 |
| 9. No section of rewords; `unit::frames` against CAT-UNIT-001 and 002. | 2.3 is that section: D61 and the units, `q23_8`, `PLAN.md` 13, the glossary's four rows, the refusal lists, the C ABI's new kind of row, the trial and `docs/trial.md`, and `PLAN.md` 10. The format is Q5's, E21. | design 2.3, 7.1 |

## Minor findings

| Finding | What was done | Where |
|---|---|---|
| 10. Nothing is left of `trial/`. | Q6, E22. | design 2.1, 2.3, 11 |
| 11. Subnormals. | Q3, E19. | design 3.4 |
| 12. A NaN at a feedback and a mix of 0. | Q4, E20. | design 5.3 |
| 13. The fixed-point message of `unit::frames`. | Q5, E21: no such message, the format chosen. | design 7.1 |
| 14. The pull's rounding did nothing in `double`. | Checked in the stored words (above). N4 now says it overshoots by no more than its steps' rounding, 2^-32 frames a frame. | design 4.2, 10 (N4) |
| 15. The step's conversion was asymmetric. | Finding 1's correction: one Q32.32 word, rounded away from zero either way, no clamp. A jump of one frame over 2^24 now reaches 1 % at 0.9901 of its glide in `double` and 1.0123 in `float`, against 0.64. | design 4.1, 4.2 |
| 16. The tail wrapped a 32-bit `size_t`. | Both tails saturate at `SIZE_MAX`, computed in `double` and converted by `saturate()`. | design 3.4; `echo_sketch.h` |
| 17. `glide_frames` of 0 was unlisted. | N13: it jumps on the frame the design is taken, a glide running included (`measure 9`: "the read at 1000 from frame 0 after"). | design 3.1, 4.1, 10 |
| 18. `glide_frames` is not the frames to 1 %. | 3.1 and 4.2 say 1 % is reached on frame `glide_frames + 1`, the first frame not moving; `float` 48,003 at 48,000. The battery pins it. | design 3.1, 4.2, 8.3 |
| 19. A truncated read accepted any fraction. | The designer refuses a fraction not finite or not in [0, 1) at every read (`measure 9`: NaN and 1 refused); N14 says a truncated read drops a valid one. | design 3.1, 10 (N14); `echo_sketch.h` |
| 20. The loop stage had no workspace. | The echo's workspace holds the loop's and hands it over on every chunk: 516 bytes over the DC blocker (`measure 8`). A loop stage with a workspace of its own is in the battery; the sketch does not build one (design 13). | design 3.2, 5.1, 8.3 |
| 21. No field for `run_held`. | The state holds the last control, or the design's time before any; `run_held` reads at it (`measure 9`: 500.25 before, 700.5 after a control of 700.5). | design 7.2; `echo_sketch.h` |
| 22. Chunks agree only above each one's least. | 3.3 says so; `measure 7` compares at 4800 and 2000 frames. | design 3.3 |
| 23. The hold is needed only by the control and rounding. | 4.3 says a glide cannot leave its range, with the reviewer's argument and figures, and N5 why the hold stays. | design 4.3, 10 (N5) |
| 24. The truncated read moving; `double` alone. | 4.4's table has the truncated rows and is run in both formats, `float` within 0.2 dB (`measure 3`). | design 4.4 |
| 25. The mix's errors were sampled. | Every `float` x and 2^26 random `double` x: 3.60e-7 (1.56e-6 dB) at x = 0.4937 and 6.7e-16; cosine 1.52e-7 and 2.8e-16 (`measure 4`). | design 6.2 |
| 26. No command printed the seven-coefficient row. | `fit_mix.py` prints it, with `double`'s floor named. | design 6.2; `fit_mix.py` |
| 27. "Bit for bit at a mix of 0" compared the dry path. | Gone; 8.3 says that row is not evidence. | design 6.2, 8.3 |
| 28. Two statements of 4.2 contradicted. | 4.2 states the departure per glide and the `float` rows' later end from the recounted `measure 2`: up to 73 frames. | design 4.2 |
| 29. 4.1's stall figure was not reproducible. | Removed; 4.1 quotes the lead's stall over the sketch as audited. | design 4.1 |
| 30. The trial's checksum differs in two groups. | 8.1 names the two groups and their checksums. | design 8.1 |
| 31. The `.text` table did not reproduce; Hexagon's control row measured the driver. | The driver is the same in every image, with no maths library; the counts and sizes are made again from clean builds on each key, and the table names `table 4` as its source. | design 8.1; `echo_main.cpp`, `counts_<key>.json` |
| 32. 8.1's attributions did not isolate what they named. | 8.1 says what each row measures: the copy stage bounds the loop's cost (14.3 on the M4F, 12.2 on the M55, -4.0 on Hexagon), the glide 71.2 on the M4F, the trial 6.32 and 8.34 times, and why its row is not D66's. | design 8.1 |
| 33. *Reach* had three senses. | The echo's is *span*; D66's keeps *reach*; the least time's extra frame is said in words. | design 3.2, 3.3 |
| 34. The workspace is D50's. | Said. | design 3.2 |
| 35. N10 cited `svf` wrongly. | N10 and 7.2 say `svf`'s controlled form has a design of its own and why the echo's needs none. | design 7.2, 10 (N10) |
| 36. PR 1 lacked the mix's generator and a `PLAN.md` row. | Both are in PR 1: rows in mpmath, carried by `tools/tablegen`, checked by CTest; the row in `PLAN.md` section 10. | design 6.2, 11 |
| 37. Limits without tests. | 8.3 names a test for each: the fold, the reversal, the control's resolution, a loop's latency and a loop of gain above 1. | design 8.3 |

## Notes

| Note | What was done | Where |
|---|---|---|
| 38. `Chunk` 8 for a flanger. | 3.3 names it, with its first notch; the ratchet counts `svf`'s loop at 8; the example has a flanger at 8. | design 3.3, 8.3 |
| 39. The DC blocker depends on the rate. | Q7, E23. | design 5.1 |
| 40. The controlled echo is TapTools' `process(in, time_ms)`. | The model covers it, `measure 1`'s `parity_controlled`. | design 7.2, 8.3 |
| 41. `count.py` shared a fixed directory. | Each run takes `/tmp/catenae-icount-echo-` and a random tag. | `count.py` |
| 42. Four sources were not read. | 2.2 and 13 say so. | design 2.2, 13 |
| 43. The glide's path is smooth. | Nothing to do: 4.1 says so. | |

## What stands

Every number the design quotes from sections 3 to 8 is printed by the revised sketch's programs,
the counts made again on the five keys; the lead's program prints what the record quotes, but the
fold at 13.2, the lead's error above. The design's sections 2 and 11 carry what the decision
rewords, in the pull requests that change what each describes.
