# The response to the audit of the integer method of `agc`

<!-- Copyright 2026 Timothy Place -->

The audit is `2026-12-07-agc-fixed-point.md`: 28 findings on section 9 of
`docs/designs/agc.md` at `73cdb81` and its model. This file records what was done about it. It
is a record: it is not kept up to date with the design, and where the two differ the design is
right. Nothing of the integer arithmetic is built.

## What was done without a decision, and why none was needed

The audit's first proposal was carried out the same day, before the maintainer had seen it.
Each change corrects what section 9 said of its own method, or follows a rule the library
already keeps; none changes what the maintainer decided.

- **Requirement 012 is bounded as the integers behave** (finding 1). The bounds are proven from
  the one-pole's own recursion and measured at every gate from one unit to 4.5e10 (`rest`).
- **The power is floored once** (finding 2), after the sum: the same products, a shift less a
  channel, and a signal summed above a gate opens it. The model's sections print the method as
  audited beside it where a finding compares them.
- **`make()`'s refusals are worded on the rounded word, rounded half away from 0** (findings 8,
  10), as the dynamics family words and rounds its own (CAT-DYNAMICS-DESIGN-004).
- **A gate above the power's range is held at 2^62** (finding 9), a gate no mean reaches. A gate
  above every power never opens in `float` either, and the family makes a q31 threshold no
  input reaches (`fixed_level` accepts 200 dB), so refusing it would be fixed point's alone.
- **`from_table()`'s checks are the family's form** (finding 11): `valid_fixed`'s ranges for the
  levels, the gate within [1, 2^62], weights not all 0.
- **Every requirement that names a time is read in fixed point of the time its step runs**
  (finding 14). That is the card's statement that a time runs at its step in Q0.32, made the
  reading of 012, 015, 016 and 017; against it each holds (`bounds`). The requirements are
  outlined again, requirement by requirement.
- **The limits are bounds** (findings 3, 5, 12, 13), each printed by the model, and the Q4.27
  promise is a requirement of its own.
- **The workspace's copy is a block of words** (finding 19): the first pull request's type is
  a slip, and the size `float` already has is what the card's row said.

## What was put to the maintainer, and what he decided

Each is in the design's section 13 with the alternatives and a recommendation. On 2026-12-07
he accepted all five as proposed.

| | The question | Proposed, and decided | From |
|---|---|---|---|
| F-A | A time too long for Q0.32 | (b) refuse it, as D-F's rule and the family's are; the first form recommended (a) on a misreading | finding 15 |
| F-B | The least gate | (a) refuse a gate whose units round to 0, as every other refusal is worded; (b) one whole unit, (c) 217 units and (d) rounding up beside it | findings 8, 16 |
| F-C | The example's strip in q31 | (a) everything after the conversion in Q4.27, the high-pass included; (b) with the dynamics example's precedent | finding 17 |
| F-D | The numbers in fixed point | (a) `agc_numbers<std::int32_t, Ch>` with `_coefficient` names, in `float`'s order; (c), the float names holding the step, is new | finding 18 |
| F-E | A weighting that does not run in place, in fixed point | (a) a `static_assert` in q15 and q31; (b) a second block | finding 20 |

## Where each finding went

Numbers are the audit's. "Design" is `docs/designs/agc.md` at the commit that adds this file;
"model" is `docs/sketches/agc/fixed_model.cpp`, its sections named as `fixed_measure.sh` runs
them.

| Finding | Where |
|---|---|
| 1, requirement 012 | Design 9, "What the model measured": the bounds, how they follow, and the float card's bound passed. The requirements' table carries them as 012's fixed-point form. Model `rest`. |
| 2, the power floored a channel at a time | Design 9's method: floored once, its cost unchanged. Model `floor`, both forms; the method as revised elsewhere. The printed numbers of `steps`, `programme` and `static` did not move. |
| 3, the level near the least unit | Design 9, limit "The level": within two units under and one over, as a bound in dB. Model `floor` prints the gap on any frame. |
| 4, the channel count | Design 9's method: Ch at most 65536, a `static_assert`. The model's numbers type asserts it. |
| 5, a Q4.27 input's headroom | Design 9, a limit of its own. Model `kweight` prints it. |
| 6, the same frames | Design 9: measured, not guaranteed; the battery records and pins none, and tests the gate's edge in units. |
| 7, the model's arithmetic | Design 9: `shift_right`, and d - g widened before the product. The carry at a time of 0 is one unit of Q8.24 at most and is the integer's form; nothing else owed. |
| 8, the least gate | Design 9's table of refusals, at half a unit; F-B, put again with the bound and the other options. |
| 9, the gate's top | Design 9: held at 2^62, with its dB at one, two and sixteen channels. Model `edges`. |
| 10, a weight's word | Design 9's table of refusals: on the word, from 4 - 2^-15 and below 2^-15, half away from 0; the most gain's refusal said to be on its word. Model `edges`. |
| 11, `from_table()` | Design 9: the table's checks. The model's `make` reads its own status in `edges`. |
| 12, the limits as points | Design 9's limits, each a bound: the gate's -10 log10(1 - 1 / (2u)), the gain applied within half a unit of Q4.27, `exp2_q4_27`'s 3.24e-6 dB; a weight between 2^-15 and 2^-14, up to 3 dB of its channel's power. |
| 13, the clipping | Design 9, limit "The output": every format at its word, bounded by the most gain over the input's peak; the Q4.27 promise apart. The audit's lens 2 numbers are not quoted, being of signals the model does not have; `steps`'s are. |
| 14, the requirements | Design 9, "The requirements in fixed point": one rule for times, then a row for every requirement, the narrowed WHENs, the forms of 004, 013, 016, 018, 021, 022 and 024, 039 narrowed, 033 to 038 and 041 standing in every format. Model `bounds`. |
| 15, F-A | Design 13, put again with D-F's own words, the family's rule and the measures made one. Recommended (b). |
| 16, F-B | Design 13, put again with its costs and two more options. |
| 17, F-C | Design 13: (a) written with the high-pass after the conversion; the dynamics example's precedent under (b); the ratchet's rows of `agc<q31, Ch>` either way. Model `highpass`. |
| 18, F-D | Design 13: the family's names, option (c), Q0.32's reason (also in design 9), `float`'s order. |
| 19, the workspace | Design 9's state paragraph; design 12's first row. Model `workspace`. |
| 20, a weighting in place | Design 7 narrowed to `float` and `double`; design 9; F-E. |
| 21, section 12 | Design 12's third pull request is a table of files, each item the audit named among them. PLAN.md's D59 says what is open. |
| 22, Cortex-M | Design 9's paragraph on cost quotes the counts and the 22 instructions a normalised `log2` would save. |
| 23, sizes | Design 9's requirements table (024); design 12's C ABI row says the readers scale by 2^-27. |
| 24, clang-tidy | Recorded for the third pull request: the weighting in a function of its own. |
| 25, the copy | Design 9's method: the copy is `convert<S, q4_27>`'s bits. |
| 26, `reset` | Design 9 names it beside the other three. |
| 27, the README | The sketch's README: "carry" for the remainder, the six channel counts, the host's `pow` and `sin` named, the synthetic speech beside the float model it describes, the reference's missing rests said. |
| 28, q31's output | Design 9 quotes it. |

## Not done

- Anything the audit listed as not checked: listening, recordings, Hexagon, MSVC, the M55, the
  M4 without an FPU, `make()`'s cost on a target, K-weighting in Q4.27 at other rates, q15
  strips. The third pull request's legs and ratchet measure what a build can.
- A second audit of the method: the audit's proposal 4 is that none is owed, the battery being
  held to the bounds stated here.
