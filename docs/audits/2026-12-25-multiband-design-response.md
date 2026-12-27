<!-- Copyright 2026 Timothy Place -->

# The response to the audit of the design of the bands

The audit is `2026-12-25-multiband-design.md`: 48 findings, 2 of them major, on
`docs/design/multiband.md` and its sketch at `4df664a`, over `main` at `1cad190`. This file, of
2026-12-27, records what was done about it. It is a record: it is not kept up to date with the
design, and where the two differ the design is right, and `PLAN.md` over both. Nothing of the
crossover, the holder, the bank or the meter is built, no contract header has changed, and the
design still awaits the maintainer's decision.

"Design" below is `docs/design/multiband.md` at the commit that adds this file, and a number one of
its sections. The sketch, `docs/sketches/multiband/`, was revised with it, and over `main` as it
stood at `b6fbbae5`. The numbers below are the revised sketch's, written as the design writes them,
each with the record that holds it; a record's command is in the README of the part it is under.
A path that opens with `crossover/`, `holder/`, `bank/`, `bench/` or `patch/` is under the sketch.

What the audit's programs read of the sketch as it was audited is kept in
`docs/sketches/multiband/as_audited/`, each file as at `4df664a` and its two build files in
`project/`. `docs/sketches/multiband/audit/` builds against it, and `audit/checks.sh`, run again over
the library as it now is, printed the eight records it writes as they are committed; the other three are
`audit/longer.sh`'s, which was not run again. The rest of the audited sketch is at that commit:
`git show 4df664a:docs/sketches/multiband/README.md`.

## The decisions

The audit left five questions to the maintainer, Q1 to Q5, each with the lead's recommendation. He
answered them on 2026-12-26, each as recommended. An answer to catedyn's own audit, MC44, asks a
line of catenae and is recorded beside them (design 7.7).

| Choice | The problem | Decided | Where |
|---|---|---|---|
| Q1 (finding 1, and 31 and 32) | A crossover moved from near the top of its range by a step was tens to hundreds of times full scale, and 64 frames of ramp were not always enough, where the design had 45 at most and said they were. | MB74. A step stays a step: `redesign::ramps` stays a crossover's own default and `redesign::steps` catedyn's alias's. The Limit says how loud a move is by where the old corner stood. A host ramps over 64 frames from a corner up to 20 kHz and over 480 from one above. MB75. A corner is at most 0.49 cycles per sample in every format, `float` and `double` too, and a higher one is refused. Not taken: a default that ramps, and a memory cleared or carried at a step. | design 1.3, 5.5, 10.1, 11 |
| Q2 (2) | Part way between two unlike bands the bank's words are no band's, up to 80 dB over either, where the design had 28. | MB76. The ramp keeps its straight line of `g`, `k` and mix, on the same sections, its Limit stated, and a host makes a far move through about 16 designs between. Not taken: a line in the logarithm, a fade, a jump. | design 1.3, 8.2, 10.3 |
| Q3 | How a bank that ramps notices a design whose table it views. | MB72, as drafted: every section's three words are compared, every call. | design 1.3, 8.2 |
| Q4 | Which bands read by their edges are held under Nyquist. | MB73, as drafted: every one whose upper edge would pass 0.49 of the rate, wherever it stands in the list. | design 1.3, 8.5 |
| Q5 | MB42's resting loop, out of line in each form. | It stands as he chose it on 2026-12-25; its five keys are counted, and in a chain it costs nothing on any. | design 1.3, 5.7 |

## What the revision found that the audit did not have

- **What counts is the corner's fraction of the rate.** Q1's 20 kHz is 0.4167 of 48 kHz and 0.4535 of
  44.1 kHz, so the design states the length as 0.4535. At 32 kHz the highest corner is 15,680 Hz, under
  20 kHz, and takes the 480 frames: 64 leave LR8 at 14.49 times full scale and 480 at 5.17
  (`crossover/out/loud.txt`, H).
- **More bands are louder than two.** A step from 20 kHz at 48 kHz, 12.65 at two bands of LR4, is 96.5 at ten,
  and 175.1 at ten of LR8 (the same, C). Ten of LR8, which reach up to 15.43 at rest in these climbs, reach
  35.14 over 64 frames from 20 kHz at 48 kHz and 67.20 at 44.1, and 23.80 and 24.62 over 480; from the highest
  corner 46.14 over 480 (I). From 10 kHz over 64 frames they reach 24.83 where rest gives 15.79, and ten of
  LR4 16.96 where it gives 11.41 (M). So a crossover of more than two bands ramps over 480 frames from any
  corner above 0.2083 of the rate, 10 kHz at 48 kHz, and no length tried brought every move of ten bands of
  LR8 near its rest (design 10.1). The maintainer was told 64 frames up to 20 kHz: design 14.
- **Orders 11 to 16 rise further.** Over the lengths of Q1 two bands stay within 1.4 times their rest at
  orders 1 to 10, and within 1.9 at 11 to 16 (the same, H; design 10.1).
- **A band has a second cause of loudness, at one section too.** Its sections hold what their old words
  left, for about Q over the centre in frames, and where either falls the new words pass more of it. So the
  rule for a far move is in three parts, the last of them how long the whole of it lasts
  (`bank/out/between.txt`, 6; design 10.3).
- **Designs of 64 frames each are not enough.** A 20 Hz band whose Q rises comes to +10.58 dB through them,
  so each design between is ramped to over 480 frames or more at 48 kHz (the same, 5; design 10.3).
- **Between unlike bands the most is above the audit's 80 dB.** Over any centre and a Q of 1/16 to 100 it
  is +90.43 dB read by the centre and +125.48 by the edges, at four sections (the same, 1; design 10.3).
- **Always inlining the section, which the critic tried, is taken, and is not free.** It saves 58 to 78 % of
  a static crossover at `MinSizeRel` on the keys with hardware floats. At Release it costs the M55 32.2 %
  on a ramping stereo crossover of two bands of LR4, and 21.7 % on a static stereo bank of 31 bands of three
  sections. The bits are the same (`bench/README.md`, "What moved since the sketch was last counted";
  design 5.7).
- **One set of numbers for a range is not the ends' past two bands.** Note 36 asked which corner's numbers a
  range takes. The larger of the two ends' holds at two bands of LR4 and LR8; four bands of LR4 report 1,549
  frames of practical tail between ends of 1,369 and 1,131 (`crossover/out/still.txt`, F; design 5.6).
- **A bank's step is as loud as a crossover's.** One band taken from 20 kHz to 1 kHz at one Q comes to +11.65 dB
  at one section and +22.78 at three, and from 23,900 Hz to +43.99. The static form is the bank's default, so
  a host that moves a bank under a signal writes `redesign::ramps` (`bank/out/between.txt`, 7; design 10.3).
- **The library had moved.** `steady` holds a stage out of place where its two ports differ, and a name on a
  holder binds the one backing inside it; the design says both of its own stages (design 5.4, 7.1).

## Major findings

| Finding | What was done | Where |
|---|---|---|
| 1. A crossover moved from near the top | Q1, MB74 and MB75. The Limit is a table by the old corner, 5 kHz to 0.49 of the rate, by a step, 64 frames and 480: a step from 20 kHz at 48 kHz is 12.65 at LR4 and 23.69 at LR8, and from the highest corner 99.1 and 190.7. Its goals, its rates, the many bands and the range of the tones are named. `crossover_max_frequency<S>` is the format's number nearest 0.49, tested on both sides. Section 11's sentence on 64 frames is gone, and says to ramp by MB74's lengths. The bank is answered for a ramp: from 23,900 Hz to 1 kHz at a Q of 4.32 and one section, 480 frames are +14.21 dB and 4,800 bring it to its rest. The bank's own default, a step, is a table beside it: +43.44 dB for that move, +11.65 from 20 kHz, and +43.99 and +22.78 at three sections. More bands have a table of their own, by a step and by both lengths. | design 5.5, 10.1, 10.3, 11; `crossover/out/loud.txt`, A, C, D, H, I, M; `bank/out/between.txt`, 7 |
| 2. A band ramped between unlike dampings | Q2, MB76. 10.3 has a table over three named domains and `double`'s, at two, three and four sections and both readings, from three searches. Over every band `float` accepts the most is +261.42 dB, since two and four sections take a Q far under 1/16. A second table has what a move that a list makes costs, both ways: an octave at 125 Hz to a third at 8 kHz, +10.73 dB at four sections and +0.73 through 16 designs, and the loudest of them, thirds to octaves, +12.38 and +3.50. Sixteen designs of 480 frames alone leave any move at up to +25.13 dB, and the rule a host follows +12.59, or +4.82 where the Q does not fall. A test holds the rule's second part. | design 8.2, 10.3; `bank/out/between.txt`, 1, 3, 5 |

## Minor findings

| Finding | What was done | Where |
|---|---|---|
| 3. The click at one phase | The row is over the sine's phases: 0.1891 to 0.4602 at a new design, at most 0.1593 over 64 frames. A row of its own keeps a case that holds, LR8 from 8,000 to 200 Hz, 2.25 by a step and 2.61 over 480 frames. | design 10.1; `crossover/out/loud.txt`, E |
| 4. Odd orders past two bands | 5.3 says two bands, and an even order at any count. A Limit has orders 1, 3 and 7 at three and four bands, with its test, and the sixth pull request's page has a paragraph on the odd orders. | design 5.3, 10.1, 15; `crossover/out/still.txt`, A |
| 5. A moving crossover in silence | A Limit: no bound is claimed with an input, and in silence each crossover's first section never rises however its corners move. `CrossoverSilence.NothingRisesHoweverTheCornersMove`. | design 10.1 |
| 6. A design set after a reset | Both stages say that it is ramped to, and a host that wants new corners from the first frame sets them and then resets. Tested in each, the bank's now run. | design 5.4, 8.2 |
| 7. The delay at Nyquist from a high corner | 5.6 sends a corner high up to the Limit, which has 0.379 frames stated and 5.278 at Nyquist for LR4 at 20 kHz, a deviation of 6.182. | design 5.6, 10.1; `crossover/out/still.txt`, B |
| 8. The low corners are two bands' | Each row names its bands and layout: 0.0012 dB at two bands of LR4 crossing at 5 Hz and up to 0.0115 at ten to thirteen; a quiet tone at -100 dBFS 10.683 dB low at four bands from 100 Hz, 0.29 at two crossing at 1 kHz, 52.36 at the audit's 100, 200 and 400 Hz, and 44.7 and 78.4 at ten octave bands of LR4 and LR8. | design 10.1; `crossover/out/still.txt`, C; `crossover/out/motion.txt`, F |
| 9. "A knob is gentler" | Stated by range, buffer and rate: 1.05 from 200 to 4,000 Hz, and from 1 to 20 kHz with a design every 512 frames 1.24 at 48 kHz and 1.53 at 44.1, 1.02 ramped over the buffer; turned in a fifth of a second 2.12 and 3.32, and 1.04 ramped. It says that catedyn's compressor steps by default. | design 10.1; `crossover/out/loud.txt`, F |
| 10. Two sentences no test held | The sketch has a test of each, `CrossoverFloor.AnUpperCrossoversFirstWordsAreHeldToo` and `CrossoverRamp.ALongerLengthSetWhileARampRunsIsTakenWhole`, and the audit's two surviving mutants are killed. The library's batteries carry the sketch's tests. | design 5.4, 12.1; `crossover/out/mutants.txt` |
| 11. The holder's flush at 1:2 | 7.1 says that at a ratio the bits are the same and the flush may end sooner, the wait being rounded once; the stop says "as far as both flushes go"; and `each_band.AtARatioItsFlushIsNestedParallelsAsFarAsItGoes` runs it. | design 7.1, 16 |
| 12. A band's own workspace | 7.3 says that a band with a workspace adds it, one a band: 1,032, 2,580 and 4,644 bytes at one, four and eight stereo bands of two gains. One workspace that such bands take in turn is left out, and 7.3 says why. | design 7.3; `holder/out/sizes.txt` |
| 13. What writes bands side by side | A public trait in a header of its own, `splits_into_bands<T>`, which the crossover, the bank and a `named` of either say and an author specialises. Two mono stages widened to stereo no longer pass. The refusal of a chain says to write it with a bar. | design 2.3, 7.2; `include/sketch/splits_into_bands.h` |
| 14. Five refusals were the holder's | The maker has all thirteen refusals, one message each, alone under both compilers; the two on latency name `multiband_of<align::by_caller>`. | design 7.2; `holder/out/compile-fail.txt` |
| 15. The meter at its longest time | Stated by the dead band: at 1,048,576 frames up to 0.2633 dB low after a rise and 0.2803 high after a fall, 0.0124 at 48,000. The audit's tone, a quarter of the rate, reads -0.2586 dB from `double`, and `meter.a_level_stops_short_of_a_steady_square_by_its_dead_band` holds it. | design 10.3; `bank/out/tests-host-g++-boundary.txt` |
| 16. "At one section never" | The row speaks of the words between two designs, whose gain the table states at rest on them, and the memory is a second cause, said to act at one section too. | design 10.3 |
| 17. The bound in silence | It is the first section's, but for `float`'s 1.4e-07. The whole band's energy can grow at two sections and more: by 1.06e-02 and 1.52e-02 of itself in a frame at three and four after an impulse at a Q of 4.32, and from the memory that makes the most of it many times over, 1.3e7 times at a Q of 0.1. No bound is claimed of it but that it comes to rest. | design 8.2; `bank/out/between.txt`, 8 |
| 18. `from_table()`'s coefficient | It refuses one above one frame's by more than a few last places, or under the longest time's. Two mutants that widen it are killed. | design 9; `bank/out/mutants.txt` |
| 19. An uneven list's edges | 8.1 says that such a list's bands do not meet, with the audit's list, and a test holds it. | design 8.1 |
| 20. The vocoder's fewer bands | 8.7 says that `explicit_bands` refuses two of one centre and a spec written as an aggregate does not, and a test makes one. | design 8.7 |
| 21. The meter's floor | Moved to the hop in the sketch. No result of a falling level depends on the split, 0 of 6,004 whether or not the thread flushes; the Limit is gone, and MB64's row is worded so. | design 1.2, 9; `include/sketch/band_meter.h` |
| 22. The ramp's cost, bare and in stereo | The table is of a chain, stereo and mono: at most 2.44 times rest in stereo and 2.25 in mono, both on the M55, for a call of 64 frames whose last is at rest, the harness counted; 2.62 and 2.60 less the harness, and 2.48 and 2.28 where every frame ramps. With the vectorisers off 1.48 in stereo and 1.94 in mono. MB43's row and the stop have those figures, and the maintainer has them there. | design 1.2, 5.7, 16; `bench/out/tables.txt`, 3 |
| 23. What a constant compressor saves | Both are stated: 4.0 to 13.8 % with bands at rest, and with every band compressing 6.0 to 8.7 % on the host and 1.0 to 2.0 on a Cortex-M. MB25's row has the second for a core with an FPU, and 7.4 is counted at -40 dB, which is what catedyn's design starts from. It names no table of catedyn's. | design 1.1, 5.7, 7.4 |
| 24. The harness in the percentages | Each figure is given as counted and less the harness, and the stop at 3 % says "as counted": 2.33 % at most for the crossover and 2.43 for the bank. | design 5.7, 16 |
| 25. Mono on the M55 | The table has a mono row and what rest adds in mono, and the rows of 12.2 two mono shapes. The oddity is gone with the section always inlined: less the harness 30.5 static against 31.2 at rest at two bands, 64.9 against 66.5 at three. | design 5.7, 12.2; `bench/out/tables.txt`, 3 |
| 26. Four requirements left out | Section 13 has a row for the four and for the others that name each holder, with the contract pages; 12.4 lists the files; and `each_band.AnEventReachesABand` is the event. | design 7.1, 12.4, 13 |
| 27. "Each is a requirement of kind Limit" | Section 10 names its exceptions, the row on contraction and catedyn's two, and 10.4 has the plain maker's drift. | design 10, 10.4 |
| 28. The mailbox's own words | A row for the page, `PLAN.md` 6.3, both headers and CAT-MAILBOX-004's reason, in the seventh pull request; the message's new words are a patch in the sketch that keeps the opening its case pins. | design 12.4, 13; `bank/mailbox_words.patch` |
| 29. `is_size_exempt`'s page | The promise is an assumption of use, and the first pull request has `docs/assumptions.md` and `docs/contracts/stage.md`. | design 7.6, 12.4 |
| 30. `PLAN.md`'s own lists | A row each for section 2's "Out", section 4 and 7.1, with its pull request. | design 13 |
| 31. The sum of idle bands in Q4.27 | From 10 bands of LR8, 16.08, and 17.40 at twelve. MC39 stands on that count. | design 11; `crossover/out/still.txt`, D |
| 32. The least margin is a state's | A state reaches 36.1 at two bands of LR4 and 45.6 of LR8 at the highest corner, 118.6 at ten bands crowded there and 132.5 at thirteen, against 180 in q31 and 45 in q15: q31 holds every shape tried, and q15 does not hold a corner at the top. | design 11; the same |
| 33. A designer that counts | It does not count. The model states a largest state measured over the range and a residue in closed form, and the audit's cost is quoted as the reason. | design 11 |

## Notes

| Note | What was done | Where |
|---|---|---|
| 34 | "At the shapes the battery runs", and a sixth at order 1 with a corner at 4.8 Hz. | design 5.6 |
| 35 | Up to 68 sections, at 14 bands of order 16, by a test that finds the longest. | design 5.6 |
| 36 | At two bands of LR4 or LR8, for each number the larger of what the range's two ends report, with what 10 to 20 kHz does to the lowest's. Past two bands that is not enough, and a host takes the largest of nine designs over its range and a quarter more, or each design's own. `g` by `svf_fit_g`, and a test the second pull request owes. | design 5.6, 5.8 |
| 37 | The arrays are sized by the shape. At `-Os` on the M4F the design states 944 bytes at four bands of LR4 and 2,320 at ten of LR8, by a probe, against `svf`'s 984, and the probe's card carries the figure. | design 5.8, 12.2; `bench/out/tables.txt`, 10; `crossover/out/stack.txt` |
| 38 | `spaced_bands()` refuses ends so near that a band between has no width in the format, as `explicit_bands()` does. The audit's list is refused. | design 3.1; `include/sketch/bands.h` |
| 39 | Every series the labels name, 1,275 of third-octaves and 136 of octaves. | design 3.3 |
| 40 | Said to be a scan's, at 66 frequencies a band. | design 8.6 |
| 41 | Made up to 599, 423, 299 and 229 bands at one to four sections, and refused from the next. | design 8.1 |
| 42 | An `M` row makes one again with its state kept, and a bank that views is a `D` row; the two files are listed. | design 12.3, 12.4 |
| 43 | The lines are said to be of a multiband that stands alone, and the lookup by the holder's type or name is stated and tested. | design 7.2 |
| 44 | The latest band's nominal, with a deviation that reaches the earliest: 20 against 30 at three bands of 0, 10 and 20 frames. | design 7.1 |
| 45 | A row of the holder's Limits, a finding for the library. It is changed nowhere. | design 10.2 |
| 46 | In fixed point the promise and the stop take CAT-SVF-028's wording. Section 11 says so for both, and so does the stop. | design 11, 16 |
| 47 | Section 4 names the floating form and the two fixed overloads; `svf`'s rows are the first pull request's gate, and 17 says that the overloads were not split in the sketch. | design 4, 16, 17 |
| 48 | A row: the error stands 110 dB under white noise at a corner of 5 Hz, 135 at 1 kHz and 125 at 23 kHz, at LR4. | design 10.1; `crossover/out/still.txt`, G |

## What the revision did not do

- It has not been audited (design 17).
- Nothing was built or counted for Hexagon, and nothing with MSVC or AppleClang or through waf.
- No standard, paper or patent was read against its text.
- Nothing of the crossover, the band sum, the bank or the meter is in fixed point, and `svf_frame`'s two
  fixed overloads were not split.
- The largest figures are searches' and climbs', and none is proven to be the largest.
- The Limits marked *owed* in section 10 have a measurement and no test: they are written by the pull
  requests named there.
- catedyn's battery was not run over the change of D54's rule, and catenae's ran over it with g++ alone.
- Finding 45 is `parallel`'s today too, and the library was not changed for it.
