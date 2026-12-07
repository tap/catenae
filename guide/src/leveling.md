<!-- Copyright 2026 Timothy Place -->

# Leveling

A *leveler* brings a signal's level toward one target, and it does so well by doing little.
Its gain moves only while there is signal, which a *gate* decides; it moves over seconds;
and a limiter after it holds the ceiling that a slow gain cannot. `agc` is catenae's
leveler, and this page takes those three decisions in turn.

It has no threshold and no ratio, as a [compressor](dynamics.md) has. Every level its gate
admits is moved toward the target, within the limits its design sets on the gain.

## A microphone

The example is a talker's microphone at 48 kHz. Talkers come at different levels, and each
should leave near -20 dB.

### What you would naturally write

You would measure the level, subtract it from the target, and move the gain toward the
difference, on every frame. catenae can say the same thing: a leveler whose gate is at
-100 dB, under any room, made at run time.

```cpp
{{#include ../../examples/leveling.cpp:ungated}}
```

### What it costs on the target

- **A pause is turned up.** The example plays a talker for 3 s and then 10 s of the room,
  at -60 dB. The gain cannot tell the room from a quiet talker, so it rises, and the room
  leaves at -37.4 dB: 22.6 dB louder than it went in.
- **An onset arrives before the gain has fallen.** A talker at -44 dB leaves at -20.6 dB,
  with the gain at +23.5 dB. When the level then steps up by 40 dB the gain is still
  there: it falls over the attack's 12000 frames, not at once. Nothing in a leveler looks
  ahead.
- **Every frame above -100 dB is a `log` and an `exp`.** The level goes to a logarithm and
  the gain comes back from one, on each frame on which the gain moves. With no gate that
  is every frame above -100 dB, the room's frames included.

These reproduce the first two:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target catenae_example_leveling
build/examples/catenae_example_leveling
```

```text
a 10 s pause, the room at -60 dB: it leaves at -37.4 dB with no gate, -60.0 dB with the gate at -50 dB
a talker at -44 dB leaves at -20.6 dB; the gain at a 40 dB step +23.5 dB; after it the largest sample 0.891181, the ceiling 0.891251
a programme of noise at -15.8 LUFS leaves at -23.0 LUFS
the microphone: a voice 844 bytes, the workspace 260; the programme: 1060 and 1036
CATENAE_EXAMPLE_DONE ok=1
```

The example runs on every CI leg.

![The leveler's gain over a talker for 3 s and then 20 s of the room, with no gate and with the gate at -50 dB.](figures/leveling/pause.svg)

The notebook leaves the pause for 20 s. With no gate the gain climbs to its most,
+24.0 dB, and the room leaves at -36.0 dB; with the gate at -50 dB the gain holds and the
room leaves at -60.0 dB.

### What catenae does instead

The stage runs a *design*, a small constant, made from a *spec* in the caller's units. Here
both are in flash, with the high-pass that takes the rumble out ahead of the leveler.

```cpp
{{#include ../../examples/leveling_tables.h:microphone}}
```

The spec names two means of the signal's power. The *envelope*, over `gate_frames`, says
whether there is signal now. The mean over `integration_frames` is the level that is
leveled. On a frame where both are at or above the gate, the gain moves toward the *gain
asked for*: the target less the mean's level, held within the limits. On any other frame
it keeps its bits. With the gate at -50 dB the room of the first line leaves at -60.0 dB,
as it went in, and the talker who resumes finds the gain where it was left.

The gain falls by the attack's time and rises by the release's, and the release is the
long one: 150000 frames. A step that small can be less than the gain's last bit in
`float`, so the stage keeps a *carry*, what rounding took from one step, and adds it to
the next.

A limiter follows the leveler, and the three are one strip.

```cpp
{{#include ../../examples/leveling.h:microphone_strip}}
```

It is the limiter of [Dynamics](dynamics.md), 48 frames ahead of its output, and it is
what answers the onset. After the 40 dB step the largest sample is 0.891181, under the
ceiling of 0.891251.

The strip goes in a callback. Its state and workspace are plain storage in `.bss`, reset
once, and the block is processed in place.

```cpp
{{#include ../../examples/leveling.cpp:callback}}
```

### Where the gate goes

The gate belongs 10 to 20 dB below the quietest talker the strip serves, and above the
room. It is a level, and nothing more: it does not tell noise from signal. White noise 10 dB
above the gate, at the microphone's times, leaves at -20.02 dB, brought to the target as
any signal is. And near the gate the level reads low, because only the louder syllables
open it: speech-like bursts 10 dB and 2 dB above the gate settle 0.9 and 3.6 dB under
where the same bursts 30 dB above it settle. The battery pins both (CAT-AGC-033 and
CAT-AGC-034 in `requirements/agc.sdoc`).

### What the times give

The notebook steps noise between -40, -20, -5, -30 and -60 dB, 12 s at each, through the
microphone's leveler. The gain comes within 1 dB of where it ends in 0.7 to 0.9 s when it
falls and in 8.2 to 8.9 s when it rises. At -5 dB it stops at its least, -12 dB, and the
output stays at -17.0 dB, 3 dB over the target: the limits are part of the design. At
-60 dB, under the gate, it holds +9.4 dB, where -30 dB left it.

![Noise at five levels through the microphone's leveler: above, the level in and out against the target and the gate; below, the gain.](figures/leveling/steps.svg)

The gain's slopes are the two times, the long rises and the short falls. It lies flat at
its least and again under the gate, where the -60 dB step leaves at -50.6 dB.

## A programme, by its loudness

A level in dB follows a signal's power. A listener follows its loudness, which
[Loudness and true peak](loudness.md) measures through K-weighting. The leveler takes a
*weighting*: a stage it holds and runs over a copy of its input, the level then taken of
what the copy writes.

```cpp
{{#include ../../examples/leveling_tables.h:programme}}
```

```cpp
{{#include ../../examples/leveling.h:programme_strip}}
```

What the weighting writes is the level's alone, never the audio's: the programme leaves
as itself times one gain, and the weighting delays no audio. The listing's assertion
shows it: the strip's exact latency is 48 frames, the limiter's alone. With the reference at -0.691 dB the target is in LUFS. The example's third
line is its result: stereo noise at -15.8 LUFS leaves at -23.0 LUFS.

### What a frame costs

The harness runs the programme's leveler, stereo, over 1000 callbacks of 64 frames:
128,000 samples, whose level steps between -70, -30, -12 and +6 dBFS. The design is a
table. The counts are instructions executed.

| Target | unweighted | K-weighted |
|---|--:|--:|
| `m4-softfp` | 252,908,491 | 351,687,432 |
| `m33` | 15,619,274 | 18,714,507 |
| `m55` | 10,256,269 | 13,227,102 |

The numbers are from
[bench run 47717061163](https://github.com/tap/catenae/actions/runs/47717061163),
recorded in `bench/README.md`. These reproduce the M33's counts and then its sizes:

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

[Measuring](measuring.md) explains the plugin and both scripts.

- **The leveler is 122 instructions a sample on the M33**, and 146 K-weighted. The
  dynamics family's compressor is 120. A frame takes one `logf` and one `expf` when the
  gain moves, and neither under the gate.
- **The microphone's voice is 844 bytes and its workspace 260**; the programme's are 1,060
  and 1,036, the example's last line. On the M33 the microphone's callback reaches 112
  bytes of stack by the static measure, 108 painted, and the programme's 176.
- **`make()` is 20,042 instructions on the M33 at worst**, and 604 bytes of stack by the
  static measure. On the M55, whose unit has `double`, it is 635. It belongs outside the
  callback, and `set_design()` applies its result between calls.

### What was given up

**A short loud sound costs the speech after it.** The notebook puts 150 ms of noise at
-6 dB, a cough, half a second into a pause in speech at -36 dB. The gain falls from
+13.2 dB to -1.0 dB, and the limiter holds the ceiling: the largest sample is 0.891243
against 0.891251. Beside the same speech without the cough, the speech is 11.6 dB quieter
1 s after the talker resumes, 10.2 dB at 2 s, 6.5 dB at 4 s and 0.6 dB at 8 s.

![The microphone strip's gain over speech with a cough at 38.3 s and without it: it falls from +13.2 to -1.0 dB.](figures/leveling/cough.svg)

After the cough the gain rises only on frames where the talker speaks, and lies flat in
the pauses between: the times count the frames on which it moves.

**A leveler is not a loudness normaliser.** A signal that fluctuates settles off the
target, each material by its own amount. The notebook feeds the programme's strip four
materials for 120 s each, and takes the integrated loudness of the last 60 s, less the
target, in LU:

| Fed at | steady noise | dialogue | music | effects | spread |
|---|--:|--:|--:|--:|--:|
| -30 LUFS | -0.00 | +0.38 | -0.26 | +0.48 | 0.74 |
| -23 LUFS | -0.00 | +1.00 | -0.26 | +0.91 | 1.26 |
| -16 LUFS | -0.00 | +3.06 | -0.26 | +1.99 | 3.31 |

The battery pins these. A programme that must meet a loudness is measured whole, by the
meter, and corrected by one gain.

**One gain serves every channel.** The channels' powers add into one level, as
BS.1770's do, so one signal in both channels of a stereo stage settles its gain 3.01 dB
lower than in a mono stage of the same numbers (CAT-AGC-038). A channel is not leveled on
its own, and the image does not move. A caller who wants the channels' mean gives each a
weight of 1 / Ch.

**Fixed point does not run yet.** In `q15`, `q31` and Q4.27 the stage's contract is
declared and nothing more. A frame that is not finite moves nothing, in any format that
runs.

The cards are on the pages of [`agc.h`](api/agc_8h.html) and
[`agc_design.h`](api/agc__design_8h.html), and the words are in the
[glossary](glossary.md).

[Its notebook](https://github.com/tap/catenae/blob/main/notebooks/leveling.ipynb) measures this page's numbers again, on the shipping code.
