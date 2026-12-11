<!-- Copyright 2026 Timothy Place -->

# A voice

[Test signals](test_signals.md) made a sine whose every number is known. A synthesizer's
voice starts from richer shapes: a saw, a pulse, a triangle. Each has edges, and an edge
is what a sampled signal cannot hold. This page makes a saw at 440 Hz on a stereo bus at
48 kHz three ways: with its frequency moved by another oscillator, frequency modulation
or FM; restarted by a second oscillator, hard sync; and made at twice the rate for fewer
aliases.

## What you would naturally write

You would keep a phase that grows by the frequency each frame and wraps at 1, and write
the saw straight from it.

```cpp
float phase = 0.0f; // cycles, on [0, 1)

float next_saw(float hz) {
    phase += hz / 48000.0f;
    if (phase >= 1.0f) {
        phase -= 1.0f;
    }
    return 2.0f * phase - 1.0f;
}
```

A pulse compares the phase with its width, and a sine is `sinf` of it. For FM the
frequency is read from a second such function each frame. For sync the phase is set to 0
in the frame where the other oscillator's phase wraps.

## What it costs on the target

The example runs each of its chains for two seconds in callbacks of 64 frames, and
measures the second.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target catenae_example_voice
build/examples/catenae_example_voice
```

```text
fm: the carrier from 220.0 Hz to 660.0 Hz, its largest sample 0.4936
sync: 440 restarts in a second, the largest sample 0.4787
twice: into down2 the largest sample 0.5554, 9.5 frames late; into iir_down2 0.6639, 1.2 frames late
CATENAE_EXAMPLE_DONE ok=1
```

Against it, the function above costs in three ways.

- **A sampled edge aliases.** A saw's step holds harmonics without end. Those above
  Nyquist fold back below it, at frequencies that are no multiple of the pitch. The
  notebook samples a saw at 3520.8 Hz with an
  exact phase and no correction: its largest alias below 20 kHz stands -18.1 dB from
  its largest harmonic.
- **A restart falls on a whole frame.** The other oscillator wraps somewhere between
  two frames, and the phase is set to 0 at the next one. Every restart is one more
  uncorrected step, and its time is wrong by up to a frame, differently each cycle.
- **The phase and the sine are [Test signals](test_signals.md)' again.** A `float`
  phase rounds at every frame, and `sinf` is the C library's routine inside the deadline.

## What catenae does instead

### An oscillator is a generator

`oscillator<S, Ch, Control>` writes one shape, the same sample on every channel. Its
phase is a 32-bit integer that wraps by itself. Its *design* holds the shape, a
frequency in cycles per sample as `tone`'s is, the amplitude, the phase a reset starts
at and a pulse's width.

An edge is a step, or a turn of the slope: a saw has one step a cycle, a pulse two, and
a triangle two turns. The stage finds the fraction of a frame at which each falls and
corrects the two samples either side of it by a polynomial in that fraction. The
result is the shape convolved with a triangle two frames wide. The step's correction is
Välimäki and Huovilainen's (2007) and the turn's is Esqueda, Välimäki and Bilbao's
(2015), each on two samples. So an edge has no latency, the shape keeps its mean, and
in exact arithmetic no sample passes the amplitude.

The sine has no edge. It is `tone`'s series on the same phase, and the free sine is
`tone` bit for bit.

### A frequency that is a control

```cpp
{{#include ../../examples/voice.h:fm}}
```

The third template argument gives the oscillator a control of `unit::frequency`, as
[the last page's filter](lfo_sweep.md) has. Each frame's value
is that frame's increment of the phase. A negative one runs the shape backwards, so the
modulation may pass through zero. A value outside [-1, 1] is clamped, and one that is
not a number is 0.

The modulator is a chain of one channel: `emit` holding a `tone` of 110 Hz, and an
`offset` that adds the centre, each a fraction of Nyquist too. `emit` declares its
generator's controls as its own, and `name` gives the stage a name the control is
entered by.

### Sync to a phasor

```cpp
{{#include ../../examples/voice.h:sync}}
```

The pair are the *sync source* and the *synced oscillator*. The source is a `phasor`:
a generator that writes its own 32-bit phase as a signal of `unit::phase`, in
half-cycles on [-1, 1). The synced oscillator reads that phase every frame. In the
frame where it rises through 0, the oscillator finds the fraction of the frame at which
it did, from the phase before and after, and restarts there at its design's phase. The
restart's step and its turn are edges like any other, corrected by the same
polynomials. So the restart is placed within the frame and not at its end.

### Twice the rate

```cpp
{{#include ../../examples/voice.h:twice}}
```

Two samples an edge is the cheapest correction, and it leaves aliases. For fewer, the
oscillator runs at 96 kHz, where its harmonics have twice the room before they fold,
and a decimator takes it to 48 kHz. The chain's type has what that means for the
caller: 128 frames in for 64 out, and the decimator's latency, 9.5 frames through
`down2` and 1.2 through the recursive `iir_down2`.

### The callbacks

Every design is a constant, and the memory of each chain is static.

```cpp
{{#include ../../examples/voice.cpp:memory}}
```

```cpp
{{#include ../../examples/voice.cpp:callbacks}}
```

Each chain is headed by an `emit`, whose input is counted and never read. The chain that
makes a control runs first and fills a buffer of 64 values. The voice then writes over its
own buffer and takes the control after `out`, named by its stage and its unit. A control
has one value for each frame, and a count that is wrong is `check::control_length`, or
through the C ABI the status `control_length`.

### What it measures

The notebook reads a period of 65,536 frames. A line on a multiple of the fundamental
is a harmonic, and any other below 20 kHz is an alias. The figure draws a saw at
3520.8 Hz three ways.

![Three spectra of a saw at 3520.8 Hz to 24 kHz: sampled with no correction, by the stage at 48 kHz, and at 96 kHz into down2, the aliases lower in each.](figures/voice/spectra.svg)

| The largest alias against the largest harmonic, dB | 440 Hz | 3520.8 Hz | 7040 Hz |
|---|--:|--:|--:|
| a saw sampled, no correction | | -18.1 | |
| a saw by the stage | -47.4 | -29.2 | -22.7 |
| a saw at twice the rate into `down2` | -69.5 | -52.7 | |
| the same into `iir_down2` | -69.3 | | |

- **A triangle is cleaner, a narrow pulse is not.** A triangle at 440 Hz has its largest
  alias at -84.2 dB: a turn is a gentler edge than a step. A pulse of width 0.05 at
  7040 Hz has -11.2 dB.
- **FM costs no more than the frequencies it visits.** The example's carrier has its
  largest alias at -46.0 dB, and the power of every alias together is -40.7 dB. A
  steady saw's is -43.9 dB at 220 Hz and -39.0 at 660 Hz, the ends of the carrier's
  range.
- **Sync is corrected too.** The example's pair has its largest alias at -39.2 dB and
  every alias together at -36.8.

### What a frame costs

The harness runs 1000 callbacks of 64 stereo frames through each shape, free, at 440
and at 7040 Hz. With no control the stage's loop runs from one edge to the next, so a
frame's cost is a straight line in the edges it holds. The counts are instructions a
stereo frame on the Cortex-M33.

![Instructions a stereo frame on the Cortex-M33 against the fundamental, a rising line for each shape and a level one for the sine: a saw passes the sine at 8.6 kHz, a pulse and a triangle near 3.4 kHz.](figures/voice/cost.svg)

| Shape | at 440 Hz | at 7040 Hz | a frame no edge touches | an edge | passes the sine at |
|---|--:|--:|--:|--:|--:|
| saw | 13.7 | 32.6 | 12.5 | 137.2 | 8576 Hz |
| pulse | 16.1 | 61.8 | 13.0 | 166.3 | 3460 Hz |
| triangle | 16.2 | 62.8 | 13.1 | 169.5 | 3382 Hz |
| sine | 37.0 | 37.0 | | | |

An edge costs 137.2 to 169.5 instructions. The sine, `tone`'s series, costs 37.0 at
any pitch. So at a musical pitch a straight shape is cheaper than `tone`, and its
frame passes `tone`'s only where the edges come often: a saw at 8.6 kHz, and a pulse
and a triangle, with two edges a cycle where a saw has one, at 3460 and 3382 Hz.

A control ends the run from edge to edge: it is read, and its turn taken, each frame.
Under a frequency control a straight shape costs 51.0 to 93.1 and the sine 44.0.
Synced, with the phasor's chain counted, a frame costs 37.7 to 104.1. The saw at twice
the rate into `down2` costs 466.5 a frame out. The numbers are from
[bench run 48702973388](https://github.com/tap/catenae/actions/runs/48702973388),
recorded in `bench/README.md`.

### What was given up

**The aliases rise with the pitch.** Two samples an edge is the only kernel so far. A
saw's largest alias is -47.4 dB at 440 Hz and -22.7 at 7040 Hz, and a narrow pulse is
worse. A test pins the lines.

**The top of the band droops.** Convolving with a triangle is a low-pass: each harmonic
is the ideal shape's times a factor that falls toward Nyquist, -3.30 dB at 16 kHz.

**Twice the rate costs many times more, and rings.** It is 466.5 instructions a frame
against 13.7. The decimator rings at each edge, past the amplitude: the example's saw
reaches 1.111 times it through `down2` and 1.328 through `iir_down2`, and the card
bounds a saw at 1.13 and 1.36. What follows needs that headroom.

**A synced sine is clamped.** A sine restarted beside a peak can pass the amplitude,
and the stage clamps it. The card says by how much it would pass.

**A design made at run time links software `double`.** A design's frequency is a
`double`, realised when the stage is constructed: for a constant, at compile time. A
design made on a core with no double-precision hardware links software `double`, as
`link_gate.AnOscillatorRetunedAtRunTimeLinksSoftwareDouble` shows. A voice that retunes
keeps its design a constant and moves its frequency control.

**It is `float` and `double` only.** A fixed-point chain reaches it through `convert`.
In `float` a phasor writes the top 24 bits of its phase, so an oscillator synced to a
phasor of its own frequency is the free one only within an error the card states.

The cards are on the pages of [`oscillator.h`](api/oscillator_8h.html),
[`phasor.h`](api/phasor_8h.html) and [`emit.h`](api/emit_8h.html), the rules a
generator and a control keep on [the generator contract's](api/generator_contract.html)
and [the control contract's](api/control_contract.html) pages, and the words are in the
[glossary](glossary.md).

[Its notebook](https://github.com/tap/catenae/blob/main/notebooks/voice.ipynb) measures this page's numbers again, on the shipping code.
