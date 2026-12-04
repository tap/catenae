# Recursive third-bands, up and down by 3: a draft plan

**Status: a draft for the maintainer, 2026-12-04. `PLAN.md` is unchanged.** One thing is
decided: the stage is a template of its own, not part of the half-band (Q2). The draft was
audited the same day (`audit.md`, 25 findings). The errors of fact the audit found in section
2 and in Q11 are corrected below; its other findings change the exploration, the decisions and
the order of work, and are not yet folded in. C7 is closed and `iir_halfband` refuses a ratio of 3 on purpose
(`tests/compile_fail/iir_halfband_ratio.cpp`), so this is new scope ahead of C9. The plan has
an exploration that is throwaway and ends in findings, a set of decisions that are the
maintainer's, and then the implementation in three pull requests.

## 1. What is proposed

A three-path recursive stage by 3, the sibling of the two-path half-band:

    H(z) = 1/3 [A0(z^3) + z^-1 A1(z^3) + z^-2 A2(z^3)]

Each path is a cascade of allpass sections in z^3 behind a commutator (Renfors and Saramäki,
"Recursive Nth-band digital filters", Parts I and II, IEEE Trans. CAS 34(1), 1987; Valenzuela
and Constantinides 1983). It would be written `iir_up3<S, Ch, Profile, Divisor, Phase>` and
`iir_down3<...>`, with cascades by 6 and 12.

## 2. What is known

Lawson's reweighted least squares over first-order sections reaches every profile's
attenuation, once the ascending coefficients are dealt to the paths in turn (path 0, 1, 2, 0,
and so on), as the half-band's even and odd rule deals them. The smallest design that meets
A + 1 dB:

| Profile, divisor | Multiplies per decimated output | Stopband reached | Multiplies the FIR `down3` executes |
|---|---|---|---|
| economy, 1 | 7 | 72.7 dB | 41 |
| economy, 2 | 4 | 82.1 dB | 17 |
| transparent, 1 | 14 | 128.4 dB | 101 |

    pip install numpy scipy
    python3 docs/sketches/third-band/measure_designs.py   # all four profiles at 1, 2, 4 and 8

The designs are `designs.json`, made by the audit's reviewer and measured here from their
coefficients alone; `audit.md` has the whole table. The FIR's figure is 4 m + 1, the taps left
once `resample.h` trims each row to its nonzero span, with m from `detail/rational_pins.h`.
Multiplies overstate the gain: the ratchet puts the existing `iir_down2` at 2.2 to 4.4 times
fewer instructions than `down2`, not the 9.75 their multiplies suggest (audit, finding 4).

`third_band.py` and `third_band_transparent.py` are this draft's first search, kept because
the audit refers to them. They deal the coefficients in blocks and so stop one multiply short
of these: 8 at economy and 15 at transparent.

- **Every coefficient is real and in (0, 1)**, as the half-band's are, so `allpass1_path` runs
  these designs unchanged. The largest pole radius, in z^3, is 0.967 at transparent.
- **The response at the higher rate's Nyquist is 1/3 (-9.54 dB) when the coefficients are
  dealt in turn**, and 1 when the first and third paths' orders share a parity the second's
  does not: H(-1) = 1/3 [(-1)^n0 - (-1)^n1 + (-1)^n2]. Only 1/3 ± f_pass of the higher rate
  is attenuated. Below it, around 1/6, and above it, up to 1/2, nothing is (audit, finding 8).
- **At transparent and divisor 1 a joint can reach 4.34 full scales**, past the two guard
  bits the fixed-point sections have (audit, finding 2). No other design passes 3.41.
- **Only the paper's abstract has been read.** It confirms a Remez-type design for N > 2, in
  both phase variants, and that Part II covers multistage converters.

What carries over from the half-band, by reading the code:

- `detail/iir_allpass.h`: the sections and paths in all five formats.
- `iir_halfband.h`: the counts (`outputs_for`, `frames_needed`, `max_lead`) are already in
  terms of L and M. The machine needs a third path, a latch of two frames and a phase of three.
- `tools/tablegen/iir_numbers.h`: the flush and practical windows of first-order paths.
- `tools/reference/make_iir_vectors.py`: scipy's direct form of a sum of allpass paths.

What does not:

- **The design.** Gazsi's closed form is the two-path case. The near-linear half-bands are
  carried rows whose designer was never in catenae.
- **The decimator's output in fixed point.** It is a third of three joints. `output_mean2` is
  a shift, and three Q2.60 joints do not fit one `int64` sum.
- **The stopband's wording.** CAT-IIR-HALFBAND-007 promises A "from" an edge. A third-band can
  promise it only on the bands that alias onto the passband.

## 3. Exploration (throwaway, in this directory)

No library code, no change to a contract. Each item ends in a finding with its number and the
command that prints it, as `docs/fit.md` and `trial/README.md` do.

| | Question | How | Done when |
|---|---|---|---|
| E1 | Does the paper's Remez-type design reach A + 1 dB at every profile and divisor, and at how few multiplies? | The designer in Python over mpmath at 60 digits, the paper's rule for the paths' orders; the crude search as its cross-check | A table of 4 profiles by the divisors 1, 2, 4, 8: orders, coefficients, attained attenuation, largest pole radius |
| E2 | Are the optimal designs always first-order sections with coefficients in (0, 1)? | Read from E1; where not, design with second-order sections | Stated per design; if any needs `allpass2_path`, the windows' counts are re-derived |
| E3 | What survives rounding the coefficients? | E1's designs through `float` and Q0.31 coefficients, measured at 60 digits | Attained attenuation per format; transparent in `float` is the one to watch |
| E4 | What do the paths cost in headroom and residue? | A bit-exact Python model of the Q15 and Q31 sections (as `iir_numbers.h` runs them), full-scale drive, zero-input decay | Largest joint against 4 full scales; no limit cycle; the windows |
| E5 | How should a third of three joints be rounded? | The model with the exact sum over 3, round half up, against a Q0.31 multiply by 1/3 | Full-scale DC within 1 LSB or not, for each |
| E6 | What does the unattenuated band cost, and does the guard band filter cover it? | Worst alias onto (p, 1/2) of the lower rate, alone and behind each existing `guard_band` order, by SampleRateTap's rule of -A/2 | The order the rule asks for at each profile; whether it is one of the six settings |
| E7 | Is a near-linear third-band worth having? | Two allpass paths approximating delays of K - 1/3 and K - 2/3 beside a pure delay, by E1's algorithm | Orders, delay and deviation per profile, against the FIR's cost |
| E8 | Where does the stage by 3 sit in a cascade? | Multiplies per frame for by 6 and 12 with the by-3 stage at the high-rate end (third-band divisors 2 and 4, no new half-band) and at the low end (half-bands at divisors 3 and 6, which do not exist) | A table; Part II's own advice quoted |
| E9 | Is it worth it? | Multiplies and latency against `up3` and `down3` at each profile | A go or no-go for the maintainer, with the numbers |

The exploration stops and reports if E1 fails at any profile, if E3 loses transparent in
`float`, or if E4 finds a limit cycle the half-band's truncation rule does not remove.

## 4. Decisions for the maintainer

Q1 is asked before any work; the rest after the exploration, each with what it found.

| | Decision | Recommendation |
|---|---|---|
| Q1 | Is this a milestone, and where? | A row of its own after CG and before C9, since the freeze follows it |
| Q2 | Its name and shape | **Decided 2026-12-04: a template of its own.** As recommended: `iir_thirdband<S, Ch, Ratio, Profile, Divisor, Phase>` in `iir_thirdband.h`, with `iir_up3` and `iir_down3`. Not a generalised `iir_halfband`: that card is at its budget and its pins stay untouched. The half-band's refusal is reworded to name it. "Third-band" gets its glossary row |
| Q3 | How the designs are pinned | Decide after E1. Either the designer is C++ in `tools/tablegen` over `cx_math.h` with a fixed iteration count, so the tables stay the generator's output bit for bit; or it is Python in `tools/reference`, its rows committed as the near-linear ones are, re-designed by `--check` to a tolerance. The first is the repository's habit and more work |
| Q4 | Which designs exist | The four profiles at the divisors 1, 2 and 4, which serve by 3, 6 and 12 with the stage by 3 at the high-rate end; 8 if E1 shows it costs nothing |
| Q5 | The cascades | `iir_up_by` and `iir_down_by` take the factors 3, 6 and 12 beside 2 to 16, or two new names if E8 argues for it |
| Q6 | Near-linear | A later part, only if E7 shows a design worth its cost |
| Q7 | The stopband's requirement | A new one, worded on the bands 1/3 ± p / (3 d) of the higher rate, and the card stating the -9.54 dB at Nyquist as a limit a test pins (D12) |
| Q8 | The guard band filter behind it | A third-band kind beside `half_band_kind`'s, its order from E6. If the rule asks for an order outside the six settings, the linear form needs an FIR row that nothing in catenae designs today: that is its own decision |
| Q9 | The mean of three in fixed point | The exact sum over 3, round half up, through `wide_accumulator` in Q31, if E5 holds DC within 1 LSB |
| Q10 | Formats | All five in the first version, Q4.27 on Q31's words as the half-band runs it |
| Q11 | Pages | A section of `rate_within_a_family` (the page, its notebook, its C ABI section), not a page of its own. The page is at 1251 of 1600 words by `scripts/check_budgets.py` |

## 5. Implementation, in three pull requests

Each ends with the battery green on every CI leg at both levels, and its numbers recorded.

**1. The designs.** The designer (Q3), the designs keyed like the half-band's
(`nonlinear_thirdband_design<A, PassNum, PassDen, Divisor>` in `iir_tables.h`) with their
group delay at DC, deviations and windows written beside them, their fingerprints pinned
(CAT-IIR-TABLES), and `make_iir_vectors.py` extended to write their scipy reference. The method
is cited in the generator and the header; nothing is carried, so `NOTICE.md` gains no row.

**2. The stage.** `iir_thirdband.h` with its card and requirements, the section arithmetic's
mean of three (Q9), and the cascades (Q5). Its battery mirrors the half-band's nine
requirements:

- the machine against the formula on its card, the same bits for any chunking, through the
  generic harness;
- the arrival numbers, latency, tails and residue;
- the compile-fail cases (a ratio, a divisor, a factor), and `iir_halfband_ratio.cpp` reworded;
- the pins, taken from the battery's own output (`docs/contracts/conventions.md`, "Pins");
- scipy's direct form, in `float` and `double` within measured floors;
- the alias and image A down on the stated bands, and the Nyquist limit;
- saturation and headroom in Q15 and Q31, non-finite input, flush-to-zero.

The tests are an image of their own, as the half-band's are, for the M55's code and ITCM. The
guard band's third-band kind (Q8) and an all-recursive 8 to 48 kHz case in
`test_iir_composition.cpp` come here.

**3. The harness and the pages.** The ratchet's rows (`iir_up3` and `iir_down3` in `float`, Q15
and Q31, 64 stereo frames a call) and the `iir` probe set's ceilings, each number copied from
the CI run that measured it; the C ABI's rows with `capi/exports.txt`; the notebook
re-executed; the guide's section, written by a spawned Fable-model agent (D53); the umbrella
header, the glossary, `PLAN.md`'s row and `CLAUDE.md`'s paragraph.

A fourth, the near-linear variant, follows only on Q6.

## 6. What could stop it

- **The design's convergence.** The crude search already falls into poles at the bound. E1 has
  to show the Remez-type iteration is reliable at 120 dB, or the designs are not reproducible.
- **Transparent in `float`.** A pole radius of 0.97 in z^3 at 120 dB is where coefficient
  rounding and round-off show first. E3 and E4 measure it before any library code.
- **The unattenuated band.** Alone, the stage is weaker than the FIR `down3`, which attenuates
  everything above its edge. If E6 shows the guard band filter must grow to cover it, the cost
  in E9 changes.
- **The 60-line budget** on a header's card: the half-band's and the guard band filter's are
  both at 60 of 60.

## 7. Not in this plan

The four-path stage by 4, any other factor, a custom profile and a designer at run time.
