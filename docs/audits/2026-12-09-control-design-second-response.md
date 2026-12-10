# The response to the second audit of the control input's design

The audit is `2026-12-09-control-design-second.md`: 51 findings, 7 of them major, on
`docs/design/control.md` at commit `2f10df8` and on its sketch. This file records what was done
about it. It is a record: it is not kept up to date with the design, and where the two differ
the design is right, and `PLAN.md` over both. Nothing of the design is built, and no contract
header has changed.

"Design" below is `docs/design/control.md` at the commit that adds the rest of this file, and a
number of its sections. The sketch was revised with it. The audit's checks,
`docs/sketches/control/audit2_checks.py` and the programs of `audit2/`, still print each line
the record quotes as *lead:*: they call the model's functions that were left as they were, and
`shelf` and `moving` were run again over the revised model and print what they printed. The
numbers below are the revised sketch's, each with the command that prints it, written as the
design writes them: a section of `python3 docs/sketches/control/model.py`, a program of
`build-control/` (`exhaust` with its section, `limit`, `report_range`, `promise_witness`), or
`table`, which is `python3 docs/sketches/control/table.py` over the counts made again on the
five targets. The sketch's `README.md` has each in full.

## The decisions

The audit left eleven choices to the maintainer, Q38 to Q48, each with the lead's
recommendation. He answered them on 2026-12-09: ten as recommended, and of Q48 he chose
otherwise. They are the design's S64 to S74, in order.

| Choice | The problem | Decided | Where |
|---|---|---|---|
| Q38 (finding 3) | The fixed-point count is placed by the control's corner, and a shelf's poles are not there, so it accepts a range `make()` refuses inside and in which the kernel saturates. | S64. The fractions are of the row's `g`: a design is counted where its row's `g` is the tangent of a fraction of the rate to 24ths, with a 64th of an octave either side. For every response but a shelf that is the corner itself; for a shelf it is that corner over or times √A. A ramp of a shelf's gain moves those corners and stays under the Limit of a ramp's words. It rewords S44 and S58. | design 6.5, 6.6, 6.7 |
| Q39 (4, 5, 6) | A shelf's residue is reported up to 56,518 times too small, the deviation is 7.00 % short and not 0.13 %, and a cascade's residue is not the largest over its range. | S65. The extra point is where the row's `g` is 1, a quarter of the rate for every response but a shelf. The deviation, the residue and the tails stay the largest over the points, and each shortfall is a Limit with the figure of a search that rests at either end and holds cascades and shelves. More points to the octave were not taken. It rewords S59 and S60. | design 6.8, 6.10 |
| Q40 (12) | Under a consumer's `-ffinite-math-only` Clang lets a control that is not a number through the clamp. | S66. The clamp's test for it reads the bits, as `sanitize` and `agc` do, and the octave stage's the same, so S32 holds under any flags; what it costs a frame is counted in step 3. | design 5.3, 6.4 |
| Q41 (20) | Where two ranges do not meet, S57 steps `g` where the ramp starts, and a long ramp saturates; holding the old range's end saturates the other way. | S67. S57 stands. The card says `g` steps where the ramp starts and that a state can reach its limit before it lands, with a ramp of 2^20 frames as its test. | design 6.4, 6.7 |
| Q42 (19) | The clamp was not defined when a design is set while a ramp runs. | S68. It is the intersection of every range set since a ramp last landed. It adds to S49. | design 6.4, 6.7 |
| Q43 (18) | Morph cascades at positions the model did not try miss by more than the 1/32, and the sixth stop as worded would fire where nothing saturates. | S69. The 1/32 stands. The stop is worded by the Promise. The model's search takes morphs at more positions and resonances between 0 and 1 and looks for an accepted range that passes a limit, before the design is decided; if it finds one the margin is the maintainer's to choose again. | design 6.6, 9, 11 |
| Q44 (23) | A Python generator was to write a library header, which the CS row gives to `tools/tablegen` and no `tablegen.*` check would hold. | S70. The Python generator writes committed rows under `tools/tablegen/`, the C++ generator carries them into the header, and a `tablegen.*` CTest check holds it on every leg, as the third-bands' are. The CS row stands as it reads. It rewords S47. | design 2.3, 6.3, 10 |
| Q45 (24) | Step 3's opening measurement had no public spelling in `bench/`, and came before the table it needs. | S71. The tables first. The two workloads are the sketch's, counted by `bench.yml` on its six keys in a run on demand that gates nothing, and the run is named where the choice is recorded. It bears on S51. | design 2.3, 10, 11 |
| Q46 (8) | An event is not exact behind a stage that bursts or changes rate. | S72. S2's exactness is stated for a stage with only frame-synchronous stages of ratio 1 ahead of it. Behind any other it is a Limit: the event is early by up to the shortfall ahead. | design 3.8, 4.2 |
| Q47 (9) | A sub-chain with a control cannot appear twice in a chain, and the chain forms anyway. | S73. A stage with a control has one type or name in the whole chain; two entries of one type are refused where the chain's type is formed, with a message of its own. A holder's name does not qualify an entry. It bears on S36. | design 3.3, 10 |
| Q48 (25) | `svf.h`'s card has 8 of its 60 lines left and the design sends nine statements to it. | S74, the maintainer's own choice over the recommendation, which was a header of its own for the controlled stage. The controlled stage stays in `svf.h`, its statements go on that card, and the card's budget is raised. | design 6.1, 6.10, 9, 10 |

## What the revision found that the audit did not have

Each is in the design.

- **The search S69 asked for found a range.** The model's `promise` takes 252 designs, morphs at
  35 positions among them, over 8,861 corners and 67,775 to 93,857 ranges each. The largest miss
  of the count is 5.43 %, a morph of two sections; 22 designs are past 1/32, every one a morph
  cascade, and none is past 1/16. None of them as it stands has an accepted range with a sum
  past a limit. With a missing design's resonance set so that its missed sum stands just above
  a limit, the search finds nothing in q31 and, in q15, ranges that are accepted and should not
  be: a morph of two sections at resonance 0.977515 and position 0.08 over 0.053785 to 0.254925
  of the rate counts 43.284 full scales at most, 44.636 raised by 1/32, and has 45.459 at
  0.249643. The library agrees (`build-control/promise_witness`): its q15 `make()` accepts all
  123 of the count's points and refuses 27 of 20,001 corners inside, and the kernel held at one
  of them reaches its limit of 45 on that corner's worst input. So by S69 the margin is the
  maintainer's to choose again, and it is the first question of the design's section 9, with
  what each margin covers and what it costs.
- **Why the count misses a morph cascade.** Its sum peaks about a thousandth of an octave from
  the fraction, between the fraction and its side point a 64th of an octave away, where the
  count has no point: 77.60 at 0.24982 of the rate where the count's largest is 73.60
  (`promise`).
- **S74 leaves a number open.** By how much the card's budget is raised, and for which headers,
  is the second question of section 9.
- **A control against a ramp, like for like.** With one long ramp in place of a ramp's start in
  every call, a control by the fit costs less than a frame of a ramp at every channel count on
  the M4F, the M33 and the M55 in `float` and in q31, as the audit said. On Hexagon in `float`
  it then costs less too, 69.3 packets a frame for 72.6 at one channel, where against the
  per-call ramp it had cost more; in q31 on Hexagon it costs 100.0 more, and in `float` on the
  M4 without an FPU 131.5 more. On Hexagon in `float` the long ramp costs more than the
  per-call one, 72.6 for 56.4, which nothing here explains (`table`, 4 and 10).
- **Two rules for ranges that do not meet, both ways.** The model's `ramp` runs S57's rule and
  the old range's end each way at three lengths, on a square at the held corner. S57's rule
  reaches 198.94 full scales over 1,048,576 frames one way and 136.10 the other; the old
  range's end 136.10 and 214.39. The figures at the shorter lengths are below the reviewer's,
  whose input was not kept.
- **The shelf's `float` column.** Its lowest corners had been made from the tangent of 1e-4 of
  the rate and not from the makers' lowest `g`, 3.1415e-4, as the fixed-point column's highest
  had been made from the fit: they are 0.0001188467, 0.0001412496 and 0.0001995203 in both
  formats (`shelf`).
- **One more Newton case.** With the clamp's highest word moved, `limit` finds another word than
  the quotient's at 23,359 of its 528,264 cases, where it had 23,358.
- **Six smaller things the revision decided.** The order of the call's refusals; the ramp's
  Limit stated on the controlled stage; the held control's test against the input; which
  targets section 11's last stop reads; S33's pull request; and the new files' names. Section
  9 lists each with what else could be done, for the maintainer to overrule.

## Where each finding went

Major findings first, as the audit numbers them.

| | Finding | What was done |
|---|---|---|
| 1 | 3.2's second refusal refuses the holders 3.10 carries. | The clause is asked of a stage that runs and not of a holder, and 3.2 says why, with the audit's two cases (design 3.2; step 1 in section 10). |
| 2 | 2.3 does not list everything the decision changes. | It has a row for D27 with CAT-CHAIN-015; `fwd.h` and `fwd.sdoc` among the contract headers; `PLAN.md` 3.4's first row, its sentence on the dynamic-extent overload and S53's check; section 13's "or a key" among the plan's words the design departs from; the two contract pages; and `PLAN.md` 11.2's budget, for S74 (design 2.3, 3.5, section 10). |
| 3 | The count misses a shelf's peaks. | S64. The count's fractions are of the row's `g`. The model has twelve shelves among its designs, and its search of 44 then finds a shelf's sum 0.23 % at most above the count's largest where the count as audited was 9.76 % short (`range`); the audit's four witnesses are refused (*audit 2* `shelf`: "with the displaced fractions counted too, 182.00, raised 187.69"). A ramp of a shelf's gain is under the Limit of a ramp's words, which 6.7 now states (design 6.5 to 6.7). |
| 4 | A shelf's reported residue can be 56,518 times too small. | S65. The extra point is where the row's `g` is 1. The low shelf of the finding then reports 7.74e-30 where the corner needs 4.64e-30, and of 1,152 shelf rows the residue is short by more than 0.1 % in 6, by at most 1.005 times, where it was 166 (`report_range`; design 6.8). |
| 5 | S60's shortfall of the deviation is 7.00 %, not 0.13 %. | S65. `report_range` rests each design at either end of twelve ranges and holds cascades and shelves: 7.00 % is the figure the card's Limit states, and the document says what the 0.13 % was the worst of (design 6.8, 6.10). |
| 6 | The residue is not the largest over the range at four sections, nor a shelf's tails to the frame. | S65. Each is a Limit with its figure: 1.040 times a cascade's residue (40 of 432 rows at four sections), one frame of a shelf's exact tail (24 of 1,152 rows) and of its practical tail (6). 6.8 has the table, and says that the dense corners are a search and not a reference (design 6.8, 6.10). |
| 7 | Two figures carried from the first audit had no command. | Both are quoted from the second audit's checks. 3.5 states the condition on which a chain without a control pays nothing, with the seven builds (*audit 2* `nocost`), and step 1 keeps the two sets of bodies apart. 6.10 has the damping's -3.988 % to +4.183 % over 195,185,537 floats (*audit 2* `damping`). |

The minor findings and the notes.

| | What was done |
|---|---|
| 8 | S72. 4.2 states the Promise's reach and the Limit behind a stage that bursts or changes rate, with the reviewer's chain as its test; 3.8 says the same of alignment; 8.2's voice is the MIDI part's to place (design 3.8, 4.2). |
| 9 | S73. 3.3 has the rule, its message, where it fires and what a voice used twice becomes (design 3.3; step 1). |
| 10 | 3.6's walk reads each leaf's own published `input_group` and ratio and asks nothing of its kind; the paragraph has the two examples (design 3.6). |
| 11 | 3.5's table is in the order the call's function asks, eight rows, with a chain that takes no control and a container given bare among them; it says which rows the prototype reached and that a control ahead of `out` is outside it (design 3.5). |
| 12 | S66. The clamp and the octave stage tell a NaN by its bits; 6.4 says why and what the comparisons alone do under Clang's flags (design 5.3, 6.4). |
| 13 | A range of one point is one word in fixed point, the nearest, which is the rest corner's too; `exhaust one_point` prints the audit's counts (design 6.2). |
| 14 | The `double` figures are given as the largest found over two samples, with the RMS that separates the degrees, and S47's degree is said to stand for that reason; the octave quotient has a second sample near 0 (`exhaust fit_double`, `octaves_double`; design 5.3, 6.3). |
| 15 | The clamp's highest word is 2,104,534,016 and the largest `g` 2,135,440,703; `exhaust fit_fixed`, `host_check` and the model's `check` run to it (design 6.2, 6.3). |
| 16 | The table by degree is `exhaust fit_degrees`'s, over every `float`: 28.30, 5.041, 4.608, 4.508 and 4.508 of 2^-24 at degrees 3 to 7 (design 6.3). |
| 17 | The moving control's figure is 10.2 %, from a table of sixteen ranges that the model's `states` prints; the sentence no longer says it is beside a quarter alone, and the Limit's witness is the range that gives it (design 6.6, 6.10). |
| 18 | S69. The model's `promise` is the search, and it found a range (below). Section 11's stop is worded by the Promise (design 6.6, 9, 11). |
| 19 | S68. The clamp is the intersection of every range set since a ramp last landed; the model's `ramp` has the case, 2,446.68 full scales against 160.00 (design 6.4, 6.7). |
| 20 | S67. S57 stands, and 6.4 says what the card states, with both rules run both ways at three lengths (`ramp`). The figures are the model's, on a square at the held corner, and are not the reviewer's: 198.94 full scales over 1,048,576 frames where he reports the kernel saturated (design 6.4, 6.7, 6.10). |
| 21 | 6.9 has the Limit by response and against the input's peak, and the test's bound is relative to the input (`limit`'s "by response" block; design 6.9). |
| 22 | The shelf's table is from the makers' bounds of `g` in both columns. The `float` column's lowest corners moved too, at the fifth digit: they had been made from the tangent of 1e-4 and not from the bound (`shelf`; design 6.5). |
| 23 | S70. Section 10's step 2 names the rows, the C++ generator, the header and its CTest check, and 2.3 says the CS row stands (design 2.3, 6.3, section 10). |
| 24 | S71. Step 3 makes the tables first and counts the sketch's two workloads by `bench.yml` in a run on demand (design 2.3, section 10, 11). |
| 25 | S74, the maintainer's own choice. 6.10 lists the nine statements and says the budget is raised; by how much, and for which headers, is put to him (design 6.1, 6.10, 9). |
| 26 | 8.3 lists the places by file, with the `grep` that finds each (design 8.3). |
| 27 | Section 10 names the glossary's rows for *format* and *designer*, the umbrella's entries, `control_tables.sdoc` in step 2, the six broken fixtures and `svf_controlled_design.sdoc`; 6.10's table says which document holds each row (design 6.10, section 10). |
| 28 | 3.4 writes the chain as `emit(tone) \| gain \| offset \| octaves_to_frequency`, and says that the library has no fixed-point generator, so a fixed-point chain of that shape has no source of the library's yet (design 3.4, 5.2). |
| 29 | 6.9 says the four runs do not show the Newton steps' word and why, and that no run was built that does (`limit`'s banner says the same; design 6.9). |
| 30 | The table says what `limit` drives and where the output peaks, has q15 at Q 10 and Q 30 in their own columns and the q31 row at 0.489, and says the `float` rows are not `float`'s worst (design 6.9). |
| 31 | The paragraph answers all four of T2's costs less half of the first, each named in T2's order (design 1, 7.2). |
| 32 | The counts have a ramp that is like a control, `svf_ramp_long`, and the library's steady filter with `run` called bare, on the five targets; 7's opening, 7.4 and 7.5 are rewritten over them, and section 11's last stop compares with the long ramp (`table`, 4, 6, 7, 9 and 10; design 7, 11). |
| 33 | 7's opening lists what the skeleton does not do (design 7). |
| 34 | The stops name which control, which targets stop the work and which are recorded, that q15 has no ramp, a stop on a ranged `make()`'s cost, and how dense the battery's search is (design 11). |
| 35 | The README says where the plugin's header comes from, that `octaves` needs mpmath, and where `count.py` writes. |
| 36 | 3.8 says which lookup `latency_before` uses and that a holder gives the latency ahead of an entry inside it (design 3.8). |
| 37 | 3.11 says the driver calls `run` with controls the test gives, what the two controls are, and that only the third check calls `run_held` (design 3.11). |
| 38 | 3.3 and 8.3 say a generator's control is named by its `emit` or `inject` (design 3.3, 8.3). |
| 39 | 3.12's example row is `swept`, and "what it changes" lists every expander of the manifest, CAT-CAPI-001's "5 to 9", and what the bridge needs (design 3.12). |
| 40 | 3.2 says where S35's protection fires, that 3.10's case makes a call, and the one thing that gets through (design 3.2, 3.10). |
| 41 | 4.1's `Inner` is the chain's type, and it says how an event reaches a stage in `oversample`, `emit`, `inject` and `agc`'s weighting (design 4.1). |
| 42 | Section 1's rows name the later rows that change them: S2, S22, S30, S32, S36, S44 to S49, S51, S57 to S60, S62 and S63 gain a note (design 1). |
| 43 | 6.7 no longer cites CAT-SVF-015 for a ramp; it says no requirement of today's stage states that Limit and that the controlled stage's does. 6.1's size is pinned by the test's `static_assert`, and 3.12 names CAT-CAPI-001 (design 3.12, 6.1, 6.7). |
| 44 | Each is mended where it stood: a block stage with a control is refused by 3.2; S33's pull request is step 2; a range of one point is today's count at the fit's word; 27 points with the quarter; 3.5's listing; *entry*'s two senses are told apart in 3.3; 6.10 has the three limits' rows; the events' assumption is a new AOU in step 1; and what S50 reaches is listed in section 9 (design 3.2, 3.3, 3.5, 4.2, 6.2, 6.8, 6.10, 9, 10). |
| 45 | Recorded. 6.8's table is `report_range`'s own rows; the reviewer's 26,190 are not reproduced. |
| 46 | 6.6 says how the peaks' heights go and that 1/26 is not counted, and gives the reason for the step between a range of one point and one of two words (design 6.6). |
| 47 | 6.3 says the `float` figures are of an unfused build, that the battery's number is that one, and what a fused stage differs by (design 6.3). |
| 48 | 6.3 states the integer function's other choices and has the divisor's word the right way round (design 6.3). |
| 49 | 5.3 says 2^o rounds to 1 at 859,351,611 values and that the stage gives 1 at 868,220,927, inside its 1.809 (design 5.3). |
| 50 | The model's `tables` checks numpy's interpolation against mpmath's: the same six `float` coefficients and the same six Q2.30 words, and not the same doubles. Step 2's generator is mpmath's (S70). |
| 51 | 7.2 gives both percentages; 6.6 places the 100 Hz sine about 0.02 and says what happens about 0.2; the frames the fractions add are printed by `range`; 6.6 says `range` sums at the exact tangent; 2.2 has the block size of 1, on the reviewer's reading; 4.3 says the sketch does not explain why the M4 without an FPU adds 66 instructions where the M4F adds 381 (design 2.2, 4.3, 6.6, 7.2). |

## What is still not checked

What the audit listed as not checked, less what this revision ran, and what the revision adds.

- MSVC and AppleClang for the entries, which lean on partial ordering over packs; step 1 tries
  MSVC first. 3.6's refusal as one message on Clang. The audit level, waf, the amalgamation and
  the bare-metal targets for the contract.
- The clamp's test of the control's bits is designed and not compiled: what it costs a frame,
  and that no compiler's flags remove it, are step 3's to show.
- A shelf under a moving control, and the sums while a shelf's factor ramps. The hardest moving
  control for a cascade, a joint or q15's own words. The range 0.0002 to 0.58 of Nyquist, where
  the model's ladder does not hold the steady worst `g`.
- The search for a range the count wrongly accepts is over the model's sums in `double`, and the
  library's words were run for the one witness. No q31 witness was found, which is not a proof
  that there is none. A count with a point between each fraction and its sides, section 9's
  fourth way, was not searched.
- A margin of 1/16 covers what was found and is not a bound.
- The reviewers' figures that no kept program prints are not in the design: 8,000 excursions at
  each of 14 designs (29), 26,190 rows (45), 9,996 q15 rows (6), the ramp figures of finding 20
  as he had them, and the witness of finding 17 through the q31 kernel.
- Puckette's chapter was not read again for 2.2's new sentence: the book's server answered 503
  on 2026-12-09, and the sentence rests on the audit's reviewer, who read it, and says so.
- The designer's word on a target, newlib's `tanf`. A proven bound for either `double` figure.
  Whether an `a1` one last bit from the quotient changes an output. The cost of a ranged
  `make()` on a target. Compile time. Why Hexagon's long ramp costs more than its per-call one.
- Sections 8 to 10 beyond their citations and numbers.
