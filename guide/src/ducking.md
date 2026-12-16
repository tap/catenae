<!-- Copyright 2026 Timothy Place -->

# A key

A compressor turns its input down by its input's own level. Two common jobs want the
level of something else. A voice-over *ducks* music: the music falls while the voice
speaks, so the gain on the music follows the voice. A de-esser cuts a voice's sibilants,
so its gain follows the top of the voice's spectrum and not the vowels under it. This
page builds both at 48 kHz. The signal a ducker listens to is a *key*: a second audio
signal a stage reads and does not output.

## What you would naturally write

For the de-esser you would put a high-pass ahead of the compressor, and then find the
voice has lost its low end, so you would drop the filter and compress the voice as it
is. For the ducker you would follow the voice's level in the callback yourself and set a
gain on the music from it, once a callback, or mix the voice in first and compress the
sum.

## What it costs on the target

The notebook runs a de-esser's compressor over speech: a vowel for 12,000 frames, then a
sibilant of the same length some 30 dB below full scale, and again. Each part's gain is
its power out over its power in, the compressor's make-up of 3 dB included.

| The compressor detects | the vowel, dB | the sibilant, dB |
|---|--:|--:|
| its input as it is | -9.29 | -5.04 |
| its input through a high-pass at 5 kHz | +0.83 | -3.80 |

- **A compressor follows what is loudest.** Detecting its input as it is, it cuts the
  vowel, the louder of the two, by 9.29 dB and the sibilant by less. That is the
  opposite of the job.
- **A filter ahead of the compressor filters the voice.** The detector wants the
  high-pass, and the listener does not.
- **A compressor on the sum compresses the voice too**, and a gain set once a callback
  moves in steps of 64 frames, with the attack and release written a second time by
  hand.

## What catenae does instead

### A detector that is not the audio

`compressor` takes a third template argument that says what its level is taken of. The
default, `detect::input<>`, is the input itself. `detect::input<F>` is a copy of the
input that a stage `F` has filtered, the stage held inside the compressor.

```cpp
{{#include ../../examples/dynamics_tables.h:deesser}}
```

The compressor runs the high-pass over a copy and takes its level of what the copy
holds. The audio never passes through the filter: what leaves is the input times one
gain, and the listing asserts a latency of 0. The second half is the same de-esser in
`q31`, whose filter is a Q4.27 stage that runs in place over the detector's own Q4.27
copy.

![Over one second of a vowel and a sibilant, a quarter of a second each, the gain of the compressor that detects through a high-pass at 5 kHz stays near +1 dB under the vowel and falls under the sibilant, while the same compressor detecting its input as it is holds the vowel near -9 dB.](figures/ducking/deesser.svg)

The vowel's +0.83 dB is the make-up, less what the gain still holds as it releases
from the sibilant before it.

### A stage that takes a key

`detect::key<K>` takes the level from a key of K channels in place of the input. The
voice's chain makes the key, and the music's chain holds the ducker.

```cpp
{{#include ../../examples/ducking.h:voice}}
```

```cpp
{{#include ../../examples/ducking.h:duck}}
```

`ducker_t` is a stereo compressor with one more port: beside `input_port` and
`output_port` it declares `key_port`, here `port<float, 1>`. A key is audio, in the
stage's own sample type, interleaved. Its channels are its own count: the level is the
largest magnitude across the key's channels at each frame, and the one gain multiplies
every channel of the music. A mono key on a stereo bus is the usual case.

The duck's design is an ordinary compressor's, a table in flash: a threshold of -40 dB,
ratio 8, an attack of 480 frames and a release of 14,400. Nothing in it knows of the
key. `detect::key<K, F>` is the fourth form, a key through a filter.

### The callback

```cpp
{{#include ../../examples/ducking.cpp:memory}}
```

```cpp
{{#include ../../examples/ducking.cpp:callback}}
```

The voice's chain runs first. The music's chain then takes its input, its output and,
after `out`, the key, named by the stage it is for: `catenae::key<example::ducker_t>(voice)`.
A chain that also takes controls takes them and the key in any order. A call that
leaves the key out, gives one to a chain that takes none or names a stage that is not
keyed does not compile, and each mistake prints a message of its own.

The key holds the call's frames times its channels, here 64 values. That length is in
no type, so the chain checks it where the caller's buffers enter, as it checks the
output's room: `check::key_length`. Through the C ABI, whose eighth kind of row is a
chain that takes a key (`capi/ducking.cpp`), the same mistake is the status
`key_length`, 11, and the handler is never called.

### Aligning the key

A key's frame n is the audio's frame n at the keyed stage. The chain proves what it can
of that when its type is formed: a key enters only where every stage ahead of its stage
is frame-synchronous and of ratio 1. It does not delay a key to meet audio that a
latency has delayed, and it cannot know how late the key itself was made.

Here the voice is late. Its limiter looks 48 frames ahead, so the voice leaves its
chain 48 frames after it entered, and a ducker on undelayed music would hear each
syllable 48 frames after the music it belongs with. So the music passes a delay of the
same 48 frames ahead of the ducker, and the mix then adds a voice and a music that are
equally late. The example reads both latencies from the chains and compares them;
`latency_before<T>()` is the latency of the stages ahead of `T`.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target catenae_example_ducking
build/examples/catenae_example_ducking
```

```text
the voice leaves 48.00 frames late; the music reaches the ducker 48.00 late
the voice's peak: 0.446, -7.0 dB re full scale
the music: -28.54 dB at the end of the vowel, -5.62 dB at the end of the pause
the mix's largest sample: 0.440
CATENAE_EXAMPLE_DONE ok=1
```

The voice's low cut at 80 Hz is a recursive filter, whose delay in its passband is a
small fraction of a frame. It does not show in the two decimals printed, and the
example accepts any difference under half a frame.

### What it measures

The example plays a vowel for the first half of each second over a 1 kHz tone at
-20 dB re full scale, for three seconds, and measures the third.

![Over three seconds a vowel sounds for the first half of each second: the voice's level stands above the threshold of -40 dB while it sounds, the music's gain falls to about -28 dB within some 30 ms of each onset, and climbs through each pause to within 6 dB of unity.](figures/ducking/duck.svg)

- **The duck's depth is the compressor's own.** The voice reaches the ducker with a
  peak of 0.446. The vowel's own is 0.216: the de-esser's make-up of 3 dB has raised it,
  and the filters have moved its harmonics' phases. Under it the music stands at
  -28.54 dB.
- **It falls quickly and returns slowly.** From rest the gain is within 1 dB of its
  depth 1,645 frames after the vowel reaches it, 34 ms. After a single vowel it is
  within 1 dB of unity 48,784 frames after the vowel ends, about a second. So a pause
  of 24,000 frames brings the music back only to -5.62 dB, and the next word ducks it
  from there.
- **A table is its spec.** The notebook makes the duck again from the spec's six
  numbers through the C ABI and gets the table's output bit for bit.
- **The mix stays inside full scale.** The voice is held under -1 dB by its limiter and
  the music is down while it sounds: the largest sample is 0.440.

### What a key costs

The harness runs the stereo compressor of [Dynamics](dynamics.md) over 128,000 samples
with a key. On the Cortex-M33, keyed by its own input it costs what the unkeyed stage
does, 120 instructions a sample. A mono key adds 8, of which making the key inside the
measured region is part. The de-esser costs 136, the 16 more being its high-pass, a
section a channel; in `q31` it costs 264, with the copy and the section in Q4.27. The
numbers are from bench runs
[49009343411](https://github.com/tap/catenae/actions/runs/49009343411) and
[48897040871](https://github.com/tap/catenae/actions/runs/48897040871), recorded in
`bench/README.md`.

### What was given up

**The key is not delayed to meet the audio.** A latency ahead of the keyed stage, or in
the key's own path, is the caller's to match, as the 48 frames are here. A key that
arrives late lets an onset through before the gain falls.

**A flush has no key.** A flush runs with no input, so the keyed stage reads its key as
silence, and a filter over the key is fed silence. A compressor's reduction then
releases; an expander keyed by silence closes.

**A keyed stage follows only stages that keep frames in step.** Behind a segmented
stage or a change of rate, or inside `parallel` or `oversample`, it is refused: such a
chain does not compile.

**One key to a stage.** The key is in the stage's sample type and interleaved, and the
filter over it is a frame-synchronous stage of ratio 1 with no control and no key of
its own.

`expander` and the leveler of [Leveling](leveling.md) take the same four forms, so a
gate opens on a kick and a leveler follows a key's level.

The cards are on the pages of [`detect.h`](api/detect_8h.html),
[`compressor.h`](api/compressor_8h.html), [`expander.h`](api/expander_8h.html) and
[`agc.h`](api/agc_8h.html), the rules a key keeps on
[the control contract's page](api/control_contract.html), and the words are in the
[glossary](glossary.md).

[Its notebook](https://github.com/tap/catenae/blob/main/notebooks/ducking.ipynb) measures this page's numbers again, on the shipping code.
