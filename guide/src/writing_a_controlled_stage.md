<!-- Copyright 2026 Timothy Place -->

# Writing a controlled stage

[Writing a stage](writing_a_stage.md) wrote a stage of your own, its card and its battery.
This chapter writes one that takes a *control*: a signal read beside the audio, one value
a frame, in a stated unit. [A filter an LFO sweeps](lfo_sweep.md) used the library's;
here the stage is yours.

The stage is an amplifier, `y[n] = g[n] x[n]` on every channel, its level `g` a control.
The ports, the arrival numbers, latency, tails and `is_stage` are as the last chapter
left them. This one covers what a control adds, each member documented on
[the control contract's page](api/control_contract.html).

## A level a frame

You would naturally keep the `gain` you have and move its level. A level is part of a
design, so each callback sets a new one.

A design is set between calls. It moves once a callback, and the output steps at the
callback's edge: at 64 frames and 48 kHz, 750 steps a second. A ramp hides the step, as
[A filter that moves](filter_sweep.md) does, and then the level follows its source in
straight lines. A fast envelope, or a level that moves at audio rate, does not survive
that.

A control is the level at every frame. It enters the chain's call beside the audio, and
the stage reads frame n's value for frame n. Nothing is set and nothing is ramped.

## The contract

Here is the whole stage.

```cpp
{{#include ../../examples/amplifier.h:stage}}
```

The base is `catenae::one_to_one_immediate`: a stage that keeps pace frame by frame, with
no latency and no tail. Four things are new.

**The control port.** `controls` lists the stage's control ports, here one:
`control_port<float, unit::level>`. A control port is a port of its own kind, a single
channel whose type carries a *unit*. A level is a linear factor. A unit means the same
number in every sample format, and a chain's type proves that a level goes only where a
level is taken.

The control is absolute: the level itself, not a modulation about some level the stage
is configured with. This stage is configured by nothing. So the stage states the range it
accepts and clamps to it, here [0, 1], because a control comes from outside and may
hold anything. A value that is not a number goes to the safe end, silence. That is why
`clamp` is written as it is: a NaN fails every comparison, so it fails `c >= 0.0f` and
falls to 0. Written as `c < 0 ? 0 : c > 1 ? 1 : c`, the NaN would pass through.

**`run` takes the control after `out`.** Its view holds one value for each frame of
`in`, whatever the channel count. The level is derived once a frame and applied to every
channel of that frame: a control drives the whole stage.

**The state remembers the last level, and rests at 1.** The first difference declared
`rests_at_zero`. This stage cannot: all-zero storage would be a level of 0, silence. So
it writes `reset`, the other of the two ways to rest.

**`run_held` is the held form.** It is the work with the control held at the value its
last frame had, or at the rest value before any frame. Two callers need it. A chain's
`flush` takes no control: the input has ended, so there is no frame to give one for, and
the chain runs the stage held. And a holder that carries a control calls it in a
`run_held` of its own.

The stage has no `run` of four arguments, and this is deliberate. Every stage without a
control has one, and a holder written before controls existed calls it. If the held form
had that signature, such a holder would compile around your amplifier. It would publish
no control, so the chain would never ask for one, and the stage would run held for every
frame: an amplifier stuck at 1, with no error anywhere. With the held form named apart,
that holder does not compile, and its author decides whether to carry the control or
refuse it. [The contract page](api/control_contract.html) gives the
argument in full.

`catenae::stage_traits` checks all of this as it checks the rest: a stage with
`controls` and no `run_held`, or with a `run` of four arguments, fails to compile with a
message that says so. The opt-in is the last chapter's.

```cpp
{{#include ../../examples/amplifier.h:opt_in}}
```

A stage may also have an *event*, a member that acts on its state between calls: a
trigger, a note that begins. This one has none. Events have a section of
[the same page](api/control_contract.html).

### Joining a chain

```cpp
{{#include ../../examples/tremolo.h:chain}}
```

`tremolo` puts the amplifier behind a `gain` of a half. The `static_assert` shows what
the chain's type now says: its `controls` hold one entry, the amplifier's level. A holder
*publishes* the controls of what it holds, and that is how a chain knows what its call
must be given.

A control may enter only where every stage ahead of its stage is frame-synchronous and
of ratio 1. Then each call hands the stage the caller's own frames, and the control's
frame n is the stage's frame n. A `gain` qualifies. A decimator ahead of the amplifier
would not, and the chain would not compile. The rule, and which holders carry a control,
are on [the contract page](api/control_contract.html).

`depth` makes the level, and it is an ordinary chain. A control port joins a plain mono
port of its format, so the library's mono stages make controls: `emit` of a `tone` at
4 Hz and half of full scale, then an `offset` of a half, swings between 0 and 1.

```cpp
{{#include ../../examples/writing_a_controlled_stage.cpp:memory}}
```

```cpp
{{#include ../../examples/writing_a_controlled_stage.cpp:callback}}
```

Each callback runs `depth` first, into a buffer of 64 levels, then the tremolo. The
control is named by its stage's type and its unit:
`control<example::amplifier<2>, catenae::unit::level>(level)`. A chain with several
takes them in any order after `out`. A call without the control does not compile. Its
count, one value for each frame of `in`, is checked where the caller's buffers are, at
the boundary, as `check::control_length`. A chain with two amplifiers would need to tell
them apart, by a name from `catenae::named`.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target catenae_example_writing_a_controlled_stage
build/examples/catenae_example_writing_a_controlled_stage
```

```text
tremolo: the loudest callback's largest sample 0.4999, the quietest's 4.1e-05
CATENAE_EXAMPLE_DONE ok=1
```

That is a second of a full-scale 440 Hz tone in callbacks of 64 frames: the gain's half
at the level's crest, near silence at its trough. The notebook runs the same chain
through the C ABI and finds every frame to be the input, halved, times the control at
that frame, bit for bit. No callback's edge shows.

## The card

```cpp
{{#include ../../examples/amplifier.h:card}}
```

The fields are the last chapter's, with one more row. `Controls` says what a caller must
know to drive the stage: the range, that it clamps, what a NaN becomes, and what
`run_held` holds. `State` says the rest is 1 and not zero.

The limits are two.

A step in the control steps the output. The stage smooths nothing, by design: a control
is the level itself. A host that wants no click makes a smooth control, as `depth` does.

A NaN or an infinity in the input spoils its own frame, even at a level of 0. Zero times
infinity is not a number, so a closed amplifier does not stop a bad frame. It has no
memory of the audio, so the next frame is finite again.

![The card measured through the tremolo: a 440 Hz tone whose level, a 4 Hz tone, rises and falls between silence and 0.5; controls of 9, -3, NaN, infinity and 0.5 come out as 0.5, 0, 0, 0.5 and 0.25 for an input of 1; a control that steps from 0 to 1 at frame 8 steps the output in the same frame.](figures/writing_a_controlled_stage/card.svg)

The notebook measured each panel on the shipping chain, whose gain halves everything:
the clamp's 1 reads 0.5, and a control of 0.5 reads 0.25. The step lands at frame 8, the
frame the control steps in.

## The battery

The generic tests drive a stage's `run`, and this stage's `run` wants a control. So the
battery first says what the control is.

```cpp
{{#include ../../examples/amplifier_battery.cpp:signals}}
```

A signal is a function from a frame's index to the control's value. The harness calls
it for whichever frames it is about to pass, so it drives the control as a chain would,
however it divides the input. `moving` changes at every frame, so a stage that read the
wrong frame's value would show. `wild` leaves the range both ways and is a NaN at some
frames.

```cpp
{{#include ../../examples/amplifier_battery.cpp:battery}}
```

The first test is the last chapter's four, each given `signals(moving)`.
`splitting_is_bit_exact` now divides the control with the audio.

The second test runs three checks a control has of its own.

- **`steady_control_is_its_design`** holds the control at 0.25 and compares the output
  with the library's `gain<float, 2>{0.25f, 0}`, bit for bit. Under a control that does
  not move, a controlled stage must be the designed stage: a reference you did not
  write.
- **`held_is_run_repeating`** checks the held form against `run`. From reset, `run_held`
  must equal `run` with the control at rest, here 1. After some frames of `moving`, it
  must equal `run` with the control repeating its last value. It catches a `run` that
  forgets to store the level, and a `reset` at the wrong one.
- **`wild_control_is_clamped`** drives the stage with `wild`. The output must be finite,
  and equal to the output for the control passed through `clamp` first. It catches the
  NaN that slips past a comparison.

As before, none of these knows what an amplifier is.

```cpp
{{#include ../../examples/amplifier_battery.cpp:card_tests}}
```

These are the card, line by line, each a known input and a known output: the arithmetic,
the clamp, the rest and the hold, the step, the spoiled frame. This is still the part
only you can write.

[Its notebook](https://github.com/tap/catenae/blob/main/notebooks/writing_a_controlled_stage.ipynb) measures this page's numbers again, on the shipping code.
