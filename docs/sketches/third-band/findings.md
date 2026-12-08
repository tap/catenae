# Findings of the exploration (E1 to E9)

What `README.md` section 4 asked, measured on 2026-12-04 at commit `b8b5a96`. Everything here
is throwaway evidence: no library file changed. Each finding names the command that prints its
numbers; the commands are listed once, under "The commands".

## The result

- **The go test (Q13) is passed** at every profile, in `float` and Q15 on the M4F, in both
  directions (B19, B20). The skeleton runs in 11 to 16 % of the FIR's instructions in `float`
  and 33 to 38 % in Q15, and its latency is 10 to 17 % of the FIR's. Behind the guard band
  filter it is still under two thirds of the bare FIR's instructions; the closest is economy,
  decimating, in Q15: 0.652.
- **No stop condition was met.** The designer is bit-stable (B2), no profile is lost in
  `float` (B5), no joint reaches 8 and nothing cycles (B8, B12), and the guard band filter's
  orders hold (B15).
- **The near-linear form comes back** (B22 to B24). It can be built at every key, but at
  divisor 1 its latency is 0.62 to 0.77 of the FIR's, not a half; the library's own near-linear
  half-band stands in the same relation to its FIR.
- **Five smaller things come back too**, listed under "To decide": the Q31 joint's format
  (B10), the order of the interpolator by 12 (B18), how latency is read behind a guard band
  filter (B20), the designer's distance from the best design (B3), and how the guard band's
  rule reads with two aliases (B16).

## The commands

Run from the repository's root unless a line says otherwise. `S` is any scratch directory.
GCC 13.3.0, Clang 18.1.3, arm-none-eabi-gcc 13.2.1, QEMU 8.2.2, Python 3.13 with numpy 2.5.3,
scipy 1.18.1 and mpmath 1.4.1 (numpy's pin in `notebooks/requirements.txt` is 2.5.5).

| | Command | Time here |
|---|---|---|
| [designer] | `g++ -std=c++17 -O2 -ffp-contract=off -I tools/tablegen docs/sketches/third-band/designer.cpp -o $S/designer`, then `$S/designer > designer_output.txt` and `$S/designer --json > designer_output.json` | 95 s a run |
| [e1] | in this directory, `python3 measure_e1.py` | 1 min |
| [host] | `cmake -S docs/sketches/third-band -B $S/host -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build $S/host --target host_check`, then `$S/host/host_check impulse \| python3 check_skeleton.py`, `host_check float`, `host_check q15 \| python3 check_skeleton_q15.py`, `host_check latency` | 2 min |
| [m4f] | `cmake -S docs/sketches/third-band -B $S/m4f -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/arm-cortex-m4-mps2.cmake -DCATENAE_M4_FPU=ON && cmake --build $S/m4f`; the plugin as `.github/workflows/bench.yml` builds it; then in this directory `python3 count_m4f.py $S/m4f PLUGIN.so counts_m4f.json` and `python3 analyse_counts.py` | 10 min to build, 12 s to count |
| [fixed] | in this directory, `python3 fixed_model.py`; against the library, `fixed_model_check.cpp` built as its banner says and `python3 fixed_model.py --library FILE` | 2.5 min |
| [mean3] | `cc -O2 -DMEAN3_TEST mean3.c -o $S/mean3_test && $S/mean3_test`; the Cortex-M4 loop in `mean3.c`'s banner | 1 min |
| [guard] | in this directory, `python3 guard_band.py` | 70 s |
| [near] | in this directory, `python3 near_linear.py` (measures `near_linear_designs.json`; `--design` searches again, `--probe` looks for shorter delays), and `python3 check_near_linear.py` | 21 s; 3.3 min; 42 s |

The scenarios (`scenarios.h`, `scenarios.cmake`) are written by `python3 make_scenarios.py`, and
`thirdband_designs.h` by `python3 make_designs_header.py designer_output.json designer_output.txt`.

The counting set-up was checked against the ratchet first: the repository's own bench, built
the same way, gives CI's baselines exactly (`iir_down2_f32` 3,456,867, `callmax_iir_down2_f32`
2085, `iir_up2_q15` 11,492,854, as `bench/baselines.json` has them).

## E1. The designer

**B1. It finds all sixteen designs, with the audit's counts.** [designer]
`designer.cpp` is 353 lines over `tools/tablegen/cx_math.h`: coefficients ascending and dealt to
the paths in turn, then 120 reweightings of Lawson's, each 24 damped Gauss-Newton steps with an
analytic Jacobian, on 600 points. Nothing is seeded and every count is fixed. Delay and stray
are in frames of the lower rate.

| Profile | d | n | Split | Stopband, dB | One fewer, dB | Delay at DC | Stray | Largest pole radius |
|---|---|---|---|---|---|---|---|---|
| super_economy | 1 | 6 | 2, 2, 2 | -76.73 | -59.09 | 1.314 | 0.802 | 0.9521 |
| | 2 | 4 | 2, 1, 1 | -87.49 | -56.27 | 1.045 | 0.102 | 0.8990 |
| | 4 | 3 | 1, 1, 1 | -74.84 | -69.26 | 0.856 | 0.018 | 0.8794 |
| | 8 | 2 | 1, 1, 0 | -87.44 | none | 0.666 | 0.004 | 0.7945 |
| economy | 1 | 7 | 3, 2, 2 | -72.70 | -66.95 | 1.424 | 1.355 | 0.9697 |
| | 2 | 4 | 2, 1, 1 | -82.07 | -53.02 | 1.038 | 0.132 | 0.9010 |
| | 4 | 3 | 1, 1, 1 | -71.73 | -66.14 | 0.855 | 0.024 | 0.8799 |
| | 8 | 2 | 1, 1, 0 | -84.36 | none | 0.665 | 0.005 | 0.7947 |
| balanced | 1 | 8 | 3, 3, 2 | -81.29 | -67.70 | 1.547 | 1.960 | 0.9740 |
| | 2 | 4 | 2, 1, 1 | -79.55 | -51.51 | 1.034 | 0.149 | 0.9021 |
| | 4 | 4 | 2, 1, 1 | -110.84 | -70.29 | 1.061 | 0.034 | 0.8943 |
| | 8 | 2 | 1, 1, 0 | -82.94 | none | 0.665 | 0.005 | 0.7948 |
| transparent | 1 | 14 | 5, 5, 4 | -126.09 | -116.12 | 2.459 | 4.179 | 0.9891 |
| | 2 | 8 | 3, 3, 2 | -140.19 | -103.19 | 1.822 | 0.291 | 0.9564 |
| | 4 | 6 | 2, 2, 2 | -152.10 | -114.02 | 1.465 | 0.051 | 0.9327 |
| | 8 | 4 | 2, 1, 1 | -138.98 | -87.18 | 1.067 | 0.009 | 0.8925 |

Economy at divisor 4 clears its bar (-71 dB) by 0.73 dB and balanced at divisor 4 misses it
with three coefficients by 0.71 dB: both are margins a change of method could move.

**B2. Its output is the same bits on every build tried, with contraction off.** [designer]
The whole output (every coefficient, stopband, delay and stray in hexadecimal) has one SHA-256,
`720228e4...7570`, from GCC 13 and Clang 18 at -O0 and at -O2 and Clang at -O3 -march=native, all with
`-ffp-contract=off`, and from GCC at -O2 with contraction left at its default (x86-64 without
`-march` has no fused multiply-add to contract to). GCC 13 for AArch64 at -O2 with `-ffp-contract=off`, run under `qemu-aarch64`, gives the same hash.
With contraction allowed and a fused multiply-add available (GCC at -O3 -march=native, and
GCC for AArch64 at -O2, neither with `-ffp-contract=off`) 97 of 98 lines differ, in the low bits: the same counts and the same
decibels to 0.01, coefficients equal to about ten digits. So the generator must be built with
contraction off, as `catenae_tablegen` already is (`tests/CMakeLists.txt:399`).

**B3. It stops short of the best design at three keys, by 1.9 to 2.8 dB; the counts do not
change.** [e1] At transparent, divisors 1, 2 and 4, the audit's designs (scipy, random
restarts, in `designs.json`) reach -128.42, -142.95 and -153.98 dB where the designer's reach
-126.09, -140.19 and -152.10. At the other thirteen keys the two agree to 0.01 dB. More
reweightings would close the gap; the fixed counts are part of what is pinned.
The plan's design at 60 digits was not made: Lawson's iteration in mpmath was too slow to run
here. What was done instead: each design's stopband peak evaluated again at 60 digits agrees
with double's to 0.01 dB at every key, -152.10 dB included, so double's evaluation is not what
limits the designer.

**B4. One run costs 95 s at -O2.** [designer] A CTest check that the committed table is the
generator's output would take that long on a host like this one, and far longer unoptimised
(the -O0 builds took between five and eleven minutes each here, beside other work).

## E2. The coefficients' range

**B4b. Every coefficient is inside (0, 1) at every key.** [designer] The smallest is 0.00894
and the largest 0.96760, both at transparent, divisor 1. E4's truncation analysis needs no
negative case.

## E3. What survives `float`

**B5. No profile is lost.** [e1] With each coefficient rounded to `float` the stopband does
not move at the second decimal at the twelve keys of the 70 dB profiles, and at transparent it
moves by 0.03, 0.27, 0.53 and 0.07 dB at the divisors 1, 2, 4 and 8 (the worst -151.57 from
-152.10, against a bar of -121). Rounded to Q0.31 it does not move at the second decimal at any
key.

**B6. The recursion in `float` stays 139 dB or more below full scale of the one in `double`.**
[host], `host_check float`. The skeleton's `float` stage against its `double` stage, 60,000
frames, full-scale noise and a -1 dB tone in the passband, both directions, all sixteen
designs: the rms difference is between -158.0 and -139.0 dB re full scale and the peak
difference at most -122.5 dB (transparent, divisor 1, interpolating, noise).

**B7. The tails.** [e1] By the table generator's own rule (`iir_numbers.h`,
`floating_flush_frames`) the `float` flush window is 257 to 2235 path frames at the 70 dB
profiles and 5351 at transparent, divisor 1. The impulse response run in `float` is 120 dB down
after 62 to 476 frames of the higher rate at the 70 dB profiles and 1076 at transparent,
divisor 1.

## E4. Fixed point with three guard bits

The model (`fixed_model.py`) was written by a reviewer and checked two ways. At two guard bits
it is the library's half-band bit for bit: 130,080 lines of `iir_down2` and `iir_up2` output in
Q15 and Q31, 0 differ, and eight deliberate mutants of the model each differ in thousands. At
three guard bits it is the skeleton's Q15 bit for bit, the two written apart: 1000 outputs
decimating and 3000 interpolating at transparent, divisor 1, full-scale noise, 0 differ
([host], `check_skeleton_q15.py`).

**B8. Every joint is below 8 and every difference below 16.** [fixed] As L1 norms of the
impulse response to each node, in full scales, with Q0.31 coefficients. The model's table is of
`designs.json`'s designs; the designer's own differ in the third decimal and are the figures
here.

| Profile | d = 1 | d = 2 | d = 4 | d = 8 |
|---|---|---|---|---|
| super_economy | 2.817, 3.841 | 2.505, 3.530 | 2.360, 3.360 | 2.003, 3.003 |
| economy | 3.151, 4.123 | 2.515, 3.540 | 2.362, 3.362 | 2.004, 3.004 |
| balanced | 3.411, 4.270 | 2.521, 3.546 | 2.480, 3.505 | 2.004, 3.004 |
| transparent | 4.341, 5.866 | 3.013, 3.967 | 2.693, 3.685 | 2.471, 3.496 |

Each cell is the largest joint, then the largest difference. The library's half-bands, measured
the same way, reach 3.710 and 5.224.

**B9. In Q15 two guard bits wrap at transparent, divisor 1, and nowhere else; three never
wrap.** [fixed] Driven by rails in the worst node's pattern, both polarities, both machines:
Q2.29 stores a true 4.337 as -3.663 (`designs.json`'s design). At Q3.28 there are 0 wraps at every design.

**B10. In Q31 the third bit is not needed to hold the signal.** [fixed], and
`include/catenae/detail/iir_allpass.h:148`. A Q2.60 joint is an `int64`, which holds 8 full
scales, not 4: the header keeps the top bit for the difference. At transparent, divisor 1, the
joint (4.34) is past the header's stated bound of 4 but inside the word, and the difference
(5.87) is inside it too: 0 wraps at Q2.60 in every run. Q3.59, which Q9a chose, holds with the
header's invariant intact (joints below 8, differences below 16) and costs one bit. See "To
decide".

**B11. The third bit costs 6.02 dB at the joints and nothing at the output.** [fixed] The
joints' round-off rises by 5.98 to 6.06 dB on full-scale noise. The output's error against a
double run is unchanged to 0.000 dB, -101.1 dB in Q15 and -197.4 dB in Q31, being the output's
own rounding. The worst joints sit 62 dB (Q15) and 153 dB (Q31) under it.

**B12. Nothing cycles, and the window method carries over.** [fixed] From the states after
both adversarial drives and after rail noise in three phases, at two and three guard bits: 0
limit cycles, 0 stuck values, 0 runs longer than the window; the least slack is 2 frames. The
method of `iir_numbers.h` (`first_order_decay`) reproduces `iir_tables.h`'s `flush_path` at 16
of 16 half-bands and needs no change for a third bit, its starting values being the word's. For
three paths the window is the longest path's 1 plus its sections' decays: p path frames
interpolating, 3(p + 1) input frames decimating. The longest is transparent, divisor 1: 732
path frames in Q15, 1501 in Q31 (`designs.json`'s design). Full-scale DC of either sign settles to exactly the level.

**B13. `iir_allpass.h` changes only in its input and output shifts.** [fixed] `allpass1` has
no shift that belongs to the joint's format, and its bounds come from the word. The input
becomes a shift by 13 (Q15) and 28 (Q31). Not examined: `allpass2` at three guard bits, which
the near-linear form would use, and Q4.27 on its own (it runs Q31's words).

## E5. The exact mean of three

**B14. It is exact, and one form compiles the same at every level.** [mean3]
`t = (j0 + j1 + j2 + 3 2^(k-1)) >> k`, then the floor of `t / 3`, then the saturation, with k
13 in Q15 and 28 in Q31; in Q31 each joint is split at bit k so the sum fits. Against exact
rational rounding, 20,003,375 triples a form (ties and rails among them): 0 differ. Full-scale
DC through the decimator is exact in both formats.

Instructions a call on the Cortex-M4 at -Os, then -O2:

| Form | Q15 | Q31 |
|---|---|---|
| `output_mean2`, for scale | 17, 17 | 33, 33 |
| `/ 3` on 32 bits | 23, 24 | 42, 44 |
| multiply by 0x55555556, high word | 23, 23 | 43, 45 |
| `/ 3` on 64 bits | | 39, 47 |

The 64-bit division is a call to `__aeabi_uldivmod` at -Os, which is the bare-metal legs'
level, as the audit's finding 15 expected. The 32-bit division is a `udiv` at -Os and a
multiply at -O2. The reciprocal multiply has no division at any level and costs 6 instructions
over the mean of two in Q15 and 10 to 12 in Q31. Cycle counts were not measured.

## E6. The guard band filter

`guard_band.py` was written by a reviewer. Its checks: it reproduces the battery's eight pinned
levels (`tests/test_guard_band_quality.cpp`) to 0.01 dB and the card's orders, its Chebyshev II
designs are `iir_tables.h`'s six to 1.8e-15, and its model of a chain agrees with a run in the
time domain to 8.9e-07 dB over 482 tones.

**B15. The existing orders hold, in both directions, alone and in every cascade.** [guard]
The rule is the battery's (`worst_guard_band_alias`): the worst alias from the guard band, re
the tone that aliases, at or below -A/2. A half-band folds one frequency onto each output
frequency; a stage by 3 folds two, so beside each tone's alias the table gives the power sum of
the two. Margins to -A/2, in dB:

| | super_economy, order 5 | economy, 7 | balanced, 7 | transparent, 7 |
|---|---|---|---|---|
| The stage by 3 alone, each tone's alias | 5.53 | 12.85 | 15.38 | 10.91 |
| The same, the two aliases' power sum | 2.58 | 9.86 | 12.37 | 7.90 |
| Cascades with the stage by 3 last, power sum | 2.58 | 9.84 to 9.86 | 12.35 to 12.37 | 7.90 |
| Cascades with a half-band last, power sum | 5.08 to 5.10 | 8.42 to 8.46 | 5.22 to 5.23 | 1.59 |
| The library's own cascades by 2 | 5.09 to 5.11 | 8.44 to 8.47 | 5.22 to 5.23 | 1.59 |

The lowest-rate stage sets the level; the stages above it move the sum by at most 0.15 dB. An
interpolating chain has the same numbers, its images being the decimator's aliases. The
near-linear orders (7, 7, 7, 11) were measured behind the nonlinear stage only, where they hold
with more margin.

**B16. Read as amplitudes that meet in phase, super_economy's order 5 misses by 0.43 dB.**
[guard] The plain sum of the two aliases is -34.57 dB against -35 where the stage by 3 is
alone, and -33.04 to -32.38 dB where it is last in a cascade. Order 7 holds this reading, and
no other cell fails it. The battery's rule is each tone's, and by it nothing fails; which
reading a stage that folds two frequencies answers to is not written anywhere yet.

**B17. Two limits for the card.** [guard] With no guard band filter the worst alias from the
guard band is -3.52 dB (the band about 1/6) and -9.54 dB (at Nyquist), -2.55 dB together; the
half-band's is -3.01 dB. And on a passband frequency the two folds of one stage each meet A,
but their power sum is 3 dB higher: -69.69 dB at economy, divisor 1, where each is -72.70. In
a cascade the sum of every stage's folds reaches -67.48 dB at economy (by 24, the order 2322);
the library's own by 16 at balanced is -68.72. The library's bar is each tone's
(`iir_halfband.h:65`), and each tone's alias is at or below -A in every order.

## E8. The cheapest order

The skeleton (`thirdband_skeleton.h`) is a stage on catenae's contract over the half-band's own
kernel (`detail::allpass1_path`), in `float`, `double` and Q15 at Q3.28. Its impulse responses
are the formula's to 2e-16 ([host], `check_skeleton.py`). A count is ratchet instructions for
32 stereo frames of the scenario's lowest rate, the mean of 200 calls; a frame's is that over 32.

**B18. The stage by 3 at the high-rate end is cheapest in five of the six; the interpolator by
12 is too close to call.** [m4f] An order is written from the high-rate end. Instructions a
frame of the lowest rate, summed over the four profiles:

| | Order | `float` | Q15 | Sum | Over the cheapest | Half-band designs it adds |
|---|---|---|---|---|---|---|
| down by 6 | **32** | 1062.3 | 2761.2 | 3823.5 | | none |
| | 23 | 1168.4 | 2848.9 | 4017.4 | 5.1 % | divisor 3 |
| down by 12 | **322** | 2151.3 | 5143.1 | 7294.3 | | none |
| | 232 | 2305.0 | 5266.3 | 7571.3 | 3.8 % | 6 |
| | 223 | 2344.6 | 5409.5 | 7754.1 | 6.3 % | 6, 3 |
| down by 24 | **3222** | 4072.5 | 9322.9 | 13395.4 | | none |
| | 2322 | 4659.5 | 10007.8 | 14667.3 | 9.5 % | 12 |
| | 2232 | 4630.1 | 9926.0 | 14556.1 | 8.7 % | 12, 6 |
| | 2223 | 4648.7 | 10260.9 | 14909.5 | 11.3 % | 12, 6, 3 |
| up by 6 | **32** | 657.6 | 2449.9 | 3107.4 | | none |
| | 23 | 718.6 | 2568.4 | 3287.0 | 5.8 % | 3 |
| up by 12 | 322 | 1182.8 | 4608.4 | 5791.2 | 2.8 % | none |
| | **232** | 1188.3 | 4447.0 | 5635.3 | | 6 |
| | 223 | 1288.6 | 4500.3 | 5788.9 | 2.7 % | 6, 3 |
| up by 24 | **3222** | 1944.3 | 7556.8 | 9501.1 | | none |
| | 2322 | 2144.4 | 7915.4 | 10059.8 | 5.9 % | 12 |
| | 2232 | 2151.8 | 7936.9 | 10088.7 | 6.2 % | 12, 6 |
| | 2223 | 2265.0 | 8005.1 | 10270.0 | 8.1 % | 12, 6, 3 |

Three things qualify the table.

- A half-band at a divisor the library has no design for (3, 6, 12) was stood in for by a
  library design of the same coefficient count (`make_scenarios.py`); the counts those divisors
  need are Gazsi's, 2, 1 and 1 at the 70 dB profiles and 3, 3 and 2 at transparent.
- In Q15 the count moves with the coefficients' values, not only their number: the compiler
  turns some constant multiplies into shifts and adds. The same structure (interpolating by 6, order
  32, four coefficients and four) costs 510.6, 598.5 and 508.6 instructions a frame at
  super_economy, economy and balanced, a spread of 18 %; in `float` all three cost 135.8. A
  margin of 3 % in Q15 is inside that.
- By multiplies alone the orders are nearly level (by 12: 104, 96 and 98 over the four
  profiles). What separates them is the work a stage does per frame at its rate besides
  multiplying, and that favours the fewest coefficients at the highest rate.

With the stage by 3 at the high-rate end everywhere, no half-band design is added and
`iir_halfband`'s tables and its refusal stay as they are. By the rule as Q5a words it, the
interpolator by 12 would be 232, on a 2.8 % margin that `float` alone reverses (322 is cheaper
there by 0.5 %), and it would add a half-band at divisor 6. See "To decide".

## E9. The go test

**B19. Instructions: passed at every profile, format and direction.** [m4f] The skeleton at
divisor 1 against the library's `down3` and `up3`, instructions a stereo frame of the lower
rate, and the skeleton's share of the FIR's. "Guard" is the skeleton with the nonlinear guard
band filter behind it (ahead of it, interpolating), against the FIR with none. The bar is
0.667.

| Profile | | | FIR | Skeleton | With guard | Share | Share with guard |
|---|---|---|---|---|---|---|---|
| super_economy | down | `float` | 691.3 | 96.8 | 164.8 | 0.140 | 0.238 |
| | | Q15 | 677.6 | 251.8 | 407.9 | 0.372 | 0.602 |
| | up | `float` | 565.2 | 63.8 | 125.3 | 0.113 | 0.222 |
| | | Q15 | 709.6 | 234.8 | 384.9 | 0.331 | 0.542 |
| economy | down | `float` | 736.3 | 112.0 | 201.2 | 0.152 | 0.273 |
| | | Q15 | 759.9 | 277.8 | 495.3 | 0.366 | 0.652 |
| | up | `float` | 667.9 | 72.9 | 154.3 | 0.109 | 0.231 |
| | | Q15 | 765.9 | 260.2 | 472.5 | 0.340 | 0.617 |
| balanced | down | `float` | 801.3 | 124.1 | 212.3 | 0.155 | 0.265 |
| | | Q15 | 841.5 | 304.2 | 511.6 | 0.361 | 0.608 |
| | up | `float` | 732.2 | 85.1 | 163.5 | 0.116 | 0.223 |
| | | Q15 | 849.0 | 291.3 | 486.6 | 0.343 | 0.573 |
| transparent | down | `float` | 1279.0 | 190.7 | 283.2 | 0.149 | 0.221 |
| | | Q15 | 1224.0 | 462.1 | 676.2 | 0.378 | 0.552 |
| | up | `float` | 1209.8 | 156.2 | 235.5 | 0.129 | 0.195 |
| | | Q15 | 1198.8 | 439.9 | 633.1 | 0.367 | 0.528 |

By the worst call instead of the mean the largest share with the guard band filter is 0.659,
at the same cell. The comparison with a guard band is the hard one: the FIR is counted bare,
though its own transition band aliases too and its linear guard band filter was not added.

The skeleton is not tuned. Its Q15 costs 2.4 to 3.7 times its `float`, its sections being
64-bit products.

**B20. Latency: passed as the stage states it; behind the guard band filter the worst delay
in the passband is over half the bare FIR's.** [host], `host_check latency`. Frames of the
lower rate; the same in both directions. A recursive stage's latency is its delay at DC, and
its deviation is how far the delay departs from that over the passband.

| Profile | FIR | Half of it | Skeleton at DC | Its worst in the passband | With the guard band, at DC | With the guard band, worst | FIR with its linear guard band |
|---|---|---|---|---|---|---|---|
| super_economy | 7.667 | 3.833 | 1.314 | 2.116 | 1.803 | 4.449 | 26.167 |
| economy | 9.667 | 4.833 | 1.424 | 2.779 | 1.959 | 7.822 | 34.167 |
| balanced | 11.667 | 5.833 | 1.547 | 3.507 | 1.986 | 9.365 | 40.167 |
| transparent | 24.667 | 12.333 | 2.459 | 6.638 | 2.840 | 13.775 | 75.167 |

The stage alone passes on either reading. Behind the Chebyshev II the latency at DC passes,
and the worst delay does not: 4.4 to 13.8 frames against 3.8 to 12.3. That worst is a bound,
the two filters' deviations added as if they peaked at one frequency. Like for like (each with the guard band filter of its form)
the recursive pair's worst is 17 to 23 % of the FIR pair's. Q13 says "its latency"; the reading
taken here is the stated one, the delay at DC of the stage alone. See "To decide".

## E7. The near-linear form

`near_linear.py` was written by a reviewer. Its checks: on the two-path case its designer gives
the library's sixteen near-linear half-bands again (the same order and delay at 16 of 16, the
stopband within 0.005 dB, coefficients within 9.1e-6), and its sixteen third-bands and their
sixteen flatter alternatives were measured again by code written apart from it
(`check_near_linear.py`): the stopband agrees to 0.0001 dB and the deviation to six digits.

**B22. A near-linear stage by 3 exists at every key, and is stable.** [near]
`H(z) = 1/3 [z^-3K + z^-1 A1(z^3) + z^-2 A2(z^3)]`, each allpass in second-order sections. The
cheapest design that holds A + 1 dB, the fewest multiplies and then the smallest delay K:

| Profile | d | Orders | K | Stopband, dB | Deviation, frames of the lower rate | Pole radius | Largest joint |
|---|---|---|---|---|---|---|---|
| super_economy | 1 | 5, 4 | 5 | -72.97 | 0.0156 | 0.790 | 2.67 |
| | 2 | 2, 2 | 2 | -77.70 | 0.0058 | 0.639 | 2.28 |
| | 4 | 2, 1 | 2 | -71.69 | 0.0080 | 0.506 | 2.01 |
| | 8 | 1, 1 | 1 | -87.44 | 0.0029 | 0.501 | 2.00 |
| economy | 1 | 6, 6 | 6 | -71.81 | 0.0218 | 0.846 | 2.87 |
| | 2 | 2, 2 | 2 | -72.30 | 0.0095 | 0.644 | 2.29 |
| | 4 | 2, 2 | 2 | -103.40 | 0.0005 | 0.624 | 2.25 |
| | 8 | 1, 1 | 1 | -84.36 | 0.0036 | 0.502 | 2.00 |
| balanced | 1 | 8, 7 | 8 | -75.44 | 0.0218 | 0.869 | 2.97 |
| | 2 | 3, 2 | 3 | -73.82 | 0.0077 | 0.648 | 2.30 |
| | 4 | 2, 2 | 2 | -101.02 | 0.0007 | 0.625 | 2.25 |
| | 8 | 1, 1 | 1 | -82.94 | 0.0041 | 0.502 | 2.00 |
| transparent | 1 | 19, 18 | 19 | -121.89 | 0.0004 | 0.924 | 3.54 |
| | 2 | 5, 5 | 5 | -129.49 | 0.00005 | 0.765 | 2.59 |
| | 4 | 3, 3 | 3 | -132.56 | 0.00003 | 0.684 | 2.38 |
| | 8 | 2, 2 | 2 | -129.15 | 0.00005 | 0.620 | 2.24 |

Where an order is one less than K the path carries a pure delay beside its sections, which
costs no multiply. In every design the three paths have one parity, so `|H|` is 1/3 at Nyquist
and 2/3 at 1/6, as the nonlinear form's; the parity that passes Nyquist whole is never the
cheapest. One multiply fewer fails at every key that has more than two. Its joints stay below 4,
the largest difference 5.09.

**B23. It is the near-linear half-band's sibling: as far from its FIR as that one is.** [near],
and [host], `host_check latency`. Latency is K frames of the lower rate, exact but for the
deviation. Multiplies are counted, not instructions: no skeleton of this form was built.

| Profile, d = 1 | Multiplies, of the FIR's | Latency, of the FIR's | The library's near-linear half-band's latency, of its FIR's |
|---|---|---|---|
| super_economy | 9 of 33 | 5 of 7.667: 0.65 | 5 of 7.5: 0.67 |
| economy | 12 of 41 | 6 of 9.667: 0.62 | 7 of 9.5: 0.74 |
| balanced | 15 of 49 | 8 of 11.667: 0.69 | 8 of 11.5: 0.70 |
| transparent | 37 of 101 | 19 of 24.667: 0.77 | 19 of 24.5: 0.78 |

Held to Q13's half of the FIR's latency it fails at divisor 1 at every profile, as the library's
own near-linear half-band would against `down2`. A shorter delay was looked for and not found:
stable designs of the same or two more orders at one frame less fall short of A + 1 by 1.2 to
34 dB, in a local search that proves nothing. Against the FIR at the same divisor, the latency is under half at
divisor 8 at every profile and at transparent 4, and nowhere else.

**B24. Its delay is flat to 0.022 frames, which is 1.2 to 29 times the half-band's.** [near]
In frames of the lower rate the cheapest designs deviate by 0.00003 to 0.0218, against the
library's near-linear half-band's 0.00003 to 0.0134 at the same keys; the ratio is 1.18 to 2.5
at thirteen keys and 5.5, 9.7 and 29 at balanced 2, economy 2 and super_economy 4, where the
cheapest design has little to spare. A design that deviates no more than the half-band costs 1
to 3 multiplies more and one frame more of delay (two at economy 1 and 2).

Not examined for this form: instructions, `float`, fixed point in second-order sections (their
windows and limit cycles), and the guard band filter's near-linear orders behind it.

## To decide

Each with what the measurements suggest; none is settled here.

1. **Q31's joints (B10).** Q9a chose Q3.59. The measurements show Q2.60 would hold the signal
   too, at the price of rewording the header's invariant for one design. Suggested: keep
   Q3.59, so the stage has one rule (three guard bits) and the invariant stands; its cost is
   6 dB at a joint 150 dB under the output's rounding.
2. **The interpolator by 12 (B18).** By Q5a's rule to the letter it is 232, on 2.8 %, and it
   adds a half-band design at divisor 6. Suggested: 322, the stage by 3 at the high-rate end as
   in the other five, since the margin is inside what the constants' values move and `float`
   alone prefers 322. Then `iir_halfband` and its tables do not change at all.
3. **Latency behind a guard band filter (B20).** The test is passed as the stage states its
   latency. Whether the worst delay in the passband with the guard band filter was meant is
   the maintainer's to say; if it was, the pair fails against the bare FIR at every profile and
   passes against the FIR with its own guard band filter.
4. **The designer's fixed counts (B3, B4).** As they are, three transparent designs are 1.9 to
   2.8 dB short of the best with the same coefficient counts, and a run takes 95 s optimised.
   More reweightings buy the decibels and cost time in the check that the table is the
   generator's output.
5. **The guard band's rule for a stage that folds two frequencies (B15, B16).** By each tone's
   alias, the battery's rule, the orders hold. By the power sum they hold. By amplitudes in
   phase super_economy would need order 7, which Q8 (no new kind) does not provide for.
6. **The near-linear form (B22 to B24).** Q6 said a failure comes back, and no bar was set for
   it. It can be built at every key. It does not meet Q13's latency at divisor 1 (0.62 to 0.77
   of the FIR's against a half), and neither does the near-linear half-band the library has.
   What it would give is `iir_phase::near_linear` for the cascades by 6, 12 and 24, at 27 to
   37 % of the FIR's multiplies and a delay flat to 0.022 frames. Three ways on: take it on
   those terms, as the half-band's sibling; ask first for what was not measured (its
   instructions, its fixed point, its guard band orders); or leave `near_linear` refused for a
   stage by 3. The measurements do not choose between them.

## Not done

- The design at 60 digits (B3), and the designer under MSVC or on a host that is not x86-64 or
  AArch64.
- The counts on the M33 and the M55, and in Q31: the skeleton has no Q31, and the ratchet's
  other keys were not built.
- Nonlinear half-band designs at the divisors 3, 6 and 12 in the counts (stood in for, B18);
  `near_linear.py` designs the near-linear ones. The cascades' counts in the near-linear phase,
  and everything B24's last paragraph lists.
- The second-order section at three guard bits and Q4.27 on its own (B13).
- The skeleton's tails and residue, which are placeholders; B7 and B12 give the numbers they
  would hold.
- Cycle counts of the two ways to divide by 3 (B14).

## After the exploration: what Q6 left to the near-linear pull request

Added on 2026-12-05 with CT's fourth part, at the commit that brings it. These are measurements
of the library's own stage (`include/catenae/iir_thirdband.h`), not of the skeleton, and the
battery repeats all but the first on every leg.

**B25. Instructions: the near-linear stage by 3 stands to its FIR as the near-linear half-band
stands to its own, and in Q15 at transparent both cost more than their FIR.** [m4f], with
`python3 make_scenarios.py` adding the `lib_` scenarios, their targets alone built, then
`python3 count_m4f.py $S/m4f PLUGIN.so counts_library_m4f.json` and
`python3 analyse_library_counts.py`. Each cell is instructions a stereo frame of the lower rate
and its share of the FIR's in the same row:

| Format | Profile | | FIR by 3 | Skeleton | Nonlinear | Near-linear | FIR by 2 | Near-linear half-band |
|---|---|---|---|---|---|---|---|---|
| f32 | super_economy | down | 691.3 | 96.8 | 101.5: 0.147 | 163.7: 0.237 | 406.7 | 98.3: 0.242 |
| f32 | super_economy | up | 565.2 | 63.8 | 64.3: 0.114 | 124.4: 0.220 | 350.0 | 63.2: 0.181 |
| f32 | economy | down | 736.3 | 112.0 | 110.5: 0.150 | 189.8: 0.258 | 430.7 | 117.6: 0.273 |
| f32 | economy | up | 667.9 | 72.9 | 73.5: 0.110 | 150.6: 0.225 | 408.8 | 82.5: 0.202 |
| f32 | balanced | down | 801.3 | 124.1 | 144.9: 0.181 | 235.5: 0.294 | 463.4 | 125.6: 0.271 |
| f32 | balanced | up | 732.2 | 85.1 | 85.7: 0.117 | 201.0: 0.275 | 441.1 | 90.5: 0.205 |
| f32 | transparent | down | 1279.0 | 190.7 | 194.5: 0.152 | 500.7: 0.391 | 703.1 | 284.0: 0.404 |
| f32 | transparent | up | 1209.8 | 156.2 | 156.5: 0.129 | 459.4: 0.380 | 680.6 | 232.1: 0.341 |
| q15 | super_economy | down | 677.6 | 251.8 | 255.6: 0.377 | 511.7: 0.755 | 400.3 | 266.3: 0.665 |
| q15 | super_economy | up | 709.6 | 234.8 | 250.7: 0.353 | 436.6: 0.615 | 433.4 | 224.7: 0.519 |
| q15 | economy | down | 759.9 | 277.8 | 273.8: 0.360 | 567.8: 0.747 | 428.8 | 354.3: 0.826 |
| q15 | economy | up | 765.9 | 260.2 | 273.8: 0.358 | 530.9: 0.693 | 456.7 | 310.1: 0.679 |
| q15 | balanced | down | 841.5 | 304.2 | 301.2: 0.358 | 675.9: 0.803 | 470.0 | 399.6: 0.850 |
| q15 | balanced | up | 849.0 | 291.3 | 298.8: 0.352 | 637.9: 0.751 | 498.8 | 356.3: 0.714 |
| q15 | transparent | down | 1224.0 | 462.1 | 471.7: 0.385 | 1402.7: 1.146 | 664.6 | 731.9: 1.101 |
| q15 | transparent | up | 1198.8 | 439.9 | 453.9: 0.379 | 1352.5: 1.128 | 659.5 | 715.9: 1.085 |

In `float` the near-linear stage by 3 runs in 0.22 to 0.39 of the FIR's instructions (the
half-band: 0.18 to 0.40). In Q15 it runs in 0.62 to 0.80 at the 70 dB profiles and 1.13 to 1.15
at transparent (the half-band: 0.52 to 0.85, and 1.09 to 1.10): a second-order section is two
32 by 32 multiplies into 64 bits against the FIR's 16-bit taps, and transparent's design has 37
of them a decimated frame. No bar was set for it (Q6); by Q13's two thirds, which it is not held
to, it passes in `float` everywhere and fails in Q15 everywhere but super_economy interpolating.

The same counts found a fault in the stage as its second part wrote it: the nonlinear
interpolator named its path by a loop variable, so its sections were not unrolled, and it ran
298 to 443 instructions a frame in `float` where the skeleton runs 64 to 156. The path is a
template argument now; the nonlinear column is the stage after that, within 7 % of the skeleton
but for balanced decimating in `float` (145 against 124), and no pin moved.

**B26. Fixed point: no second-order section cycles, and no joint reaches 4 full scales.**
`ctest --test-dir build -R catenae_tests_iir_thirdband`, its "[ measured ]" lines of
`iir_thirdband_saturation`. After every drive of the battery each joint is exactly zero inside
the stage's tail in Q15, Q31 and Q4.27, at the sixteen designs in both directions (least slack
36 frames in Q15, 66 in Q31). Each joint driven to its own worst case reaches 2.668, 2.870,
2.969 and 3.544 full scales (super_economy to transparent), below the nonlinear stage's 4.341.
In Q31 the stage is the card's formula in double over its coefficients as Q2.30 holds them to
-199 dB RMS re full scale; against the design's own coefficients transparent at divisor 1 shows
their rounding, -186.5 dB, the one design that does.

In floating point under flush-to-zero the stage at transparent and divisor 1 is left in a
zero-input cycle of about 3.4 of the format's smallest normals in `float`, as the near-linear
half-band is at the same key; the card states it within 8. Without flush-to-zero every design
is left with 1 to 8 of the smallest subnormals.

**B27. The guard band filter's orders hold behind it.** The same command, the line of
`iir_thirdband_quality.TheGuardBandFiltersOrdersHoldBehindTheStageBy3`. By the rule Q8 chose,
the power sum of the two folds at or below -A/2, behind the near-linear stage at the near-linear
orders (7, 7, 7 and 11): -38.85, -37.27, -37.95 and -64.25 dB, margins of 3.85, 2.27, 2.95 and
4.25 dB. Behind the nonlinear stage at the nonlinear orders (5, 7, 7 and 7): -37.58, -44.86,
-47.37 and -68.15 dB. By the reading Q8 set aside, the two as amplitudes that meet in phase,
which the same line prints, the near-linear stage would miss at economy and at balanced by 0.74
and 0.06 dB (-34.26 and -34.94), as the nonlinear one misses at super_economy by 0.43 (B16).

## After the exploration: the cascades

Added on 2026-12-05 with CT's fifth part. Both are of the library's own cascades
(`include/catenae/iir_cascade.h`), printed by `ctest --test-dir build -R catenae_tests_iir_cascade`
in its "[ measured ]" lines, and both are stated on the card as limits.

**B28. A near-linear round trip with a stage by 3 cancels a passband tone to -58.3 dB at worst,
where the half-bands' own cascades hold -60.** `iir_cascade.ANearLinearRoundTripCancelsToItsDesignsDeviation`:
a tone down by the factor and up again, less the tone delayed by the two cascades' whole
latency, in dB re the tone, the worst of five tones to 0.99 of the passband's edge:

| | by 3 | by 6 | by 12 | by 24 |
|---|---|---|---|---|
| super_economy | -64.8 | -63.5 | -58.3 | -65.6 |
| economy | -61.5 | -59.0 | -70.1 | -71.9 |
| balanced | -64.1 | -63.3 | -70.4 | -69.4 |
| transparent | -111.0 | -114.8 | -115.1 | -117.2 |

The half-bands' cascades by 2 to 16 measure -64.5, -70.0, -68.6 and -114.8 dB
(`ctest --test-dir build -R iir_quality.RoundTripCancelsToTheProfilesThreshold`) against
thresholds of -60 and -100 carried from SampleRateTap. Two cells miss -60: super_economy by 12,
whose stage by 3 is the design at divisor 4, and economy by 6, at divisor 2. The rows are the
cheapest that hold A + 1 dB (Q6, B22), and that rule sets no bar on the delay's deviation; one
would be a change to the generator's rule and would move rows.

Corrected on 2026-12-05 after the review of the pull request. Five tones miss the worst of the
passband: over 200 tones to the edge, the edge among them, the same test measures

| | by 3 | by 6 | by 12 | by 24 |
|---|---|---|---|---|
| super_economy | -61.03 | -61.70 | -55.69 | -60.73 |
| economy | -61.22 | -58.64 | -69.33 | -64.81 |
| balanced | -63.44 | -59.36 | -66.42 | -62.49 |
| transparent | -110.66 | -110.81 | -109.15 | -106.67 |

all but two at the edge itself, and the half-bands' own cascades -60.98 at the 70 dB profiles and
-107.10 at transparent over the same grid. The card and CAT-IIR-CASCADE-003 state -55 and
-106 dB, of any tone to the passband's edge.

**B29. In the order chosen every fold is A down, and their power sum stands up to 3.11 dB above
-A.** `iir_cascade.EachFoldIsADownAndTheirSumTheCards`, read from each cascade's own response at
16 passband frequencies to the edge: the Factor - 1 tones that fold onto one going down, or its
images going up, which are the same numbers. The largest single fold is -71.31 dB at the 70 dB
profiles (balanced, nonlinear) and -121.21 dB at transparent (near-linear). The largest power
sum is -66.89 dB (super_economy, near-linear, by 12), then -67.50 (economy, nonlinear, by 12),
and -118.78 dB at transparent (near-linear, by 24). B17's -67.48 dB was the order 2322, which
was not chosen. The card states the sum as a limit, within 3.2 dB of A.

## After the review of the pull request

**B30. On AArch64 the designer finds the same coefficients, and the header differs in its
deviations alone.** The generator cross-compiled and run under QEMU (3 min 46 s):

```sh
aarch64-linux-gnu-g++ -std=c++17 -O2 -ffp-contract=off -fno-exceptions -fno-rtti -static \
    -Iinclude -Ibuild/generated/include -Itools/tablegen tools/tablegen/iir_tables.cpp -o tablegen_iir
qemu-aarch64 ./tablegen_iir iir_tables_aarch64.h && diff include/catenae/iir_tables.h iir_tables_aarch64.h
```

Sixteen lines differ, each a `deviation`, `deviation_down` or `deviation_up` in its last one to
three hexadecimal digits: seven among the nonlinear third-bands, eight among the half-bands and
one in the guard band filter's section. Those are the last bits of the C library's maths. Every
coefficient, count, split, stopband, delay at DC and tail of the sixteen nonlinear third-bands is
the same text, so D57's sentence holds for what the designer finds on the two processors
measured. `tablegen.IirThirdbandDesignsAreTheDesignersOutput` makes that comparison on a Linux
host that is not x86-64, which in CI is the arm64 leg; no other host has been measured.

**B31. After the practical tail a resonant drive is at -114.8 dB, not -120.** The stage's
practical tail is the frames in which its largest pole radius decays by 120 dB. Driven at the
resonance of its own direction, a path frame of full scale and one of its negative in turn, the
worst of the 64 frames after that count is -120.31, -117.70, -117.54 and -114.82 dB re full scale
at the nonlinear super_economy, economy, balanced and transparent, and -124.68, -122.13, -121.78
and -123.41 at the near-linear ones
(`ctest --test-dir build -R iir_thirdband.AfterThePracticalTailAResonantDriveIsAtItsMeasuredLevel`).
A section's response to a drive at its pole is the pole's decay times a gain above one, which the
count does not carry. The half-band's practical tail is counted by the same rule. The stage
contract words a practical tail as "the frames to -120 dB re full scale"
(`docs/contracts/stage.md`): whether the count grows or the wording changes is the maintainer's.
The test pins what is measured, -114 and -120 dB.

The maintainer chose the count (`findings_response.md`), and it is now a level in both stages:
the table generator counts the path frames after which what is left of each path's impulse
response sums to at most 10^-6, which bounds what any drive within full scale leaves. The test
drives each stage with the worst drive there is, the signs of what each frame adds to one output,
read from the stage's own responses. With the counts as they were the half-band's worst was
-121.97, -119.18, -119.20 and -115.20 dB (nonlinear) and the stage by 3's -120.31, -117.70, -117.54
and -114.81; with the new counts the half-band's is -124.07, -122.77, -122.42 and -121.08 dB and
-125.57, -122.39, -122.94 and -121.81 (near-linear), and the stage by 3's -121.59, -120.91, -120.97
and -120.54 and -122.96, -122.13, -121.78 and -121.35
(`ctest --test-dir build -R 'AfterThePracticalTailAnyDriveIs120DbDown'`, its "[ measured ]" lines).
Of the 64 counts 8 grow, the nonlinear designs at divisor 1, by up to 20 path frames (the stage by
3 at transparent, 434 to 454); 32 shrink by 1 to 8, the frame a section the old rule added being
more than those designs need; and 24 stay as they were.


**B32. Hexagon's clang 19.1.5 miscompiled one test at -O3, and the test's body is now out of
line.** On the pull request's Hexagon leg (CI run 47545252804) one test of 1268 failed, with a
segmentation fault: the near-linear worst-case joints in Q15. At `b32cc1a`:

```sh
cmake -S . -B build-hexagon -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=cmake/hexagon-linux-musl.cmake
cmake --build build-hexagon --target catenae_tests_iir_thirdband
qemu-hexagon build-hexagon/tests/catenae_tests_iir_thirdband \
    --gtest_filter='iir_thirdband_saturation/0.EveryNearLinearJointHoldsItsWorstCaseBelowEightFullScales'
```

The fault is a store of an output sample at the top of the stack, in the chain's `run` for the
stage up by 3 at balanced. Its caller, the test's lambda with everything inlined, passes an input
span whose size is 0xbfe00000 where the source passes 1 frame: the register that held the 1 (r17,
set once outside the loops) is given the high word of -0.5 for the drive's rounding, and the call
reads it without a reload (`llvm-objdump -d --mcpu=hexagonv68`: `r17 = ##-0x40200000`, then
`r5:4 = combine(r17,r16)` before the call). The stage then runs on, writing past a
buffer of three samples until a store leaves the stack. Nothing in the source is undefined that the other legs can see: the test
passes under ASan and UBSan and on every other compiler and target.

`tests/test_iir_thirdband_saturation.cpp` compiled again by the build's own command with one
option added, and the image linked again:

| Added | The six worst-case tests |
|---|---|
| nothing (`-O3`) | Q15 near-linear faults |
| `-O2` | Q15 passes, Q31 near-linear aborts |
| `-mllvm -hexagon-noopt` | pass |
| `-mllvm -disable-hsdr`, `-mllvm -rdf-opt=0` or `-mllvm -hexagon-bit=0`, each alone | pass |
| `-mllvm -hexagon-opt-spill=0`, `-hexagon-copy-hoist=0` or `-hexagon-tfr-cleanup=0`, each alone | Q15 near-linear faults |
| `-mllvm -verify-machineinstrs` | no report, and the same fault |

So it is that back end's, and no one pass's. The test's innermost body, one joint on one drive, is
now a function of its own held out of line (`joint_holds_its_worst_case`), and all thirty tests of
the file pass at `-O3` and at `-O2`; with it the image's 81 tests pass at boundary and the
battery's 1268 at audit, which the leg had not reached (the leg's two commands in
`.github/workflows/ci.yml`, with `qemu-hexagon` 8.2.2). The library's code is not changed, and no library code has
been seen miscompiled: the stage did what its caller's span told it. Whether the pinned toolchain
moves is the maintainer's. CodeLinaro's clang 22.1.8 does not fault at `b32cc1a` and 19.1.5 still
does (`docs/sketches/fixed-ramp/findings.md`, R13, with the commands); the pin moved to 22.1.8,
and `joint_holds_its_worst_case` is an ordinary function again.


**B33. Without flush-to-zero the residue holds to a drive of 10^30 full scales in `float` and 10^290
in `double`.** A recursive stage's tail is counted from the format's largest value down to its
smallest normal. Where nothing flushes to zero the subnormals take more decay still, and a drive
within full scale has the range above full scale to spare for it; a drive near the largest value
does not. The maintainer chose to state it as a limit (`findings_response.md`), now
CAT-IIR-HALFBAND-010 and CAT-IIR-THIRDBAND-011. The battery drives every design of both stages, both
directions and both phases, at the largest level the limit allows, where the card's 16 hold (the
half-band's tails leave 7 of the smallest subnormal at most in either format), and past it, at 10^34
in `float` and 10^296 in `double`, the design at super_economy and divisor 8 leaves 145 and 1568
(half-band) and 32 and 438 (the stage by 3) (`ctest --test-dir build -R
'iir_flush_to_zero|iir_thirdband_residue'`, its "[ measured ]" lines, where nothing flushes to
zero). Under flush-to-zero the tail leaves nothing, whatever the drive. The guard band filter's
Chebyshev II was not measured for this.
