# The response to the audit of the control input's design

The audit is `2026-12-09-control-design.md`: 64 findings, 16 of them major, on
`docs/design/control.md` at commit `b30334f` and on its sketch. This file records what was done
about it. It is a record: it is not kept up to date with the design, and where the two differ
the design is right, and `PLAN.md` over both. Nothing of the design is built, and no contract
header has changed.

"Design" below is `docs/design/control.md` at the commit that adds this file, and a number of
its sections. The sketch was revised with it. The audit's checks,
`docs/sketches/control/audit_checks.py`, run over the model, the skeleton and the workloads as
they were audited, kept beside the revised ones as `model_as_audited.py`,
`control_sketch_as_audited.h` and `control_main_as_audited.cpp`, and still print each line the
record quotes as *lead:*. The numbers below are the revised sketch's, each with the command
that prints it, written as the design writes them: a section of
`python3 docs/sketches/control/model.py`, a program of `build-control/` (`exhaust` with its
section, `limit`, `report_range`, `host_check`), or `table`, which is
`python3 docs/sketches/control/table.py` over the counts made again on the five targets. The
sketch's `README.md` has each in full.

## The decisions

The audit left seventeen choices to the maintainer, Q21 to Q37, each with the lead's
recommendation. He answered them on 2026-12-09: sixteen as recommended, and of Q36 he said he
leaned to the other choice and asked why the first had been recommended. Given the reasons, and
that they did not hold up, he chose the other the same day. They are the design's S35 to S51, in
order.

| Choice | The problem | Decided | Where |
|---|---|---|---|
| Q21 (findings 3, 2) | The held form was the stage contract's own `run`, so a holder that was never taught ran a controlled stage with its control silently held. | S35. Two names: `run` with the controls and `run_held` with none, and no `run` of four arguments. `controls` stays optional, a stated exception to D10. | design 3.2, 2.3 |
| Q22 (1, 2) | Nothing said how a holder states the controls inside it, and the call's lookup could not find a stage inside one. | S36. A holder publishes the controls inside it with their stages, composed as arrival numbers are; `control<T, Unit>(c)` is found through that list. `stage<T>()` does not change, and an event is spelled through each holder. | design 3.3, 4.1 |
| Q23 (4) | The rule of where a control may enter was called exact and is sufficient, and its answer depended on how a chain was spelled. | S37. The rule as worded, said to be sufficient; its walk reads through `named`; `up2 \| down2 \| stage` is refused. | design 3.6 |
| Q24 (3) | `agc`'s weighting, `feeding` and `fed_by` were not in the table of holders. | S38. Each refuses, with a message of its own. A junction that carries a control waits for S34's document. | design 3.10 |
| Q25 (5) | A joint of two ports that are not one type changed D6 and CAT-PORT-003, unstated, and the port did not name its format. | S39. `control_port<Format, Unit>`, with an alias from a stage's sample type. A joint of two control ports is `is_same`; the two rows with a plain port are an amendment of D6 and CAT-PORT-003, and the decision says so. | design 3.1, 3.4, 2.3 |
| Q26 (7, 24) | One design type could not serve both stages without growing today's, moving its pin and the C ABI's sizes. | S40. A controlled `svf` has a design type of its own that holds an `svf_design`, made from an `svf_spec` and a range of its own. `svf_design`, its pin, `from_table()` and `svf_spec` do not move. | design 6.1 |
| Q27 (6) | The C ABI's control row could not be built as worded: a row expands alone. | S41. A chain row of its own kind that carries its controls; a pointer with its count; a null or a wrong count is a status. It lands in step 3. | design 3.12 |
| Q28 (8, 26) | The key and the MIDI queue change the charter and the rule on threads, and the document said the key did not; the generators' amendment reversed sentences it did not name. | S42. S4 stands. The key and the queue each get a design document and a decision of their own; this decision amends neither. The generators' amendment stays, with the sentences it replaces listed. | design 2.1, 2.3, 8.1 to 8.3 |
| Q29 (9) | S22's "no jitter" and "one block after its stamp" cannot both be had at the block's edge. | S43. No jitter: a packet is applied at its stamp and a block, which splits the call, and the MIDI part carries the split's price. | design 4.3, 8.2, 2.2 |
| Q30 (10, 11, 34) | The count over a range accepted designs that `make()` refuses inside it; a moving control passes the hardest steady `g` by more than the margin; and the margin moved the edge of what is accepted today. | S44. The two ends, two to the octave and the rate's fractions to 24ths with a 64th of an octave either side. A range of one point is counted as today. Acceptance promises no saturation at a steady corner; a moving control is a Limit. | design 6.6, 11 |
| Q31 (12, 39) | A shelf's factor took `g` out of the makers' bounds, in fixed point out of its word, and stepped where the mixes ramp. | S45. `make()` refuses such a range, and the factor is a ramped word. | design 6.2, 6.5, 6.7 |
| Q32 (13, 40) | The Limit for a control that does not move quoted its two mildest corners, and the fit was biased low by half a last bit. | S46. S31 stands. The quotient is rounded, a frame keeps the frame before's `a1` where the divisor did not move, and the Limit is the corner's error with the output's consequence at stated designs. | design 6.3, 6.6, 6.9, 3.11 |
| Q33 (15, 35, 37) | `tools/tablegen`'s route cannot write the `double` table as the same text on every host, and the `double` octave stage was right to 5.7e-09. | S47. One Python generator over mpmath in the notebooks' pinned environment, with `--check`. Degree 10 in `double`. The octave stage in `double` gets a polynomial of `double`'s worth. | design 6.3, 5.3, 10 |
| Q34 (14) | The latency's deviation, widened to the range's ends, did not cover a band-pass. | S48. Widened over every point the design reports at, and a quarter of the rate where the range holds it. | design 6.8 |
| Q35 (41) | A new design's range took effect at once, beside the old design's `k`. | S49. The clamp is the intersection of the two ranges until the ramp lands. | design 6.4, 6.7 |
| Q36 (36) | `octaves_to_frequency` in `float` returned exactly 1 below 0 octaves, outside S7's [-1, 1), and stepped down at 0. | S50, **not as recommended**: exactly 1 at and above 0 octaves in `float` and `double`, so a frequency there is on [-1, 1]. The lead had recommended the largest value below 1; asked why, he found his reasons thin, and the design's section 9 has them. | design 5.3, 6.4, 9 |
| Q37 (20, 25) | "Once a frame" was cited to the ratchet, which is no test and cannot show it; the CS row's "measured by the ratchet before it is chosen" was not met. | S51. A requirement pinned by a fixture that counts what it derives; the ratchet's rows are the record. Step 3 opens with the ratchet's measurement of the fit against `tan`. | design 3.9, 10, 11 |

## What the revision found that the audit did not have

Each is in the design. The first six are among twelve things the revision decided that no
answer covered, which the design's section 9 listed for the maintainer to overrule. He went
through the twelve on 2026-12-09, each with what else could have been done, and kept them all:
they are the design's S52 to S63.

- **The count's side points.** S44's count, with the fractions strictly inside the range, is
  found short of a search of 1,920 corners to the octave by at most 2.57 %, over 20,000 ranges
  of each of 32 designs. A range that stops just short of a fraction still meets the slope of
  its peak, so the design counts a side point that is inside the range whether or not its
  fraction is, and the search then finds at most 1.97 %. Either is under the 1/32. As audited
  the figure is 20.02 % (`range`).
- **What the fractions cost.** There are 89 to 24ths below a half. A range that reaches down to
  1e-4 of the rate costs 4.20 times its longest point with them and 3.87 without; a range high
  in the band, where every point is short, costs up to 118 times its longest point, and fewer
  frames than the one point at 1e-4 that `make()` counts today (`range`). S44 asked for the cost
  before the count was fixed; it is fixed as S44 words it, and the maintainer has the table.
- **S48's deviation is still short.** Over the points a design reports at, a band-pass of Q 10
  over 0.1 to 0.4 of the rate reports 24.157 frames where 4,001 corners need 24.170, and the
  worst of 35 designs is short by 0.13 % (`report_range`). The design states it as a Limit.
- **Ranges that do not meet.** S49 says the intersection, and two ranges may have none. The
  stage then holds the control at the end of the new range nearest the old until the ramp
  lands.
- **A control that comes back.** With the frame before's `a1` kept where the divisor did not
  move, a control that has never moved is the quotient's word every frame. After an excursion
  `a1` is what two Newton steps left, another word than the quotient's in 23,358 of 528,264
  cases, by one last bit of Q1.30; four runs an octave away and back give the designed stage's
  output in every bit forty time constants later (`limit`). So S46's "the same `g` is the same
  filter" is exact for a control at rest since the reset.
- **A result below the smallest normal number.** `octaves_to_frequency` in `float` and `double`
  gives 0 there, so that no frequency is subnormal and none depends on the host's flush-to-zero.
- **The `float` fit is not monotone to the last bit**: it falls from one `float` to the next at
  764,294 of 103,693,263 (`exhaust fit_float`). The fixed-point fit, rounded, never falls
  (`exhaust fit_fixed`).
- **Degree 10 holds in `double`.** Over 40 million doubles the fit is within 4.354 of 2^-53 at
  degree 10 and 4.394 at 11, the host's `tan` within 2.968 (`exhaust fit_double`), so S47's
  condition does not separate them.
- **The port is the cheaper form on every target**, with the two given the same work: by 11.3 %
  on the M4F, 11.2 % on the M33, 8.1 % on the M55 and 2.4 % on Hexagon (`table`, 2). The audit
  had the M4F's figure.
- **The fast control against the slow at eight channels** no longer has the opposite sign: it
  is 4.4 instructions a frame more on the M4F (`table`, 4). It is still two workloads'
  difference and not the division's cost, and the design says so.

Two mistakes were made on the way and caught, each by a number that could not be right. The
model's `double` section first made its references before setting mpmath's precision, and
printed one error, 47,764 of 2^-53, for every degree and for `tan`. And `limit`'s control that
goes away and comes back first compared the outputs twelve time constants after the return,
where the excursion's own ringing at Q 100 was still 93 dB under the peak, and read as a
difference of the filter's words; at forty time constants the outputs are the same bits.

## Where each finding went

"Sketch" is `docs/sketches/control/`.

| Finding | What was done | Where |
|---|---|---|
| 1 | The call's lookup is a new one, through the list the outermost chain publishes, and reaches every stage of every holder that carries. `stage<T>()` is left as it is. | design 3.3 |
| 2 | A holder's `controls` is a list of entries, each a stage and one of its ports, composed from its members' in their order; its two forms follow from the list. | design 3.3 |
| 3 | S35 and S38. The held form is `run_held`; a wrapper that knows nothing of controls does not compile around a controlled stage; `agc`'s weighting, `feeding` and `fed_by` are in the table with their messages. | design 3.2, 3.10 |
| 4 | S37. "Sufficient, not exact", with `up2 \| down2` as the case it refuses; the walk reads through `named` and is the rule's own, `leaves_of` untouched. The plan's "frame-synchronous" narrowed to "and of ratio 1" is listed as a departure. | design 3.6, 2.3 |
| 5 | S39. The port names its format; the joint's first row is `is_same`; the two rows with a plain port are named as an amendment of D6 and CAT-PORT-003. | design 3.1, 3.4, 2.3 |
| 6 | S41. Kind `K`, a chain row that carries its own controls, with what it changes listed: every section's first line, the texts that count six kinds, `catenae_c_manifest()` and the bridge. | design 3.12 |
| 7 | S40. `svf_controlled_design` and `svf_control_range`; the inner design's own `g` is not used, so `run_held` is `run` with a repeated value in every bit. | design 6.1 |
| 8 | S42. A section lists every contract header, decision and section of the plan the decision changes. The charter and D19 are left to the key's and the queue's own decisions, and 8.1 and 8.2 say what each has to reword. | design 2.1, 2.3, 8.1, 8.2 |
| 9 | S43. A packet splits the call at its stamp and a block; "pays nothing, which is what S22 does" is gone; Puckette's three conversions are mapped again, S22 as his second, delayed by a block. | design 2.2, 4.3, 8.2 |
| 10 | S44. The count takes the fractions; the case the audit found, Q 93 over 0.2 to 0.26, is quoted as what the old count accepted. | design 6.6 |
| 11 | S44. The model's greedy search is replaced by value iteration over every control sequence on a ladder of `g`, checked on a ladder of one. Eight ranges by three Q: the hardest control passes the hardest steady `g` by up to 7.5 % (`states`). It is a Limit, the witness its test; section 11's stops are reworded so that reaching the limit stops nothing and wrapping, or not returning, does. | design 6.6, 6.10, 11 |
| 12 | S45. `make()` refuses the range; the table of a shelf's widest ranges (`shelf`). | design 6.2, 6.5 |
| 13 | S46. The Limit is the corner's error; its table has the worst corners, Q 100 at 1e-4 of the rate among them, 40.5 dB under the peak in q31 (`limit`). The harness's check takes its bound from the design. | design 6.9, 3.11 |
| 14 | S48. Over the points, with what is still short stated (above). | design 6.8 |
| 15 | S47. `tools/reference/make_control_tables.py`; the sketch's tables are made the same way, at 50 digits, the series to monomials in exact arithmetic (`tables`). A stop is added for two hosts writing different text. | design 6.3, 10, 11 |
| 16 | The skeleton's two forms do the same work, and are counted again on five targets. 3.5 no longer cites the comparison for what finding and slicing a control cost, and says that is not measured. | design 7.2, 3.5 |
| 17 | `latency_before` is a run-time sum, a constant only where every stage ahead has an exact latency. | design 3.8 |
| 18 | `steady` at or after its block stage is refused by 3.6's rule and message, and the compile-fail case expects that message. | design 3.10 |
| 19 | The listing uses the chain's static member; a table says how a stage and its state are reached inside each holder; an event with arguments is one function for each set the test tries; an event between two calls of a `flush` is not covered. | design 4.1, 4.2 |
| 20 | S51. A fixture that counts what it derives; for `svf`, each channel of eight is the one-channel stage's bits. The design says why a ratchet row cannot show it. | design 3.9 |
| 21 | A control does not overlap `out`: AOU-007 gains the sentence, and the entry checks it at the audit level. | design 3.5 |
| 22 | Six refusals, a control given twice among them; one message and no cascade; the boundary check's place among the others; a fixed block's one run-time check. | design 3.5 |
| 23 | S18's last pipe has a paragraph: it joins a control port to the filter's audio input, and is a joint of the control only in S34's part. S18's and S26's rows say so. | design 3.4, 1 |
| 24 | S40. `svf_spec` gains nothing. | design 6.1 |
| 25 | S51, and a list of the plan's words the design departs from: the CS row's ratchet, 3.3's unit types, section 13's rule. | design 2.3 |
| 26 | The five sentences the amendment replaces are listed, CAT-GENERATOR-001 and the glossary's row among them; `generate_held`. | design 8.3 |
| 27 | The two rows are gone from the table of candidates: a control at audio rate is a paragraph of the card, and the dead band is CAT-SVF-006's. Each candidate names its document. | design 6.10 |
| 28 | Each step lists its requirements documents, glossary rows, images, umbrella, generator and its check, probe and link gate. The controlled design has a header and a card of its own. A delay's time is said not to be among the steps. | design 10 |
| 29 | A new function of `detail/log_domain.h` over the same polynomial; the header's card and requirements gain it. | design 5.3, 10 |
| 30 | "Until it is full it loses nothing; when it is full it drops the packet that arrives and counts it." | design 8.2, 4.4 |
| 31 | The method is cited through the log domain generator's own citation, which was not read again, and the rate is quoted as measured. | design 2.2, 6.3 |
| 32 | What is bounded with no input is `ic1² + ic2²`, not the output; CAT-SVF-027's return is of a design that does not move, and under a control it is what the Limit's test pins. A control still moving when its input stops is covered by no tail. The reviewer's 22.1 dB is not quoted: its program is gone. | design 6.6, 6.8 |
| 33 | The glossary's row for *control* tells the three senses apart; "the rest corner" replaces "the design's own `frequency`"; the unit's row says `level` is signed; the ramp's rows cite CAT-SVF-015. | design 10, 6.1, 3.1, 6.7 |
| 34 | S44. No 1/32 on a range of one point (*audit* `margin`). | design 6.6 |
| 35 | Each "within" is over every word or every `float` (`exhaust`, seven sections); where a figure is of a sample the design says of how many. | design 5.3, 6.3 |
| 36 | S50. The skeleton's octave conversion has the table's ends, and the table has rows for `float` and `double`. | design 5.3; sketch |
| 37 | S47. A quotient of degree 10 for `double`, within 1.548 of 2^-53 over 40 million doubles (`exhaust octaves_double`). | design 5.3 |
| 38 | The lowest end rounds up and the highest down; the words are stated (429,497 and 2,104,533,975); `make()` counts and reports at the fit's word of a control's word. With the quotient rounded the fit at the lowest word is 21,083. | design 6.2 |
| 39 | S45. The factor is ramped (*audit* `shelf_ramp`). | design 6.5, 6.7 |
| 40 | S46. Rounded: within 0.584 of the last bit to a quarter of the rate, -0.006 in the mean, over every word (`exhaust fit_fixed`); the same word as the designer's at 98.7 % of corners in the lowest decade where it was 50.1 % (`exhaust fit_words`). | design 6.3 |
| 41 | S49. The reviewer's case in the model: 303.2 full scales with the new range at once, 159.8 with the intersection (`ramp`). | design 6.4 |
| 42 | 1.250 of the last bit below the quotient and never above, over 528,264 cases (`limit`); the controlled stage's requirement states 1.25. | design 6.6, 6.10 |
| 43 | A quarter of the rate is among the points a design reports at; the deadbeat row's residue is quoted (`report_range`). | design 6.8 |
| 44 | The model's bracket is open; the tables are printed rising and falling (`newton`). | design 6.6 |
| 45 | The stop is the library's stage costing more a call than a ramp does today; the M55's slope a channel is stated where it is measured. | design 11, 7.4 |
| 46 | No figure a stage. The table is of one split point of each chain and says so; step 1's ratchet rows are a call split at each of several frames. | design 4.3 |
| 47 | The sentence is of the three cores with an FPU, with the M4's and Hexagon's figures beside it; section 7 opens with what the counts leave out. | design 7, 7.4 |
| 48 | The pair is given as two workloads' difference; "not measured apart on any target here". | design 6.6, 7.4 |
| 49 | The sentence is gone. | |
| 50 | 7.2.2, 4 and 4.1.1, each for what it says; the translator's "may generate JR Timestamps" is quoted. | design 2.2, 8.2 |
| 51 | The held form is a second body of the stage's loop; step 3's probe records what it costs. | design 3.7 |
| 52 | Three of the harness's checks take what the control means from the stage's test; before any frame the stage rests at the fit of the rest corner. | design 3.11, 6.1 |
| 53 | S20's row says what S29, S40 and S44 did to it; every earlier row a later one changes says which. | design 1 |
| 54 | "Three of them, less half of one." | design 1 |
| 55 | The function is defined inside the clamp, and checks both ends at the audit level. | design 6.3 |
| 56 | Not carried as a figure: it was a reviewer's, whose program is gone. The design says the figure waits for step 3's battery, which measures it over every `float` c. | design 6.10 |
| 57 | "Every word below -32: 0." | design 5.3 |
| 58 | The arithmetic is shown beside each figure that needs it; the designer's bounds and the two limits are cited to `svf_design.h` and CAT-SVF-026. | design 5.3, 6.4, 6.6, 7.4, 7.5 |
| 59 | No "at most": a table of nine ranges at two Q, with and without the fractions (`range`). A `float` or `double` `make()` is one design for each point it reports at. | design 6.6, 6.8 |
| 60 | The README and the model's docstring: mpmath, what writes a file (`tables` alone, which a run with no argument leaves out), four emulators at once. | sketch |
| 61 | Said where `tan` is costed and where the counts' limits are listed. | design 6.3, 7 |
| 62 | 4.2, 6.1 and 6.3, each for what it has. | design 2.2 |
| 63 | "After a control has moved": the practical tail is below where the states were, which were made at other corners. | design 6.8 |
| 64 | Left to the MIDI part's document, with the finding's point stated. | design 8.2 |

## What is still not checked

- Cascades, joints and q15 under the hardest moving control. `states` searches one section in
  the `double` model, and the 7.5 % is the largest found, not a bound.
- The witness through the integer kernel. A reviewer ran one through q31; the revision did not
  run it again, and it is the Limit's test in step 3.
- The count beyond 32 designs and one grid of corners and ranges. Section 11 has the stop.
- The cost of a ranged `make()` on a target: the model's measure is frames.
- newlib's `tanf` for accuracy, the cost of the `double` stages on any target, and what a
  consumer's `-ffinite-math-only` does to the clamp.
- MSVC with the entries, which step 1 tries first.
- The damping of a frame's words under a control (finding 56).
- The UART's battery under `qemu-system-arm`, the MIDI 1.0 Detailed Specification, and anything
  of 8.1 to 8.5 beyond what the design says of them.
