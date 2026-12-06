# The response to the audit of the state-variable filter's design

The decision this record calls D56 is D58 since 2026-12-06: `ramped_biquad`'s row and the
stages by 3's reached `main` first as D56 and D57. The record is left as it was written.

The audit is `2026-12-06-svf-design.md`: 53 findings on `docs/design/svf.md` at commit `face855`
and on its model. This file records what was done about it. It is a record: it is not kept up to
date with the design, and where the two differ the design is right, and `PLAN.md` over both.

The lead's checks of the audit, `docs/sketches/svf/audit_checks.py`, run over the model as it was
audited, kept as `docs/sketches/svf/model_as_audited.py`. The numbers below are the revised
model's, each quoted with the section that prints it:
`python3 docs/sketches/svf/model.py <section>`.

## The decisions

The audit left ten choices to the maintainer, each with a recommendation. He agreed to all ten,
as recommended, on 2026-12-06. "Design" is `docs/design/svf.md` at the commit that adds this
file.

| Choice | The problem | Decided | Where |
|---|---|---|---|
| A (finding 15) | D56 and the CS row named `biquad_design`'s search as the tails' oracle, which is of another filter's states. | The battery holds the tails and the residue against the stage's own kernel, run in `S` from its largest states. | D56, the CS row; design 7, 12 |
| B (16) | D36 put any image that links a designer outside the link gate, so "a `float` design links no software double" had no test. | A gated image that links `svf_design<float, 4>::make()` and a `float` stage and nothing else, in the first pull request, before fixed point is built on that designer; D36 and section 7.3 of the plan extended to a designer in `float`. | D36, plan 7.3, the CS row; design 9, 14.1 step 4 |
| C (1, 20) | The row is stable for any positive `g` and `k`; the words a stage holds are not: in `float` at 1e-5 of the rate and Q 1000, `a1` rounds to 1 and the filter grows. | `k` from 1/100 to 16 in every format, at every section count; `make()` and `from_table()` refuse words whose damping, computed exactly, is not the row's within an eighth. | D56; design 2.2, 5.2, 7.1 |
| D (2, 3, 4) | The tails were computed from the ideal row through a pole radius, and came out as short as half the float kernel's; the recurrence had no answer at the deadbeat row and no saturation; and under flush-to-zero the states stop above the residue borrowed from `biquad`. | The decay from the stored `g`, `a1` and `a2` by `log1p`, never through a radius; the exact tail counted to the level the design states; the residue that level through the mixes. | D56; design 7.1 to 7.3 |
| E (6, 7, 8) | The deviation's 67 points missed what they measure (0.000 frames for a band-pass whose deviation is 1,665); its 3 dB band was a tie at a Butterworth's cutoff; a morph's nominal was unbounded. | The grid and the points the design knows, with the band's edges found; a threshold of half power less a sixty-fourth; the reference by response, a morph's at the corner for the first half of its walk and at DC for the second. | D56; design 6 |
| F (9, 10) | q15's states, 9 bits below the sample in 32 bits, could not keep its promises. | q15 runs the 64-bit kernel q31 and Q4.27 share: one integer kernel. Its cost on the soft-float M4 is measured before it is fixed; if refused, q15 is designed again in 32 bits with bounds for promises. | D56, the CS row; design 10.2, 10.8 |
| G (14) | A state that wraps can lock a section into a full-scale oscillation for good. | The two states saturate, and a joint between sections. | D56; design 10.3 |
| H (11, 12) | The headroom rule was not a bound and its evidence not the worst input; a +24 dB high shelf's mix did not fit Q4.27. | A fixed-point `make()` counts the sum of magnitudes of the impulse response to each state and refuses past the limit; the accepted set is stated per response; `g`, `k` and the mixes are Q5.26. | D56, the CS row; design 10.2, 10.5 |
| I (13) | The integer ramp's step was 0 for `g` at low corners: the whole ramp on its last frame. | 30 fraction bits in the 64-bit step. | design 10.7 |
| J (23) | Sharpest section last was stated for its headroom alone. | Kept, with the noise it costs stated: 5.4, 11.8 and 13.7 dB at resonance 0, 0.9 and 1. | design 3.2 |

## What the revision found that the audit did not have

Three things, each done as the choice it falls under intends. The maintainer read them the same
day and kept each as it is here, and decided the three questions the design still had open; the
design's section 15 has both.

- **The level of choice D.** The audit's estimate of where the states stop, the smallest normal
  value times `1 / a1 + 1 / a2`, is not a bound: a low-pass of Q 1/16 at 0.01 stops at 10.3 times
  it, and one of Q 10 at 0.4999 is still above it at 1.46 times the frames its decay to that
  level takes (`stall`). The design's level is instead proven: a flushed result is wrong by less
  than one smallest normal value, the kernel is linear, and what a frame's flushes can add sums
  through the filter to a closed form. It is larger than the estimate by about 30 at low
  corners. Over 546 float designs, flushed and not, the states after the tail are at most 0.175
  of it and the output 0.172 of the residue (`stall`).
- **The cost of choice H.** A closed form for the sum was looked for: the product of the
  sections' own bounds is rigorous and is two orders loose for a resonant cascade of four, so it
  cannot be the rule. The count stands as the audit costed it: the frames of the design's
  practical tail, 9,049 for a low-pass at 0.01 and Q 20 and 4.5 million at 1e-4 and Q 100
  (`fixed`). The design says what that means on a core without a floating-point unit, and the
  second pull request measures it first.
- **What the limits leave near half the rate.** With states saturating at 180 full scales, one
  section is accepted to Q 100 up to 0.2 of the rate, 40 at 0.4, 20 at 0.45 and 4 at 0.49
  (`fixed`): `ic2` there carries `g` times the band-pass node.

And two of the audit's own sub-claims did not reproduce at the lead's sample sizes and were
recorded so in the audit; the revision does not rest on either.

## Where each finding went

"Model" is `docs/sketches/svf/model.py`; a section of it in code type is the one that prints the
evidence.

| Finding | What was done | Where |
|---|---|---|
| 1 | The stability claim is now of the row; of the words, a bound on `k` and an exact check of their damping. Within the bounds no float design is refused and the words' damping is the row's within 1.6 %; outside, of 400 at Q 1000 from 1e-5 to 1e-4, 102 are not stable and none of those is accepted. | design 2.2, 5.2; `words` |
| 2 | The decay is taken from the stored words. Over 1,112 designs in `float` and 1,112 in `double`, the bound evaluated in the design's type is never shorter than the count over the words' transition, and the float kernel itself falls 12 nepers in at most 0.9725 of the bound's frames. | design 7.1, 7.2; `tails` |
| 3 | No pole radius is formed and given to a logarithm; `conv` has no float equality; the deadbeat row has 16 frames; the tail saturates at `size_t`'s largest (4,545,029,804 frames for a double cascade at 1e-5). | design 7.1, 7.2; `tails` |
| 4 | The level and the residue are the design's own, a proven bound, measured with flush-to-zero on and off; CAT-SVF-016 is worded by the contract's "within the residue". | design 7.3, 11.2; `stall` |
| 5 | The dead band is stated beside the exact DC gain, with its table (a tone 80 dB under a DC of 0.5 at a corner of 1e-3 is 0.90 dB low; at 1e-4, 0.83 dB low at 60 dB under and gone at 80), and is a limit of its own. | design 2.2, 9; CAT-SVF-006; `float` |
| 6 | The deviation's points: at most 1.92 % under a search of 400,002 points under the same rule, over 1,640 designs. | design 6; `latency` |
| 7 | The threshold is half power less a sixty-fourth. A high-pass of four sections at 0.01: 145.887 frames from the float design and from the double. | design 6; CAT-SVF-DESIGN-018; `latency` |
| 8 | The reference is the response's. A morph's nominal at 0.01 and Q 0.7071 is between 15.2 and 22.5 frames along its walk. | design 6; `latency` |
| 9 | One 64-bit kernel: q15's states have 40 bits below the sample. Steps of full scale, of 1 LSB, of 327 and of -7345 settle on the input exactly, 44 of 44 in each format. | design 10.2, 10.3; `fixed` |
| 10 | Zero input from random states, shelves of +24 dB and Q to 64 among them: an output of 0 at rest in 32 of 32 runs in each format. What the roundings can hold is bounded by the design and is under half the sample's last bit for every q15 design of 114. | design 10.6; `fixed` |
| 11 | Acceptance by the counted sum of magnitudes; the square wave is gone as evidence. | design 10.5; `fixed` |
| 12 | Mixes in Q5.26: a +24 dB high shelf fits from Q 0.371. | design 10.2; `fixed` |
| 13 | 30 fraction bits in the step: 20 to 30 Hz over 48,000 frames runs 87,846, ..., 109,807 half way, ..., 131,768. | design 10.7; `fixed` |
| 14 | The states saturate; with zero input a clamp cannot raise `ic1^2 + ic2^2`. Driven into the limit and released: back at 0 in 8 runs of 8 in each format, and no node leaves the word. | design 10.3; `fixed` |
| 15 | Choice A. | D56, the CS row, plan 10.1's table; design 7, 12 |
| 16 | Choice B. | D36, plan 7.3; design 14.1 step 4 |
| 17 | 8.4 is rewritten: what is proven (zero input: nothing grows), what is not (any bound with an input), and three measured figures, none called a sweep's bound. | design 2.2, 8.4; CAT-SVF-013, 015; `ramp` |
| 18 | The false sentence is gone; the true one (the stable set of a biquad's `a1'`, `a2'` is convex) is in its place, with what the row gives over it. | design 2.2 |
| 19 | A ramp starts only in a call that has a frame, so "now" is always a word a frame applied, recomputed by the function that applied it. | design 8.1; CAT-SVF-011 |
| 20 | `g` and `k` are not let below the lower end of a ramp; `ramp_frames` is at most 2^24; `k` is bounded. | design 5.2, 8.1 |
| 21 | The two statements are turned round and the third corrected: toward half the rate the frequency runs ahead of a straight line. | D56; design 8.3 |
| 22 | Every response's cascade is described, with the resonance past which nothing changes. | design 3.2; CAT-SVF-DESIGN-006; `responses` |
| 23 | Choice J. | design 3.2; `responses` |
| 24 | The morph's level between stops is stated: -5.2, -8.4 and -14.4 dB at one, two and four sections. | design 3.3; CAT-SVF-DESIGN-008; `responses` |
| 25 | `g` by two forms is measured, against the `g` of the frequency the float holds: 1.8e-7, where one form is 2.2e-4. | design 5.1; `float` |
| 26 | A high shelf's `m2` word is 1 less its `m0` word in fixed point. In `float` the two roundings stay and are within the stated rounding of CAT-SVF-DESIGN-001. | design 10.6 |
| 27 | "Searches" is "the scan and the searches", and no saving is quoted before the designer's scenario has measured one. | D56; design 5.1 |
| 28 | The count walks three periods past the crossing; the grid has the deadbeat row, the bell, the shelves and the morph; the float kernel is run. The battery's oracle is the stage. | model `true_tail`, `tail_grid`; design 12 |
| 29 | The mid-ramp limit is a bound: `ramp_frames` more than the reported tail is enough, by the zero-input identity. A design that differs only in `ramp_frames` restarts nothing, which is stated. | design 7.3, 8.1; CAT-SVF-017 |
| 30 | With the states and the joint saturated, `v3` is at most 244 of the word's 256 full scales. | design 10.3 |
| 31 | The products are formed in limbs in a constant expression; the error is stated as one-sided; whether a frame takes the seeded steps is decided every frame on the two `d`s; "one way" is gone. | design 5.1, 10.4; `fixed` |
| 32 | `wide_accumulator` gains half-up rounding and the shifts this kernel needs, in the second pull request. | design 10.3, 14.2 |
| 33 | `g`'s precision is stated as the word's: 2.4e-5 at 1e-4 of the rate. | design 10.2 |
| 34 | The tones include corners at resonance (Q 50); the error against the ideal design is a limit of its own, -88 dBFS at worst. | design 10.3; CAT-SVF-023; `fixed` |
| 35 | The design has `row_type`, `table_type`, `derived()` and `numbers()`, and `from_table(d.rows(), d.numbers(), d.ramp_frames())` is `d`; `all_have_the_surface<>` is given stages. | design 4.2, 12; CAT-SVF-DESIGN-020 |
| 36 | The q31 contract is the first pull request's, with a fixed-point `make()` returning `unsupported` and a requirement the compile-fail case cites. | design 4.4, 14.1; CAT-SVF-021 |
| 37 | Each requirement is one promise or one limit, its kind written; a requirement's pull request is the one that first cites it. | design 11 |
| 38 | `scripts/build_site.sh` and `docs.yml` take a second image. | design 12, 14.1 step 8 |
| 39 | The generic harness runs the steady stage; the ramp's chunk invariance is its own test. | design 12; CAT-SVF-001, 012 |
| 40 | The stage's workload and the designer's scenario are the first pull request's and the fixed formats' the second's; each lands reporting and is baselined from that run in a second commit; the designer's is held to a tolerance, not a checksum. | design 14.1 step 10, 14.2 step 5 |
| 41 | The removal list has the `host` class and its test, the comparison program, `taptools_kernels.h`, the README's tables, T2, T12 and T13, and "three kernels"; `ramp.h` stays. | design 14.1 step 12 |
| 42 | One name, `filter_sweep`, for the example, the C ABI section, the notebook and the page. | design 14.3 |
| 43 | The CS row and `CLAUDE.md` are reworded; section 15 says five choices and one wording; plan 7.1's table names `svf`'s designer; 176.8 is 176.06. | plan, `CLAUDE.md`; design 15 |
| 44 | `expected.h`'s comment and the C ABI page state the new sense of `unsupported`. | design 4.4 |
| 45 | No float equality in the recurrence; the designer keeps no array of points and is inside the stack warning; the frequency bounds are of the designer's type. | design 5.1, 5.3, 7.2 |
| 46 | A row is five numbers throughout; the morph's five are stops, and a corner is a frequency; the glossary's row for *mix* tells it from the stage. | design 3.3, 14.1 step 9 |
| 47 | Q4.27 is in the model as a format of its own (states Q12.51). | `fixed` |
| 48 | 2.1 says the kernel is the second of Simper's listings and what he notes of it. | design 2.1 |
| 49 | The digits are `2.56291544774150618` and `0.50979557910415917`. | design 3.2; model |
| 50 | Each description is of what ran: 240 designs' spectra; the low-pass and the high-pass at three section counts and five frequencies; the settled gain at three corners; designs made in `float` by the float's own `tan`; the trivial "bit for bit" is gone. | model; design 2.1, 2.2, 3.2 |
| 51 | 264 bytes, 248 where `size_t` is 32 bits; the stage asserts its size. | design 4.2 |
| 52 | The flush-to-zero check is each call's; the compile-fail case is `svf_table_undamped.cpp`; the example is inside the threads gate; a limit's table is its requirement's, the card being 60 lines. | design 4.3, 9, 11, 12, 14.3 |
| 53 | The exact tail's "any state" is short of one whose first frame overflows, as `biquad`'s is; the last ramp frame applies the goal's words themselves, so -0.0 lands as -0.0. | design 7, 8.1 |

## What is still not checked

No Arm toolchain or emulator was installed for the audit or for this revision. So nothing here is
an instruction count, and whether newlib's `tanf`, `expf`, `logf`, `log1pf` or `sqrtf` bring
software double on a core without a double-precision unit is still unknown; the first pull
request's gated image is where that is found out, before anything rests on it. The integer
kernel's cost is likewise the second pull request's first measurement.

The model is numpy on one host. Its `float` is IEEE single precision with numpy's `tan`, `exp`
and `log1p`; a target's `libm` may round differently in the last bit, which the damping check
and the battery's grids are there for.
