# Second audit of the control input's design

2026-12-09. The design of the control input and of events, `docs/design/control.md`, was audited
earlier today (`2026-12-09-control-design.md`), revised by the maintainer's seventeen answers and
by twelve smaller decisions he kept (its S35 to S63; `2026-12-09-control-design-response.md`).
Much of it changed, and the maintainer asked for it to be audited again before he decides it.
This is that audit, of the document and its sketch `docs/sketches/control/` at `2f10df8`, by the
first one's method. Five independent reviewers each read it through one lens (the contract in
C++; the numerics; fixed point and the filter's states; conformance with the library, the plan
and the response file; the evidence and the premises), each told that the model, the skeleton
and the first audit's checks were the author's and proved little by agreeing with him, and each
required to verify a claim before reporting it. The lead, who wrote the design, then re-ran what
stands behind every major finding, and behind the minor ones that bear on a settled point, with
programs of his own: `docs/sketches/control/audit2_checks.py` and the one-file programs under
`docs/sketches/control/audit2/`. A line quoted below as *lead:* is that file's output, and its
section is named. The reviewers' programs were under the session's scratch directory and do not
survive it, but for four files of the contract reviewer's that are kept in `audit2/` and said to
be his where they are used: the prototype of 3.1 to 3.8 as a patch of the library's headers, its
fixture stages, and two programs over it.

Nothing of the design is built, so nothing here is a defect of the library. Every finding is of
the design. The document is not revised in this change: the choices in the last section are the
maintainer's, and it is revised by them.

## Result

51 findings. What the first audit broke and the revision mended has held: a holder's published
controls and the lookup through them build in strict C++17 under the repository's warning sets
on GCC 13 and Clang 18; a holder that was never taught about controls does not compile around a
controlled stage; today's calls resolve unchanged against the prototype's entries in 263 of 264
files; the count over a range catches the first audit's case and misses no accepted range of a
design that is not a shelf, in anything five reviewers ran; the reciprocal's three cases do not
accumulate over 69 million frames; the fits' figures hold over every word and every `float`;
the generator's tables are the same text from 40 to 300 digits and on two versions of mpmath;
and every count on the M4F and the M55 reproduces to the instruction ("What held", below). What
does not stand is in three places, and all three are about what the revision added.

**A shelf.** S45 gave a shelf's row its `g` times or over √A. The count of S44, and the points
of S59, are placed by the control's corner, and a shelf's poles are not there: they stand where
the row's `g` is the tangent of a fraction of the rate. So the count steps over a shelf's peaks
as the first audit's count stepped over everyone's, and accepts a range the library's own
`make()` refuses inside and in which the kernel saturates. That is the sixth of section 11's
stops, met on paper again. The same displacement makes a shelf's reported residue up to 56,518
times too small.

**What a controlled design reports.** S60 put the deviation's shortfall on the card as a Limit
"with that figure", 0.13 %. The figure was the worst of 35 rows, 27 of them one range resting at
its lower end. Resting at the upper end of a range of an octave it is 7.00 %, and the residue of
a cascade of four sections is not the largest over its range either.

**What the design says of itself.** 3.2's second refusal, as it is worded, refuses the very
holders 3.10 says carry a control. 2.3, which the first audit asked for, lists the contracts the
decision changes and leaves out D27, `fwd.h`, two contract pages and one sentence of section 13.
And two figures the document carries from the first audit had no program behind them; they have
one now, and one of them holds only on a condition the document does not state.

| Severity | Count | Meaning |
|---|---:|---|
| major | 7 | a claim that does not hold, a bound that fails, a promise the design cannot keep, or a part of the plan the design changes without saying so |
| minor | 28 | a real point with a small fix or a narrow reach |
| note | 16 | recorded so the record is whole |

Nothing found reopens a settled point's intent. Nine need their words, or what they rest on,
decided again: S2 (where an event is exact), S32 (a control that is not a number, under a
consumer's flags), S36 (a controlled stage held twice), S44 with S58 (a shelf's fractions), S47
with S51 (who writes the tables, and so whether the CS row stands), S49 (a design set while a
ramp runs), S57 (which end is held), S59 (the extra point) and S60 (the figure). Eleven choices
are the maintainer's (the last section).

## Major

### The contract in C++

**1. 3.2's second refusal, as worded, refuses the holders that 3.10 carries.** 3.2: "The traits
refuse, each with its message, a stage that declares a list and: ... is not frame-synchronous
(`input_group` 1)". 3.3: "A holder that carries controls declares the list itself". 3.10 has
`steady` carry a control "to a stage ahead of its block stage", and 3.6 says "Nothing is asked
of the stages after". `steady`'s configuration, the controlled stage and then a block stage, is
a chain that declares a list and whose input group is the block's hop; so is any chain that ends
in a decimator. 3.3 excuses a holder from the third bullet alone. The compile-fail case for the
refusal and `steady`'s battery cannot both pass. Two reviewers found it apart, one by building
it. *Lead (`group`):* in the library today "chain<gain, block_stage<2, 16>>: input_group 16;
steady of it: input_group 1" and "chain<gain, down2>: input_group 2"; and in the reviewer's
prototype, with the refusal asked of every type with a list, both
`steady<chain<controlled stage, block_stage<2, 16>>>` and `gain | name<tail>(controlled stage |
a decimator)` are "refused: static assertion failed: catenae: a stage with controls is
frame-synchronous, input_group 1"; asked of a stage that runs and not of a holder, both
compile. The fix is one clause, and every chain the reviewer's prototype ran was built with it.

### What the decision reaches

**2. 2.3 does not list everything the decision changes.** The response's row 8 says the section
"lists every contract header, decision and section of the plan the decision changes". Four
things are not in it.

- **D27, `PLAN.md` 3.4 and CAT-CHAIN-015.** 3.5 says "A fixed-block entry makes no run-time
  check today; with a control whose length is in no type it makes this one." D27 reads "with
  fixed-size blocks it is compile-time too", 3.4 "Only the dynamic-extent overload checks at
  run time", and `docs/contracts/chain.md` says the same. 2.3 has no row for D27 and gives 3.4
  "one boundary code"; 3.4's first row, "The ports are the same type", which the two new joints
  change, and S53's audit check at the entry are not there either.
- **`fwd.h`.** The plan's C0b row names it among the contracts, its card says it declares the
  ports, and it declares `signal_kind`. A fourth kind of port belongs in it by that card. 2.3
  names seven headers and not this one, and step 1 has no `fwd.sdoc`.
- **Section 13's "or a key".** Section 13 defines the control input "for a control at signal
  rate or a key" and names "a compressor's key" as its consumer. S4, which is this decision's,
  says a key is audio. The list of the plan's words the design departs from has three bullets
  and not this.
- **The contract pages.** `docs/contracts/stage.md` gives `run(state&, workspace&, in, out)` as
  the stage's work and `chain.md` the fixed block's check; neither page is named in 2.3 or in
  section 10.

*Lead:* by reading, with `grep -n '^| D27 |' PLAN.md`, `grep -n 'dynamic-extent overload'
PLAN.md`, `grep -n signal_kind include/catenae/fwd.h`, `grep -n 'or a key' PLAN.md` and `grep -n
'fwd\|contracts/stage.md\|contracts/chain.md' docs/design/control.md`, which finds nothing.

### The filter under a control

**3. The count misses a shelf's peaks, so 6.6's Promise is false for a shelf and section 11's
sixth stop is met.** 6.6 counts "each fraction p/q of the rate with q up to 24 that is inside
the range". 6.5 says a shelf's row holds `g` times or over √A. A state's sum peaks where the
poles stand at a fraction of the rate, which for a shelf is where the factor times the corner's
`g` is tan(πp/q): with +24 dB a high shelf's poles are at a quarter of the rate when its corner
is 0.147886, and the count's points fall either side. The model's 32 designs hold no shelf.
*Lead (`shelf`):* for a q31 high shelf of +24 dB and Q 91 over 0.1 to 0.16 of the rate, "make()
accepts 37 of the count's 37 points", "the count's largest over its 37 points 172.22, raised by
1/32 177.60, so accepted", and "make() refuses 13 of 6001 corners inside, 0.147817 to
0.147956", where the sum is 182.00, 5.68 % above the count's. The sketch's controlled stage
over that shelf's own rows, "its g held at the corner 0.147887 (the word 67109484), on the worst
input of ic1 (its sum of magnitudes there 181.999): the state reaches 180.000 full scales and is
at its limit in 59590 of 120000 frames", and `ic2` the same. A low shelf of +12 dB and Q 91 over
0.26 to 0.32 does the same at 0.303909. Over 0.1 to 0.149 the count is 9.30 % short at Q 91 and
9.41 % at Q 95. Over 5,000 ranges for each of twelve shelves at Q 50 the count is short by 4.86
to 9.74 %. A low-pass of Q 91 over 0.1 to 0.16 is refused nowhere. The reviewer found no
accepted q15 range that saturates: there the largest miss was 2.44 %, inside the 1/32, q15's
limit of 45 holding Q to about 22. Both he and the lead took `g` by the designer's `tan` where
6.6 has the fit's, which differ by at most 0.08 cents against misses of 5 to 9 %. What a ramp of
a shelf's gain does to these corners (S45), 6.4 and 6.5 do not say.

**4. A shelf's reported residue can be 56,518 times too small.** 6.8: "The quarter of the rate
is among the points for the residue's sake: in `float` the residue at the deadbeat row, Q 0.5 at
exactly a quarter, is 4.6e-31". For a shelf of Q 0.5 the deadbeat row is where the row's `g` is
1, the displaced corner of finding 3, and S59's points do not hold it. `report_range`'s shelves
are at Q 0.7071, 10 and 50 over one range. *Lead (`reports`):* "1 sec low shelf Q 0.5 ... +24
dB, 0.15 to 0.4 resting at 0.15: ... residue 8.21e-35 of 4.64e-30 at 0.352115 (56518.428
times)", and a high shelf of +12 dB over 0.1 to 0.3 is 1,710 times short at a corner the lead's
4,001 hold (4,346 times at the reviewer's 20,001). Of 1,152 rows of the two shelves at six
gains, the residue is short by more than 0.1 % in 166.

**5. S60's shortfall of the deviation is 7.00 %, not 0.13 %.** 6.8: "0.13 % in the worst of the
35 (1.547 against 1.549). The card states it as a Limit, with that figure". The 35 are designs
of one section, 27 of them over 0.1 to 0.4 resting at 0.1. Two reviewers found it apart.
*Lead (`reports`):* "1 sec band-pass Q 0.5 ... 0.2119 to 0.42379 resting at 0.42379: the points
give 1.3727 frames, the corner 0.37623 needs 1.4688 (+7.00 %)"; a band-pass of Q 0.7071 over
0.3 to 0.4 resting at 0.4 is 3.50 % short, one of Q 2 over 0.15 to 0.35 1.98 %, one of four
sections there 1.78 %, a morph at position 0.125 1.43 %. Of 840 rows of one section the
deviation is short by more than 0.1 % in 21. The raise by 1/32 that S60 set
aside would not cover it. With four points to the octave in place of two the worst of the rows
tried is 1.93 %, with eight 0.32 % and with sixteen 0.14 %, at a design a point.

**6. The reported residue is not the largest over the range at four sections, nor a shelf's
tails to the frame.** 6.8: "Against 4,001 corners of each of 35 `float` designs' ranges the
reported tails and residue are the largest found in every row". True of its rows, all of one
section. *Lead (`reports`):* "4 sec all-pass Q 0.7071 ... 0.2 to 0.3 resting at 0.2: the points
give 2.88e-33, the corner 0.229958 has 3e-33 (1.040 times)"; of 432 rows at four sections the
residue is short by more than 0.1 % in 40, and at two sections in none. More points do not mend
it: at sixteen to the octave it is still 1.9 % short. The tails held in every row that is not a
shelf's. Of the shelves' 1,152 rows the exact tail is one frame short in 24 (235 for 236) and
the practical tail in 6 (159 for 160). The dense search is not an upper reference for the
residue either: at Q 0.5 over 0.2 to 0.3 it finds 1.62e-32 where the point at a quarter reports
4.6e-31. In q15 a reviewer found tails and residue short in none of 9,996 rows.

### The evidence

**7. Two figures carried from the first audit had no command and no program.** 3.5: "The
audit's prototype of these entries ... cost a chain without a control no byte and no
instruction". 6.10: "The audit found nothing refused at any frame of a control, over every
`float` c at four values of `k`, and a figure above 1.73 % near the top of the range that no
program of this sketch prints". By the repository's rule a measured number is quoted with the
command that reproduces it, and `docs/sketches/control/audit/` holds neither. Both are measured
again here, and kept.

- *Lead (`nocost`),* over the contract reviewer's prototype (`audit2/prototype.patch`) and his
  workload: with a chain without a control keeping today's bodies apart, the object code is the
  library's in six of seven builds (GCC 13 at `-O2`, `-Os` and `-O3`, Clang 18 at `-O2` and
  `-Os`, the M4F at `-O2`), and on the M4F at `-Os` it is the same 867 instructions and 2,364
  bytes with one body reordered. With every chain sent through the entries that take controls,
  with none, all seven change: "g++ -O3; library 2323 instructions, 9123 bytes of .text; ... one
  path 3034 instructions, 11864 bytes". So the sentence holds on a condition the document does
  not state, that a chain without a control keeps today's `run`, `enter` and `step` as they are.
- *Lead (`damping`):* "k 0.01 195185537 floats of g, 0.00031415 to 3184: the damping against k
  a2 from -3.988 % (g 3154.69775) to +4.183 % (g 3172.46021); the kernel's test refuses 0", and
  ±2.1 % at `k` 0.02. Nothing is refused, and the figure is 4.18 %, where the first audit's
  finding 56 had 3.74 %.

## Minor

| | Where | Finding |
|---|---|---|
| 8 | 3.8, 4.1, 4.2; S2 | **An event is not exact behind a stage that bursts or changes rate.** 3.6 restricts controls, and nothing restricts an event. Behind a block stage the next frame the event's stage runs is the start of the burst still held: over `block_stage<2, 16> \| env` an event split at frame 20 first acts on input frame 16, and one at 31 on 16 too (a reviewer's program over the library). Behind a rate change `latency_before` is in output frames where 3.8's sentence counts frames taken in. 4.2's promise itself held: the frames either side divided into calls of 96, 1, 7 and 64 gave the same bits. It bears on S22 and S43's "no jitter" for a stage so placed. |
| 9 | 3.3, 3.5; S36 | **A sub-chain with a control cannot appear twice in one chain, and the chain forms anyway.** Today `name<left>(voice) \| name<right>(voice)` works, each inner stage reached through its holder. The published list is flat and carries no path, so with a control inside `voice` the two entries are one type; the chain's type forms, and no call of `process` can be written. The refusal arrives at the first call, not where the type is formed. The same holds for one name at two depths. |
| 10 | 3.6; S37 | `parallel` and `planar_section` are not "frame-synchronous at a ratio of 1 from outside, by its own contract": each publishes what it holds (`planar_section<2, block_stage<1, 16>>` has an input group of 16, `parallel<up2, up2>` a ratio of 2). True of `steady` and `oversample`, the two S37 names. The rule is safe only if its walk reads each leaf's own numbers, which the sentence does not say. Two reviewers. |
| 11 | 3.5 | **The table of refusals is not "one of them and not a cascade".** The rows are not exclusive and have no order: a wrong unit fires two. A control for a stage that takes none gets the second row's message, not the third's. A control given to a chain with none is not in the table. A container given bare, `control<>()` over a `std::list` and a control ahead of `out` fall outside it, the second in 253 lines on GCC. Each of the six rows is reachable with exactly its message. |
| 12 | 6.4, 5.3; S32, S50 | **Under a consumer's `-ffinite-math-only` the clamp lets a NaN through.** The stage is a header template compiled under the consumer's flags; the response lists this as not checked. *Lead (`nan`):* "clang++-18 -O2 -ffinite-math-only: not a number comes through", and with `-ffast-math`; GCC 13 keeps the range's lowest under all three flag sets here, and a reviewer has it take a NaN to the range's highest in a loop under `-ffast-math`. The octave stage under Clang's flag gives 0 for a NaN where its table says a NaN. The library's own tests of a NaN read the bits (`sanitize`, and `agc` after its audit); AOU-016 is the precedent for stating a flag. Two reviewers. |
| 13 | 6.1, 6.2, 6.4 | **A range of one point in fixed point gets its two clamp words in the wrong order.** "The lowest end is rounded up to a q31 word and the highest down": for one corner that is not on a word, lowest is highest + 1. That is 28,628,642 of the 103,361,074 `float` corners in the designer's bounds, every one below 2^-9 of the rate, and the default range is among them. 6.4's expression then gives the stage two corners; at 1,405,311 of them the two words give two `g`, so a stage "that does not move" does, by one word. S49's intersection of such a range with itself is empty. |
| 14 | 5.3, 6.3; S47 | **The `double` figures are one sample's largest, and no measure of `double` is exhaustive.** Another 40 million doubles give 4.469 of 2^-53 for both degrees where 6.3 has 4.354 and 4.394, and 1e9 give 4.469 and 4.589. The sample's largest cannot separate the degrees; RMS does, 1.0275 against 1.0646, and favours 10, so S47's degree stands for a reason the document does not give. The octave quotient passes 5.3's 1.548 near o = 0: 1.879 at -2.07e-08. |
| 15 | 6.2, 6.3 | The fixed-point clamp's highest word is 2,104,534,016, `float(0.49)` being above 0.49, not 2,104,533,975; the widest range has 2,104,104,520 words and its largest `g` is 2,135,440,703. Every figure of 6.3 holds over the 41 words more. |
| 16 | 6.3 | The `float` table by degree: degree 7's 9.4e-11 is the model's own reference error (R's interpolant is within 1.13e-12), and over every `float` `g` is within 28.30, 5.04, 4.608 and 4.508 of 2^-24 at degrees 3, 4, 5 and 6 to 7, so degree 4 is 9 % worse than 5 and not its equal. Degree 5 stands. Two reviewers. |
| 17 | 6.6, 6.10; S44 | **The moving control passes the steady sum by 10.18 %, not 7.5 %, and not beside a quarter alone.** 7.5 % is the largest of the table's ranges. *Lead (`moving`),* by the model's own search: "0.0002 to 0.498: steady, at its worst g, 180.40; the hardest control found 198.76 (+10.18 %)", and a range that holds a quarter is passed too ("0.4 to 0.56: ... 204.14 (+2.07 %)"), as is one far from it ("0.3 to 0.33: ... +2.87 %", "0.0002 to 0.664: ... +4.43 %"). A reviewer's own search has 0.0002 to 0.58 at +2.75 %, which the model's ladder of nine does not reach, and ranges beside a third and a sixth at +3.17 and +3.37 %. Through the q31 kernel the witness saturates for 4,833 frames and returns; the Q 96 witness's range is one the count accepts. Two reviewers. |
| 18 | 6.6, 11; S58 | **Morph cascades at other positions miss by more than the 1/32, and the stop as worded would fire where nothing saturates.** The model's morphs are at positions 0.125 and 0.5. At 0.08, two sections, the count is 5.2 % short (0.02 to 0.25218, at 0.2498); at 0.34 and at 0.47 of four sections, 4.2 %. Those designs stand at 0.43 of the limit, so no accepted range saturates, but "covers the search at every range and design tried" is not so, and section 11's "a sum above the count's largest raised by 1/32" is not the Promise. All-pass cascades reach 2.14 % at resonance 0.8. An exhaustive scan of every range on the model's grid, by another reviewer, holds 6.6's four figures and finds at most 1.93 % in 18 designs the 32 leave out. |
| 19 | 6.4, 6.7; S49 | **The clamp is not defined when a design is set while a ramp runs.** The second design becomes "the old", while the rows' `k` is still near the first's. Q 100 over a range to 0.2, then Q 0.7071 to 0.49 over 2^20 frames, then 64 frames later a third: clamped to the second and third ranges the kernel saturates; clamped to the intersection of every range set since a ramp last landed its largest state is 160.00. |
| 20 | 6.4; S57 | **S57 steps `g` where the ramp starts, and a long ramp then saturates.** Nothing steps when the ramp lands, but `g` steps at its first frame to a corner the old `k` was never counted at. Old Q 100 over a range to 0.1, new Q 0.7071 over 0.3 to 0.4, held at 0.3: 139.80 over 4,800 frames, 159.65 over 48,000, and saturated at 2^20 and at 2^24. Holding the old range's end gives 136.10 at every length there. *Lead:* by 6.6's own table that rule saturates the other way: from Q 0.7071 over 0.3 to 0.4 to Q 100 over a range to 0.1, held at 0.3, the sum nears 220.22 as `k` nears its landing. Neither end is safe both ways. |
| 21 | 6.9 | The "worst of the Limit" is a low-pass's. At the same corner and Q 100 an all-pass is 34.4 dB under its peak where the low-pass is 40.5, and a notch at its null has the two outputs further apart than its own output is high. The test's bound has to be relative to the input. |
| 22 | 6.5; S45 | The fixed-point column of the shelf's table is not what S45's rule gives. The makers' bounds are 3.1415e-4 and 31.9; the column was made from the fit's 31.82 and tan(π 1e-4). By `make()` the highest are 0.4881462, 0.4859144 and 0.4801164 and the lowest 0.0001188467, 0.0001412496 and 0.0001995203. The `float` column is right. |
| 23 | 6.3, 2.3; S47, S51 | **"The CS row stands as it reads" is undone by S47, and S47's precedent is not what the third-bands' rows do.** The row reads "through a fit `tools/tablegen` writes"; by S47 a Python generator writes `catenae/detail/control_tables.h`. The third-bands' Python writes `tools/tablegen/iir_thirdband_rows.h`, an input of the C++ generator, and the library header is still that generator's, held by a CTest check on every leg. No Python program writes under `include/` today; this header would be the first with no `tablegen.*` check, held only on the notebooks' leg. Two reviewers. |
| 24 | 10, 11; S51 | **Step 3's opening measurement cannot be written as worded.** The ratchet's workloads are `bench/`'s, which `scripts/check_detail.py` holds to the public surface; "`tan` on the library's kernel" has no public spelling. And the fit needs its table, which the step puts after the measurement. |
| 25 | S62, 6.4 to 6.10 | `svf.h`'s card is at 52 of its 60 lines and the design sends nine statements to it (5.3's 1, the clamp, the ranges that do not meet, two Limits, the paragraph on a control at audio rate, CAT-SVF-006's pointer, 7.4's cost, S29's unit). S62 moved the design's card for want of three lines. |
| 26 | 8.3; S42 | The list of the sentences the generators' amendment replaces has five; 14 lines say it: D55's two, `PLAN.md` 6.4's table, `docs/contracts/generator.md`, `generator.sdoc`, `generator_traits.h` and its assertion, `noise.h`, and two of the guide's Test signals. |
| 27 | 10 | Section 10 does not name what the response's row 28 says each step lists: the glossary's *format* and *designer* rows, the umbrella's entry for `svf_controlled_design.h`, the requirements document of `control_tables.h` in the step that creates it, the broken fixtures 3.11's five checks and 4.2's one need (`docs/contracts/stage.md`), and which `.sdoc` holds the controlled design's (6.10 still reads `svf_design`). |
| 28 | 3.4; S18, S26, S33 | "`tone \| gain \| offset \| octaves_to_frequency` compiles" is not so as written: `tone` is a generator and enters through `emit`. And no generator exists in fixed point, so `gain` and `convert` in `q7_24` serve a chain whose source the library does not have. |
| 29 | 6.9; S46, S61 | The four away-and-back runs do not show what their sentence is about: in all four `a1` after the return is the designed word, a return from an octave away taking the quotient. A reviewer could build no run whose `a1` comes back another word, in 8,000 excursions at each of 14 designs. |
| 30 | 6.9 | The table's cells: `limit` drives 0.9 over Q, so at Q 0.7071 the output peaks at 0.636 and not "near 0.9"; the q15 figure is of Q 30 and sits under Q 10; the `float` rows' errors are 3 to 8 times under the bound the section states; a row `limit` prints (q31, 0.489, Q 0.7071, 115.7 dB) is left out. |
| 31 | 1, 7.2 | T2's costs: interleaving is its third and not its fourth, whose text is "the channel carries Hz or milliseconds"; and the paragraph answers all four less half of one, not three. Two reviewers. |
| 32 | 7.4, 7.5, 11 | **The ramp's rows are not like for like, and two images differ by more than some differences drawn.** Without a ramp's start in every call the M4F `float` ramp is 91.4, 120.8 and 394.0 a frame, so its slope a channel is 43.2 against the control's 42.8, not 47.7. The library's steady q31 filter counts 840.7 a frame through the chain and 870.6 with `run` called bare, one checksum: 30 instructions a frame from code generation, more than the fast q31 control's margin under the ramp. "A control costs less than a ramp does today" held like for like at every channel count. |
| 33 | 7 | "What the counts are not" leaves out what the skeleton does not do: no intersection of ranges, no shelf factor, no held form, no check of the control's length; its filter a `constexpr`, so the clamp's bounds are immediates; every filter two sections; and the kept case of the reciprocal in no row. |
| 34 | 11 | The stops leave gaps: the last names three targets and not Hexagon or the M4 without an FPU, where the sketch already has a control dearer than a ramp, and not which control; q15 has no ramp to compare; nothing stops on what a ranged `make()` costs; the sixth does not say how dense the battery's ranges are. |
| 35 | README | The plugin's line fails from a clean shell (`qemu-plugin.h`); `model.py octaves` needs mpmath, which the README does not say; `count.py hexagon` writes into `/tmp/catenae-icount-control`. |

## Notes

| | Where | Note |
|---|---|---|
| 36 | 3.8, 3.3 | `latency_before<T>()` is not defined for a stage the lookup reaches inside a holder: 3.8 does not say which lookup it uses, nor that a holder gives the latency ahead of an entry inside it. |
| 37 | 3.11 | The harness's existing checks all go through its driver's four-argument `run`, which a controlled stage has not; the document does not say whether they run such a stage held or with a control the test gives, nor what "controls that move every frame" are. |
| 38 | 8.3, 3.3 | Which type names a generator's control at the call is not said. A generator is not a stage and `named` takes a stage; in the prototype `emit` declares the generator's ports as its own, and a name on the `emit` finds it. |
| 39 | 3.12; S41 | The kind `K` expands as shown, in C11 and C++17, and moves no export. But the example row's name `sweep` is taken (`CATENAE_C_FILTER_SWEEP`); "what it changes" omits every expander of the manifest (`catenae_c.h`, `catenae_c.cpp`, `tests/capi/test_capi.cpp`, `catenae_c_definitions.h`, `capi/exports.txt`); the bridge has no pointer type and no `size_t`, and skips a kind it does not know without an error; and the row carries neither the stage nor the unit of each control. |
| 40 | 3.2, 3.10; S35 | S35's protection holds, and fires only where `run` is instantiated: an untaught holder around a controlled stage forms its type, and the chain around it publishes no control. 3.10's compile-fail case for a reader's wrapper must make a call. A wrapper that forwards `controls` but has only a four-argument `run`, and a stage with both forms and no list, are refused without the list being named; a stage with a five-argument `run`, a four-argument `run` and no list compiles as a plain stage. |
| 41 | 4.1 | The table of holders has no row for `oversample`, `emit` and `inject`, or `agc`'s weighting, though 8.3 has a voice triggered by an event. `Inner::stage_state<T>(...)` needs the chain's type, not its name tag. The six cells it has compile and run. Two reviewers. |
| 42 | 1 | "Where a later row changes it, it says which" is not kept for the rows the revision added: S44 does not name S58 or S63, S46 S61, S48 S60, or S49 S57; S30 names S48 alone; S63 says "as S44 words it" though S58 changed what is counted. |
| 43 | 6.7, 6.1, 3.12 | Citations: 6.7's CAT-SVF-015 says nothing of a ramp or of the count; 6.1's CAT-SVF-DESIGN-014 is "a float design in float", the size's pin being a `static_assert` in the test that cites it; CAT-CAPI-003 counts exports, and CAT-CAPI-001's "5 to 9 are the C ABI's own", which status 10 changes, is not named. |
| 44 | 3.5, 3.10, 6.6, 6.8, 6.10, 9; S33 | Small disagreements. A block stage that itself declares a control is refused by 3.2 and not by 3.6. S33's "a pull request of their own" against step 2. A range of one point "is today's count" where 6.2 counts at the fit's word. "26 of them" is 27 with the quarter. 3.5's listing takes a count from a call with a fixed block. *Entry* in two senses in one table. 6.10 has no row for three limits other sections send to the card. The events' assumption on the caller is registered nowhere. What S50 reaches is not "all in 5.3". |
| 45 | 6.8 | Without shelves, over 26,190 rows of a reviewer's, the exact tail is short by at most 0.37 % and the residue by 0.83 % (a bell of Q 2 and -24 dB); a tail is not monotonic between two points to the frame. |
| 46 | 6.6 | The peaks' heights go by q for odd q and by q/2 for even, so 1/26 (0.24 % at Q 100) is taller than 1/23, which the count holds. And a range two words wide is raised by 1/32 where a range of one point is not, so a design accepted at 176.2 at a corner is refused over that corner and its neighbour; 6.6 gives the reason for the one point and not the step. |
| 47 | 6.3, 6.9, 6.2 | The `float` figures are of an unfused build. With each Horner step fused the fit is within 4.636, and another word at 597,822 floats; the sketch's own M4F image has `vfma.f32` in its loop. So 4.608 is the battery's number, and a compiled `make()` computes another word than a contracted stage at 0.6 % of controls. |
| 48 | 6.3 | The sentence does not determine the fixed-point function: the sketch also floors u, floors c R by three bits, and takes the divisor as 2^32 - u, and a divisor made as a floored product gives another word at 12.1 % of words. "Below c = 2^15 its divisor's high word is 0" is the wrong way round. |
| 49 | 5.3 | "2^o rounds to 1 in the type at each of the 868,220,927 values" overstates by 8,869,316: the stage gives 1 there, inside its 1.809. |
| 50 | 6.3; S47 | The sketch's degree-5 tables are made by numpy's `double` interpolation, not mpmath, the `float` one rounded twice; an exact generator gives the same words in all five tables. |
| 51 | 2.2, 4.3, 6.6, 7.2 | Small wordings. 7.2's "the port is the cheaper by 11.3 %" is the extra channel dearer by 11.3 %, the port cheaper by 10.2 %. 100 Hz over an octave each way takes the two steps about 0.02 of the rate and not about 0.2. "About 1.5 million" and "11,000" come by subtraction and are printed nowhere. `range` sums at the exact tangent, not the fit's `g`. Puckette's "a block size of 1" beside "he names no technique of smaller blocks". 4.3's "a call's fixed work" does not say why the M4F's is six times the M4's. |

## What held

**The contract in C++.** The reviewer wrote 3.1 to 3.8 and 8.3 as worded into a copy of the
library's headers. It builds in strict C++17 on GCC 13 and Clang 18 under the repository's
warning sets with `-Werror`, and four programs also at C++20 and 23. The joint's four rows
behave as tabled. Lists compose through a chain in a chain, `with_block`, `named` of a chain,
three nested blocks and `steady` ahead of its block stage; controls are accepted in any order,
by name or by named type; every entry takes them, the caller's planar containers and the fixed
block among them. The boundary check fires for one value short and one long, in its place among
the others. In eight chains every frame met its own call's value and any chunking gave one
call's bits. The rule refuses `up2 | down2 | stage` however spelled. A generator's two forms,
`emit` and `inject` passing its control, and `generate_held` in a flush, work. Of 264 files of
the tests, examples, C ABI and bench compiled against the prototype's entries, 263 resolve
unchanged, the other failing on a macro the build passes. The kind `K` expands in C11 and C++17
and moves no existing declaration. 4.1's table and 4.2's promise hold.

**The numerics.** The fixed-point fit over every word: 0.5844 to a quarter of the rate, 19.326
above, never falling, no intermediate leaving its word. Degree 5 is where it stops gaining, in
fixed point and in `float`. The `float` fit over all 103,693,263 floats: 4.6083, glibc's `tanf`
3.4162. The fit's word against the designer's at every `float` corner: 6.3's percentages and
8.21e-02 cents. The octave stage in fixed point over all 570,425,344 words, and in `float` over
every negative float: 6.3's and 5.3's figures, every row of the ends, no maths-library call.
S47's generator: the same tables from 40 to 300 digits, and identical text on mpmath 1.3.0 and
1.4.1. Every figure of 5.1.

**Fixed point.** 6.6's two tables of sums from the library's own count; the count's points
(169 for 0.1 to 0.4 where the document has 168); the first audit's case refused. The Promise on
designs that are not shelves, through the kernel at dense corners of four accepted ranges near
the limit, a cascade among them: none at a limit. The reciprocal over 45 sweeps: never above
the quotient, below by at most 1.2494 of the last bit, no accumulation over 69,154,306 frames;
S61's "within one last bit" follows by derivation. 6.4's 303.2 and 159.8; 6.5's ramped factor;
saturate and return in q31 and in q15.

**Conformance.** Of the response's 64 rows, all but four do what they say (8, 28 and 53 are
partial, findings 2, 27 and 42; 33 points at the wrong requirement, 43). Its decisions table and
its ten bullets agree with the design. A controlled design is at most 328 of a mailbox's 512
bytes. Check code 10 and status 10 are free. The names are clean beside the library's.
Thirty-odd citations of requirements and decisions each say what they are cited for.

**The evidence.** The M4F and the M55 recounted, 45 scenarios each, none differing in mean,
worst or checksum. Every cell of 4.3, 5.3 and 7.2 to 7.5 is `table.py`'s; every section of the
model and every host program prints what is quoted. The count's 1.97 % over every range on the
grid, not a sample of them. The sources word for word: Puckette, Brandt, and M2-104-UM.

## Not checked

MSVC and AppleClang for the entries, which lean on partial ordering over packs; step 1 tries
MSVC first and nothing here says it will pass. 3.6's refusal as one message on Clang, where the
prototype prints further errors after it. The audit level, waf, the amalgamation and the
bare-metal targets for the contract, beyond one object-code comparison on the M4F. A shelf under
a moving control, and the sums while a shelf's factor ramps. Whether any morph cascade stands
near a limit and is missed by more than 1/32; none was found. The hardest moving control for a
cascade, a joint or q15's own words. The lead did not confirm one row of finding 17, 0.0002 to
0.58 of Nyquist. The designer's word on a target, newlib's `tanf`. The clamp on Clang for arm64,
MSVC's `/fp:fast` and Hexagon's clang. A proven bound for either `double` figure. Whether an
`a1` one bit from the quotient changes an output. Recounts on Hexagon, the M33 and the M4
without an FPU. The cost of a ranged `make()` on a target. Compile time. Sections 8 to 10 beyond
their citations and numbers.

## What is the maintainer's

Each with the lead's recommendation, numbered on from the first audit's Q37. None is acted on in
this change.

| | Choice | Recommended |
|---|---|---|
| Q38 | **Where a shelf is counted** (3). It rewords S44 and S58. | The fractions are of the row's `g`. A design is counted where its row's `g` is the tangent of a fraction of the rate to 24ths, with a 64th of an octave either side: for every response but a shelf that is the corner itself, as today, and for a shelf it is that corner over or times √A. *Lead (`shelf`):* with those points counted too the twelve shelves are short by at most 0.23 %, and the four witnesses are refused. A ramp of a shelf's gain moves the corners, and stays under 6.7's Limit, which says so. |
| Q39 | **What a controlled design reports, and how** (4, 5, 6). It rewords S59 and S60. | S59's extra point is where the row's `g` is 1, a quarter of the rate for every response but a shelf: a correction. The deviation, the residue and the tails stay the largest over the points, and the shortfall stays a Limit, as S60 has it, with the figures of a search that rests at either end and holds cascades and shelves: 7.0 % of the deviation, 4.0 % of a cascade's residue, one frame of a shelf's tail. The other way is more points: eight to the octave leaves the deviation 0.32 % short at four times the designs a `make()`, and does not mend the residue. |
| Q40 | **A control that is not a number, under a consumer's flags** (12). It bears on S32. | The clamp's test for it reads the bits, as `sanitize` and `agc` do, and the octave stage's the same, so S32 holds under any flags; what it costs a frame is counted in step 3. The other way is an assumption of use beside AOU-016. |
| Q41 | **Which end is held where two ranges do not meet** (20). It bears on S57. | S57 stands: the new range's nearest end, from the ramp's first frame. No end is safe both ways, and S57's keeps the landing free of a step. The card's sentence says more than it does: `g` steps where the ramp starts, and a state can reach its limit before it lands, with the reviewer's ramp of 2^20 frames as its test. The other ways are the old range's end, which steps at the landing and saturates when the new design is the sharper, or the end of whichever design has the smaller `k`, which is right for one section and unproven for a cascade. |
| Q42 | **A design set while a ramp runs** (19). It adds to S49. | The clamp is the intersection of every range set since a ramp last landed: two words of state. |
| Q43 | **The margin, and the sixth stop** (18). | The 1/32 stands. The stop is worded by the Promise: a state or a joint at its limit, or a sum past it, at a steady corner of an accepted range. Before the design is decided the model's search takes morphs at every eighth of a position and resonances between 0 and 1, and looks for a cascade that stands near a limit where the count is short; if it finds one, the margin is the maintainer's to choose again. |
| Q44 | **Who writes the tangent's tables** (23). It bears on S47 and S51. | As the third-bands' rows are in fact made: the Python generator writes committed rows under `tools/tablegen/`, the C++ generator carries them into the library's header, and a `tablegen.*` CTest check holds the header on every leg. The CS row then stands as it reads. |
| Q45 | **Step 3's opening measurement** (24). It bears on S51. | The tables first. The two workloads are the sketch's, which may reach the kernel, counted by `bench.yml` on its six keys in a run on demand and gating nothing, as the layout benchmark is counted; the run is named where the choice is recorded. |
| Q46 | **Where an event is exact** (8). It bears on S2, and through it on S22 and S43. | S2's exactness is stated for a stage with only frame-synchronous stages of ratio 1 ahead of it, which is 3.6's condition. Behind a stage that bursts or changes rate it is a Limit: the event is early by up to the shortfall ahead. The MIDI part's document says what that does to a voice so placed. |
| Q47 | **A controlled stage held twice** (9). It bears on S36. | A stage with a control has one type or name in the whole chain. Two entries of one type are refused where the chain's type is formed, with a message of its own, and 3.3 says so; a holder's name does not qualify an entry. A voice used twice is then a template over a name. |
| Q48 | **The controlled stage's card** (25). | The controlled stage is in a header of its own with a card of its own, beside S62's, and `svf.h` gains only the fourth argument's declaration; the design says how a source that names the controlled stage with `svf.h` alone is told. The other way is one row on `svf.h`'s card that names the requirements and nothing else. |

The rest are corrections the design document owes without a choice: the one clause (1); 2.3's
rows (2); the condition on which a chain without a control costs nothing, and the two figures'
commands (7); the leaves' wording (10); the refusals' order and reach (11); the two words of a
range of one point, both the nearest (13); the `double` figures as the largest found, with the
RMS (14); the clamp's word (15); the tables' cells (16, 22, 30); the moving control's figure,
its witness and its sentence (17); the Limit's bound relative to the input (21); the generators'
list (26); what section 10 names (27); S18's chain as it compiles (28); the runs that show
nothing (29); T2 (31); the ramp's rows like for like (32); what the counts are not (33); the
stops' gaps (34); the README (35); and the notes (36 to 51).

## What this does to the plan

The seven steps stand, in their order. Step 1 gains a clause and two refusals' wording (1, 11),
the uniqueness of a controlled stage (Q47) and the events' Limit (Q46), and its list of what the
decision changes grows by D27, `fwd.h` and two pages (2). Step 2 changes who writes its header
(Q44). Step 3 cannot start from section 6 as written: Q38 and Q39 are decided first, in the
model, with a shelf among its designs, and Q40 to Q43 and Q48 before its card and its clamp are
written; it opens as Q45 says. Of section 11's stops, the sixth is met on paper for a shelf (3)
and needs new words (Q43); the list is rewritten with the document. A response file says what
was done for each finding once the maintainer has chosen, and the decision follows that.
