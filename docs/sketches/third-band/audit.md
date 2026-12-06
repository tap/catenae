# Audit of the draft plan for recursive third-bands

2026-12-04. The draft is `README.md` beside this file, as first written the same day. It was
read by two independent reviewers who had not seen its author's reasoning: one attacked the
signal-processing and numerical claims, one checked every claim about the repository and
every proposal against `PLAN.md` section 1. Each was required to verify before reporting. The
lead then re-ran each major finding with a program of his own and read the code behind the
rest. This file is the record. The reviewers' scripts were in the session's scratch directory
and do not survive it; what is quoted here, and the two files beside this one, are the record.

## Result

25 findings. None stops the work. The structure is sound and cheaper than the draft said; the
draft's numbers, one of its fixed-point assumptions and one of its claims of fact were wrong.

| Severity | Count | Meaning |
|---|---:|---|
| major | 10 | a wrong number or claim, or something that changes a decision or the order of work |
| minor | 13 | a real point with a small fix or a narrow reach |
| note | 2 | recorded so the record is whole |

What the lead ran:

    python3 docs/sketches/third-band/measure_designs.py    # about 4 minutes

It measures the 29 designs of `designs.json` from their coefficients alone, on 4,000,001
points, and the library's own half-bands from `include/catenae/iir_tables.h`. The smallest
design that meets A + 1 dB at each profile and divisor, with the worst case of any joint for
a full-scale input (the L1 norm of its impulse response, in full scales):

| Profile | d = 1 | d = 2 | d = 4 | d = 8 |
|---|---|---|---|---|
| super_economy | 6, 76.7 dB, 2.82 | 4, 87.5 dB, 2.51 | 3, 74.8 dB, 2.36 | 2, 87.4 dB, 2.00 |
| economy | 7, 72.7 dB, 3.15 | 4, 82.1 dB, 2.52 | 3, 71.7 dB, 2.36 | 2, 84.4 dB, 2.00 |
| balanced | 8, 81.3 dB, 3.41 | 4, 79.5 dB, 2.52 | 4, 110.8 dB, 2.48 | 2, 82.9 dB, 2.00 |
| transparent | 14, 128.4 dB, **4.34** | 8, 143.0 dB, 3.01 | 6, 154.0 dB, 2.69 | 4, 139.0 dB, 2.47 |

One coefficient fewer fails A + 1 at every entry (the script prints each). The library's
half-bands, by the same measure, are at most 3.71 (transparent, divisor 1).

## Major

**1. The draft's counts were not minimal, and its search was at fault, not the structure.**
The draft dealt sorted random starts to the paths in blocks. The optimum deals ascending
coefficients to the paths in turn (path 0, 1, 2, 0, …), as the half-band's even and odd rule
does. From that start Lawson's iteration converges at all sixteen keys in about a minute.
Economy at divisor 1 takes 7 coefficients, not 8; transparent takes 14, not 15. The draft's
"stalled with a pole at the bound" at 13 and 14 was the search, and 13 truly reaches 116.1 dB.
*Verified by the lead: the table above.* It changes section 2's table, weakens section 6's
first risk, and means E1 need not wait on the paper.

**2. At transparent and divisor 1 a joint can exceed the two guard bits.** Its worst case is
4.34 full scales; Q2.29 and Q2.60 hold 4. The reviewer's bit-exact Q2.29 model wrapped (a true
4.485 stored as -3.515). No half-band design and no other third-band design passes 3.71. The
draft's E4 drives with "full scale", and the battery's drives are square waves and clipped
sines (`tests/test_iir_saturation.cpp:71`), which would not find it. *Verified by the lead:
4.337.* Q10 cannot stand as worded: fixed point at transparent, divisor 1, needs a third guard
bit, a scaled input, or to be refused, and that is a decision.

**3. The response at the higher rate's Nyquist is not always 1/3.** The draft said -9.54 dB
"in every design" and that it "follows from the structure". It is
H(-1) = 1/3 [(-1)^n0 - (-1)^n1 + (-1)^n2]: 1 when n0 and n2 share a parity that n1 does not,
1/3 otherwise, never 0. The draft's own probe printed 0.00 dB for the split (2, 1, 2).
*Verified by the lead* on seven splits with random coefficients. Dealing in turn always gives
1/3. The designer must fix the rule, and Q7's requirement must state it.

**4. The cost comparison was not like for like.** `resample.h` trims each row to its nonzero
span, so `down3` executes 4 m + 1 multiplies: 41, 17 and 101, where the draft counted the taps,
59, 23 and 149. The fair ratios are 7 to 41, 4 to 17 and 14 to 101. Multiplies also mispredict
cost. The ratchet's own rows for the existing pair on the M4F (`bench/baselines.json`, 64
stereo frames a call, 1000 calls) put `iir_down2` at 4.4 times fewer instructions than `down2`
in `float`, 2.5 in Q15 and 2.2 in Q31, where the taps say 9.75. `guard_band_q31` costs more
than `down2_q31`. *Verified by the lead* from the file and the arithmetic. E9 should be in
ratchet instructions per frame of the lower rate, both directions, with and without the guard
band filter.

**5. Q5's cascades do not fit the template, and the stage cannot be wholly apart.**
`iir_cascade_stages` is log2 of 2 to 16 and the cascade is one pack of half-bands
(`iir_halfband.h:461-498`); a chain with one stage by 3 is a new template. `Phase` is a
cascade argument, so a near-linear cascade by 6 has no stage by 3 while Q6 is deferred. A
template of its own still needs `iir_phase`, `iir_rows`, `k_iir_format_index` and
`iir_residue`, which live in `iir_halfband.h`. CAT-IIR-HALFBAND-003 and -005, the card's
Cascades row (the card is at 60 of 60 lines), `tests/compile_fail/iir_cascade_factor.cpp` and
`tests/support/iir_chain_fingerprints.h` would change. *Verified by the lead* by reading. The
plan must name the cascades' home and their phase rule, and say which pieces move to a shared
header.

**6. Q3's second option conflicts with the plan of record, and its first has no exploration
behind it.** `PLAN.md` 3.3: a table design "is a generated ROM table with a bit pin"; section
12: "Each becomes a generated, committed table with a bit pin, and the generator is a host
tool in the build." The near-linear rows are a precedent only as carried data.
`make_iir_vectors.py --check` is exact text equality (lines 420 to 426), not "to a tolerance".
No item tests whether a designer in double over `cx_math.h` converges and is bit-stable.
*Verified by the lead.* Finding 1 makes the generated option much cheaper than the draft
feared: a fixed start and a fixed count of iterations.

**7. Section 5 leaves for the third pull request what the rules ask of the first two.**
`scripts/check_umbrella.py:9`: "a header added to the library is added to the umbrella in the
same change". `CLAUDE.md`: "A new word gets its row in the change that brings it." `PLAN.md`,
`CLAUDE.md` and `NOTICE.md` were recorded with each part of C7. Not mentioned at all:
`tests/q31_traits.cpp`, `examples/rate_within_a_family.{h,cpp}` (the guide's listings come
from compiled examples), CI's time limits, `scripts/ceilings.py` and `bench/README.md`.
*Verified by the lead* for the two quoted rules.

**8. The unattenuated bands are understated.** There are two: between the passband and
1/3 - f_pass, and from 1/3 + f_pass to Nyquist. At the lower rate's Nyquist a decimator
delivers the wanted signal at -3.52 dB, one alias at -3.52 dB and another at -9.54 dB; from
144 kHz to 48 kHz, 66 to 72 kHz lands in 18 to 24 kHz. An interpolator leaves a second image
of its input's guard band at the output's Nyquist. Neither the half-band nor the FIR by 3 does
either. Milić (2009, chapters V and VII) states the peaks as known and cures them with a
low-order filter at the lower rate. *The two bands and the image follow from the formula and
finding 3; the levels behind the guard band filter are the reviewer's and were not re-run by
the lead.* The reviewer found the existing guard orders hold -A/2 for a decimator at divisor
1, both aliases summed (economy -44.9 dB against the half-band's -43.5). The card must state
the limit plainly, and E6 must cover the interpolator and the cascades.

**9. Q10 runs against D47 as it was last applied.** D47: fixed point "arrives at C6 where it
is new design (recursive ...)". D55 applied it to the generators: "in `float` and `double`
first". D29: "A stage accepts only the formats its battery pins." *Verified by the lead.* With
finding 2, all five formats at once is the maintainer's choice, not a default.

**10. `Phase` is a template argument with one legal value, and the freeze follows.** Q2 puts
it in the signature and Q6 defers the near-linear variant, so C9 would freeze an argument that
accepts one value, or its later arrival changes a frozen signature. Section 5's compile-fail
list omits it.

## Minor

| | Finding | Evidence | Calls for |
|---|---|---|---|
| 11 | The guide page is at 1251 of 1600 words, not 1491 | `python3 scripts/check_budgets.py`; 1491 is `wc -w`, which counts listings | Q11 corrected; nothing there need shorten |
| 12 | Q8 understates the guard band work, and may not need a new order | The card is at 60 of 60 lines; "six settings" is pinned in three requirements, the generator, the scipy script and the fingerprints; `cheby2_practical_frames` handles 3, 4 and 6 sections only; `half_band_kind` is named in 14 files | Q8 reworded: probably a name, not a design; the cascades by 6 and 12 measured |
| 13 | "`NOTICE.md` gains no row" is wrong | The work edits files whose rows describe them (`NOTICE.md:69-71, 94-96`), and the machine is copied from ported code (D3) | The rows updated with each part |
| 14 | "What carries over" is overstated | `iir_numbers.h`'s group delay and fixed-point windows take the two-path design; `make_iir_vectors.py`'s `two_path` is fixed at 2 | Listed as new code |
| 15 | Q9 poses a false choice and names a tool without the operation | Shift first, then divide a value of at most 36 bits: floor(floor(s / 2^k) / 3) = floor(s / (3 2^k)). `wide_accumulator` has `mac`, `add_shifted30` and `toward_zero` only. A Q0.31 third errs by up to 1 LSB at Q31 full scale | The function, its header and its requirement named. Suspected, not settled: a 64-bit division on the M4 is a library call |
| 16 | E3 cannot see what its stop condition names, and the float risk is overstated | E3 rounds coefficients and never runs float arithmetic. The reviewer measured float32 coefficients costing under 0.5 dB and the recursion's error at -142.3 dB (the half-band's -145.0) | E3 gains a float32 run; section 6's second risk shrinks |
| 17 | The high-rate end is not cheaper for the stage by 3, and E8 omits an order | Multiplies per frame of the lowest rate, by 6: 12 either way at super_economy. By 12 the order 2, 3, 2 is cheapest at the three 70 dB profiles (18 against 20) | Q4's reasons restated: no new half-band design, and joints at most 3.01. E8 adds 2, 3, 2 |
| 18 | Group delay is absent from E1's table | Stray, in frames of the lowest rate: economy 1.36 against the half-band's 1.28, transparent 4.17 against 3.88 | Added to E1 |
| 19 | "The `iir` probe set's ceilings" moves existing pins | `bench/probe/iir_probe.cpp` is the example's monitor path; adding a stage changes its pinned sizes | A probe of its own, or the move stated |
| 20 | Process gaps | E9's go or no-go has no threshold, no decision row, and the draft never says who needs the stage. Nothing says where the findings live. `pip install` is unpinned. Access to the paper is not among the risks. CG is unfinished. D55 and CG were written into `PLAN.md` as *proposed* before work began | Each stated |
| 21 | "Third-band" already has a meaning | The FIR Nyquist filter by 3 (`tests/compile_fail/resample_design_band.cpp:3`); the glossary has no half-band row | One row that covers both senses |
| 22 | The probe's numbers do not reproduce from what it prints | Six places, at which transparent measures -119.2 dB; the transparent script prints no coefficients | `designs.json` holds every digit |
| 23 | E1 explores divisor 8 and Q4 recommends 1, 2 and 4; balanced at divisor 4 needs 4 coefficients, not 3 | The table above | Q4 and E1 agree; the designs at divisor 8 cost 2 to 4 multiplies |

## Notes

24. The first pull request would write scipy vectors no test reads until the second. C7 wrote
    them after the stage (`83f3af7`).
25. Supported by the literature found: a Remez-type design in both phase variants, and real
    first-order sections dealt in turn. Not found: Part II's advice on where a factor sits in a
    cascade, so E8's "quoted" cannot be met without the full text.

## What held up

The stopband figures the draft printed, to 0.001 dB on 4,000,001 points and at 50 digits. The
FIR's tap counts. That three Q2.60 joints overflow one `int64`. That every winning coefficient
is in (0, 1), so `allpass1_path` serves. That `iir_halfband` refuses 3 on purpose, and that its
counts are in L and M. That Gazsi's form is the two-path case and the near-linear designer was
never here. That divisors 1, 2 and 4 serve by 3, 6 and 12 in both directions. E7's delays of
K - 1/3 and K - 2/3. No limit cycle in the reviewer's Q15 model. D24, D53 and the charter.

Sources the reviewers used: Milić, *Multirate Filtering for Digital Signal Processing* (2009),
at https://homepages.tuni.fi/tapio.saramaki/multirate_copy.pdf; the record of Renfors and
Saramäki's Part II at
https://researchportal.tuni.fi/en/publications/recursive-nth-band-digital-filters-part-ii-design-of-multistate-d/.
