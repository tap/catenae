<!-- Copyright 2026 Timothy Place -->

# Fixed point

When does fixed point pay, and what does it give up? On a core without a
floating-point unit it is the only fast arithmetic: about eleven times cheaper than
emulated `float` for the same strip. On a core with one it costs a little more than
`float`, and buys precision in recursions near the unit circle and the same bits on
every target. Its formats have limits `make()` states: q15 cannot
make a 20 Hz high-pass at 48 kHz.

The example is a codec's path: stereo words of 24 bits in, a 20 Hz high-pass against
rumble, the strip of [Dynamics](dynamics.md) (an expander, a compressor and a look-ahead
limiter), and words of 24 bits out. [What arithmetic costs](what_arithmetic_costs.md)
has the Q formats, which this page takes as read.

## What you would naturally write

You would keep the `float` code. It compiles for a Cortex-M4 without an FPU as it
stands: the compiler emulates each operation with a library call, correctly. The
codec's integers become `float` on the way in and integers on the way out.

If that proved slow, you would convert the filter by hand: design the high-pass in
`float`, multiply its five coefficients by a power of two, round them to integers, and
shift each product back down. The dynamics would keep `logf` and `expf`: a level in
decibels is a logarithm, and an integer's is not obvious.

## What it costs on the target

**Emulated float is slow.** The harness runs the dynamics strip in `float` and in q31:
stereo, 1000 blocks of 64 frames, 128,000 samples. The counts are instructions executed,
on Hexagon packets.

| Key | `dynamics` (float) | `dynamics_q31` |
|---|--:|--:|
| `m4-softfp` | 510,812,898 | 46,920,596 |
| `m4f` | 41,814,042 | 46,921,607 |
| `m33` | 41,866,374 | 47,067,406 |
| `m55` | 28,863,894 | 50,679,011 |
| [`hexagon`](https://github.com/tap/catenae/actions/runs/47820068078) | 62,317,567 | 25,347,677 |

On the M4 without an FPU, `float` costs 10.9 times q31, and on Hexagon 2.5 times: 487
packets a sample against 198. Where there is an FPU the order turns. On the M33, q31
costs 1.12 times `float`, 368 instructions a sample against 327, and on the M55, whose
`logf` and `expf` take the double path in hardware, 1.76 times.

Both columns are
[bench run 46196851470](https://github.com/tap/catenae/actions/runs/46196851470)'s, and
Hexagon's row, with clang 22.1.8,
[bench run 47820068078](https://github.com/tap/catenae/actions/runs/47820068078)'s,
recorded in `bench/README.md`. This reproduces the soft-float M4's row;
[Measuring](measuring.md) explains the script and the plugin.

```sh
cmake -S . -B build-17 -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=cmake/arm-cortex-m4-mps2.cmake \
      -DCATENAE_BUILD_TESTS=OFF -DCATENAE_BUILD_EXAMPLES=OFF -DCATENAE_BUILD_BENCH=ON
cmake --build build-17
scripts/icount.py --key m4-softfp --build-dir build-17 --plugin /tmp/libinsncount.so
```

**Float is noisy at 20 Hz.** A high-pass that low has its poles near the unit
circle. Its recursion adds large numbers that almost cancel, and `float` rounds each sum
to 24 bits. The notebook measures the high-pass section's error, Q 0.7071, by frequency:
half-scale noise through the filter, against the same coefficients in `double`, so the
figure is the arithmetic's, not the design's rounding, in dBFS rms.

| Cycles per sample | float | q15 | q31 |
|--:|--:|--:|--:|
| 0.0001 | -67.0 | refused | -197.4 |
| 0.0002 | -72.9 | refused | -197.4 |
| 0.000417 (20 Hz) | -82.6 | refused | -197.5 |
| 0.001 | -92.9 | -101.0 | -197.5 |
| 0.002 | -102.2 | -101.0 | -197.4 |
| 0.01 | -123.7 | -101.1 | -197.5 |
| 0.1 | -151.5 | -101.1 | -197.4 |
| 0.2 | -158.4 | -101.1 | -197.5 |

At 20 Hz `float`'s floor is -82.6 dBFS, as the example prints: the
codec's words are 24 bits, and the first filter has thrown some away.

**The hand conversion has no check.** The library's designer refuses this filter in
q15: `make()` returns `out_of_range`, 20 Hz being below q15's lowest frequency. By hand,
the filter's distance from the design is its author's to measure.

**The bits are the target's.** `logf` and `expf` belong to the runtime, so the `float`
strip's output differs between C libraries, and no constant pins it.

## What catenae does instead

### The format is in the type

q15, q31 and Q4.27 are tags over raw integers. A stage of a fixed format holds and takes
integers; the tag only says where the binary point is. The q31 path is the `float`
path's stages, each in another format:

```cpp
{{#include ../../examples/fixed_point.h:path_q31}}
```

```cpp
{{#include ../../examples/fixed_point.h:path_float}}
```

The codec speaks integers, so the `float` path needs two `convert` stages. The q31 path,
q31 from unpack to pack, needs none.

### make() scales, checks and refuses

A fixed-point design is not a `float` design with its coefficients rounded. `make()`
scales each section's numerator by the L-infinity rule, so a full-scale sine, at
any frequency, peaks at one full scale at every joint between sections
(`tests/test_biquad_fixed.cpp`, `EveryInnerJointPeaksAtOneAndTheLastAtTheDesigns`). It
rounds the rows to Q2.30, and where a numerator will not fit it takes a gain shift out,
which the kernel puts back. It refuses a design whose peak gain is 4 or more, or
whose coefficients do not fit Q2.30 even with a gain shift of 3. The example's tables
are what it gave:

```cpp
{{#include ../../examples/fixed_point.h:rumble}}
```

Each format has a lowest frequency: 1e-4 of the rate in `float`, q31 and Q4.27, and
1e-3 in q15, 48 Hz at 48 kHz. Below it `make()` returns `out_of_range`, outside the
audio path, a status the caller reads: the table's "refused".

Float's 1e-4 is where its design is still stable, not where its gain holds: below about
1e-3 of the rate that gain, at and below the design's frequency, departs from the
`double` design's by an amount that depends on the signal's level. On low-passes and a
low shelf it is within 0.077 dB from 1e-3 up, and off by up to 0.19 dB from
5e-4, 0.90 from 2e-4 and 4.28 below that (`min_frequency` in `biquad_design.h`).
`double`, q31 and Q4.27 hold theirs.

```cpp
{{#include ../../examples/fixed_point.cpp:refused}}
```

### The joints are wider than the samples

`float`'s biquad is a transposed direct form II, whose sums are rounded inside the
recursion. The q31 kernel is direct form I. Its coefficients are Q2.30, its sums
Q2.60 in 64 bits, and its output is rounded once: the only error, so the floor is the
same at every frequency, the q31 column above. q15's floor is its output's rounding
too, -101 dBFS for this section down to its
lowest frequency. A q15 low-pass does rise there: the card's Butterworth floors at 1e-3
are -93.8 dB at order 2 and -71.6 at order 16.

A fixed-point [stage of your own](writing_a_stage.md) makes the same conversions, with a
function of `catenae/stage.h` for each. `round_sat<I>(x)` rounds a `double` half
away from zero and saturates it at `I`'s limits: how a coefficient or a level becomes a
fixed-point word. `clamp_sat<I>(a)` saturates a 64-bit accumulator there, the last step
of a sum of products after its one rounding. `narrow<To>(v)` is an integer as another
integer type, its value unchanged, which the audit check level checks.

### A joint past its word

A joint's word is 4 full scales in q15, 8 in q31 and 128 in Q4.27, eight times its
largest value. A square wave at a resonance, a sine's onset at a low Q near +12 dB or a
redesign under a live signal can pass it. The joint then wraps, and the output inverts
(`tests/test_biquad_fixed.cpp`, `AFullScaleSquareWaveAtAResonanceWrapsQ15`). A fourth
template argument clamps the joint at its word, and the output clips:

```cpp
{{#include ../../examples/fixed_point.h:path_q31_saturating}}
```

Under that square wave, 0 of 4000 frames have the wrong sign
(`SaturatingTheOverloadsKeepsTheirSign`). Where no joint leaves its word, the bits are
the default's (`fixed_formats.SaturatingIsUncheckedWhereNoJointLeavesItsWord`). On the
M33 a q15 Butterworth of order 4 then counts 12,265,848 instructions against 8,976,958,
1.37 times
([bench run 47661591160](https://github.com/tap/catenae/actions/runs/47661591160)).
`float` and `double` take only the default.

Neither brings back every redesign under a live signal
(`ARedesignUnderALiveSignalCanLeaveTheOutputWrong`): wrapped or clamped, the output can
stay wrong until a reset.

[`ramped_biquad`](api/ramped__biquad_8h.html) takes the fixed formats and that argument.
A fixed-point design's output is its last joint times 2^k, k its gain shift. So a ramp
runs at the larger of two filters' shifts, and takes the last joint's history to the
shift of the rows that read it, at its start and its end. The output keeps its level,
even at 0 frames (`tests/test_ramped_biquad_fixed.cpp`,
`ARampOfNoFramesTakesTheLastJointToTheNewShift`), where `biquad`'s redesign reads the
old history at the new shift. Through adjustments (+1 dB on a peak or shelf, a cutoff moved a
semitone or an octave) no joint left its word (`AnAdjustmentKeepsEveryJointInItsWord`).
Between unlike filters one can, and the output can stay wrong
(`BetweenUnlikeFiltersAJointCanLeaveItsWordAndStayWrong`).

### The dynamics need no libm

In fixed point the compressor, the limiter and the expander work in an integer log
domain. A level is in bits, not decibels, held as Q8.24, and `log2` and `exp2` are
polynomials over integers. Nothing calls `logf` or uses the FPU. The designs
are tables of integers that `make()` wrote:

```cpp
{{#include ../../examples/dynamics_tables.h:q31}}
```

### The callback, and the same bits everywhere

```cpp
{{#include ../../examples/fixed_point.cpp:callback}}
```

The q31 path is integers end to end: unpack, the biquad, the three dynamics
stages, pack. So its bits do not depend on the target. The example runs half a
second of a programme through the callback, and checks the words' hash
against one constant on every CI leg, and against the saturating path's.

```text
the 20 Hz high-pass in q15: out_of_range
its arithmetic against a double model of its rows: float -82.6 dBFS rms, q31 -197.5
the codec path in q31, half a second: checksum efe576c4f7672b97, every target's
the same path, saturating: checksum efe576c4f7672b97, the same
CATENAE_EXAMPLE_DONE ok=1
```

This is the hosted Linux build's output under GCC 13, and the Cortex-M4's without an FPU
and the Cortex-M33's under QEMU, line for line.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target catenae_example_fixed_point
build/examples/catenae_example_fixed_point
```

### What was given up

- **Speed where there is an FPU.** q31 costs more than `float` on the M33 and the M55,
  chosen there for its floor or bits, not speed.
- **q15's low end.** Nothing below 1e-3 of the rate: the 20 Hz high-pass needs q31.
- **Float's words.** The two paths are two roundings of the same designs: over the
  example's programme the notebook finds 47,525 of 48,000 words different, by at most
  1,144 LSB of the 24 bits. A test that pins one path does not pin the other.
- **A flag.** The format is in every type along the path: changing it edits each stage
  and each table, and the designs are made again.

The cards: [`biquad.h`](api/biquad_8h.html),
[`ramped_biquad.h`](api/ramped__biquad_8h.html),
[`biquad_design.h`](api/biquad__design_8h.html),
[`dynamics_design.h`](api/dynamics__design_8h.html),
[`narrow.h`](api/narrow_8h.html) and [`sample_format.h`](api/sample__format_8h.html).

[Its notebook](https://github.com/tap/catenae/blob/main/notebooks/fixed_point.ipynb)
measures again, on the shipping code, what `make()` refuses, each format's floor at 20 Hz
and by frequency, and the codec path's bits.
