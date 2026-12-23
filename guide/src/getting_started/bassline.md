<!-- Copyright 2026 Timothy Place -->

# A bassline

[The first sound](first_sound.md) never changes: its pitch and its corner are fixed where
the stages are made. A bassline needs both to move, the pitch at each note and the corner
all the time. This page moves them with *controls*.

## A control

A control is a signal a stage reads beside the audio: one value a frame, in a stated
unit, passed in the same call. The stage uses frame n's value for frame n, so nothing
steps at the edge of a buffer.

A stage takes a control only if its type says so. The oscillator and the filter each have
a form that takes a frequency:

```cpp
{{#include ../../../tutorial/bassline.cpp:types}}
```

## The stages

```cpp
{{#include ../../../tutorial/bassline.cpp:design}}
```

Two things differ from the first page. The filter's `from_spec` takes a second argument,
the range its corner may move over, 60 Hz to 6 kHz. A control outside the range is held
at its nearest end. And the oscillator is made from a design with no frequency, since the
control gives one every frame. A design's default shape is a saw.

## The tune

```cpp
{{#include ../../../tutorial/bassline.cpp:tune}}
```

The tune is sixteen MIDI note numbers, each a sixteenth-note at 120 beats a minute, which
is 6,000 frames at 48 kHz. The loop fills two buffers, a value for every frame of the
eight seconds.

`pitch` is the note's frequency. `cutoff` is the filter's corner: `pluck` starts each
note at 1 and falls, so every note opens the filter and lets it close, and `sweep` rises
and falls once over the whole eight seconds, opening it further in the middle.

Note the helper. A design or a spec takes cycles per sample, 1/2 at Nyquist. A control
of `unit::frequency` takes a fraction of Nyquist, 1 at Nyquist, and
`fraction_of_nyquist(hertz, rate)` makes one. There are two units and a helper for each.
The wrong one still compiles, and plays an octave off.

## The call

```cpp
{{#include ../../../tutorial/bassline.cpp:process}}
```

Each control follows the output, and names the stage it is for by that stage's type and
its unit. `control<saw_t, unit::frequency>(pitch)` reaches the oscillator inside the
`emit`, which answers to the type of what it holds. The order of the controls does not
matter. Each must hold a value for every frame of the call. Here the values come from a
loop; in [A filter an LFO sweeps](../lfo_sweep.md) a second chain makes them.

## Hear it

```sh
cmake --build build-tutorial --config Release
cd build-tutorial
./bassline
```

`bassline.wav` is eight seconds: the phrase four times, each note plucked, the tone
brightening toward the middle and darkening again. The notes run into each other, because
nothing here turns the saw off; the falling corner is what separates them. The last page
gives each note an end.

Try another tune: change the numbers in `tune`. 33 is the A of the first page, and 12
more is an octave up.

Next, the same sound [through the sound card](live.md).
