<!-- Copyright 2026 Timothy Place -->

# Between 44.1 and 48 kHz

The ratio is the type: `bridge_to_48k` is 160/147, `bridge_to_44k1` is 147/160, and there
is no other. Its filter is a table in ROM, chosen by a quality profile. 147 frames in are
160 out exactly, and a callback of another length writes a count that varies by one. A
chain across the two rate families is one type through it.

## What you would naturally write

You would treat it as resampling by a fractional step. Going up, each output frame is
147/160 = 0.91875 of an input frame after the last. You would hold that position as a
phase in a `float` or a `double`, add the step for every output, and interpolate between
the input samples, linearly or with a polyphase filter. Or you would write one routine
that takes the two rates as numbers and serves any pair.

Two things are wrong with it. 147/160 has the factor 1/5, so it has no exact binary
representation, and a phase accumulated in floating point drifts from the true position
as the stream runs. And a good filter is large: one of 160 phases is 160 times its taps
a phase, which you would compute at start-up.

## What it costs on the target

The start-up is the cost that can be measured before any audio runs. Designing a
1,023-tap low-pass at run time costs 12,708,776 instructions on the M33, which has no
double-precision unit: `callmax_design_fir_f32_1023`, from
[bench run 45866666441](https://github.com/tap/catenae/actions/runs/45866666441),
recorded in `bench/README.md` under "What an FIR design's from_spec() costs". The filter this
conversion needs at its economy profile is 6,080 taps, 160 phases of 38: about six times
the length of the one measured. This reproduces the M33's counts:

```sh
cmake -S . -B build-17 -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=cmake/arm-cortex-m33-mps2.cmake \
      -DCATENAE_BUILD_TESTS=OFF -DCATENAE_BUILD_EXAMPLES=OFF -DCATENAE_BUILD_BENCH=ON
cmake --build build-17
scripts/icount.py --key m33 --build-dir build-17 --plugin /tmp/libinsncount.so
```

[Measuring](measuring.md) explains the plugin and the script.

The drift has no count. Nothing reports it: the program runs, and the output slides
against the input by an amount that depends on how long it has run.

## What catenae does instead

### The ratio is the type

```cpp
{{#include ../../examples/between_44k1_and_48k.h:bridge}}
```

Because the ratio is the type and not a pair of rates, no type is scaled by a rate. A
profile's edges are fractions of the rate, and 88.2 kHz to 96 kHz runs the same
`bridge_to_48k` with the same coefficients.

The phase walks an exact integer schedule: output n reads phase (n x 147) mod 160.
Nothing accumulates, so nothing drifts.

### How many frames a call writes

147 frames in are 160 out from any state. A buffer of that length is an array, and the
compiler checks both sizes.

```cpp
{{#include ../../examples/between_44k1_and_48k.cpp:superblock}}
```

The stage's input group is 147, so a buffer of another length cannot be an array. It goes
through spans, and the sizes are checked at run time.

```cpp
{{#include ../../examples/between_44k1_and_48k.cpp:callback}}
```

A callback of 64 frames writes 69 or 70, as the phase falls, and never more than the
type's bound for 64. Over 147 callbacks, 9,408 frames in are 10,240 out.
[Bursts and buffering](bursts_and_buffering.md) is about a count that varies by call.

### The filter is a table

`bridge_to_48k` is one filter at 160 times 44.1 kHz, read a phase at a time.
`tools/tablegen` designs it on the host and writes it as a constant. Each phase is scaled
to sum to 1 exactly. The filter is symmetric, so its centre is the latency:
(160 T - 1) / 294 frames at 48 kHz for T taps a phase, an exact fraction of the type.

![Above, bridge_to_48k's filter at economy, 160 phases of 38 taps, with the 38 taps of phase 147, the ones output frame 1 reads, one in every 160, picked out; its centre is the latency, 20.68 frames at 48 kHz. Below, the frames each callback of 64 writes over the first 48 of 147 calls: 69 or 70, about a mean of 69.66.](figures/between_44k1_and_48k/one_filter.svg)

The upper panel is economy's whole filter, 6,080 taps, and the marked taps are all that
output frame 1 reads: phase 147, 38 taps, 160 apart, summing to 1. The next output reads
another 38, and the schedule decides which. The lower panel is the same schedule counted
by the call: of 147 calls of 64 frames, 50 write 69 and 97 write 70, about the dotted
mean of 69.66.

The profile names the passband edge. The notebook measures each:

| Profile | Taps a phase | Rejection from 24 kHz, dB | Ripple to the passband edge, dB | Latency, frames at 48 kHz |
|---|--:|--:|--:|--:|
| `super_economy` (16 kHz) | 28 | 71.68 | 0.0024 | 15.23 |
| `economy` (18 kHz) | 38 | 71.76 | 0.0024 | 20.68 |
| `balanced` (19 kHz) | 44 | 72.65 | 0.0027 | 23.94 |
| `transparent` (20 kHz) | 96 | 121.26 | 0.0000 | 52.24 |

Down at economy is 147 phases of 58 taps: 71.56 dB of rejection from 22.05 kHz, 0.0026 dB
of ripple to 18 kHz, and 26.64 frames of latency at 44.1 kHz. Its transition is narrower,
so the filter is longer.

The rejection is of what the passband holds. The notebook steps tones from 100 Hz to
22 kHz through `bridge_to_48k` at economy and at transparent, and a tone above the
passband comes out with its image:

![Tones from 100 Hz to 22 kHz at 44.1 kHz through bridge_to_48k, at economy and at transparent. Above, the tone's level out, flat through each profile's passband and falling past its edge. Below, the tone's image: at most -71.7 dB at economy and -121.5 dB at transparent for every tone below 20.1 kHz, and rising from 20.1 kHz, shaded, where the image lands at or below 24 kHz.](figures/between_44k1_and_48k/sweep.svg)

The upper panel is the tone itself: flat to the profile's edge, then falling. The lower
is the largest component beside it, the tone's image. For every tone below 20.1 kHz the
image falls in the stopband and is at most -71.7 dB at economy and -121.5 dB at
transparent. From 20.1 kHz it lands at or below 24 kHz, where the filter has not
finished falling, and it rises. Content there is the source's to remove.

Each format has a floor against `double` fed the same rounded input. At economy, going
up, the notebook measures -131.8 dB of the peak for `float`, -75.4 dB for Q15 and
-169.4 dB for Q31.

### What it costs

The harness runs each direction at economy, stereo, over 1000 calls of 64 frames in. The
counts are instructions executed, or packets on Hexagon, from
[bench run 46637913972](https://github.com/tap/catenae/actions/runs/46637913972), and
Hexagon's row, built with clang 22.1.8, from
[bench run 47820068078](https://github.com/tap/catenae/actions/runs/47820068078); the commands
are those above.

| Key | `bridge_up_f32` | `bridge_up_q15` | `bridge_up_q31` | `bridge_down_f32` | `bridge_down_q15` | `bridge_down_q31` |
|---|--:|--:|--:|--:|--:|--:|
| `m4-softfp` | 514,214,107 | 35,605,266 | 61,994,229 | 644,423,304 | 42,401,577 | 76,340,272 |
| `m4f` | 31,246,091 | 35,605,277 | 61,994,240 | 35,072,134 | 42,401,588 | 76,340,283 |
| `m33` | 31,432,652 | 35,978,930 | 61,853,414 | 35,214,928 | 42,594,478 | 76,297,983 |
| `m55` | 31,248,150 | 30,828,449 | 51,370,714 | 33,692,547 | 36,124,894 | 63,053,371 |
| [`hexagon`](https://github.com/tap/catenae/actions/runs/47820068078) | 9,516,156 | 11,681,804 | 11,847,241 | 10,536,454 | 13,967,038 | 14,067,251 |
| `host` | 36,162,633 | 42,315,469 | 55,143,021 | 13,471,654 | 50,215,841 | 68,008,974 |

- **On the M33, a sample written is 225.6 instructions up and 299.4 down**, in `float`.
  Q15 costs 1.14 and 1.21 times `float` there, and Q31 1.97 and 2.17 times.
- **Without a floating-point unit, use Q15.** On the soft-float M4, `float` costs 14.44
  and 15.20 times Q15.
- **The worst single call** of 64 frames in, `float`, on the M33, is 30,214 instructions
  up and 33,905 down.

The sizes are the M33's, from the same run, of the probe set `bridge`: both directions at
economy, stereo, `float`.

```sh
cmake -S . -B build-size -DCMAKE_BUILD_TYPE=MinSizeRel -DCMAKE_TOOLCHAIN_FILE=cmake/arm-cortex-m33-mps2.cmake \
      -DCATENAE_BUILD_TESTS=OFF -DCATENAE_BUILD_EXAMPLES=OFF -DCATENAE_BUILD_BENCH=ON
cmake --build build-size
scripts/ceilings.py measure --key m33 --build-dir build-size
```

- **The two tables are 31,784 bytes of `.rodata`.** That is the stored half of each
  phase table: the filter is symmetric, so the other half is read backwards.
- **A state is 836 bytes**, each call's stack 136 on its static worst path, and each
  direction's code 1,168.
- **The image links no software `double`**: `link_gate.BridgeImageHasNoSoftwareDouble`
  passes on every Arm key. Nothing is designed as the image runs.

On the M55 its linker script places the tables in the board's DDR, beside CMSIS-DSP's.

### Across the families

A 44.1 kHz source into a 96 kHz path is the bridge and then a doubling.
`bridge_chain<S, Ch, Profile, Ratios...>` holds exactly one bridge, and designs each
rational stage for where it sits. [Changing the rate within a family](rate_within_a_family.md) is
about those stages.

```cpp
{{#include ../../examples/between_44k1_and_48k.h:across}}
```

147 frames in are 320 out at 96 kHz. In the notebook a click's largest output is frame
60, where the exact latency of 60.35 puts it.

The example runs all of it:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
build/examples/catenae_example_between_44k1_and_48k
```

Among its lines:

```text
44.1 -> 48 kHz: 9,408 frames in, 10240 out, 69 to 70 a call (bound 70)
a click peaks at output frame 21; exact latency 20.68 frames
44.1 -> 48 -> 44.1 kHz: DC 0.5 comes back as 0.500000
44.1 -> 96 kHz: 147 frames in, 320 out; latency 60.35 frames at 96 kHz
a superblock of 147 frames: 160 out; DC 0.5 within 8.9e-08
```

### What was given up

The ratios are 160/147 and 147/160 only. There are four quality profiles and no custom
design. Q15's floor is the weakest of the three formats, -75.4 dB. Two economy tables are
31,784 bytes of ROM, and transparent's are larger. `double` and the fixed formats give the
same bits on every target CI runs, and the battery holds each to a pin. `float` adds in
`float`, as [What arithmetic costs](what_arithmetic_costs.md) explains: it is held to
`double` within its floor, and is not bit-identical across targets.

The bridge converts a number. It assumes both rates come from one clock. When they come
from two independent clocks, it does not absorb the drift between them: the asynchronous
converter of [Two clocks](two_clocks.md) does. [Threads and clocks](threads_and_clocks.md)
is about two call sites.

The cards are on the pages of [`bridge.h`](api/bridge_8h.html),
[`bridge_chain.h`](api/bridge__chain_8h.html) and [`profile.h`](api/profile_8h.html).

[Its notebook](https://github.com/tap/catenae/blob/main/notebooks/between_44k1_and_48k.ipynb) measures this page's numbers again, on the shipping code.
