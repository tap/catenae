<!-- Copyright 2026 Timothy Place -->

# Changing the rate within a family

Name the ratio as a type, and the stage's design is a constant chosen when it compiles.
Use a rational FIR stage or chain when the phase must stay linear and the latency exact.
Use a recursive stage, by 2 or by 3, with its guard band filter at the low rate, where
delay matters more than phase. This page takes 48 kHz to 96, 32, 192, 16 and 8 kHz.

## What you would naturally write

You would design the filter when the program starts: a Kaiser-windowed sinc, in double,
into a table you allocate. One function serves every ratio and quality.

For a monitor path, where a player hears the delay, you would shorten it and lose
rejection.

## What it costs on the target

**The design is paid for at start-up.** The M33 has no double-precision unit. A 63-tap
low-pass designed at run time costs it 795,684 instructions (`callmax_design_fir_f32_63`,
[Bench run 45866666441](https://github.com/tap/catenae/actions/runs/45866666441),
`bench/README.md`, "What an FIR design's from_spec() costs"). The M55, which has one, takes
19,018: a ratio of 42. The M33's image also links the software double routines the
link-stage gate exists to catch.

**An FIR half-band is paid for on every call.** At economy, over 1000 calls of 64 stereo
frames, `up2_f32` is 27,050,511 instructions on the M33, 105.7 a sample written, and
`down2_f32` is 15,498,006, 242.2
([Bench run 45922339828](https://github.com/tap/catenae/actions/runs/45922339828)).

**Its delay is half its length.** The half-band up is 39 taps and 19 frames late at
96 kHz; down, 9.5 at 48 kHz. A linear-phase filter cannot be both sooner and as sharp.

These reproduce the M33's counts, then its sizes ([Measuring](measuring.md)):

```sh
cmake -S . -B build-17 -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=cmake/arm-cortex-m33-mps2.cmake \
      -DCATENAE_BUILD_TESTS=OFF -DCATENAE_BUILD_EXAMPLES=OFF -DCATENAE_BUILD_BENCH=ON
cmake --build build-17
scripts/icount.py --key m33 --build-dir build-17 --plugin /tmp/libinsncount.so
```

```sh
cmake -S . -B build-size -DCMAKE_BUILD_TYPE=MinSizeRel -DCMAKE_TOOLCHAIN_FILE=cmake/arm-cortex-m33-mps2.cmake \
      -DCATENAE_BUILD_TESTS=OFF -DCATENAE_BUILD_EXAMPLES=OFF -DCATENAE_BUILD_BENCH=ON
cmake --build build-size
scripts/ceilings.py measure --key m33 --build-dir build-size
```

## What catenae does instead

Counts and sizes below are from
[Bench run 46637913972](https://github.com/tap/catenae/actions/runs/46637913972), the
stage by 3's from
[Bench run 47521691455](https://github.com/tap/catenae/actions/runs/47521691455), and
Hexagon's row, with clang 22.1.8, from
[Bench run 47820068078](https://github.com/tap/catenae/actions/runs/47820068078); the
responses are the notebook's. Each workload is one stage at economy, stereo, 1000 calls
of 64 frames in.

### The ratio is a type

```cpp
{{#include ../../examples/rate_within_a_family.h:family}}
```

Nothing is designed at run time. The three paths hold their designs' tables in 560 bytes
of `.rodata` on the M33, and the image links no software double
(`link_gate.RationalImageHasNoSoftwareDouble`, on every Arm key). The latencies are
numbers of the types. The signal agrees: of 300 frames in, the 2/3 stage writes 200, a
click's largest at frame 10, beside its 29/3; the chain by 4 writes 1,024 for 256, the
largest at frame 47.

A fixed ratio into fixed extents needs no queue:

```cpp
{{#include ../../examples/rate_within_a_family.cpp:callback}}
```

On the M33 the chain by 4's state is 1,304 bytes. A call's stack, static worst path, is
104 bytes for the half-band up and the 2/3 stage and 176 for the chain by 4; their
code is 962, 990 and 1,354 bytes.

### The quality profile is a type

```cpp
{{#include ../../examples/rate_within_a_family.h:profile}}
```

Three profiles reject 70 dB and pass to 1/3, 3/8 and 19/48 of the input rate: 16, 18 and
19 kHz at 48 kHz. `transparent` rejects 120 dB and passes to 5/12, 20 kHz. The half-band
up, its output at 96 kHz:

| Profile | Taps | Latency, frames | Stopband rejection, dB | Passband ripple, dB |
|---|--:|--:|--:|--:|
| `super_economy` | 31 | 15 | 72.44 | 0.0021 |
| `economy` | 39 | 19 | 73.05 | 0.0019 |
| `balanced` | 47 | 23 | 72.49 | 0.0021 |
| `transparent` | 99 | 49 | 122.08 | 0.0000 |

### Where delay matters more than phase

```cpp
{{#include ../../examples/rate_within_a_family.h:monitor}}
```

`iir_down2` is a recursive half-band: two allpass paths, summed. A half-band's transition
band folds onto the top of the low rate's band, its aliases strongest near half that rate.
The guard band filter removes it there. At economy it is flat to 3/8 of its rate within
0.0100 dB, and its design in `double` is 70 dB down from its stop edge, 0.4530 of its rate
(`ctest -R guard_band_quality.EachForm -V`).

![The guard band filter at economy in float, its stopband magnified.](figures/rate_within_a_family/guard_band.svg)

In `float` the lobes peak at -70.016, -69.986 and -70.006 dB: only the second, at 0.4706,
is short, by 0.014 dB, so the response stays 70 dB down only from 0.471.

In frames at 48 kHz, the monitor path is 1.73 late at DC and 7.52 at 3/8. The FIR
half-band down is 9.50 at every frequency. A recursion delays each frequency its own way,
so the type has no `exact_latency`, and the `parallel` of
[Rate and latency](rate_and_latency.md) does not align a dry path to it by type.

The recursive half-band up, at the table's four profiles, rejects 89.96, 77.55, 71.31 and
125.40 dB in the notebook, a click through the `float` stage. The designs in `double`
attain 89.97, 77.56, 71.31 and 127.89 (`ctest -R iir_quality.EveryStage -V`), so `float`'s
rounding shows at transparent alone. Its group delay at DC is 2.53, 2.40, 2.31 and 4.16
frames at 96 kHz, rising to 4.21, 4.96, 5.54 and 11.92 at the passband edge.

![Up by 2 at economy, the FIR and recursive half-bands: magnitude above group delay.](figures/rate_within_a_family/half_bands.svg)

Each is at least 70 dB down from 5/16. The FIR is 19 frames late at every frequency; the
nonlinear stage's delay rises with frequency. A near-linear variant sits between the two
kinds: 14.00 frames, within 0.02, with 77.48 dB.

### By 3 and by 6, for a codec

```cpp
{{#include ../../examples/rate_within_a_family.h:by3}}
```

`iir_down3` is the half-band's structure with three allpass paths: 48 kHz to 16 kHz in
one stage. `iir_down_by<float, 2, 6>` is a chain to 8 kHz: that stage at design divisor
2, then a half-band, each holding its rejection on what folds onto the passband at 8 kHz.

In frames at 16 kHz, the first path is 1.96 late at DC and 7.81 at 3/8, flat to there
within 0.0100 dB; the FIR stage down by 3 is 9.67 at every frequency. The path to 8 kHz is
2.25 and 8.11, in frames at 8 kHz, flat within 0.0095 dB.

The stage holds its profile's rejection on one band, where a passband tone's two aliases
come from: 1/3 of the higher rate, p/3 either side, for a passband to p of the lower. At
economy and 48 kHz that is 10 to 22 kHz. The stage up by 3 rejects 76.73, 72.70, 81.29
and 125.69 dB there at the four profiles. Its group delay at DC is 3.94, 4.27, 4.64 and
7.38 frames at 48 kHz, rising to 6.35, 8.34, 10.52 and 19.91 at the passband edge. The
near-linear variant at economy is 18.01 frames, within 0.06, and rejects 71.81 dB.

Outside that band the stage promises nothing. At every design its magnitude is 2/3 at
1/6 of the higher rate and 1/3 at its Nyquist: -3.52 and -9.54 dB. What folds from there
lands in the guard band, above the low rate's passband edge, so the path needs its
filter. Behind the stage it leaves the power sum of that band's two aliases half the
profile's rejection down, in dB (`ctest -R iir_thirdband_quality.TheGuardBand -V`).

### What each costs

Float; instructions, or packets on Hexagon:

| Key | `two_thirds_f32` | `up_by4_f32` | `iir_up2_f32` | `iir_down2_f32` | `guard_band_f32` | `iir_up3_f32` | `iir_down3_f32` |
|---|--:|--:|--:|--:|--:|--:|--:|
| `m4-softfp` | 218,050,400 | 587,863,135 | 90,902,756 | 58,760,403 | 194,324,704 | 146,753,119 | 66,068,289 |
| `m4f` | 18,255,521 | 70,637,385 | 3,864,095 | 3,456,867 | 6,786,984 | 5,983,279 | 3,607,647 |
| `m33` | 18,393,701 | 71,019,313 | 3,864,100 | 3,456,872 | 6,915,021 | 5,791,281 | 4,036,349 |
| `m55` | 24,627,738 | 94,630,345 | 3,741,109 | 3,202,875 | 8,925,023 | 5,664,295 | 3,782,352 |
| [`hexagon`](https://github.com/tap/catenae/actions/runs/47820068078) | 10,150,367 | 26,557,369 | 972,323 | 1,281,696 | 2,767,113 | 3,139,696 | 1,374,488 |
| `host` | 14,311,101 | 67,839,689 | 5,844,276 | 3,954,174 | 10,058,162 | 8,356,376 | 4,317,248 |

On the M33, a sample written costs 215.6 instructions through the 2/3 stage and 138.7
through the chain by 4. The recursive half-band up is 15.1 against the FIR's 105.7, a
ratio of 7.0; down, 54.0 against 242.2, a ratio of 4.5. The stage up by 3 is 15.1 too;
down, 94.6, or 31.5 a sample read, where the recursive half-band down is 27.0. The guard
band filter is 54.0. The worst call of 64 frames in is 17,225 instructions for the 2/3
stage and 2,211 for the recursive half-band down.

On the M33 the monitor path's state is 148 bytes, its coefficients 96 of `.rodata`, a
call's stack 216 and its code 850; `to_16k`'s are 196, 108, 192 and 1,006
(`link_gate.IirImageHasNoSoftwareDouble` and
`link_gate.IirThirdbandImageHasNoSoftwareDouble` pass).

Fixed point on the M33, as a multiple of float:

| Workload | Q15 | Q31 |
|---|--:|--:|
| `two_thirds` | 1.07 | 1.71 |
| `up_by4` | 1.03 | 1.33 |
| `iir_up2` | 3.02 | 4.35 |
| `iir_down2` | 1.77 | 2.95 |
| `guard_band` | 2.09 | 7.69 |
| `iir_up3` | 3.12 | 4.89 |
| `iir_down3` | 1.74 | 2.77 |

Each format's floor against double fed the same rounded input, at economy, the largest
difference over the peak: for the FIR half-band up, float -134.7 dB, Q15 -87.8 and Q31
-186.7; for the recursive one, -137.6, -93.8 and -187.8; for the stage up by 3, -133.7,
-93.8 and -185.5. `double` and the fixed formats give the same bits on every target CI
runs, and the battery holds each stage to a pin. `float` adds in `float`
([What arithmetic costs](what_arithmetic_costs.md)) and is held to `double` within its
floor.

The example runs on every CI leg:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
build/examples/catenae_example_rate_within_a_family
```

Among its lines:

```text
48 -> 96 kHz: a click peaks at output frame 19; exact latency 19 frames
48 -> 32 kHz: 96 frames in, 64 out; 48 -> 192 kHz: 64 in, 256 out
96 -> 48 kHz: the recursive monitor path 1.73 frames, the FIR half-band 9.50; DC 0.500000
48 -> 16 kHz: the recursive path 1.96 frames, the FIR down by 3 9.67; 768 frames in, 256 out; DC 0.500000
48 -> 8 kHz: the recursive cascade by 6 and its filter 2.25 frames; 768 frames in, 128 out; DC 0.500000
```

### What was given up

There are four quality profiles and no custom design. The recursive stages change the rate
by 2 and by 3, at design divisors 1, 2, 4 and 8. `iir_up_by` and `iir_down_by` cascade
them by 2, 4, 8 and 16 and by 3, 6, 12 and 24; no other ratio, 2/3 among them, is
recursive. Their latency is nominal, and their delay rises over the passband. A cascade's
folds onto a passband frequency are each the profile's rejection down; their power sum is
not, by up to 3.2 dB (`ctest -R iir_cascade.EachFold -V`). The guard band filter in Q31
costs 7.69 times float on the M33: its sections run on 64-bit joints, Q2.60.

The 2/3 stage does not return n frames for n:
[Bursts and buffering](bursts_and_buffering.md) is about that. A rate outside the family
is [Between 44.1 and 48 kHz](between_44k1_and_48k.md).

The cards are in [`resample.h`](api/resample_8h.html),
[`rational_chain.h`](api/rational__chain_8h.html),
[`iir_halfband.h`](api/iir__halfband_8h.html),
[`iir_thirdband.h`](api/iir__thirdband_8h.html),
[`iir_cascade.h`](api/iir__cascade_8h.html), [`guard_band.h`](api/guard__band_8h.html)
and [`profile.h`](api/profile_8h.html).

[Its notebook](https://github.com/tap/catenae/blob/main/notebooks/rate_within_a_family.ipynb) measures this page's numbers again, on the shipping code.
