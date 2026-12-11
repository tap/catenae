<!-- Copyright 2026 Timothy Place -->

# A filter an LFO sweeps

[A filter that moves](filter_sweep.md) changed a filter's cutoff by giving it a new
design, once a callback, and ramping to it. Some cutoffs move faster than that, and by a
signal: a low-frequency oscillator, an LFO, turns one up and down without pause, and an
envelope does the same. This page takes the same resonant low-pass, on a stereo bus at
48 kHz, and lets an LFO of 0.5 Hz sweep its cutoff two octaves each way about 1 kHz. The
cutoff is a *control*: a value every frame, which enters the chain beside the audio.

## What you would naturally write

You would keep the last page's filter and feed it from the LFO. Each callback reads the
oscillator once, makes a design at that cutoff and sets it, and the stage ramps to it
over the callback. Or, to follow the oscillator exactly, the audio thread computes the
filter's numbers itself at every frame, a `tan` each.

Both put the oscillator outside the chain, as a function called before it, with a phase
of its own to keep.

## What it costs on the target

The example sweeps a 1 kHz tone at -20 dBFS through the filter for two of the LFO's
periods of 2 s, in callbacks of 64 frames, and measures the second.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target catenae_example_lfo_sweep
build/examples/catenae_example_lfo_sweep
```

```text
cutoff: 250.0 Hz to 4000.0 Hz
tone: +12.1 dB with the cutoff at 1035 Hz, -23.6 dB at 250 Hz
CATENAE_EXAMPLE_DONE ok=1
```

The tone rises to the resonance of a low-pass at Q 4 as the cutoff passes just above it,
and falls as the cutoff goes two octaves below. The notebook runs the same sweep three
more ways and sets each against the filter the sweep stands for: one section designed in
`double` at every frame from the LFO's cutoff, its state carried.

| The cutoff reaches the filter as | from that filter, dB |
|---|--:|
| a design a callback, jumped to | -36.7 |
| a design a callback, ramped to over the callback | -96.8 |
| a control, a value a frame, in `float` | -127.0 |
| a control, in `q31` | -144.9 |

- **A design a callback follows the LFO in straight lines.** Ramped to, each design is
  exact when its ramp lands, and between two of them the filter's numbers move linearly
  while the oscillator does not. That is -96.8 dB here, at half a hertz and 64 frames; a
  jump at each callback is the last page's buzz, -36.7 dB.
- **Every design is a call of the designer.** The last page counts one. A sweep that
  never rests makes one at every callback for as long as it runs, on the audio thread,
  where its `tan` does not belong, or on a control thread, whose designs arrive at
  whichever callback takes them and are in no fixed time with the audio.
- **A `tan` at every frame is the maths library on the audio path**, at the rate of the
  audio.

## What catenae does instead

### A filter whose cutoff is a control

The stage is the last page's `svf` with one more template argument. Its design is made
from the same spec and, beside it, a *range*: the lowest and highest cutoff the control
may ask for.

```cpp
{{#include ../../examples/lfo_sweep.h:filter}}
```

The designer checks the design over the whole range. It reports the latency and the tails
over the range and not at one cutoff, and in fixed point it refuses a range whose states
it cannot hold. So the table in flash is the design for any value the control takes, and
no designer runs while the filter does. The battery checks the table against `from_spec()`
on every CI leg.

Each frame the stage takes the filter's `g` from a fit of the control's value, one
division, once for both channels. It calls no `tan` and nothing else of the maths
library. The resonance, `k`, and the mixes stay where the design puts them. A new design
may still be set between calls, and they are ramped to it as before.

A control has a *unit*, which is a type. This one is `unit::frequency`: a fraction of
Nyquist, so 1 kHz at 48 kHz is 1000/24000. The spec and the range are written as the
last page's are, as fractions of the rate, and the table holds the range's ends in the
control's unit.

### The LFO is a chain

A control is a signal of one channel, so stages make it.

```cpp
{{#include ../../examples/lfo_sweep.h:lfo}}
```

Read left to right it is the sentence above. `emit` holds a generator, here a sine of
0.5 Hz between -1 and 1, as [Test signals](test_signals.md) describes. A gain of 2 makes
that two octaves each way. `offset` adds the centre, and `octaves_to_frequency` takes
octaves to a frequency. Octaves are a unit too, counted from Nyquist: 0 is Nyquist, -1
half of it, and 1 kHz is log2(1000/24000), -4.585.

Sweeping in octaves is what makes the sweep even to the ear, 250 Hz to 1 kHz taking as
long as 1 kHz to 4 kHz. `octaves_to_frequency` computes 2 to the power of its input
without the maths library, and its output port is a control of `unit::frequency`. The
chain's type carries the unit: a control of octaves does not join a stage that takes a
frequency, and the mistake does not compile.

### The callback

Both chains are constants, and the memory of each is static.

```cpp
{{#include ../../examples/lfo_sweep.cpp:memory}}
```

```cpp
{{#include ../../examples/lfo_sweep.cpp:callback}}
```

The LFO's chain runs first and fills a buffer of 64 cutoffs. Its input is a buffer that
`emit` counts and never reads. The filter's chain then takes the audio and, after `out`,
the control, named by the stage it is for and its unit. A chain with several controls
takes them in any order, and a call whose controls are not the chain's does not compile.

The control has one value for each frame of `in`. The chain checks its count where the
caller's buffers enter, as it checks the output's room: `check::control_length`. Through
the C ABI the same mistake is the status `control_length`.

A control's frame n is the audio's frame n. The chain proves that when its type is
formed: a control may enter only where every stage ahead of its stage is
frame-synchronous and of ratio 1, and here the filter is first.

### What it measures

![A 1 kHz tone's level at each callback over one period of the LFO, beside the same filter at rest at that callback's cutoff, with the cutoff from 250 Hz to 4 kHz on a second axis: the two curves lie together, rising to +12.1 dB as the cutoff passes the tone.](figures/lfo_sweep/sweep.svg)

- **The sweep is the filter at each cutoff.** At every callback of the second period the
  tone's level is within 0.4 dB of the same filter at rest at that callback's cutoff.
  The figure draws both.
- **A control is closer than a design a callback.** In `float` the controlled stage is
  -127.0 dB from the filter designed in `double` at every frame, where the ramped
  designs were -96.8, and in `q31` it is -144.9 dB.
- **A control outside the range is its nearest end.** The notebook holds the control at
  Nyquist, far past it and at infinity, and gets the bits the range's highest cutoff
  gives; at 0, below it and at NaN, the bits its lowest gives. `octaves_to_frequency`
  gives 1, Nyquist, for any input at or above 0 octaves, so an LFO that swings too far
  stops at the range's top.

### What a frame costs

The harness runs 200 callbacks of 64 frames through a Butterworth low-pass of two
sections whose cutoff is a control: held still, swept slowly, and moved at every frame.
The counts are instructions executed a frame on the Cortex-M4F, at one channel.

| Format | at rest | slow | fast |
|---|--:|--:|--:|
| `float` | 78.9 | 78.9 | 78.9 |
| `q31` | 645.7 | 786.8 | 840.9 |
| `q15` | 409.4 | 550.0 | 604.5 |

In `float` a frame costs the same wherever the control is, and less than a frame of
the designed filter of the same two sections, `svf<float, Ch, 2>`, inside a ramp such
as the last page's: 101.3 there, and at eight channels 444.3 against 466.7. So a filter swept at every frame is no dearer than one ramped between
posted designs. In fixed point a moving cutoff costs more than a still one. A section
keeps its reciprocal while its divisor holds, follows a small move with two Newton
steps and takes the reciprocal again past that. The soft-float M4 computes `float` in
software, 2,743.0 instructions a frame at rest. The numbers are from
[bench run 48659255941](https://github.com/tap/catenae/actions/runs/48659255941),
recorded in `bench/README.md`.

### What was given up

**The range is fixed when the design is made.** The stage clamps to it and does not
follow a control past it. A wider range is a new design, and the tails the design
reports are the longest in the range, here those at 100 Hz, wherever the control
actually goes.

**At rest it is the fit's filter.** A control that does not move gives the filter of the
fit's `g`, not of the designer's `tan`: the designed filter within the fit's error in
the cutoff.

**The designer counts at points, with the control still.** In fixed point it counts
what the states can reach at corners across the range and adds a margin, and its
latency and tails are taken at points too. Its card says what lies between them. Under
a moving control a fixed-point state can pass the count and saturate.

**Nothing band-limits a fast control.** A control at audio rate makes components at
sums and differences of its frequencies and the audio's.

**A control is not delayed to meet the audio.** After a stage with latency the audio is
late and the control is not; the chain says by how much, and does not move the control.
A controlled stage behind one that bursts or changes the rate, or inside `parallel` or
`oversample`, is refused: such a chain does not compile. A flush takes no control:
the stage runs its tail with the last value held.

The cards are on the pages of [`svf.h`](api/svf_8h.html),
[`svf_controlled_design.h`](api/svf__controlled__design_8h.html),
[`octaves_to_frequency.h`](api/octaves__to__frequency_8h.html) and
[`offset.h`](api/offset_8h.html), the rules a control keeps on
[the control contract's page](api/control_contract.html), and the words are in the
[glossary](glossary.md).

[Its notebook](https://github.com/tap/catenae/blob/main/notebooks/lfo_sweep.ipynb) measures this page's numbers again, on the shipping code.
