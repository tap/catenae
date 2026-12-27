<!-- Copyright 2026 Timothy Place -->

# Reviews of the YIN design, 2026-12-26

Three reviewers read `docs/design/yin.md` as first drafted, side by side: one its mathematics, against
the papers and with a detector of its own (findings 1 to 9); one its contracts, against the library's
headers and documents (10 to 18); and one its numbers, running the whole sketch again (19 to 28).
This file is their findings and, beside each, the evidence and what was done. It is one record, not
an audit and a response. "Major" is the reviewer's word.

Each finding was checked again before anything was changed, by the reviewer's program, by the sketch
or by reading, as its row says, and every one held. A second reading, of the document as revised, is
the last section. Five say again what an earlier one said (14, 19,
20, 22 and 24). The reviewers' programs were not kept: what most of them showed is now printed by a
part of the sketch, `docs/sketches/yin/`, and a name in the last two columns such as `quiet` is that
part.

None of the maintainer's answers, Y1 to Y9, was found unbuildable, and none is changed. Two findings
were faults of the detector's behaviour, 1 and 10, and one change to it mends both. The rest were
faults of what the document said.

## Findings

The first reviewer, the mathematics:

| | Finding | Major | Evidence | What was done |
|---|---|---|---|---|
| 1 | **Section 7's chain gave a constant a confident pitch.** Its recursive filters end in a cycle of a few units in the last place, which the detector read as a period of 6 or 8 frames at an aperiodicity of 0. The document said a constant has no pitch, which held for the detector alone, and an `rms_meter` beside it reads the constant's own level. | yes | The reviewer's program, run again: 26 to 38 constants of 100, by factor. In `quiet`, 60 to 76 of 200, and 0.1 by 4 as 8.0 frames | A floor under a running sum of d (section 6, N12), of the size the input's own rounding can put there: 0 of 200 at every factor, with the filters unchanged. A `dc_blocker` ahead does as well, here and for 10, and is not the answer taken (30). CAT-YIN-005 and 008 say it. What it costs, a tone far under a constant, is a limit. |
| 2 | **With `highest` at 0, the recommended default, a clean sine is read as a fraction of itself over bands inside the range the document declared.** Section 9 limited only tones above the highest pitch, and question 2 argued from 3 and 4 kHz alone. | yes | The reviewer's program, run again; the new part `above` | Section 4 says that the detector reads right throughout only to 0.221 cycles per sample, with either `highest`, and names the bands above. A limit has them. Question 2 has a table from 2800 to 5000 Hz, and its recommendation is no longer argued by what is read. Question 1 has what the sinc's depth does there: right to 0.450. |
| 3 | **CAT-YIN-006's bound, 3e-3 frames of the model's, was false of the sketch.** The read has a corner at each whole lag. | yes | The reviewer's program, run again: 256 results over 3e-3, the worst 4.09e-3. `agree`'s new rows by whole lags: 5.5e-3 | The requirement states the detector's steps and pins them bit for bit against a model that takes the same. The distance from the least is a limit, under 1e-2 behind the chain. Sections 5 and 6 say why there is one. |
| 4 | Section 8's worst figures came from 24 pitches a band and one result each, and the sawtooth and the pulse train had partials at random phases, so were not those waves. | | `measure.py`, read; `rates` as it now is | 96 pitches a band, a quarter of them in phase, ten results each. The table is that run's and says so, and that a worst is no bound. The document says what a `saw` is. |
| 5 | Section 9 said that from 440 to 660 Hz and back the common fundamental is never read, and left out a third kind of wrong pitch, neither the common fundamental nor between the notes. | | `change` as it now is: 240 changes a row and 1200 at three fifths, 4 of the 1200 at 440 and 660 Hz | The row is written again with its counts, and the third kind is a limit of its own. |
| 6 | d over a window that stands still is not even in the lag, so the mirror below lag 0 is an approximation. | | From the definition; the reviewer's program, run again: no effect to 0.01 cent | Section 5 says so. |
| 7 | The row's division was given as the one departure from Boersma's use of equation 22. He reads an autocorrelation, brought to half a sample a lag first, and takes up to 500 lags a side. | | The paper's text | Section 5 names the three. |
| 8 | The slack at a whole lag was given as 4 units in the last place, and the sketch's is four epsilon, relative, up to 8 units. | | The reviewer's program, run again: 5 and 7 units above are taken as the lag, 9 and 11 are not | Section 4 and CAT-YIN-002 say epsilon, relative. |
| 9 | "Fourth order was worse" is not true of fourth order at its own best cutoff. | | `cutoff` at 0.275, a cutoff it did not have: 40 gross and 6 none, against 40 and 7 for second order at 0.225 | Question 3 says so. |

The second reviewer, the contracts:

| | Finding | Major | Evidence | What was done |
|---|---|---|---|---|
| 10 | **A note that ends in digital silence could be followed by a confident wrong pitch**, 1200 to 2000 Hz at an aperiodicity of exactly 0, from a window wholly after the note. The squares underflow at the short lags before the long. | yes | The reviewer's program, run again: 34 notes of 1072, 30 with subnormals kept, and 6 decays of 268 to the detector alone. In `quiet`, 89 of 3216 | Finding 1's floor, whose second term is what underflow can lose: 0 in each, the reviewer's program among them. CAT-YIN-008 has silence through the chain. The part found that 2 notes of 3216 read a wrong pitch from a window that still holds them, floor or no floor, and that is a limit. |
| 11 | Nothing said that a call longer than a hop leaves results that cannot be read, or how a result's age is known when a call returns. | | The reviewer's program, run again. `check`: 25 of 400 gone in calls of 512 frames, 211 of 398 in calls of 1024 | On the card and in section 3, with the length that loses none and the use of `results_ready`; section 9's advice to wait for two results names it. |
| 12 | `sanitize` does not make the chain safe from finite samples near the largest a `float` has, which overflow the recursive filters. | | The reviewer's program, run again. `bad`'s new runs: two samples of 3e38 or four of 2e38, and no pitch in 250 results of 250 | In section 7, and a limit. |
| 13 | The `rms_meter` was said to read the same frames as a result rests on. It reads the last `Window` of them. | | Read; `check` has a meter beside the detector now | Section 7 and N9 reworded. It moves no bit of the pitch. |
| 14 | As finding 5: a common fundamental of 109.1 frames in the sketch's own output, past the 36 the row gave. | | As finding 5 | As finding 5. |
| 15 | A range written backwards was accepted when its two ends lay within a lag or so. | | The reviewer's program, run again: 1560 ranges of 2000 | `lowest` above `highest`, both given, is `invalid_argument` (section 4, N13, CAT-YIN-003). |
| 16 | The card was not in the fields the library's analyzers have, and lacked two, the formats and contraction. | | The analyzers' cards, read | Written again in those fields. CAT-YIN-017 says that the pins are with contraction off. |
| 17 | The chain by 8 was not run by `check`. | | `check.cpp`, read | It is. |
| 18 | Of the members named as D64's only `from_spec()` is. | | `PLAN.md` 3.3 and `requirements/stage.sdoc`, read | Section 3 cites each. |

The third reviewer, the numbers:

| | Finding | Major | Evidence | What was done |
|---|---|---|---|---|
| 19 | As finding 3, by another set of tones: 191 results of 3,500 over 3e-3 frames, the worst 5.43e-3. | yes | `agree`'s rows by whole lags | As finding 3. |
| 20 | **CAT-YIN-019's bounds, 0.6 cents clean and 4 over noise, were passed by the same tones at other phases.** | yes | `rates` as it now is: 0.72 and 6.69 | The bounds are 1 and 8 cents, above that run's worst. As finding 4. |
| 21 | **CAT-YIN-015's bound, 1.3 cents for a glide of an octave a second, was one seed's.** | yes | `moving` as it now is, three sounds and four seeds: 1.92 | The bound is 2.5 cents, and section 8 names the sounds and the draws. |
| 22 | As finding 5. | | As finding 5 | As finding 5. |
| 23 | Question 3 left out the third rate its part had measured, 192 kHz, where the recommended 0.2 has not the fewest gross errors. | | `cutoff`, at three seeds for all three rates now | The question has all three, and its recommendation says so. |
| 24 | As finding 6. | | As finding 6 | As finding 6. |
| 25 | "0 routines of software double" on the M55 shows nothing, since that core has the hardware. | | The flags, read | The M4F and the M33 alone are named and scanned. |
| 26 | No part printed how far a row's sum is from 1. | | `out/`, searched | `check` prints it: 1.63e-4. |
| 27 | The reason given for the range not lowering the cost covered `highest` alone. | | The sketch, read | Section 4 gives the other: the sums run to the type's `Longest`, so that a design set later finds its window full. |
| 28 | 316 cents is 20 % above and 17 % below, so stricter than the paper's count. | | Arithmetic | "How numbers are cited" says so. |

## What was seen besides

- `moving`, given a sine and a pulse train beside the sawtooth, found that a vibrato on a pulse train
  has no pitch for much of its swing at low notes. Neither the draft nor a reviewer had it. It is a
  limit (section 9).
- `agree`, given noise over the detector's whole band, found one result of 2,761 that lies 0.93 frames
  from the model's, in a window still partly silent with two lows of d within a lag. Section 6 has it.
- Question 1's other answer was measured by the model alone, its cost a guess. It is built behind a
  macro and counted: the worst call in noise is 90,610 instructions on the M4F and not 31,728 (that day's
  first count; finding 36 changed the calls counted, and the design has 96,774 and 31,890).

## What is the maintainer's

No finding asked for a decision that was not already a question. Section 13 still had three, each with
its evidence corrected: a dip's depth (1), the spec's defaults (2) and the low-pass's cutoff (3). The
floor and the refusal of a range written backwards are the design's own choices, no answer covering
them, and are listed as such (N12 and N13).

## What was checked and held

By the reviewers: equations 6 and 8 and the paper's six steps, its Table I and its rule for the
window, against its text; equation 22 term by term against the rows; the sums, their overflow and
their rounding; the instant and the ages; every output file of the sketch, byte for byte, and the
figures the document quotes from them, but for the findings above; the patents' numbers, titles,
dates and listed status, two of them against earlier notes only, their pages not answering; and the
words drafted for `PLAN.md` and `CLAUDE.md`, in a file of their own that was not kept, against both
and `requirements/stage.sdoc`, but for finding 35. One reviewer wrote a detector of its own from the
two papers. It never parted from the sketch on whether there is a pitch, in 480 results.

## What the revision ran

The sketch's whole script, `run.sh`, after its last change, in two halves side by side: `check` under
GCC 13, Clang 18, the sanitizers and at the audit level; every part of `measure.py`; and the counts on
the M4F, the M33 and the M55 under QEMU. The figures in the document were then read against `out/`.

## Not reached

What the document's section 16 lists: no recording, no Hexagon, MSVC or AppleClang, no build at C++20
or 23, and no rate below 22.05 kHz. The size of the floor's two terms is argued from the rounding of one frame's square and shown by the runs
above; it is not proven that no input of rounding alone can pass it.

## The second reading

Two reviewers read the document as revised above, the same day: one the floor and the refusal of a
range written backwards (29, 31, 32 and 37), the other the whole (30, 33 to 36 and 38 to 40). Each
finding was run again, and each held.

| | Finding | Major | What was seen again | What was done |
|---|---|---|---|---|
| 29 | **The floor made wrong pitches.** One total, of every lag, was compared with a sum that holds only the lags so far, so a faint tone's first dip could be under it and its second or third over: a sine of 12.5 frames 106.5 dB under a constant read as 25, at an aperiodicity of 0, and one that faded read as a falling line of notes. | yes | The reviewer's programs. By the floor for the lags a sum holds, which the reviewer proposed, almost all of it goes: over 400 periods by 0.05 dB, 62 results of 224,400 under a constant were still a multiple, at periods between whole lags | The dip is taken as the method takes it, and is a pitch only where its own running sum is above the floor for the lags it holds; where it is not, no longer one is looked for. Over the same 224,400, none is wrong. `check` holds 11 periods by 0.1 dB to it and fails on any other pitch, and `quiet` a tone that fades through the chain. Sections 5 and 6, N12, CAT-YIN-005 and 008. |
| 30 | **A `dc_blocker` ahead does end a note's decay as well as a constant's.** Section 6 and finding 1 said that it did nothing for the second. | yes | `quiet`, with that row: 0 of 3216 notes, saw and sine, against 89 and 90 | Both corrected. Section 6 gives what is left of the reason for the floor. |
| 31 | **By 3 an ended note can still read a pitch from a window wholly after it**, so "at any factor" and CAT-YIN-008 were false. It is the chain's own ring. | yes | `quiet`, which now runs the ended notes at every factor: 63 sawtooths of 3216 and 55 sines, to 415 frames after the end; by the other factors none | A limit of its own. CAT-YIN-008 promises silence once all the frames a result rests on are silent. |
| 32 | The ages given for a bad sample were the last bad result's, not the first right one's. | | `check`, at each place of a hop: 669 to 788 frames | Section 6 has both. |
| 33 | **The two answers to question 1 are not equal elsewhere.** The question said that they were, from the model alone. | yes | The new part `sinc`: below 1320 Hz a fourth reads the common fundamental in 240 changes of 240 and by the parabola in none; and of weak first partials above 800 Hz 40 to 79 results of 960 are gross, by the parabola 70 to 188 | Question 1 has both facts, and section 16 no longer says that the sinc's depth was not measured. |
| 34 | A period can lie outside the range asked for, and nothing said so; and the sketch's walk stopped at the type's longest lag where the model's stopped at the design's. | | `check`: 20.50 frames for a longest of 20, 9.52 for a shortest of 10 | The sketch walks as the model does. Section 4, the card, CAT-YIN-006 and 009 give the bound, a lag either way. |
| 35 | The words drafted for `PLAN.md` and `CLAUDE.md` were written against the tree before the contract's mend, and would have deleted the mend's words. | | Read against the checkout | Written again as edits of what is there; what D75 amends no longer names section 11.3, which gains nothing. |
| 36 | The worst calls quoted were not the worst an ordinary input gives, and the count by 16 began before the window was full. | | `count`, over whole hops after 240 calls: 33,329 instructions by 4 on the M4F in noise that comes again, against 31,921 in the low sawtooth | Section 10 quotes that input, as the worst seen and no bound. `callmax_pitch_f32` runs it. |
| 37 | The floor is of the detector's own input, so last bits left by a sound that the chain takes away can pass it. | | `quiet`: by 3, a tone at the input's Nyquist over a faint constant, 30 draws of 200 | Section 6 says so, and the limit on levels. |
| 38 | "A fast glide has none" is false of a sine, and of half of a sawtooth's results. | | `moving` | The limit says which sound, at which speed, and its test is `AFastGlideLosesResults`. |
| 39 | A figure of 0.2 % was printed by no part. | | `out/`, searched | Dropped. |
| 40 | Several facts were stated three or four times. | | Read | The bands above 0.221 are in section 9 alone; N4, N6, N7, N9 and N12 are a line or two; section 16's repeats are gone. |

The detector having changed, the whole of `run.sh` ran again. No accuracy the document quotes moved,
since no tone it measures is near the floor; the counts did, being counted over other calls. No
finding asked for a new decision: section 13 had the same three questions. The maintainer answered them
on 2026-12-27, each as recommended (the design's Y10 to Y12), and no measurement moved by it: the sketch
was already built that way.

Held, by the two reviewers: the floor's dimensions, its term for underflow and what the sums hold at
lag 0; constants, steps, slow ramps and slow sines through the chain at every factor, by the
thousand, subnormals flushed and kept; the refusals and the rounding of a spec, over 200,000 random
ranges a type; the library's generic checks of an analyzer (`catenae_test/analyzer_harness.h`), run
over the sketch; and every figure of sections 3 to 10 and 13 against `out/` but for the findings.
