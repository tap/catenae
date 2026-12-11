<!-- Copyright 2026 Timothy Place -->

# Test signals

A test signal is worth what is known about it: its frequency, its level, its peak, and
whether the next run makes the same samples. catenae's *generator* makes one: it writes
a signal and reads no audio. Each generator's numbers are on its card, and a test pins
them.

The library ships four: `tone`, a sine; `noise`, uniform white noise; `pink_noise`, at a
set RMS level and a set crest factor; and `impulse_train`, a click. The example uses
three of them, in four chains.

## What you would naturally write

You would write three small functions, each called before the chain to fill its input.

The tone keeps a `float` phase. Each sample is `std::sin` of the phase, which then grows
by the frequency's share of a cycle. The noise is `rand()`, scaled into (-1, 1). The pink
noise is that noise through a filter whose coefficients came from a page found online,
with a gain in front that was turned until the meter looked right.

## What it costs on the target

The three functions cost in four ways.

- **A `float` phase drifts.** Left to grow, it loses a bit of resolution each time it
  doubles, until the increment no longer moves it. Wrapped by subtraction, it rounds at
  every sample and keeps each error.
- **`std::sin` is a library routine, inside the deadline.** It is `double` unless you say
  otherwise, and on a core whose floating-point unit is single precision a `double` is
  software. [What arithmetic costs](what_arithmetic_costs.md) has what that costs.
  `sinf` stays in `float`, and is still the target's C library's routine.
- **`rand()` is another sequence on another target.** Each C library chooses its own, and
  may give as few as 15 bits. A test cannot pin the noise, and a run on the device cannot
  be compared with one on the host.
- **Nobody said how high it goes.** A filtered noise has a level someone measured once
  and a peak nobody did. Whether it clips the converter it feeds is found on the device.

## What catenae does instead

### A generator, and a stage that holds it

A generator is a configuration and a state, as a stage is: a small constant, and plain
storage. It has an output port and no input port, so no ratio, latency or tail; it may
take controls. It is asked for frames and writes exactly that many.

A chain is made of stages, and a stage has an input. `emit` is the stage that holds a
generator. It writes one generated frame for each frame that arrives. The arriving frames
are counted and never read: they are the generator's clock.

```cpp
{{#include ../../examples/test_signals.h:source}}
```

`emit` is 1:1 and in place, and so is `gain`. A chain headed by an `emit`, with every
stage in place, runs over the buffer it fills: `process(memory, out, out)`. The `emit`
has a name, `example::noise`, a type that is only declared: the chain's
`stage<example::noise>()` finds it, and `generator()` is what it holds.

The four chains are constants in a header, `examples/test_signals.h`. Its one include
from the library is `catenae/catenae.h`, which is every public header. A header that
defines a stage includes `catenae/stage.h`.

### A level and a crest factor make a design

`pink_noise`'s RMS level and crest factor are a *spec*. Its *design* is what `from_spec()`
makes of one, off the audio path, and `from_spec()` can fail. The header's source is a
constant, so `examples/test_signals.cpp` sets the design on a copy of it, `s_source`.

```cpp
{{#include ../../examples/test_signals.cpp:design}}
```

`design_the_source` is called before the audio starts. The example asks for 0.1 RMS,
-20 dB re full scale, at a crest factor of 6 dB. Then it asks for 2 dB and is refused: a
crest factor is from 3 to 12 dB. The refused call changes nothing.

The run's first line is the source, measured over 2^16 frames:

```text
pink noise, 0.1 RMS at 6 dB: RMS -19.77 dB re full scale, peak 0.1995, crest factor 5.77 dB
```

The peak is exact. 0.1995 is 0.1 x 10^(6/20), the design's `peak()`: every sample is
within it, and the largest reaches it. The RMS is 0.23 dB high, so the crest factor reads
0.23 dB low. That is the length of the run. 2^16 frames are 1.4 s at 48 kHz, and over a
short stretch a noise's RMS varies as noise does: by 0.3 dB over 2^18 frames, the card
says. It holds the level and the crest factor within 0.1 dB over 2^22 frames, 87 s at
48 kHz. The notebook's runs agree: its level is 0.23 dB high over 2^16 frames, 0.04 dB
low over 2^18 and 0.05 dB high over 2^22.

`tone` and `noise` need no designer: their designs are the few numbers themselves, as a
`gain`'s is. Their cards answer the costs above.

- **`tone`**: the phase is a 32-bit integer that wraps, so the tone never drifts. The
  frequency is realised to a step of 2^-32 of the rate, 11 µHz at 48 kHz. The sine is
  its Taylor series over a quarter wave, 7 terms in `float`. No sample exceeds the
  amplitude, and in `float` what is not the tone is at least 140 dB below it. The
  notebook measured 148.0 dB.
- **`noise`**: xorshift32 (Marsaglia, 2003), a sequence for each channel, from a
  configured seed. The samples are a function of the seed alone, so a test can pin them.
  Every sample is inside the amplitude, and the RMS is the amplitude over the root of 3.

### Why the clip is last

A *crest factor* is a signal's peak over its RMS, in dB: 3.01 for a sine, 4.77 for
uniform noise. Noise through a filter has no such number of its own: wait longer and a
higher peak arrives. A noise meant to load an amplifier or a loudspeaker is wanted the
other way round, at a known peak for a known RMS.

So `pink_noise` shapes the spectrum first, applies one gain, and clips at `peak()` last.
A filter after a clip raises the crest factor again. The same holds in your chain: the
`gain` after the `emit` moves the peak and the RMS together, and a filter there would
not keep the 6 dB.

The clip has a cost, and the card states it. Before the clip, the power falls 3.01 dB an
octave within 0.07 dB peak to peak, from 15.3 Hz at 48 kHz to the Nyquist frequency. A
clip tilts that up. Against the same noise at 12 dB, the octaves move by at most
+0.03 dB at 9 dB, by +0.25 and -0.1 dB at 6 dB, the top octave most, and by +1.1 and
-0.5 dB at 3 dB.

![Pink noise's power per octave at a crest factor of 12 dB, level within 0.2 dB, and the same noise at 9, 6 and 3 dB against it: the top octave rises most.](figures/test_signals/tilt.svg)

The figure is the notebook's measurement, within those limits: its top octave rises by
+0.03, +0.22 and +1.02 dB, and at 3 dB its lowest octaves fall by up to 0.31 dB.

### A pilot under a programme

`overlay` is the other stage that holds a generator. It adds the generator's frames to
the audio passing through.

```cpp
{{#include ../../examples/test_signals.h:pilot}}
```

The tone is 1 kHz at 48 kHz with an amplitude of 0.001, 60 dB below full scale. The
example passes a constant 0.25 through the chain. The `gain` halves it, and the output
stays within the tone's amplitude of that 0.125:

```text
pilot under a programme: the output is half the programme within 0.001000
```

`overlay` is 1:1 and in place, with a latency of exactly 0, as `emit` is. Its workspace
is 64 generated frames: a call is taken a chunk at a time.

### A click reads a latency

```cpp
{{#include ../../examples/test_signals.h:click}}
```

An `impulse_train` writes its amplitude every `period` frames and 0 between. With a
period of 0, as here, it is one impulse at frame 0 and silence after it. The assertion
says where it should come out: the chain's `exact_latency`
([Rate and latency](rate_and_latency.md)), which is the delay's 32 and nothing from the
`emit`. The run checks that by looking for the first frame that is not zero.

```text
click through a 32-frame delay: found at frame 32
```

### A chain that is not in place

The generators write `float` or `double`. A fixed format is reached through `convert`
after the `emit`.

```cpp
{{#include ../../examples/test_signals.h:sixteen}}
```

This chain reads `float` and writes `q15`, so it cannot run over one buffer. It is given
a constant buffer of 64 floats, purely as its clock. Their values are never read.

```cpp
{{#include ../../examples/test_signals.cpp:sixteen_callback}}
```

```text
tone at 16 bits: frames 0, 16, 32, 48 are 0 32767 0 -32768
```

The tone's period is 64 frames. Its highest sample is +1.0, which 16 bits cannot hold,
so `convert` saturates it at 32767. Its lowest is -32768, the format's -1.0. A tone that
must not touch the limit is given a smaller amplitude: no sample exceeds it.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target catenae_example_test_signals
build/examples/catenae_example_test_signals
```

### What a frame costs

The harness runs each generator, stereo, over 1000 callbacks of 64 frames. The numbers are
[bench run 47980779055](https://github.com/tap/catenae/actions/runs/47980779055)'s, in
`bench/README.md`. These reproduce the M33's counts, then its sizes
([Measuring](measuring.md) has the scripts).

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

- **A frame of `tone` is 41 instructions on the M33**, of `noise` 29, of the example's
  source 146, of the pilot 81, its programme's noise included. On the M55 the source
  is 209; on the soft-float M4 the tone is 713, the source 3,770.
- **On the M33 the source holds a state of 104 bytes and a workspace of 516**, the
  pilot's chain 28 and 1,032. Each callback reaches 176 bytes of stack, static and
  painted; their code is 874 and 826 bytes. The link-stage gate finds no software
  `double`.
- **`pink_noise`'s `from_spec()` is 803,888 instructions on the M33 at worst**, and 304
  bytes of stack by the static measure, 280 painted. It works in `double`, software on
  that core; on the M55, whose unit has `double`, it is 17,009. One `from_spec()` on the
  M33 costs 5,511 frames of the pink noise, 0.11 s at 48 kHz: hence `design_the_source`
  before the audio starts.

## What a generator is not

- **A voice.** A voice that is triggered, or an oscillator whose pitch is a signal, has
  an input. It is a stage, and its input port carries its control.
- **A source of randomness.** The noise repeats after 2^32 - 1 frames, 24.9 hours at
  48 kHz, and xorshift32 is not a cryptographic source.

The cards are on the pages of [`emit.h`](api/emit_8h.html),
[`overlay.h`](api/overlay_8h.html), [`tone.h`](api/tone_8h.html),
[`noise.h`](api/noise_8h.html), [`pink_noise.h`](api/pink__noise_8h.html) and
[`impulse_train.h`](api/impulse__train_8h.html). The generator contract is
[its own page](api/generator_contract.html).

[Its notebook](https://github.com/tap/catenae/blob/main/notebooks/test_signals.ipynb) measures this page's numbers again, on the shipping code.
