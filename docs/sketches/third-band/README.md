# Recursive third-bands, up and down by 3: the plan

**Status: explored and decided, 2026-12-04. The exploration of section 4 is run and its go
test passed (`findings.md`); the maintainer answered what it brought back
(`findings_response.md`), and `PLAN.md` now records the work as D56 and the milestone CT.**
Section 2 is what was known before the exploration; where it and `findings.md` differ,
`findings.md` is right. Everything in this directory is throwaway evidence, as
`docs/sketches/config-state/` is.

## 1. What is proposed, and what it is for

A three-path recursive stage by 3, the sibling of the two-path half-band:

    H(z) = 1/3 [A0(z^3) + z^-1 A1(z^3) + z^-2 A2(z^3)]

Each path is a cascade of allpass sections in z^3 behind a commutator (Renfors and Saramäki,
"Recursive Nth-band digital filters", Parts I and II, IEEE Trans. CAS 34(1), 1987; Milić,
*Multirate Filtering for Digital Signal Processing*, 2009, chapters V and VII). It is written
`iir_up3<S, Ch, Profile, Divisor, Phase>` and `iir_down3<...>`, in both phase variants, with
cascades by 6, 12 and 24.

It is for **cost and latency both**. The go test at the end of the exploration is that it
beats the FIR `up3` and `down3` clearly on each.

## 2. What is known

The smallest design that meets A + 1 dB at each profile and design divisor, measured from its
coefficients alone on 4,000,001 points, with the worst case of any joint for a full-scale
input (in full scales):

| Profile | d = 1 | d = 2 | d = 4 | d = 8 |
|---|---|---|---|---|
| super_economy | 6, 76.7 dB, 2.82 | 4, 87.5 dB, 2.51 | 3, 74.8 dB, 2.36 | 2, 87.4 dB, 2.00 |
| economy | 7, 72.7 dB, 3.15 | 4, 82.1 dB, 2.52 | 3, 71.7 dB, 2.36 | 2, 84.4 dB, 2.00 |
| balanced | 8, 81.3 dB, 3.41 | 4, 79.5 dB, 2.52 | 4, 110.8 dB, 2.48 | 2, 82.9 dB, 2.00 |
| transparent | 14, 128.4 dB, 4.34 | 8, 143.0 dB, 3.01 | 6, 154.0 dB, 2.69 | 4, 139.0 dB, 2.47 |

    pip install numpy==2.5.5 scipy==1.18.1                 # notebooks/requirements.txt's pins
    python3 docs/sketches/third-band/measure_designs.py    # about 4 minutes

- **The design is Lawson's reweighted least squares from one fixed start:** ascending
  coefficients dealt to the paths in turn (path 0, 1, 2, 0, and so on), as the half-band's
  even and odd rule deals them. It converged at all sixteen keys.
- **Every coefficient is real and in (0, 1)**, so `allpass1_path` runs these designs
  unchanged. The largest pole radius, in z^3, is 0.967.
- **Dealt in turn, the response at the higher rate's Nyquist is 1/3 (-9.54 dB).** Any other
  parity of the paths' orders can make it 1: H(-1) = 1/3 [(-1)^n0 - (-1)^n1 + (-1)^n2].
- **Two bands are not attenuated:** between the passband and 1/3 - f_pass (the response is
  2/3 at 1/6), and from 1/3 + f_pass to 1/2. A decimator folds both onto the lower rate's
  guard band; an interpolator leaves two images of its input's guard band, one at the output's
  Nyquist. The half-band has one such band and the FIR by 3 none.
- **The FIR `down3` executes 4 m + 1 multiplies** (41, 17 and 101 at economy 1, economy 2 and
  transparent 1), not its 6 m - 1 taps. Multiplies overstate the gain: the ratchet puts
  `iir_down2` at 2.2 to 4.4 times fewer instructions than `down2` on the M4F
  (`bench/baselines.json`), where their multiplies say 9.75.
- **The reviewer's figures, not re-run by the lead:** float32 coefficients cost under 0.5 dB
  at transparent; the float32 recursion's error is -142.3 dB; the delay at DC is 1.42 frames
  of the lower rate at economy and its stray 1.36 (the half-band's 1.20 and 1.28); the
  existing guard band orders hold -A/2 behind a decimator at divisor 1.

`third_band.py` and `third_band_transparent.py` are the first draft's search, which dealt the
coefficients in blocks and stopped one multiply short. They are kept because the audit refers
to them.

What the half-band already has that serves:

- `detail/iir_allpass.h`: the first- and second-order sections and the paths that chain them.
- `iir_halfband.h`: the arrival counts, already written in L and M.

What is new code, though it has a model beside it:

- The designer. Gazsi's closed form is the two-path case, and no near-linear designer was
  ever in catenae.
- The machine: a third path, a latch of two frames, a phase of three.
- `tools/tablegen/iir_numbers.h`: the group delay and the fixed-point windows take the
  two-path design.
- `tools/reference/make_iir_vectors.py`: its direct form is fixed at two paths.
- The fixed-point mean of three, and a third guard bit.

## 3. Decided (the maintainer, 2026-12-04)

| | Decision | Decided |
|---|---|---|
| Q1 | Where it sits | A milestone of its own, after CG and before C9: CT, "Recursive stages by 3" |
| Q2 | Its shape | A template of its own, `iir_thirdband<S, Ch, Ratio, Profile, Divisor, Phase>` in `iir_thirdband.h`, with `iir_up3` and `iir_down3`. What it shares with the half-band (`iir_phase`, the rows, the format index, the residue) moves to a header both include |
| Q3 | The designs | Generated by C++ in `tools/tablegen` over `cx_math.h`, from the fixed start and a fixed count of iterations, and bit-pinned: `iir_tables.h` stays the generator's output on every host (PLAN.md 3.3, 12). The counts are the explored designer's, kept though three transparent designs stop 1.9 to 2.8 dB short of the best (findings B3) |
| Q4 | Which designs | The four profiles at the divisors 1, 2, 4 and 8, the half-band's keys: by 3, 6, 12 and 24 |
| Q5 | The cascades | `iir_up_by` and `iir_down_by` take 3, 6, 12 and 24 beside 2 to 16, and move to a header of their own. The half-band's requirements 003 and 005 and its card's Cascades row are reworded; the existing cascades' types and pins do not change |
| Q5a | A cascade's order | The stage by 3 at the high-rate end, in every factor and both directions. It is the cheapest measured in five of the six; the interpolator by 12 goes with them, the 2.8 % by which another order led being inside what the coefficients' values move (findings B18). No half-band design is added, and `iir_halfband`'s tables and its refusal do not change |
| Q6 | Near-linear | In this milestone, as the near-linear half-band's sibling: it is not held to Q13's latency, which neither meets at divisor 1 (findings B23). At each key the cheapest design that holds A + 1 dB (B22). Its rows are committed, written by a pinned Python generator under `tools/reference` with a `--check`, as the scipy references are. What the exploration left unmeasured (its instructions, its sections in fixed point, the guard band filter's orders behind it) is measured in its pull request, which stops and reports if one fails |
| Q8 | The guard band filter | Reused with no new kind: its orders hold in both directions and in the cascades (findings B15). A stage by 3 folds two frequencies onto one, and its rule is the power sum of the two aliases at or below -A/2 |
| Q9 | The mean of three | Exact, round half up: the sum shifted down, then divided by 3 |
| Q9a | Guard bits | A third, for the whole stage: Q3.28 and Q3.59 joints at every design, kept in Q31 though Q2.60's word would hold the signal (findings B10). The section arithmetic gains the count as a parameter; the half-band's bits do not change |
| Q10 | Formats | `float` and `double` with the stage; q15, q31 and Q4.27 in the next pull request, before the freeze (D47 as last applied) |
| Q11 | The guide | A section of `rate_within_a_family`, with rows in its notebook and its C ABI section. The page is at 1251 of 1600 words |
| Q12 | `PLAN.md` | Written after the exploration, the go test passed: D56 and CT's row, 2026-12-04 |

| Q13 | "Clearly", as a number | At every profile, at most two thirds of the FIR's ratchet instructions per frame of the lower rate in `float` and in Q15 on the M4F, in both directions, and at most half its latency, which is the stage's stated latency, its delay at DC, alone. Passed (findings B19, B20) |

Following from these, and written with the stage: **Q7, the stopband's requirement.** A on
1/3 ± p / (3 d) of the higher rate, the split rule that keeps Nyquist at 1/3, and both
unattenuated bands stated on the card as a limit a test pins (D12).

## 4. The exploration (throwaway, in this directory)

No library code and no change to a contract. Its findings are numbered in `findings.md` here,
each with the command that prints it. When the milestone is recorded the findings move to
`docs/` as `docs/fit.md` did, and this directory goes. Python runs in
`notebooks/requirements.txt`'s environment.

| | Question | How | Done when |
|---|---|---|---|
| E1 | Does a designer in double over `cx_math.h` converge from the fixed start in a fixed count of iterations, to the same bits on every host? | The designer in C++ as a throwaway tool; its sixteen designs against `designs.json` and against a Python design at 60 digits; built with GCC and Clang, at -O0 and -O2, contraction off | Bit-identical output across the four builds; attenuation, pole radius, and the delay at DC and its stray at each key |
| E2 | Is every coefficient in (0, 1) at every key? | Read from E1 | Stated per design. A negative coefficient under floor truncation can stick, so one outside changes E4 |
| E3 | What survives `float`? | E1's designs with `float` coefficients, and the recursion run in float32: its error against double, and its tail | The attained attenuation and the error floor at each key |
| E4 | What do Q3.28 and Q3.59 joints cost, and do they hold? | A bit-exact model of the sections with three guard bits. Each joint's worst case as the L1 norm of its impulse response, not a drive. Round-off against the half-band's Q2.29 at the same profile. Zero-input decay | Every joint below 8 and every difference below 16; the noise the third bit costs; no limit cycle; the windows |
| E5 | What does the exact mean of three cost? | The model's sum shifted down and divided by 3, round half up; compiled for the Cortex-M4 as a division and as a reciprocal multiply | Full-scale DC exact in Q15 and Q31; the instruction count of each form, and whether the division is a library call |
| E6 | Do the guard band filter's orders hold? | Both aliases summed behind a decimator and both images ahead of an interpolator, at every key, alone and inside each cascade of E8, in both phases, by the rule of -A/2 | A table against the six settings. An order that fails comes back to the maintainer |
| E7 | Is there a near-linear third-band worth having? | Two allpass paths approximating delays of K - 1/3 and K - 2/3 beside a pure delay of K, by E1's method, in second-order sections; the parity rule of section 2 applied | At each key: the order, K, the delay's deviation against the near-linear half-band's, the joints' worst case, and the cost and latency against the linear-phase FIR. A failure comes back |
| E8 | Which order is cheapest at each factor? | A throwaway skeleton of the stage in `float` and Q15, counted by `scripts/icount.py` on the M4F, in every order of 6, 12 and 24, both directions, with Gazsi's half-bands at the divisors 3, 6 and 12 each order asks for | One order per factor and direction, with the half-band designs it adds. In the near-linear phase those designs need E7's designer too |
| E9 | Does it pass the go test? | The skeleton against `up3` and `down3` at the four profiles: instructions per frame of the lower rate, both directions, with and without the guard band filter, and the latency | The margins, against Q13 |

It stops and reports if E1's designer is not bit-stable, if E3 loses a profile in `float`, if
E4 finds a limit cycle or a joint at 8 or more, or if E9 fails.

## 5. Implementation, in six pull requests

Each ends with its battery green on every CI leg at both levels and its numbers recorded.
Each records itself: the umbrella header and the glossary's row with the header that needs
them (`scripts/check_umbrella.py`; `CLAUDE.md`), and `PLAN.md`, `CLAUDE.md` and `NOTICE.md`
with each part, as C7's parts did. `NOTICE.md`'s rows for the files this work edits
(`iir_allpass.h`, `iir_numbers.h`, `make_iir_vectors.py`) are brought up to date, and the new
header's row says its machine follows the one ported from SampleRateTap.

**1. The designer and the tables.** The designer in `tools/tablegen`; the sixteen nonlinear
designs in `iir_tables.h` with their delay at DC, strays and windows; their fingerprints
(CAT-IIR-TABLES). The generator's new group delay and
windows for three paths are written here.

**2. The stage, in `float` and `double`.** `iir_thirdband.h` with its card and requirements,
`Phase` in its signature and `near_linear` refused with a message until part 4; the shared
header (Q2); `tests/q31_traits.cpp`'s row. The battery mirrors the half-band's, in an image of
its own for the M55's code and ITCM: the machine against its card's formula, the same bits
for any chunking; arrival, latency, tails and residue; the compile-fail cases (a ratio, a
divisor, the phase), with `iir_halfband_ratio.cpp` reworded; the pins from the battery's own
output; scipy's direct form, its reference written here and not before; A on the stated bands
and the limits at 1/6 and at Nyquist; non-finite input and flush-to-zero.

**3. Fixed point.** The guard-bit count as a parameter of `detail/iir_allpass.h`; the mean of
three as a named function with its requirement; q15, q31 and Q4.27 in the battery, with
saturation, headroom judged by each joint's worst case, and the pins.

**4. Near-linear.** Its generator in `tools/reference` and the committed rows, the stage's
delay path and its ring, second-order sections at three guard bits, and the battery again in
that phase; its instructions and the guard band filter's orders behind it measured here.

**5. The cascades.** `iir_up_by` and `iir_down_by` in a header of their own, by 3, 6, 12 and
24 with the stage by 3 at the high-rate end, in both phases; the half-band's requirements 003 and 005 and its card
reworded; `iir_cascade_factor.cpp`; the chains' fingerprints; the guard band filter's card
saying it serves both stages; an all-recursive 8 to 48 kHz case in `test_iir_composition.cpp`.

**6. The harness and the pages.** The ratchet's rows (`iir_up3` and `iir_down3` in `float`,
Q15 and Q31) and a probe of the stage's own with its link-gate test, so the `iir` probe's pins
do not move; `scripts/ceilings.py` and `bench/README.md`; the C ABI's rows with
`capi/exports.txt`; `examples/rate_within_a_family.{h,cpp}`, the notebook re-executed, and the
guide's section, written by a spawned Fable-model agent (D53); CI's time limits where the new
images need them.

## 6. What could still stop it

The exploration settled the designer's bits, the cascades' order and fixed point's cost.
What is left:

- **Near-linear's unknowns** (Q6): a guard band order that fails behind it, or a second-order
  section that cycles at three guard bits, stops its pull request and comes back.
- **The generator's time.** A run takes 95 s optimised and five to eleven minutes unoptimised
  (findings B4); the check that the committed table is its output runs on every CMake leg.
- **The 60-line budget** on a header's card: the half-band's and the guard band filter's are
  both at 60 of 60, and both are reworded here.
- **CG is unfinished** (its ratchet rows, C ABI section and notebook), and this follows it.

## 7. Not in this plan

The four-path stage by 4, any other factor, a custom profile, a designer at run time, and a
new order or kind for the guard band filter.
