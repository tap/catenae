# The response to the audit of the draft plan

The audit is `audit.md`: 25 findings on the draft as first written on 2026-12-04. That first
text was never committed; commit `d5c7292` holds it with the errors of fact of findings 1, 3,
4 and 11 already corrected. This file records what the maintainer decided the same day, in an
interview of fifteen questions, and where each finding went. It is a record: where it and `README.md`
differ, `README.md` is right.

## The decisions

Each row is the question, what was decided, and what was set aside.

| Decision | The question | Decided | Set aside |
|---|---|---|---|
| Purpose (finding 20) | The go test had no threshold, and the draft never said what the stage is for | Cost and latency both: it must beat the FIR `up3` and `down3` clearly on each | Cost alone; latency alone; completeness with no bar |
| Q1 | Where the work sits | A milestone of its own, after CG and before C9 | Exploration with the milestone left open; after the freeze; inside CG |
| Q2 | Part of the half-band or apart | A template of its own | A generalised `iir_halfband` |
| Q9a (finding 2) | At transparent, divisor 1, a joint reaches 4.34 full scales and two guard bits hold 4 | A third guard bit for the whole stage, Q3.28 and Q3.59 | Refusing fixed point at that design; halving its input; measuring all three first |
| Q10 (finding 9) | Which formats arrive first | `float` and `double`, then fixed point in the next pull request, before the freeze | All five at once; no fixed point |
| Q3 (finding 6) | How the designs are made and pinned | Generated in C++ in `tools/tablegen`, bit-pinned | A Python designer with committed rows; both, the Python as the reference |
| Q4 (finding 23) | Which designs exist | The divisors 1, 2, 4 and 8: by 3, 6, 12 and 24 | 1, 2 and 4; 1 alone |
| Q5 (finding 5) | The cascades' names and home | `iir_up_by` and `iir_down_by` extended, in a header of their own | New names with the half-band untouched; no cascades |
| Q5a (finding 17) | Where the stage by 3 sits in a cascade | The cheapest order, measured; one order per factor and direction, by ratchet instructions summed over the profiles in `float` and Q15 on the M4F | The high-rate end, which was recommended; the low-rate end; an order per profile; the whole table brought back |
| Q6 (finding 10) | `Phase` in the signature while near-linear has no design | Near-linear before the freeze. If it fails its test, it comes back | `Phase` kept with `near_linear` refused, which was recommended; no `Phase` argument |
| Q8 (finding 12) | The guard band filter behind the stage | Reused with no new kind, if its orders hold; a failure comes back | Renaming `half_band_kind`; third-band kinds of their own |
| Q9 (finding 15) | The third of three joints | Exact, round half up | A Q0.31 multiply; measuring both first |
| Q11 | The guide | A section of `rate_within_a_family` | A page of its own |
| Q12 (finding 20) | When `PLAN.md` records it | After the exploration, once the go test is passed | Now as decided; now as proposed |

Two of these went against the recommendation, and each widens the work. The cheapest order
may need half-band designs at the divisors 3, 6 or 12, which changes `iir_halfband`'s refusal
and its tables. Near-linear before the freeze adds a designer nothing has yet tried, and a
pull request.

## Where each finding went

| Finding | Done |
|---|---|
| 1, 3, 4, 22, 23 | Section 2 rewritten from `designs.json` and `measure_designs.py`: the counts, the split rule and its parity, the multiplies the FIR executes |
| 2 | Decided (Q9a); E4 now judges each joint by its worst case, with three guard bits |
| 5 | Decided (Q2, Q5); section 5 names the shared header and the cascades' own |
| 6 | Decided (Q3); E1 is now the C++ designer's convergence and bit-stability |
| 7, 13, 14, 19, 24 | Section 5 rewritten: each part records itself; the files the draft omitted; `NOTICE.md`'s rows; a probe of the stage's own; the scipy reference with the stage |
| 8, 12 | Section 2 states both bands and the interpolator's image; E6 covers both directions and the cascades; decided (Q8) |
| 9, 10 | Decided (Q10, Q6) |
| 11 | Q11 corrected |
| 15 | Decided (Q9); E5 measures the two ways of dividing on the M4 |
| 16 | E3 runs the recursion in float32; the risk is gone from section 6 |
| 17 | Decided (Q5a); E8 measures every order |
| 18 | The delay at DC and its stray are in E1's table |
| 20 | Purpose decided; the findings' home and the pinned Python are in section 4; CG is in section 6 |
| 21 | Section 5: the glossary's row arrives with the header. Its wording, covering the FIR's third-band too, is written then |
| 25 | E8 no longer quotes the paper: the order is measured |

## Nothing is open

The number behind "clearly" was the last question. The maintainer accepted the proposed
reading the same day (Q13): at most two thirds of the FIR's instructions and at most half its
latency.
