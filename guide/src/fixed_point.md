<!-- Copyright 2026 Timothy Place -->

# Fixed point

When does fixed point pay, and what does it give up? On a core without a floating-point
unit it is the only fast arithmetic: about four times cheaper than emulated `float` for
the same codec path. On a core with one it costs more than `float`, and buys
precision in recursions near the unit circle and the same bits on every target. Its
formats have limits `from_spec()` states: q15 cannot make a 20 Hz high-pass at 48 kHz.

The example is a codec's path: stereo words of 24 bits in, a 20 Hz high-pass against
rumble, a `gain` that trims the level by half, and words of 24 bits out. Beside it, a
corner written in octaves becomes a frequency. [What arithmetic
costs](what_arithmetic_costs.md) has the Q formats, which this page takes as read.

## What you would naturally write

You would keep the `float` code. It compiles for a Cortex-M4 without an FPU as it
stands: the compiler emulates each operation with a library call, correctly. The
codec's integers become `float` on the way in and integers on the way out.

If that proved slow, you would convert the filter by hand: design the high-pass in
`float`, multiply its five coefficients by a power of two, round them to integers, and
shift each product back down. A corner set in octaves would keep `log2f` and `exp2f`:
an octave is a logarithm, and an integer's is not obvious.

## What it costs on the target

**Emulated float is slow.** The harness runs the codec path in `float` and in
q31: stereo, 1000 callbacks of 64 frames, 128,000 samples. The counts are instructions
executed, on Hexagon packets.

| Key | `codec_path_f32` | `codec_path_q31` |
|---|--:|--:|
| `m4-softfp` | 112,214,666 | 27,790,257 |
| `m4f` | 15,559,906 | 28,300,267 |
| `m33` | 15,687,911 | 29,441,273 |
| `m55` | 14,126,601 | 27,563,276 |
| `hexagon` | 6,250,135 packets | 7,946,906 packets |

On the M4 without an FPU, `float` costs 4.04 times q31: 877 instructions a sample
against 217. Where there is an FPU the order turns. q31 costs 1.82 times `float` on the
M4F, 1.88 times on the M33, 230 instructions a sample against 123, and 1.95 times on the
M55. On Hexagon it costs 1.27 times: 62 packets a sample against 49.

Both columns are
[bench run 50377860390](https://github.com/tap/catenae/actions/runs/50377860390)'s,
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
error is the arithmetic's, not the design's rounding.

![The section's error in dBFS rms by frequency: float's rises to -82.6 at 20 Hz and -67.0 at 1e-4; q15's is near -101, refused below 1e-3; q31's near -197.](figures/fixed_point/floor_by_frequency.svg)

Float's floor rises as the frequency falls; the other two are level. At 20 Hz the `float`
filter's floor is -82.6 dBFS, which the example prints too: the codec's words are 24 bits,
and the first filter has thrown some away.

**The hand conversion has no check.** The library's designer refuses this filter in q15:
`from_spec()` returns `out_of_range`, 20 Hz being below q15's lowest frequency. By hand,
the filter's distance from the design is its author's to measure.

**The bits are the target's.** In that run the `float` path's words hash to
`9cc03c65f8484a7b` on the host and the M4 without an FPU, and to `d84ae7ddb7178b9c` on
the M4F, the M33, the M55 and Hexagon. No one constant pins them. The q31 path's words hash to
`3bdfb9f845137b45` on every key.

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

### from_spec() scales, checks and refuses

A fixed-point design is not a `float` design with its coefficients rounded. `from_spec()`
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
1e-3 in q15, 48 Hz at 48 kHz. Below it `from_spec()` returns `out_of_range`, outside the
audio path, a status the caller reads: where the figure's q15 line ends.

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

### A frequency from octaves needs no libm

A corner in octaves below Nyquist is a level in bits, held as Q7.24, and its frequency
is 2 to that power. In fixed point both ways are the integer log domain's: `log2` and
`exp2` are polynomials over integers. Nothing calls `exp2f` or uses the FPU.
`octaves_to_frequency` in Q7.24 writes a fraction of Nyquist in q31:

```cpp
{{#include ../../examples/fixed_point.h:octaves}}
```

The example takes three corners in hertz to octaves with `log2_q7_24`, and back:

```cpp
{{#include ../../examples/fixed_point.cpp:corners}}
```

The stage's card promises 2^o within 16 of q31's last bit. Over 1025 words, every 64th
of an octave from 16 octaves below Nyquist to 0, the notebook measures 9.9 of that bit
at worst, 1.3 rms, and 1.42e-05 of the value at worst.

### The callback, and the same bits everywhere

```cpp
{{#include ../../examples/fixed_point.cpp:callback}}
```

The q31 path is integers end to end: unpack, the biquad, the gain, pack. So its bits
do not depend on the target. The example runs half a second of a programme through the
callback, and checks the words' hash against one constant, and against the saturating
path's.

```text
the 20 Hz high-pass in q15: out_of_range
its arithmetic against a double model of its rows: float -82.6 dBFS rms, q31 -197.5
the codec path in q31, half a second: checksum ae1c5c0d379258ca, every target's
the same path, saturating: checksum ae1c5c0d379258ca, the same
   20 Hz from octaves: 1789570 of q31, +0.3 of its last bit from 2 f / 48000
 1000 Hz from octaves: 89478483 of q31, -2.3 of its last bit from 2 f / 48000
10000 Hz from octaves: 894784851 of q31, -2.3 of its last bit from 2 f / 48000
the corners' words: checksum 393d01125cb16ec3, every target's
CATENAE_EXAMPLE_DONE ok=1
```

This is the hosted Linux build's output under GCC 13. The two checksums are constants
the example checks, and CI runs it on every leg.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target catenae_example_fixed_point
build/examples/catenae_example_fixed_point
```

### What was given up

- **Speed where there is an FPU.** q31 costs more than `float` on the M4F, the M33, the
  M55 and Hexagon, chosen there for its floor or bits, not speed.
- **q15's low end.** Nothing below 1e-3 of the rate: the 20 Hz high-pass needs q31.
- **Float's words.** The two paths are two roundings of the same designs: over the
  example's programme the notebook finds 47,510 of 48,000 words different, by at most
  727 LSB of the 24 bits. A test that pins one path does not pin the other.
- **A flag.** The format is in every type along the path: changing it edits each stage
  and each table, and the designs are made again.

The cards: [`biquad.h`](api/biquad_8h.html),
[`ramped_biquad.h`](api/ramped__biquad_8h.html),
[`biquad_design.h`](api/biquad__design_8h.html),
[`octaves_to_frequency.h`](api/octaves__to__frequency_8h.html),
[`log_domain.h`](api/log__domain_8h.html),
[`narrow.h`](api/narrow_8h.html) and [`sample_format.h`](api/sample__format_8h.html).

[Its notebook](https://github.com/tap/catenae/blob/main/notebooks/fixed_point.ipynb)
measures again, on the shipping code, what `from_spec()` refuses, each format's floor at 20 Hz
and by frequency, the codec path's bits, and the octaves' error.
