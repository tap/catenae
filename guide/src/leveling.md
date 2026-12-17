<!-- Copyright 2026 Timothy Place -->

# Leveling

A *leveler* brings a signal's level toward one target. Its gain moves only while a *gate*
finds signal; it moves over seconds; and a limiter after it holds the ceiling that a slow
gain cannot. `agc` is catenae's leveler.

Unlike a [compressor](dynamics.md) it has no threshold and no ratio: every level its gate
admits is moved toward the target.

## A microphone

The example is a talker's microphone at 48 kHz. Talkers come at different levels, and each
should leave near -20 dB.

### What you would naturally write

You would measure the level, subtract it from the target, and move the gain toward the
difference, on every frame. catenae can say that: a leveler whose gate is at -100 dB,
under any room, made at run time.

```cpp
{{#include ../../examples/leveling.cpp:ungated}}
```

### What it costs on the target

- **A pause is turned up.** The example plays a talker for 3 s and then 10 s of the room,
  at -60 dB. The gain cannot tell the room from a quiet talker, so it rises, and the room
  leaves at -37.4 dB: 22.6 dB louder than it went in.
- **An onset arrives before the gain has fallen.** A talker at -44 dB leaves at -20.6 dB,
  with the gain at +23.5 dB. When the level steps up by 40 dB the gain is still there: it
  falls over the attack's 12000 frames.
- **Every frame above -100 dB takes a `log` and an `exp`**, the room's included.

These reproduce the first two:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target catenae_example_leveling
build/examples/catenae_example_leveling
```

```text
a 10 s pause, the room at -60 dB: it leaves at -37.4 dB with no gate, -60.0 dB with the gate at -50 dB
a talker at -44 dB leaves at -20.6 dB; the gain at a 40 dB step +23.5 dB; after it the largest sample 0.891181, the ceiling 0.891251
in q31: the talker leaves at -20.6 dB; the gain at the step +23.5 dB; after it the largest sample 0.891225, the ceiling 0.891251
a programme of noise at -15.8 LUFS leaves at -23.0 LUFS
the microphone: a voice 844 bytes, the workspace 260; in q31, 904 and 520; the programme: 1060 and 1036
CATENAE_EXAMPLE_DONE ok=1
```

The example runs on every CI leg.

![The leveler's gain over a talker for 3 s and then 20 s of the room, with no gate and gated at -50 dB.](figures/leveling/pause.svg)

The notebook leaves the pause for 20 s. With no gate the gain climbs to its most,
+24.0 dB, and the room leaves at -36.0 dB; with the gate the gain holds and the room
leaves at -60.0 dB.

### What catenae does instead

The stage runs a *design*, a small constant, made from a *spec* in the caller's units. Here
both are in flash, with a high-pass ahead of the leveler for the rumble.

```cpp
{{#include ../../examples/leveling_tables.h:microphone}}
```

The spec names two means of the signal's power. The *envelope*, over `gate_frames`, says
whether there is signal. The mean over `integration_frames` is the level that is leveled.
On a frame where both are at or above the gate, the gain moves toward the *gain asked
for*: the target less the mean's level, held within the limits. On any other it keeps its
bits. With the gate at -50 dB a talker who resumes finds the gain where it was.

The gain falls by the attack's time and rises by the release's, the long one: 150000
frames. A step that small can be under the gain's last bit in `float`, so the stage keeps
a *carry*: what rounding took from one step, added to the next.

A limiter follows: the three are one channel strip.

```cpp
{{#include ../../examples/leveling.h:microphone_strip}}
```

It is the limiter of [Dynamics](dynamics.md), 48 frames ahead of its output, and it
answers the onset: after the 40 dB step the largest sample is 0.891181, under the ceiling
of 0.891251.

In a callback its state and workspace are plain storage in `.bss`, reset once, and the
buffer is processed in place.

```cpp
{{#include ../../examples/leveling.cpp:callback}}
```

### Where the gate goes

The gate belongs 10 to 20 dB below the quietest talker the chain serves, and above the
room. It is a level: it does not tell noise from signal. White noise 10 dB above the gate,
at the microphone's times, leaves at -20.02 dB, at the target. Near the gate the level
reads low, since only the louder syllables open it: speech-like bursts 10 dB and 2 dB
above the gate settle 0.9 and 3.8 dB under where the same bursts 30 dB above it settle
(CAT-AGC-033 and CAT-AGC-034).

### What the times give

The notebook steps noise between -40, -20, -5, -30 and -60 dB, 12 s at each, through the
microphone's leveler. The gain comes within 1 dB of where it ends in 0.7 to 0.9 s falling
and 8.2 to 8.9 s rising. At -5 dB it stops at its least, -12 dB, and the output stays at
-17.0 dB, 3 dB over the target. At -60 dB, under the gate, it holds +9.4 dB, where -30 dB
left it.

![Noise at five levels: above, the level in and out against the target and the gate; below, the gain.](figures/leveling/steps.svg)

The gain's slopes are the two times, long rises and short falls; the -60 dB step leaves
at -50.6 dB.

## A programme, by its loudness

A listener follows loudness, not power, and [Loudness and true peak](loudness.md)
measures it through K-weighting. The leveler takes a `detect` form like a
compressor's ([a de-esser](ducking.md)): `detect::input<F>` runs F, K-weighting here, over a
copy of its input: the level is the copy's.

```cpp
{{#include ../../examples/leveling_tables.h:programme}}
```

```cpp
{{#include ../../examples/leveling.h:programme_strip}}
```

The audio never passes through it: the programme leaves as itself times one gain,
undelayed, and the listing asserts the chain's exact latency, 48 frames, the limiter's
alone. With the reference at -0.691 dB the target is in LUFS: the example's stereo noise
at -15.8 LUFS leaves at -23.0 LUFS.

### What a frame costs

The harness runs the programme's leveler, stereo, over 1000 callbacks of 64 frames:
128,000 samples, whose level steps between -70, -30, -12 and +6 dBFS. The design is a
table; the counts are instructions executed; the last column is the microphone's, below.

| Target | unweighted | K-weighted | `q31`, mono |
|---|--:|--:|--:|
| `m4-softfp` | 252,908,491 | 351,687,432 | 18,433,850 |
| `m33` | 15,619,274 | 18,714,507 | 18,753,561 |
| `m55` | 10,256,269 | 13,227,102 | 20,214,115 |

The float numbers are
[bench run 47717061163](https://github.com/tap/catenae/actions/runs/47717061163)'s and the
`q31` ones
[bench run 47747251111](https://github.com/tap/catenae/actions/runs/47747251111)'s, in
`bench/README.md`. These reproduce the M33's counts, then its sizes
([Measuring](measuring.md) explains the scripts); the M4's key is `m4-softfp`, its
toolchain file `cmake/arm-cortex-m4-mps2.cmake`.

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

- **The leveler is 122 instructions a sample on the M33**, and 146 K-weighted. The
  dynamics family's compressor is 120. A frame takes one `logf` and one `expf` when the
  gain moves, and neither under the gate.
- **The microphone's voice is 844 bytes and its workspace 260**; the programme's are 1,060
  and 1,036, and the microphone's in `q31` 904 and 520, the example's last line. On the
  M33 the microphone's callback reaches 112 bytes of stack by the static measure, 108
  painted, the programme's 176 and the `q31` one's 244.
- **`from_spec()` is 20,042 instructions on the M33 at worst**, and 604 bytes of stack by
  the static measure; in `q31`, 23,504 and 628. On the M55, whose unit has `double`, the
  float one is 635.

### What was given up

**A short loud sound costs the speech after it.** The notebook puts 150 ms of noise at
-6 dB, a cough, half a second into a pause in speech at -36 dB. The gain falls from
+13.2 dB to -1.0 dB, and the limiter holds the ceiling: the largest sample is 0.891243
against 0.891251. Beside the same speech without the cough, it is 11.6 dB quieter 1 s
after the talker resumes, 10.2 dB at 2 s, 6.5 dB at 4 s and 0.6 dB at 8 s.

![The microphone chain's gain over speech with a cough at 38.3 s and without it.](figures/leveling/cough.svg)

After the cough the gain rises only on frames where the talker speaks: the times count
the frames on which it moves.

**A leveler is not a loudness normaliser.** A signal that fluctuates settles off the
target, each material by its own amount. The notebook feeds the programme's chain four
materials for 120 s each, and takes the integrated loudness of the last 60 s, less the
target, in LU:

| Fed at | steady noise | dialogue | music | effects | spread |
|---|--:|--:|--:|--:|--:|
| -30 LUFS | -0.00 | +0.38 | -0.26 | +0.48 | 0.74 |
| -23 LUFS | -0.00 | +1.00 | -0.26 | +0.91 | 1.26 |
| -16 LUFS | -0.00 | +3.06 | -0.26 | +1.99 | 3.31 |

The battery pins these. A programme that must meet a loudness is measured whole and
corrected by one gain.

**One gain serves every channel.** The channels' powers add into one level, as
BS.1770's do, so one signal in both channels of a stereo stage settles its gain 3.01 dB
lower than in a mono stage of the same numbers (CAT-AGC-038). A caller who wants the
channels' mean gives each a weight of 1 / Ch.

**A frame that is not finite moves nothing.**

## Without a floating-point unit

On a core with no FPU you would keep the float chain, and its arithmetic would be library
calls: the table's first row, the M4 without an FPU, at 3,952 instructions a frame.

In `q15`, `q31` and Q4.27 the leveler is integers end to end: the detector's copy in
Q4.27, the power an integer, the two means one-poles stepped in Q0.32 with a carry each,
the gate in units of the power, the level in bits as Q7.24 by the `log2` of the
compressor's [log domain](fixed_point.md#the-dynamics-need-no-libm), and the gain applied
by its `exp2`.

The designs are tables of integers, checked against `from_spec()`, and the chain runs in
Q4.27 between two converts.

```cpp
{{#include ../../examples/leveling_tables.h:microphone_q4_27}}
```

```cpp
{{#include ../../examples/leveling.h:microphone_strip_q31}}
```

A `q31` leveler would clip at full scale what its gain lifts past it (CAT-AGC-062). Q4.27
has headroom, to 16 full scales, until the limiter returns the signal under one.

```cpp
{{#include ../../examples/leveling.cpp:callback_q31}}
```

The example's third line has the float chain's level and gain, and a largest sample of
0.891225. The notebook finds the gain within 1.6e-05 dB of float's over the level's steps,
and the battery within 1e-5 dB of double's on every frame, over bursts none within 0.1 dB
of the gate (CAT-AGC-055).

The harness runs this leveler alone, mono, over 64,000 frames of integer noise stepping
between -72, -30, -12 and 0 dBFS: 288 instructions a frame on that M4, and 293 on the M33,
where float's stereo frame is 244.

Fixed point's `from_spec()` refuses more: a most gain from 24.0823996 dB, since Q4.27
holds less than 16; a time above 2^33 frames, whose step rounds to 0 in Q0.32; and a gate
whose units round to 0 (CAT-AGC-DESIGN-007). A `q31` input clips where it enters: the
programme's dialogue fed at -16 LUFS reaches 1.23 of full scale, and `q31` clips 610 of
its samples and reads it at +3.03 LU where float reads +3.06 (CAT-AGC-041).

The cards are on the pages of [`agc.h`](api/agc_8h.html) and
[`agc_design.h`](api/agc__design_8h.html), the words in the [glossary](glossary.md), and
[its notebook](https://github.com/tap/catenae/blob/main/notebooks/leveling.ipynb) measures
this page's numbers again.
