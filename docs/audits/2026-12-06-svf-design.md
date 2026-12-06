# Audit of the state-variable filter's design

The decision this record calls D56 is D58 since 2026-12-06: `ramped_biquad`'s row and the
stages by 3's reached `main` first as D56 and D57. The record is left as it was written.

2026-12-06. The maintainer asked for an adversarial audit of the plan for `svf`: D56 and the CS
row of `PLAN.md`, the design document `docs/design/svf.md` and its model
`docs/sketches/svf/model.py`, all at `face855`. Five independent reviewers each read it through
one lens (the mathematics; the tails and the ramp; fixed point; conformance with the library; the
evidence and the premises), each told that the model was the author's and proved little by
agreeing with him, and each required to verify a claim before reporting it: by a derivation, by a
program of their own, by compiling against the library. The lead, who wrote the design, then
re-ran what stands behind every major finding with programs of his own, which are
`docs/sketches/svf/audit_checks.py`; a line quoted below as *lead:* is that file's output, and
its section is named. The reviewers' programs were under the session's scratch directory and do
not survive it.

No C++ exists yet, so nothing here is a defect of the library. Every finding is of the design.

## Result

53 findings. The filter's shape stands: the kernel, the ten responses, every formula of sections
2, 3 and 6, the theorem behind the tail bound, the ramp's bit behaviour and the premise that this
form in `float` holds its gain where the direct form does not were each attacked and held ("What
held", below). What does not stand is how the design treats **the numbers the kernel actually
holds**: the tails, the stability claim and the residue are stated for the ideal row and fail for
the rounded one; the latency deviation's definition misses the feature it measures; and section
10's q15 column cannot keep its promises.

| Severity | Count | Meaning |
|---|---:|---|
| major | 18 | a claim that does not hold, a bound that fails, a promise the design cannot keep, or a premise of the plan that is wrong |
| minor | 25 | a real point with a small fix or a narrow reach |
| note | 10 | recorded so the record is whole |

Nothing found reopens D56's shape. Three findings touch its wording or another decision's (15, 16,
43), and ten choices are the maintainer's (the last section).

## Major

### The filter in the stage's own arithmetic

**1. "Every `g > 0`, `k > 0` is stable ... no rounding that moves a pole outside" (2.2) is false
for the words a `float` stage holds.** The damping lives in `a1 = 1 / (1 + g (g + k))`, and
`float` rounds `1 + g (g + k)` on a grid of 1.2e-7: where `g k` is near or below that, the stored
`a1` and `a2` give a transition whose determinant is 1 or more. Section 5.2 puts no upper bound
on `q`, and `from_table()` checks only the signs. Reviewers found 4,620 of 40,000 float designs
unstable for Q from 1e3 to 1e5 at 1e-4 to 1e-3 of the rate, the lowest unstable Q above 1e-4 at
6,145, and a kernel run that grows without end; and below instability the Q a design gets is not
the Q asked for (1.8 % off at f 1.02e-4, Q 97; 16.7 % at f 1.1e-5, Q 82). Q up to 1,000 from
1e-4 upward, and so the cascade's Q of 100, is stable. *Lead (`design`):* f 1e-5, Q 1000: `a1 ==
1` exactly, det C - 1 = +1.97e-9 where the ideal is -6.28e-8.

**2. The tails are computed from the ideal `(g, k)`; the kernel runs the rounded words, and
decays more slowly.** At f 1.0211e-4, Q 97.38 the float kernel's states are last at or above the
smallest normal value 870,893 frames after the document's bound (48,459,501 against 47,588,608);
a two-section low-pass at resonance 1, a design `make()` gives inside the stated range, is
247,170 frames short. The model could not see it: its "true transition" is the ideal double
matrix too. A tail shorter than the truth breaks a chain's flush. *Lead (`design`):* at that
design, -ln(rho) is 3.2350e-6 from the float words and 3.2942e-6 ideal, 1.8 % apart.

**3. The recurrence of 7.2 cannot be evaluated safely in `float` as written, and has no answer
at two rows the designer can make.** In `float`, rho just below 1 is quantised in steps of 6e-8,
so `-ln(rho)` loses its digits as `g k` falls, and "the designer adds what makes the float result
at least the double one" (7.2) is no fixed margin: the float tail is 0.9945 of the double at f
1e-4, Q 100, 0.8785 at Q 1000, 0.5271 at f 1e-5, Q 1000, and where rho rounds to 1 the result is
minus infinity. At f 0.25, Q 0.5 the float row is exactly `g = 1`, `k = 2`, rho is 0, and the
recurrence divides by it before the floor of two frames a section is applied. And a `double`
cascade at the stated lowest frequency has an exact tail past 2^32 frames, which a 32-bit
`size_t` does not hold; `decay_frames` saturates and this does not. *Lead (`tails`):* the three
ratios reproduce to four digits; the model's `bound_tail` at `(1, 2)` raises a domain error;
`float(tan(pi/4))` is 1.0.

**4. Under flush-to-zero the states do not fall below the smallest normal value: they stall
above it, and above the residue borrowed from `biquad`.** Once `a2 v3` and `g v1` flush, `ic2`
stops moving. The stall level is about the smallest normal value over `g` at low frequencies:
437.8 of them at 1e-3, 3,693 at 1e-4, and 7.6e6 near half the rate, for good. So "after the exact
tail the states are below the smallest normal value" (7.3) and CAT-SVF-011 cannot hold, and
`residue_bound<S>()`, 256 of them, is not this stage's bound. With flush-to-zero off the states
stall likewise among the subnormals, after tens of thousands of frames of subnormal arithmetic,
which section 9 does not say. *Lead (`tails`), every result flushed below the smallest normal:*
313.5 of them at 1e-3 and 3,001 at 1e-4, where the residue's bound is 256.

**5. "Its gain at DC is exact" (2.2) is the algebra's fixed point; the float kernel has a dead
band, and the settled step is the measure kindest to it.** The integrator's step below half a
last bit of the state does not move it, so a small signal riding on a large one is attenuated or
erased: about 1e-7 / f of the large one. The direct form is worse everywhere, so the premise
holds, but PR 1's planned measure (a step, at three levels) would not find this, and the card
must state it. *Lead (`float`), a tone at a quarter of the corner on a DC of 0.5:* at 1e-3, a
tone 80 dB under the DC loses 0.90 dB and one 100 dB under is erased; at 1e-4, 0.83 dB at 60 dB
under and erased at 80.

### Latency

**6. The deviation's 67 points miss what they measure.** The document tested the all-pass, the
one response whose delay peak sits on a grid point with every point counted. A band-pass of Q
above 5.76 has only `x = 1` within 3 dB of its peak, so its deviation is exactly 0 where a dense
search finds 99.7 frames (Q 5.8, f 0.01); a notch of Q 100 reports 1.2 where the truth is 170.8;
a low-pass of Q 0.05 reports 0; shelves 20 to 47 % under; morphs 33 to 100 %. *Lead (`design`):*
band-pass, Q 10, f 1e-3: 0.000 with one point in the set, 1,665.4 dense; notch, Q 20, f 0.01:
52.7 against 325.2.

**7. "Within 3 dB of the largest gain" is a tie at the default designs.** A Butterworth cascade
at resonance 0 is exactly half power at `x = 1`, a grid point where the delay is near its
largest, so the last bit decides whether it counts and a `float` and a `double` design of one
filter can report deviations 21 % apart. *Lead (`design`):* a four-section high-pass at 0.01:
G(1) / Gmax - 1/2 = -2.2e-16; deviation 145.61 with the point, 120.70 without.

**8. The nominal's reference rule is unbounded along the morph.** Referring to DC "when `n0` is
not 0" divides by an `n0` that tends to 0 as the morph nears its band-pass: -3,939 frames at
position 0.249, -3,977,526 at 0.249999, +22.5 at 0.25. The rule also tests computed numbers for
exact zero. Unstated besides: a DC-referred nominal is negative for a bell's boost (-33.6 frames
at +12 dB) and for a low shelf's cut, as `biquad_design`'s is. *Lead (`design`):* the three
figures reproduce.

### Fixed point

**9. q15's states are too narrow for its promises.** With 9 bits below the sample, the low-pass
node can stop up to `(1 + g + k) / (2 g)` state LSBs from its input: 385 at 1e-3, three quarters
of an output LSB; 10.1 sized the states against `1 / g` and missed `1 + k`, and the mixes
multiply the rest (a +24 dB shelf by 15). So a step does not always settle on its input (29 of
300 levels at 1e-3 at one section, 60 of 300 at four), and zero input can leave a constant output
that is not 0, up to 19 LSB for a +24 dB low shelf at 1e-3. DESIGN-013 and SVF-016 fail for the
candidate. The document tested two levels at one Q. *Lead (`fixed`):* at 1e-3, Q 0.7071, a step
of 327 settles at 326 and -7,345 at -7,346; at Q 1, 32,767 at 32,766; +24 dB low shelves rest at
values from -8 to 7 over six bursts.

**10. q15 has zero-input limit cycles at the output for resonant designs, and its states
cycle.** Q 64 at 0.01: output between -1 and 1 for ever in 19 of 300 histories; 2 LSB at Q 90;
7 LSB under a +24 dB high shelf at Q 50. 10.8 expected the states to come to rest. Truncating
toward zero, 10.8's remedy, removes the cycles and makes finding 9 worse. q31's states cycle too,
far below its output. *Lead (`cycles`):* Q 64 at 0.01 from 120 random states: the states cycle in
all 120, the output is not 0 in 3 (1 LSB).

**11. The headroom evidence is wrong and the rule is not a bound.** The model's "square wave at
the corner" has period `max(round(1 / f), 2)`, which at 0.40 and 0.45 is an alternation at
Nyquist: the true worst case there is above the expression, not a third of it. By the sum of
magnitudes of the impulse response to each state, 7 guard bits admit Q 100 only below 0.02 of
the rate, Q 64 at 0.25, 15.7 at 0.45 and 3.1 at 0.49, so a resonance that reaches Q 100 and a
highest frequency of 0.49 cannot both stand; a four-section `peak` stops at resonance 0.943 at
every frequency; the cascade rule ("times the earlier sections' peak gains") accepts a
four-section all-pass at 0.49 whose true worst case is 146.6. The set accepted is convex for the
expression, not for the truth, which has a spike at `g = 1`. And the model never read its own
"wrapped" flag. *Lead (`fixed`):* f 0.45, Q 4: 32.769 against the expression's 29.255; f 0.01,
Q 100: 127.4 against 103.1.

**12. A +24 dB high shelf does not fit the words.** Its middle mix is -16.78 at Q 0.7071 and
-23.7 at Q 0.5, past Q4.27's 16; and a shelf's `g`, scaled by the square root of A, passes 32
above 0.480 of the rate, not 0.49. *Lead (`design`):* mixes (15.849, -16.784, -14.849) at Q
0.7071.

**13. The integer ramp is a jump at low frequencies.** `g`'s word is small there, so the whole
change is often less than the ramp's frames and the truncated step is 0: every frame of the ramp
then applies the goal, that is, the whole change is made on the first frame.
*Lead (`design`), 48 kHz named:* 20 to 30 Hz over 48,000 frames: words 87,845 to 131,768, step
0; 100 to 200 Hz over 480,000 frames: step 0.

**14. A state that wraps can lock the section into a full-scale oscillation that never ends.**
Zero input from a state near the word's edge: 15 of 4,000 random states at f 0.01, Q 50 end in
an output between -32,768 and 32,767 for ever; also in q31. In double, two designs each inside
its steady bound, switched every 25 frames, reach 145 full scales, past the word. One integer
run from reset that both wraps and locks was not shown. *Lead:* re-ran the reviewer's program,
which reproduces (15 of 4,000, unchanged after 12.2 million frames); a sample of 400 states of
his own (`cycles`) found none, as a rate of 0.4 % allows.

### The plan and its premises

**15. The tail's oracle is not the one `PLAN.md` names, and against that one the bound fails.**
D56 says "the battery holds them against that search", `biquad_design`'s; the CS row and section
10.1's table say the same. That search multiplies the transition of the transposed direct form,
whose states are other quantities, so its tails are other numbers; the design document compares
with a search over the filter's own transition and does not say it changed the oracle. *Lead:*
`biquad_design<float, 1>::make()` for a low-pass of Q 0.7071 gives 4,023 and 397 frames at 0.01
and 40,892 and 4,187 at 1e-3 (compiled against `src/biquad_design.cpp` at `face855`, `-O2
-ffp-contract=off`); the document's bound gives 3,992 and 340, and 39,905 and 3,387.

**16. "A `float` design links no software double" has no gate that can test it, and the plan
tests it last.** The link gate reads "named probe image[s] whose designs are all tables";
`scripts/link_gate.py` says "an image that links a designer is outside the gate by definition",
and the `designers` probe, where 14.1 puts `svf`'s `make()`, is the one image the gate does not
read. A gated image that links a float designer changes D36's wording and section 7.3's. As
written the premise of D56's float designer is first tested in the third pull request, after the
second has built fixed point on it; and a probe under `bench/` cannot cite DESIGN-006, the trace
reading `tests/` alone. Whether newlib's `tanf`, `expf`, `logf` and `sqrtf` bring software
double could not be checked: no Arm toolchain was installed.

**17. Section 8.4's figure does not measure a sweep, and its last sentence has no support.** The
largest node of 13.69 under switching stands beside 10.70 for the steady band-pass alone on the
same noise; the run at a ramp of 64 never reaches any design (`g` stays in 6.8 to 9.6); a ramp of
1 is a ramp of 0. With the input chosen and not drawn, the same four designs reach 643 to 670,
ten times the worst steady design's 64.7; so SVF-010's "bounded by the figure the card states"
is not a bound. "A ramp of at least the corner's period is what keeps a sweep's states near a
steady filter's" is contradicted by sweeps that arrive: 0.91 to 1.00 of steady at every ramp
from 0 to 10 periods. What *can* be said was not: with zero input `ic1^2 + ic2^2` never grows
under any sequence of designs. *Lead (`float`):* steady, same noise: band-pass node 10.70;
low-pass at 0.49, Q 20: state 58.92.

**18. "Between two sets of [a biquad's coefficients] lie unstable ones" (2.2) is false.** A
second-order section's stable region is a triangle, and convex. The true reasons to ramp the row
are that the states keep their meaning and that each frame's gain at DC is exact.

## Minor

| | Where | Finding |
|---|---|---|
| 19 | 8.1, 4.3 | The state keeps no current row. After `set_design(A)`, a `run()` of no frames and `set_design(B)`, "now" is `A - step * R`, which in `float` is not where the stage is (off in 9,519 of 20,000 random cases). `gain` keeps `current`. |
| 20 | 8.1, 2.2 | In `float`, `goal - step * remaining` is quantised to the goal's last bit: on a ramp of 1e8 frames up to 0.4999, `g` is 0 for four frames, and negative from a lower start. `remaining` above 2^24 is inexact, and a step overflows where `k` is unbounded. |
| 21 | 8.3 | Two of the card's statements are the wrong way round: a blend of two bells of one `g` *is* a bell at a gain between; a blend of two shelves is *not* a shelf. And a ramp linear in `g` toward half the rate arrives early in frequency and then crawls. |
| 22 | 3.2 | A cascade is described for low-pass and high-pass only. `bandpass` peaks at -3.01 dB at resonance 0; `peak` at +9.0 dB (two sections) and +21.1 dB (four); `resonance` above 0.987 (two) or 0.974 (four) changes nothing; "its peak meets a signal already attenuated" is false for `allpass` and `peak`. |
| 23 | 3.2 | Sharpest section last is right for headroom and costs 5.4 to 13.7 dB of noise against the reverse; the document states only the first. |
| 24 | 3.3 | The morph's level dips between corners (-5.2 dB at one section) and a cascade raises the dip to its power (-14.4 dB at four). |
| 25 | 5.1 | The second form of `g` is good to 2.0e-7 across the upper half; but of the 2.75e-4 quoted, 1.32e-4 is `float`'s rounding of 0.4999 itself. DESIGN-006's bound must be against the `float`'s own frequency. |
| 26 | 2.2 | A shelf's gain at DC, `m0 + m2`, is two roundings (4.3e-7 of A^2 in `float`); in fixed point forming one word from the other makes it exact. |
| 27 | 5.1, D56 | The 28.2 million instructions are 95 % the 1,025-point latency scan, in software double on a single-precision unit (919,750 on the M55). By operation count the forms buy 60 to 120 times and `float` another 15 to 30; "searches" is the wrong word, and a double designer with these forms would be some hundreds of thousands. An estimate: nothing was measured on a Cortex-M. |
| 28 | model | `true_tail` is not the last failing frame (below it in 21 of 498, by up to 44,496 frames); `tails()` skips the deadbeat row, the bell, the shelves and the morph, and runs no float kernel. Section 12 plans to port `true_tail` as the reference. |
| 29 | 7.3 | The mid-ramp limit is incomplete: after `set_design()` and before any frame the stage already reports the new tail; `ramp_frames` is unbounded; a design that differs only in `ramp_frames` does not restart a ramp. By the identity of finding 17, the frames of ramp left plus the goal's tail suffice. |
| 30 | 10.3 | `v3 = v0 - ic2` reaches one full scale past the states' worst case and is multiplied, so it needs a wider temporary (65 bits in q31) or a bound of 127. |
| 31 | 10.4 | The reciprocal's `r (2^83 - d r)` is 112 bits, the library has no 128-bit integer, and `from_table()` must derive it in a constant expression. Its error is one-sided, -1.0007 to 0. The seeded way is 1.25 LSB at 2^-8 a frame, and "the two ends' `d`" does not bound the change between them. 5.1 says `a1` is derived "one way"; 10.4 has two. |
| 32 | 10.2, 14.2 | `wide_accumulator` truncates toward zero for shifts of 1 to 32; the kernel needs half-up rounding and a shift of 52. |
| 33 | 10.6 | "`g` to 6e-8 relative" is the word's, not `float`'s, below 0.03 of the rate: 2.4e-5 at 1e-4. |
| 34 | 10.3 | The tone tests avoid resonance and half of them repeat a short pattern. At the corner of a Q 50 low-pass q15 is -94.5 dBFS, so SVF-015's floor depends on Q; against the *ideal* design q31 is -137 to -182 dBFS, and no requirement holds a fixed design against the double one. |
| 35 | 12, 4.2 | `svf_spec` and `svf_design` are not stages, so `all_have_the_surface<>` rejects them; `from_table(make().rows())` does not type-check; the sketch has no `numbers()` and no public row or table alias, which an example held out of `detail` needs. |
| 36 | 4.4, 14 | The q31 contract is deferred to the second pull request, against D47 ("CI instantiates its contract ... for `q31`") and C3's precedent; the first has no refusal for a fixed-point `make()`, and its compile-fail case has no requirement to cite. |
| 37 | 11 | The grammar's `KIND` is one of Promise and Limit (SVF-011 is both); several rows bundle two to four claims; rows split over two pull requests contradict 14.1's exit; "below the residue" misuses the contract's word. |
| 38 | 12, 14.3 | `scripts/build_site.sh` runs one image for the requirements' results, so an image of its own leaves `svf`'s out of the site. |
| 39 | 12 | The generic harness resets at construction, so it cannot run a ramping stage; `gain` tests its ramp's chunking apart. |
| 40 | 14 | The bench steps: the M4's counts are wanted in the second pull request and the workload is the third's; a baseline needs a Bench run on the branch first, two commits; "`float` and q31" where the CS row says every format; a float design's bits are the target's libm's, not one checksum. |
| 41 | 14.1 | The trial's removal list is incomplete: the `host` class and its test (T13) are built on `svf`; `compare_with_taptools.cpp`, `taptools_kernels.h`, the README's tables, T2, T12 and T13, `NOTICE.md`'s rows and the "three of TapTools' kernels" in `PLAN.md` and `CLAUDE.md` all name it. `ramp.h` stays. |
| 42 | 14.3 | The notebook, the C ABI section and the page must share the page's name (`docs/contracts/c_abi.md`). |
| 43 | `PLAN.md` | The CS row and `CLAUDE.md` still say "closed-form latency and tails"; D56 says five choices and section 15 lists six; section 7.1's "designers ... are design-time arithmetic in `double`" is not in the list of changes; 7.2's "176.8" is 176.06. |

## Notes

| | Where | Note |
|---|---|---|
| 44 | 5.2 | `status::unsupported` is "a combination the build or the format does not provide"; a bell at two sections gives it a new sense, which `expected.h` and the C ABI page must state. |
| 45 | 7.2 | `-Wfloat-equal` and `STYLE.md` forbid `rho == radius` as written; `-Wstack-usage=512` binds the compiled designer; `svf_min_frequency<S>` must be of the designer's type. |
| 46 | words | "mix" is also a stage; "corner" has two senses in the document; "row" is five numbers, seven, or an array of five. |
| 47 | 10.2 | Q4.27 is q31's integer kernel exactly (1,185,000 frames, no difference): 10.8's sixth has nothing to model. |
| 48 | 2.1 | The rewritten line is Simper's own second listing, where he warns of its unbounded `g` term; in `float` the two forms are equal within a few dB to 0.4999. |
| 49 | 3.2 | `2.56291544774150610` is one unit in the last place below the correctly rounded double. |
| 50 | model | Descriptions that overstate what ran: 1.54e-11 is over 225 of 360 cases and spectra; -3.0103 dB was printed for the low-pass at one frequency; "bit for bit" is `gv - s * 0 == gv`; 0.0007 dB is the 2e-4 row; a "float design" is a double row rounded. Each number matches its line. |
| 51 | 4.2 | 264 bytes is the 64-bit hosts'; 248 on the 32-bit targets. The limit is asserted on the stage. |
| 52 | 4.3, 12 | `biquad` checks flush-to-zero every call, not the first; `svf_table_unstable.cpp` names what 2.2 says cannot happen; a control-thread example needs the threads gate; the card's budget is 60 lines. |
| 53 | 7, 8.1 | States at the type's largest value overflow in one frame where `a1 + a2 > 1`, as `biquad`'s definition also allows; a goal word of -0.0 lands as +0.0. |

## What held

- **The kernel** is the trapezoidal state-variable filter, derived from the prototype; the
  transfer function and the five biquad coefficients are exact (sympy); the operation count is
  Simper's.
- **The eight cookbook responses** are the cookbook's symbolically, signs and the shelves' Q form
  included, and `src/biquad_design.cpp` uses the same forms and references. The Butterworth Qs
  give -3.0103 dB for low-pass and high-pass at 1, 2 and 4 sections. The morph's corners are
  right and its gain continuous.
- **`D(x)`**, its warp factor and the three nominal forms.
- **Section 7.1 entire**, at 60 digits: C, b, c, d; the radius at every `k`; the condition
  number; `||C|| <= 1`; and `||C^m|| <= min(kappa, (1 + sqrt(2) m) / rho) rho^m`, proved and
  unbroken in 52,139 trials.
- **The recurrence of 7.2 as mathematics**: rigorous from any start in every section; never
  shorter than a brute-force tail over 4,290 grid designs and 1,900 random rows at three spans,
  all ten responses, `k` within 1e-9 of 2, identical poles; at most 1.057 times longer (exact)
  and 2.43 (practical). Its stopping rule never stops short.
- **The ramp's bits**: chunk invariance for any split of one or more frames, a design set
  mid-ramp included; the last frame the goal's; A, B, A between calls invisible; the compare
  safe with NaN. The two loops of section 9 give the same bits, with contraction on as well.
- **The float premise**: reproduced in strict float32 C, the model's table to five decimals; at
  1e-4 a passband sine has an SNR of 89 dB against 13 to 25 for both direct forms; the direct
  forms give NaN at 1e-5 where this form is within 0.015 dB. `tan` in `float` is good to 7e-8
  down to 1e-5, so the lowest frequency is the kernel's, not the designer's.
- **q31 and Q4.27**: every settled output exact for nine responses over 19,728 runs; zero input
  always 0 at the output; -197.2 to -197.7 dBFS against the model of its words, Q 50 and 90
  included; 1e-4 defensible. The rounded words are always stable in fixed point.
- **The sketched class** compiles against `stage_traits` in `float`, `double`, q15 and q31 under
  the library's warnings; `reset` copying the design is `gain`'s pattern; `detail::with` and
  `detail::made` fit a templated spec; the named hooks of the harness, the bench, the C ABI and
  the guide exist as the document names them.
- **Every number the document attributes to the model** matches the model's output.

## Not checked

Anything in C++ beyond the sketch: none exists. Anything on a Cortex-M or Hexagon: no toolchain
or emulator was installed, so no instruction count is measured and whether newlib's
single-precision functions link software double is open (the repository's own gate has `logf`,
`expf` and `tanhf` passing; `tanf` and `sqrtf` are evidenced nowhere). Arm's flush-to-zero and
the M55's vector unit, for which x86-64's stood in. Zavalishin's text and Simper's shelf pages.
The optimum of adversarial switching, of which the searches give a lower bound. Fixed-point
cascades under zero input. StrictDoc itself.

## What is the maintainer's

Each with the lead's recommendation. None is acted on in this change.

| | Choice | Recommended |
|---|---|---|
| A | **The tail's oracle** (15). D56 and the CS row name `biquad_design`'s search, which is of another filter's states. | Reword both: the battery holds the tails against the stage's own kernel run in S from its largest states. |
| B | **The link gate and a designer** (16). D36 excludes any image that links one. | A gated image that links `svf_design<float, N>::make()` and nothing else, in the first pull request, with D36's and 7.3's wording extended to "or a designer in `float`". If newlib's `tanf` brings double, the designer needs its own, and that is known before fixed point is built on it. |
| C | **A bound on Q** (1, 20). | `k` at least 1/100 at every section count, as the cascade already has; `make()` and `from_table()` refuse a row whose stored words leave less damping than a stated floor. |
| D | **What a tail and a residue are for this stage** (2, 3, 4). | The decay from the stored words, by `log1p` of `2 k a2` and never through rho; the exact tail counted to the stall level the design implies, and `flush_residue()` that level through the mixes, measured with flush-to-zero on and off. The alternative, a kernel that cannot stall, is a redesign. |
| E | **The deviation's definition** (6, 7, 8). | The fixed points plus those the design knows (each band edge, `1 +- k / 2`, a shelf's zeros); a threshold away from the tie, stated; the reference by response, a morph's at the corner for the first half of the walk and at DC for the second. |
| F | **q15's states** (9, 10). The CS row says `int32` under q15. | q15 runs the 64-bit kernel that q31 and Q4.27 share, one integer kernel in all, its cost on the soft-float M4 measured before it is fixed. If that cost is refused, q15 keeps 32 bits with a lowest frequency per response and its promises stated as bounds. |
| G | **Wrap or saturate** (14). `biquad`'s joints wrap. | Saturate the two states. A wrap here can be permanent, which a joint's is not. |
| H | **What fixed point accepts** (11, 12). | Acceptance by the true worst case, the sum of magnitudes, computed in `make()` (a cost: about 45 Q / (pi f) frames a section, against "searches nothing"), or a table of it; the accepted set stated per response; mixes in Q5.26. |
| I | **The fixed ramp's step** (13). | 30 fraction bits in the 64-bit step. |
| J | **The order of a cascade's sections** (23). | Keep sharpest last, for headroom, and state the noise it costs. |

The rest are corrections the design document owes without a choice: the false claims (5, 17, 18,
21), the model's faults (11, 28, 50), a current row in the state (19), the limits on a float ramp
(20), the cascades' and the morph's description (22, 24), the surface (35), the q31 contract and
the refusals in the first pull request (36), the requirements' form (37), the plan's file lists
(38 to 42) and `PLAN.md`'s own disagreements (43).

## What this does to the plan

The four pull requests stand. The first grows: the designer must work from the words it stores
(C, D), the latency's definition changes (E), and the gate's image comes forward (B). The second
cannot start from section 10 as written: F, G, H and I are decided first, in the model, as 10.8
already asked of lesser questions. Section 16's list of what would stop the work missed every
major finding here but the float gain; it is rewritten with the document.
