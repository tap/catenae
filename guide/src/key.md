<!-- Copyright 2026 Timothy Place -->

# A key

[Writing a controlled stage](writing_a_controlled_stage.md) writes a stage that reads a
control beside its audio. Some stages read a second audio signal instead: a ring
modulator multiplies its input by one, a ducker turns music down by a voice's level, a
gate opens on a kick. That signal is a *key*: a second audio signal a stage reads and
does not output. This page writes a stage of your own that takes one, a ring modulator
on a stereo bus at 48 kHz: `y[n][c] = x[n][c] k[n]`, every channel times a mono key.

## What you would naturally write

A product needs no stage. You would run the chain you have, and in the callback, after
it, multiply its output by the key's buffer in a loop of two lines.

Two things are easy not to think of. The product of two tones holds their sum and their
difference, and a sum can pass Nyquist. And when a filter goes into the chain to stop
that, the audio leaves it late, while the loop still multiplies by the key as it
arrived.

## What it costs on the target

The input is a chord, 440 Hz on the left and 660 Hz on the right at half of full scale,
each with a partial at 20 kHz a tenth as loud. The key is a full-scale tone at 6 kHz.
The notebook measures both mistakes on the shipping code:

```sh
python3 scripts/notebooks.py check key
```

**What folds back.** The partial at 20 kHz times the key holds 14 kHz and 26 kHz, and at
48 kHz a tone at 26 kHz folds to 22 kHz. With nothing ahead of the multiply, both are in
the output at -32.04 dB re full scale, and neither was in the input.

![The left channel's spectrum. The input holds 440 Hz at about -6 dB and a partial at 20 kHz at -26 dB. Times a key at 6 kHz, the output holds 5560 and 6440 Hz at -12 dB and neither 440 Hz nor 6 kHz. The ring modulator alone also holds 14 kHz and 22 kHz, the sum 26 kHz folded, at -32 dB; behind the low-pass both are near -112 dB.](figures/key/spectrum.svg)

A low-pass ahead of the multiply removes the partial. The example's has 63 taps and its
cutoff at a tenth of the rate: +0.01 dB at 440 Hz, -6.02 dB at 4.8 kHz, at most -59.9 dB
from 6.2 kHz up and -80.17 dB at 20 kHz. Behind it the two products are at -112.2 dB.

**What no longer meets.** That low-pass delays the input by 31 frames. The notebook
plays a burst of the chord and a burst of the key over the same 960 frames, from frame
2400, as two signals recorded together. Multiplied by the key as it arrived, the
product runs from frame 2400 to 3359. The input's burst leaves the low-pass 31 frames
later, so the product leaves out the burst's last 31 frames and lets in the filter's
ringing ahead of it. It keeps 96.28 % of the energy the matched product has.

![The end of the burst. The input leaves the low-pass 31 frames late, its burst ending at frame 3391. With the key delayed as much, the product follows the input to its end; without the delay the product stops at frame 3359, 31 frames early.](figures/key/meeting.svg)

## What catenae does instead

### A stage that takes a key

```cpp
{{#include ../../examples/ring_modulator.h:stage}}
```

The base, the ports, the state and the workspace are as
[Writing a stage](writing_a_stage.md) left them. Three things are the key's.

**The key's port.** Beside `input_port` and `output_port` the stage declares `key_port`,
here `port<float, 1>`. A key is audio, in the stage's own sample type, interleaved, and
its channels are its own count: a mono key on a stereo bus is the usual case.

**`run` takes the key after `out`.** Its view holds one value a frame for each of the
key's channels, here one, and frame n's value is for frame n of `in`. A stage that also
takes controls takes them after the key.

**`run_held` is the held form.** It is the work with the key silent. A chain's flush
runs with no input, so it has no key to give, and it calls `run_held`. For this stage
every frame times zero is silence. The stage has no `run` of four arguments, for the
reason [Writing a controlled stage](writing_a_controlled_stage.md) gives: a holder that
knows nothing of keys does not compile around it.

The opt-in is unchanged.

```cpp
{{#include ../../examples/ring_modulator.h:opt_in}}
```

### The chains and the call

```cpp
{{#include ../../examples/ring_modulator.h:chains}}
```

`modulated` puts the low-pass ahead of the ring modulator. The low-pass is 60 dB down
from 6.2 kHz, so the input's sum with any key below 17.8 kHz stays under Nyquist. The
chain's type publishes the key, and that is how its call knows to ask for one.

```cpp
{{#include ../../examples/ring_modulator.cpp:memory}}
```

```cpp
{{#include ../../examples/ring_modulator.cpp:callback}}
```

The key's chain runs first. The audio's chain then takes its input, its output and,
after `out`, the key, named by the stage it is for:
`catenae::key<example::ring_t>(key)`. A chain that also takes controls takes them and
the key in any order. A call that leaves the key out, gives one to a chain that takes
none or names a stage that is not keyed does not compile, and each mistake prints a
message of its own.

The key holds the call's frames times its channels, here 64 values. That length is in
no type, so the chain checks it where the caller's buffers enter, as it checks the
output's room: `check::key_length`. Through the C ABI, which has a kind of row for a
chain that takes a key (`capi/key.cpp`), the same mistake is a status: the notebook
gives 63 values for 64 frames and gets `key_length`, 11, and the handler is never
called.

### Aligning the key

A key's frame n is the audio's frame n at the keyed stage. The chain proves what it can
of that when its type is formed: a key enters only where every stage ahead of its stage
is frame-synchronous and of ratio 1, so each call hands the stage the caller's own
frames. The low-pass qualifies. A decimator ahead of the ring modulator would not, and
the chain would not compile.

The chain does not prove that the key is on time, and it does not delay a key to meet
audio that a latency has delayed. It gives the number instead: `latency_before<T>()` is
the latency of the stages ahead of `T`. Here it is the low-pass's 31 frames, so
`key_path` is a delay of 31, and the listing's `static_assert` holds the two together.
The example reads both at run time and compares them.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target catenae_example_ring_modulator
build/examples/catenae_example_ring_modulator
```

```text
the input reaches the ring modulator 31 frames late; the key 31
left: -12.04 dB at 6440 Hz, -12.04 at 5560; right: -12.03 at 6660, -12.03 at 5340
left: -181.1 dB at 440 Hz, -198.4 at 6000
left: -112.2 dB at 14 kHz, -112.2 at 22 kHz
a flush writes 62 frames, all silent
CATENAE_EXAMPLE_DONE ok=1
```

That is a second of the chord and the key in callbacks of 64 frames. Each channel holds
its tone's sum and difference with the key, each at half the product of the two
amplitudes: 0.5 times 1, halved, is 0.25, or -12.04 dB. Neither the chord's tone nor the
key is left: the notebook bounds both more than 150 dB down. With the key delayed, the
burst's product runs from frame 2431 to 3390, with the input.

The last line is the flush. The low-pass's tail of 62 frames reaches the ring modulator
held, its key silent, and what leaves is silence.

### The card and the battery

```cpp
{{#include ../../examples/ring_modulator.h:card}}
```

The card has one row more than a plain stage's, `Key`: its channels, what it does to
each frame, and what the held form writes. The limits are the two a caller must know.
The stage band-limits nothing, so sums past Nyquist fold back unless the caller filters
ahead, as `modulated` does. And a NaN or an infinity in either signal spoils its frame,
even where the other is 0.

The generic tests drive a stage's `run`, and this `run` wants a key, so the battery
first says what the key is: a function from a frame's index to the key's value there.

```cpp
{{#include ../../examples/ring_modulator_battery.cpp:signals}}
```

```cpp
{{#include ../../examples/ring_modulator_battery.cpp:battery}}
```

The first test is the four of [Writing a stage](writing_a_stage.md), each given the key;
`splitting_is_bit_exact` divides the key with the audio. The second runs two checks a
key shares with a control. Under a key that does not move, 0.25 at every frame, the
stage must be the library's `gain` at that level, bit for bit. And `run_held` must be
`run` with the key silent, from reset and after any frame.

```cpp
{{#include ../../examples/ring_modulator_battery.cpp:chain_tests}}
```

These two test the example's chains. An impulse that enters at frame 100 leaves the
low-pass's centre tap at frame 131, and there it is multiplied by the key's value from
frame 100. And a flush writes only silence. The battery runs with the library's own on
every leg.

### What was given up

**The key is not delayed to meet the audio.** A latency ahead of the keyed stage, or in
the key's own path, is the caller's to match, as the 31 frames are here.

**A flush has no key.** The keyed stage reads its key as silence, whatever the key's
last frames were. Here that means the input's last 31 frames, still in the low-pass
when the input ends, leave as silence. A caller who wants them multiplied runs `process`
over 31 more frames of silence, through both chains: the key's delay holds its last 31
frames too.

**A keyed stage follows only stages that keep frames in step.** Behind a segmented
stage or a change of rate, or inside `parallel` or `oversample`, it is refused: such a
chain does not compile.

**One key to a stage.** A stage declares one `key_port`, in its own sample type and
interleaved.

The keyed dynamics stages, a compressor that ducks one signal under another and a
de-esser, are [catedyn](https://github.com/tap/catedyn)'s, a
[companion library](about.md#companion-libraries). The rules a key keeps are on
[the control contract's page](api/control_contract.html), and the words are in the
[glossary](glossary.md).

[Its notebook](https://github.com/tap/catenae/blob/main/notebooks/key.ipynb) measures this page's numbers again, on the shipping code.
