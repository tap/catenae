# The response to the audit of the oscillator's design

The audit is `2026-12-10-oscillator-design.md`: 49 findings, 5 of them major, on
`docs/design/oscillator.md` at commit `940df07` and on its sketch. This file records what was
done about it. It is a record: it is not kept up to date with the design, and where the two
differ the design is right, and `PLAN.md` over both. Nothing of the design is built, and no
contract header has changed.

"Design" below is `docs/design/oscillator.md` at the commit that adds this file, and a number of
its sections. The sketch was mended with it: the skeleton, the model, `host_check`, `table.py`,
`double_probe.sh` and the workloads, with `twice_chain.cpp` new. The skeleton, the model and the
five counts as the audit read them are kept as `docs/sketches/oscillator/as_audited/`, and
`audit_checks.py` reads them there, so it still prints each line the record quotes as *lead:*;
its whole output is the same, byte for byte, as when the record was written. The numbers below
are the mended sketch's, each with the section that prints it, written as the design writes
them: a section of `python3 docs/sketches/oscillator/model.py`, `host_check`,
`host_check_not_held`, `twice_chain`, `double_probe.sh`, or `table.py` with its table's number
over the counts made again on the five keys. The sketch's `README.md` has each command in full.

## The decisions

The audit left eleven choices to the maintainer, Q1 to Q11, each with the lead's
recommendation. The maintainer took all eleven as recommended on 2026-12-10. They are the
design's 8.2, under the same numbers.

| Choice | The problem | Decided | Where |
|---|---|---|---|
| Q1 (finding 1) | The held form before any frame was not `generate` at the rest value, and in `float` no control value made it so. | A controlled generator rests where its control's conversion of its rest value puts it. The design's frequency is taken to its word by `tone`'s conversion (Q6) and that word, read as a value of the format, is the rest value; `rest_frequency()` gives it. The held form from a reset is `generate` at that value at all 59,943 designs in both formats; the controlled type's increment is the free type's at all of them in `double`, and at 2,894 in `float`, at most 64 words and 0.715 mHz from it (`host_check`). A `phasor` with a frequency control does the same. CAT-STAGE-021 and the harness stand as built. | design 3.1, 4.2, 4.7; 8.4, 1 to 3 |
| Q2 (2) | A restarted frame that begins on an edge and runs backwards placed the edge before the frame, up to 3 amplitudes past before the clamp. | An edge's fraction is held to 1, in the skeleton and in the model. 4.4's bound is said "within the last rounding". The checks begin on an edge and run backwards; section 6's sentence on saturation waits for the fixed-point milestone; the third stop was tried again (below). | design 4.4, 6, 7.2, 10 |
| Q3 (3) | A synced sine passes its amplitude by a closed form, not by 4.8's figures or for 4.8's reason. | The step and the slope, as designed. The card's Limit is sqrt(1 + (pi c)^2 / 9) - 1 of the amplitude before the clamp with every frequency within c of Nyquist, and a design of phase 0 passes nothing within half of Nyquist. 4.8's reason is rewritten: the slope's correction lands on a sample near the peak. | design 4.8 |
| Q4 (4) | Section 10's sixth stop was judged from rows at 440 Hz. | The stop is reworded: a frame no edge touches dearer than `tone`'s. An edge's cost is a number of its own, with the frequency at which each shape passes `tone`, and a triangle is counted at 7040 Hz. | design 7.3, 10 |
| Q5 (5, 16) | The chain O2 names was weighed without its largest sample, and the paper's measure was named and not applied. | O1 and O2 stand. The card's chain is `emit{oscillator} \| down2`, its largest sample a Limit (1.1298 for a saw, 1.3401 for a pulse, `twice_chain`), with `iir_down2` beside it as the cheaper, the nonlinear-phase variant, with its own (1.3514, 1.7884). The model's row for an ideal decimator is replaced by the real chains (`chain`). 4.5 no longer counts the amplitude against a table. 4.4 quotes the paper's Table VIII, and the later kernel's part weighs the four-point polynomial beside the table. | design 4.4, 4.5, 9 |
| Q6 (6) | The skeleton clamped a design's frequency at a half where `tone` takes it modulo 1. | `tone`'s conversion itself, the library's one: modulo 1, a tie up, 0 for what is not finite. The free sine is `tone` at 0 of 15 stated designs and 0 of 200,000 differing (`host_check`). A control still clamps at Nyquist. | design 4.1, 4.8 |
| Q7 (7) | Section 8 left out what the skeleton led to. | Each kept, and listed. | design 8.3 |
| Q8 (8, 9) | A phase control out of range, an infinite phase, a width that is not a number and a negative amplitude had no rule or a wrong one. | A phase control out of range wraps and one that is not finite is the range's lowest; a design's width that is not a number is the range's lowest; a negative amplitude inverts the shape. `host_check` runs each ("as the design has them"). | design 1, 4.1, 4.6 |
| Q9 (10, 11) | "Today's type, with today's members" was not true of the prototype's shape, and its refusals were four. | Shape B, `run` from a base chosen by the generator's list (`audit/shape_b.patch`). The five refusals are each a message of their own, as that shape asserts them. MSVC is the first thing the amendment's CI shows. | design 3.1, 3.2, 9, 10 |
| Q10 (24, 26, 43) | Three of the draft's own choices that the audit tried. | The control's conversion drops its fraction; the design's members stay `double`, and the card says what a design made at run time costs a `float` image; no enumerator for a union of controls, and an assertion that refuses a bit no control has. | design 4.1, 4.2, 5 |
| Q11 (14) | The trial's `vco` is removed with T8 and T14 open. | T8 and T14 are decided, or said to be closed by this work, before the pull request that removes the `vco`. | design 2.3, 9 |

## What the revision found that the audit did not have

Each is in the design.

- **The chain at twice the rate is not under the four-point kernel at every fundamental.** At
  the model's five tones it is, by 11 to 13 dB. Over 512 saws from 1 to 10 kHz it is above it
  at 25, from 6912 to 9305 Hz, by up to 5.2 dB through `down2` and 5.3 through `iir_down2`;
  `down2` is above an ideal decimator by up to 9.0 dB at 9346 Hz, where a harmonic between 28
  and 30 kHz is in its transition band, and `iir_down2` by 2.5; and at 9516 Hz a harmonic that
  the rate of 96 kHz folds to under 20 kHz leaves -42.4 dB, which no decimator removes. Section
  10's fifth stop is met at those fundamentals as it is worded. It is under the two-point
  kernel at the base rate at every one of the 512, by 13 dB at least (`chain`; design 4.5,
  8.5, 10).
- **In Hexagon's packets a frame no edge touches is dearer than `tone`'s**, 14.6 to 16.0
  against 10.3, and the saw's own loop 10.1 against 10.1. So the sixth stop as Q4 reworded it
  is met on Hexagon and on no Cortex-M (`table.py`, 10; design 7.3, 8.5, 10).
- **The mends cost an edge.** The audit's Q4 had 63.0 instructions for a saw's edge and 87.4
  for a pulse's on the M4F. The mended skeleton has 73.0 and 97.4 on the three Cortex-M with an
  FPU, and those are the numbers the card and the guide are to carry; which mend costs what was
  not taken apart (`table.py`, 3, and the same reckoning over `as_audited/`; design 7.3).
- **A sync source at half the rate.** Exactly at it the synced saw is the free one bit for bit.
  A word short of it, in `double`, it is restarted every second frame; in `float`, whose phasor
  carries 24 bits of phase, a word short is not seen and 512 words short is (`host_check`;
  design 4.6).
- **The part of a frame after its restart, in `float`.** Against the exact quotient rounded
  toward zero it is up to 251 words more and 225 less over 1,001,750 restarts at any increment
  and source, and up to 64 either way with a phasor's sync source; in `double` never more, and a
  word less at 38,263 of 2,174,935 (`host_check`; design 4.6). The reviewer's 371 words over
  another search is not reproduced here.
- **The software double, counted again.** 17 entries, 14 bodies they enter, and 1,896 bytes of
  libgcc's double arithmetic, for the oscillator and for `tone` alike (`double_probe.sh`; design
  5). The record's 1,928 bytes counted another set of routines; the design quotes the probe's.

## What the revision decided that no answer covers

Eleven, the design's 8.4, each the author's and each for the maintainer to keep or to change at
the decision: the rest value taken from the design's word, so that in `double` a controlled
type left alone is the free type bit for bit; `rest_frequency()`; the held frames before any
frame at the current design's rest; a design's frequency past a half running backwards;
`phasor_design` one type for every format; sync's test on the words; what a straight shape
leaves taken once by the next call's first frame, after a sine too; what a frame leaves told by
its not being zero; the clamp's bound the amplitude's magnitude; the glossary's *kernel* given a
second sense; and the card written to the budget in force when its header lands.

## Where each finding went

Major findings first, as the audit numbers them.

| | Finding | What was done |
|---|---|---|
| 1 | The held form before any frame is not `generate` at the rest value. | Q1, above. `host_check`'s section on where a controlled type rests runs the oscillator with a frequency control, with a sync source too, and a `phasor` with a frequency control, at whole hertz from 20 to 20,000 at three rates (design 3.1, 4.2, 4.7). |
| 2 | A restarted frame that begins on an edge and runs backwards places the edge before the frame. | Q2. The six fractions are held to 1 in the skeleton's edges and in the model's `kernel_run`. `model.py vectors` writes six cases that begin on an edge (`saw_edge_1` to `saw_edge_196608`), each the model bit for bit in `double`; a search of 100,000 designs a row in four bands of increment, backwards and forwards, with a sync source and with a control turning there, finds nothing in `double` and one rounding in `float`, 1.185e-07, at 17 to 1,000 words (`host_check`). The same program over the fraction not held, `host_check_not_held`, finds 2.996 amplitudes past and exits with 1; the model's `bound` has the case both ways. So section 10's third stop is not met after the mend (design 4.4, 7.2, 10). |
| 3 | A synced sine passes its amplitude by more than 4.8 says, by a closed form. | Q3. `host_check` builds a grid of every restart of two frames, which equals the closed form: 0.0085, 0.0337, 0.1288 and 0.4480 within an eighth, a quarter, a half and the whole of Nyquist, and 0, 0, 0 and 0.2928 for a design of phase 0. The random search's figures are given as the least and the most of twelve seeds. 4.8 quotes Brandt on the case and names La Pastina and D'Angelo's paper, whose method this design did not weigh (design 2.2, 4.8). |
| 4 | Section 10's sixth stop is judged wrongly. | Q4. `table.py`'s table 10 gives a frame no edge touches and the frequency at which each shape passes `tone`, from workloads at 440 and 7040 Hz, the triangle's at 7040 Hz new: on the M4F 26.4, 31.5 and 27.4 against 37.2, a saw passing `tone` at 7130 Hz, a pulse at 1408 and a triangle at 2417. Section 10 reports the stop on Hexagon (design 7.3, 10). |
| 5 | The chain O2 names is weighed without its largest sample. | Q5. `twice_chain` is the reviewer's chain written again in the sketch: the largest sample into each decimator and each decimator's gain at the higher rate. `model.py chain` measures the real chain's lines, which replace the model's row for an ideal decimator. 4.5 says `iir_down2` at its defaults is nonlinear in phase, and gives each decimator's gain from 27,981 to 30,000 Hz where a harmonic folds into the band measured (design 4.5). |

The minor findings and the notes.

| | What was done |
|---|---|
| 6 | Q6. A design's frequency is taken by `tone`'s conversion; 4.1's table of ranges has a column for what happens outside each, and a frequency past a half runs backwards (design 4.1, 4.8). |
| 7 | Q7. 8.3 lists the five things the skeleton led to; 7.3 counts the loop chosen by shape under sync and under both controls too; the synced sine's cut is 4.8's Limit (design 7.3, 8.3). |
| 8 | Q8. Section 1's S16 and S32 rows and 4.6 give a phase control's rule beside S32's (design 1, 4.6). |
| 9 | Q8. A width that is not a number is the range's lowest and a negative amplitude inverts the shape, the clamp's bound being the amplitude's magnitude. The skeleton tests the width before converting it; no sanitizer build was run again (design 4.1). |
| 10 | Q9. 3.2 is rewritten for shape B: the same 12 bytes, 4 of state and 1 of workspace, and of 57 builds 51 with the same instructions, the six at `-O0` gaining three constructor frames (design 3.2, 10). |
| 11 | Q9. 3.1 lists the five refusals as shape B asserts them, each with its message: controls that are not a list of control ports, a `generate` that does not take their views, no `generate_held`, a `generate` of two arguments beside a list, and two controls of one unit (design 3.1, 3.3). |
| 12 | Both forms are written as they compile: `chain(name<lead>(emit{fm_saw{design}}))` and `chain(emit{phasor<float>{...}})` (design 3.2, 4.7). |
| 13 | `phasor` has `phasor_design`, a frequency and a phase in `double` with a setter each, `design()` and `set_design()`, a control port, its `controls` and `generate_held`, in the design and in the skeleton; it rests as Q1 has it; its sizes are `host_check`'s, 24 and 12 bytes and a design of 16 (design 4.7). |
| 14 | 2.3 adds the places: the sentences that the library's generators are test signals, the control contract's table of holders, `emit.h`'s and `inject.h`'s cards, the control design's sentence on Brandt, the plan's order by O9, and the files the `vco`'s removal reaches; section 9 places each in its pull request (design 2.3, 9). |
| 15 | 2.2 attributes the two-point residual of the ramp to Esqueda, Välimäki and Bilbao, EUSIPCO 2015, Table 1; drops Nam, Välimäki, Abel and Smith; quotes Brandt on a synced sine; names La Pastina and D'Angelo's paper as not read; and gives every record its pages (design 2.2, 4.4, 4.8). |
| 16 | Q5. 4.4 states the paper's measure as the paper states it and quotes its Table VIII: the two-point polynomial free of audible aliasing to 2135 Hz and the four-point to 7845 Hz at 44.1 kHz. The reviewer's implementation at 48 kHz was not run again and stays in the record (design 4.4, 4.5, 11). |
| 17 | `host_check`'s sweep is twelve seeds, every frequency to half the rate either way, the sync source either way, a control exactly 1 or -1 on some frames, and each design in calls of 1 to 17 frames: nothing past the amplitude for a straight shape in either format. 4.4 and 4.8 give the least and the most of the seeds: a design set between calls 0.987 to 1.000 of the old amplitude, a synced sine 0.0005 to 0.0075, 0.0151 to 0.0327, 0.0884 to 0.1261 and 0.3636 to 0.4382 (design 4.4, 4.8, 7.2). |
| 18 | 4.6 says the difference is about the amplitude times 2 over the increment in words, 512 over it in `float`, with `host_check`'s table at eight frequencies: 5.10e-08 at 440 Hz in `double` beside 5.08e-08, and 8.97e-05 at 55 Hz in `float` beside 1.04e-04; a triangle and a sine within 1.46e-09 in `double` and 4.17e-07 in `float` (design 4.6). |
| 19 | 8.4, 8. What a frame leaves for the next is told by its not being zero. `host_check`: one call, a frame a call and calls of 1 to 17 frames, 0 of 80,000 runs differ in a bit, the sine of the finding among them (design 7.2). |
| 20 | 8.4, 6. The test is said on the words; 4.6 has the two cases, -1e-09 the word -2 and a restart, -4e-10 the word 0 and none (design 4.6). |
| 21 | 8.4, 7. The leftover is taken by the next call's first frame once, in a type without sync too; `host_check`: a saw leaves 0.25, and after a call of a sine set in its place the state holds 0 (design 4.8). |
| 22 | Section 6 has about 2 q15 steps: 0.99 and 0.29 for a saw and a triangle at the model's five tones, up to 2.00 and 0.46 at increments that are not multiples of 2^16, 1.11 at 440 Hz (`fixed`). The fixed-point milestone starts from it (design 6, 9). |
| 23 | The Limit is the formula's value at stated frequencies, -0.31, -1.26, -3.30 and -5.28 dB at 5, 10, 16 and 20 kHz, the harmonics' figures beside it as harmonics; 4.5's droop column is -3.30 and -6.60 dB at 16 kHz (`alias`; design 4.4, 4.5). |
| 24 | Q10. `double_probe.sh` counts the entries, the bodies they enter and the bytes, the same for the oscillator and for `tone`; section 5 says the `.text` of the two run-time images, 4,036 and 2,456 bytes, is of unlike images (design 5). |
| 25 | The glossary's *kernel* gains its second sense in 2.3 and section 9; a time is in frames, and 4.5's column is "Frames an edge touches" (design 2.3, 4.5, 9). |
| 26 | Q10. 4.1 has the assertion for a bit no control has; 3.3 has the test that gives each control by name and sees which parameter moved; the skeleton's enumeration is `oscillator_control`, as the design's, and GCC prints `sketch::oscillator<float, 2, (sketch::oscillator_control)3>` (`type_names.cpp`; design 3.3, 4.1). |
| 27 | 4.1's reason for the kernel parameter is rewritten: it stands on a partial specialization's silent mismatch (design 4.1). |
| 28 | 3.2 states the rule as built, every stage ahead frame-synchronous and of ratio 1, and the conclusion from a head having nothing ahead (design 3.2). |
| 29 | Not the design's: it is of the contract as built, which changes only by a decision, so it is raised here for the maintainer. Shape B (Q9) declares no empty list, so the amendment does not reach the case. |
| 30 | 4.6 has 6.9 dB, against the oscillator's own edges by the kernel with the restart on the frame, and says what the sampled column is (`sync`; design 4.6). |
| 31 | 4.2 says the tie rounds to even and the result is a word high (design 4.2). |
| 32 | 7.1 says a row depends on the moving sine's phase, and gives the third row with that sine turned by eighths of a cycle: -43.7 to -37.9 dB (`fm`; design 7.1). |
| 33 | By Q6 a frequency that is not finite is 0, as `tone` has it, either infinity included (design 4.1). |
| 34 | 4.6 says what a sync source at half the rate does, as found above (design 4.6). |
| 35 | 4.6 says the first frame is the exception, the sync source being taken at 0 before any frame (design 4.6, 4.7). |
| 36 | 8.4, 3. A design set after a reset and before any frame is the one the held frames run at (design 3.1, 4.2). |
| 37 | 4.6 has the part after a restart against the exact quotient, as found above (design 4.6). |
| 38 | 4.5 says the four-point kernel's largest is from its fourth frame on and that its first frames are the later kernel's part to measure; the note's figures were not run again. 7.3 says its skeleton's frames compare and its `.text` does not (design 4.5, 7.3). |
| 39 | 2.2 says 4.5 (design 2.2). |
| 40 | 4.5: "two up" (design 4.5). |
| 41 | 4.1 says the chosen loop writes the same bits over every frame, by the reviewer's 2,000 designs (design 4.1). |
| 42 | 4.5's decimator part is 437.7 and 67.0, over the chain's own edges (`table.py`, 6; design 4.5). |
| 43 | 4.2 says the rounding never acts in that workload, whose two forms print one checksum (design 4.2). |
| 44 | 4.6 gives the fraction's bits for each shape (`sync`; design 4.6). |
| 45 | 4.4 describes the runs as they are: five deviations of 0.44 to 3.5 kHz and one of 16.8, the 1 a pulse's flat top, and 400 frequencies to 0.45 of the rate (design 4.4). |
| 46 | Section 6 says the tenth of a dB holds of the largest line and the power, and not of the largest line below the fundamental: a triangle at 111 Hz in q15, -149.9 dB against -211.3 (`fixed`; design 6). |
| 47 | 7.3 says a difference near one instruction a frame is code layout, with `tone`'s 1.0 (design 7.3). |
| 48 | 8.4, 11. The card is written to the budget in force when its header lands (design 8.4, 9). |
| 49 | Each has its command or its arithmetic: the sizes are `host_check`'s; 4.2's 94 to 188 Hz is 2^-8 to 2^-7 of Nyquist at 48 kHz; the phasor's 12.8 and 15.2 bits are the base-2 logarithm of 2^32 f / fs / 256; "sixteen lines" is the control design's command; "a tenth of the amplitude" is gone (design 2.3, 4.2, 4.7). |

## What is still not checked

What the audit listed as not checked, less what this revision ran, and what the revision adds.

- MSVC, for anything; AppleClang, arm64 and Hexagon's clang for the contract; the
  repository's whole battery over the amended headers. Section 10's first, second and fourth
  stops on the library.
- Whether a fixed-point oscillator needs saturation inside. The floating search finds nothing
  left at 16 words or fewer, where the reviewer, by another mend and another search, had 7e-10
  in `double`; the fixed-point milestone measures its own.
- A proof of the synced sine's closed form as a bound: a grid equals it and no search passes it.
- The paper's measure at 48 kHz (finding 16's implementation), the reviewer's 371 words (note
  37), the four-point kernel's first frames (note 38) and the reviewer's 2,000 designs of the
  chosen loop (note 41): each is the record's and was not run again.
- Which mend costs an edge its 10 instructions on the Cortex-M with an FPU.
- Stilson and Smith's text; La Pastina and D'Angelo's. A published source for the turn where
  the increment changes.
- Why the reviewer's two-point figure by the paper's measure is 1947 Hz at 44.1 kHz where the
  paper has 2135. `wscript`. Listening.
