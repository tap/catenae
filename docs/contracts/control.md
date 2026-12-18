# The control contract {#control_contract}

<!-- Copyright 2026 Timothy Place -->

A control is a signal a stage reads beside its audio: one channel, one value a frame, which
drives every channel of its stage (D61). It is a real number in a stated unit that means the
same in every format, and absolute: the parameter itself, a cutoff, and not a modulation about
the design's. A design is what a stage is configured by, a value set between calls; a control
is what moves within a call. An event is what neither can say: that something happened, a
trigger or a note that begins. A key is a second audio signal a stage reads and does not output,
a ducker's voice or a gate's kick: it rides the control's way through a chain, and differs where
the section on it says (D65). The words are the @ref glossary "glossary"'s.

## The port and its units

A control's unit is a type (`catenae/unit.h`, @reqref{CAT-UNIT-001}), and a control is a port
of its own kind, `control_port<Format, Unit>` (`catenae/port.h`, @reqref{CAT-PORT-004}), so a
chain's type proves that a frequency goes only where one is taken.

| Unit | Its number | In fixed point |
|---|---|---|
| `unit::frequency` | a fraction of Nyquist, c = 2 f / fs | q31 |
| `unit::octaves` | log2 of that fraction, 0 at Nyquist | Q7.24, `fixed<std::int32_t, 24>` |
| `unit::level` | a linear factor, signed | Q4.27 |
| `unit::phase` | half-cycles on [-1, 1), wrapping | q31 |
| `unit::frames` | a time in frames, fractional, needing no rate | Q23.8, `fixed<std::int32_t, 8>` |

A control's format is its stage's in `float` and `double`, and the unit's own in fixed point,
whatever the format of the stage's audio: `control_port_for<S, Unit>` names the port for a stage
of sample type `S` (@reqref{CAT-UNIT-002}). A control port joins one of its own type, a plain
port of one interleaved channel in its format into it, and it into such a port, so a chain of
mono stages makes a control.

A design and a spec take a frequency in another unit, cycles per sample, f / fs, half the
control's number, and either compiles where the other is meant. Each is made from hertz by the
function named for it, `fraction_of_nyquist(hertz, rate)` for a control's value in `float` and
`double` and `cycles_per_sample(hertz, rate)` for a design's (`catenae/frequency.h`,
@reqref{CAT-FREQUENCY-001}, @reqref{CAT-FREQUENCY-002}).

## What a stage declares

A stage that takes controls lists its control ports as `controls`, a `control_list`, and has
two forms of its work (@reqref{CAT-STAGE-020}):

| Member | Meaning |
|---|---|
| `controls` | `control_list<control_port<...>...>`, in the order `run` takes their views. A stage with no `controls` member takes none: the one member whose absence is read, as an empty list. A stage that declares an empty list takes none too, and has the `run` of four arguments one with no member has. |
| `run(state&, workspace&, in, out, c...) const noexcept` | The work, with each control's view after `out`, one value for each frame of `in`. |
| `run_held(state&, workspace&, in, out) const noexcept` | The work with every control held at its last value, or its rest value before any frame, and a key silent: the bits `run` gives with each control repeating it and the key zeros (@reqref{CAT-STAGE-021}). What a flush runs. |

It has no `run` of four arguments, so a holder written before controls does not compile around
it (@reqref{CAT-CONTROL-006}). A stage that runs takes a control only at input group 1, and its
controls are each of a unit of its own. What a control determines is computed once a frame, for
every channel (@reqref{CAT-STAGE-022}).

## Why the held form has its own name

The two forms could have shared the name `run`, told apart by their arguments. They do not, for
two reasons.

A holder that knows nothing of controls calls `run` of four arguments on what it holds. Were
that the held form, the call would compile around a stage with a control; and since a holder
with no `controls` publishes none, the chain would never ask for the control, and the stage
would run held for every frame, in silence. With the held form named apart that holder does not
compile (@reqref{CAT-CONTROL-006}), and whoever wrote it chooses: carry the control, publishing
it, passing it in a `run` of its own and holding it in a `run_held`; or refuse it with a
message, as `parallel` does.

And the held form is not the stage without its control. It holds each control at the value its
last frame had, and at the design's rest value only before any frame, so after a sweep it
carries on where the sweep stopped. On every other stage a `run` of four arguments is the stage
as its design has it; here that would be so of some calls and not of others, by what came
before them.

What one name would have given is a call that reads the same on every stage, for a test or a
wrapper that does not care which it holds. Such code asks `stage_traits<T>::has_controls` and
calls the form it means, or asks `has_key` of a stage with a key. A parameter that is to stay fixed is not a held call either: where a
stage has a type without the control, that type is the one, and its `run` takes four arguments.

## What a holder publishes, and the call

A holder publishes the controls of what it holds as `control_at<Stage, Port>` entries, `Stage`
the type or the name the stage is found by, and a chain its members' entries in order
(@reqref{CAT-CONTROL-003}). An `emit` or an `overlay` with no name is found by its generator's
type too, its entry still its own (@reqref{CAT-EMIT-005}). One type or name finds one stage
with a control in the whole chain (@reqref{CAT-CONTROL-004}): a second of one type is given a
name with `named` (@reqref{CAT-NAMED-004}), and so is one of two holders of one generator type,
or a stage named by a type that finds another. A call's control is matched against every entry
at once, so the chain's type is refused; among a chain's members with no control it is the
lookup by such a type that is (@reqref{CAT-CHAIN-016}). The chain's call
takes each control after `out`, named by its stage and its unit, in any order:

```cpp
channel_strip.process(memory, in, out, control<cutoff, unit::frequency>(sweep));
```

`values` is a contiguous container of the port's sample type, one value for each frame of `in`,
checked at the boundary (`check::control_length`) after the input's frames and before the
output's room (@reqref{CAT-CHAIN-021}); at the audit level a control that overlaps the output
is caught (@reqref{CAT-CHAIN-024}). A call whose controls are not the chain's does not compile,
and only the first of eight refusals prints (@reqref{CAT-CHAIN-022}). A flush takes no control
and runs a stage with one held (@reqref{CAT-CONTROL-007}).

## Where a control may enter

A control enters only where every stage ahead of its stage, through chains, chains of their own
chunk and `named`, is frame-synchronous and of ratio 1: then each step hands the stage the
call's own frames, and the control's frame n is its frame n (@reqref{CAT-CONTROL-005}). The rule
is sufficient and not exact. The chain does not delay a control to meet the audio a latency
ahead has delayed: `latency_before<T>()` is the latency of the stages ahead of `T`
(@reqref{CAT-CONTROL-002}, @reqref{CAT-CHAIN-023}).

| Holder | A stage with a control inside it |
|---|---|
| a chain, `with_chunk<N>(...)`, `named` | carried |
| `steady` | carried to a stage ahead of its segmented stage (@reqref{CAT-STEADY-006}); at or after it, refused by the rule |
| `oversample`, an STFT region | refused by the rule (@reqref{CAT-OVERSAMPLE-004}) |
| `parallel`, `planar_section`, `agc`'s weighting, `feeding`, `fed_by` | refused, each with its own message (@reqref{CAT-CONTROL-008}) |
| `emit` | holds a generator and not a stage: a generator's controls are its own, its `run` passing their views to `generate` and its `run_held` calling `generate_held` (@reqref{CAT-EMIT-004}) |
| `overlay` | the same, each chunk of its workspace given its part of every control (@reqref{CAT-OVERLAY-004}) |

## A key

A stage that reads a key declares `key_port`, a `port<S, K>` beside its input and output ports:
K interleaved channels, in a format whose storage is its input's, so a Q4.27 key to a q31 stage
compiles (@reqref{CAT-CONTROL-012}). The traits fold it first into the list they publish, as
`control_at<Stage, keyed<port<S, K>>>` (@reqref{CAT-PORT-005}), so every holder that carries a
control carries a key, and the chain's call finds it as it finds a control. `has_key` says
whether a stage takes one, `has_controls` whether it takes a control besides. Its `run` takes
the key's view after `out` and before the controls', and its `run_held` reads the key as
silence (@reqref{CAT-STAGE-020}, @reqref{CAT-STAGE-021}).

```cpp
channel_strip.process(memory, in, out, key<duck>(voice));
channel_strip.process(memory, in, out, control<cutoff, unit::frequency>(sweep), key<duck>(voice));
```

`key<Stage>(values)` names the stage by its type or its name and stands anywhere among the
controls. It holds the input's frames times K values, checked at the boundary after the input's
frames and before the output's room with a code of its own, `check::key_length`
(@reqref{CAT-CONTROL-013}); the chain hands it to its stage a chunk at a time, K values a frame,
and `steady` a piece at a time. A call whose key is not the chain's prints one refusal, in a
key's words where the controls pass (@reqref{CAT-CONTROL-014}). A key enters by a control's
rule, and the chain does not delay it: a latency ahead is the caller's to match, by
`latency_before<T>()`.

A flush has no input and so no key: it runs a keyed stage by `run_held`, its key silence, and
keeps no zeros of its own (@reqref{CAT-CONTROL-015}). A caller who wants the key's last frames
read gives them by `process`. The holders of the table above carry or refuse a key as they do a
control, each that refuses with a message of its own ("catenae: parallel<> carries no key"); a
detector's filter refuses one too, and a generator that declares `key_port` does not compile:
what drives it from a signal is a control (@reqref{CAT-CONTROL-016}).

## Events

An event is a member function of a stage's configuration that acts on its state: `const
noexcept`, bounded, allocating nothing, called on the thread that runs the chain, between calls
of `process` and not during a flush (AOU-017). It takes effect from the next frame the stage
runs. Nothing in a stage's type declares one: it is a convention, a requirement and a check.

```cpp
channel_strip.stage<envelope>().trigger(channel_strip.stage_state<envelope>(memory.state));
```

A stage inside a holder is reached through each holder in turn, by `inner()`, `arm<0>()`,
`mono()`, `generator()` or `weighting()` and the holder's part of the state
(@reqref{CAT-CONTROL-010}). Applied after frame k, the call split there, an event gives the same
bits however the frames either side are divided into calls (@reqref{CAT-STAGE-023}), so a host
that wants one at frame k splits its call at k. It acts at frame k of the chain's input where
every stage ahead is frame-synchronous and of ratio 1; behind a stage that bursts it is early by
up to the shortfall ahead of it (@reqref{CAT-CONTROL-011}, a limit).

## Requirements

The control contract's requirements, @reqref{CAT-CONTROL-001} to @reqref{CAT-CONTROL-016}, are
in `requirements/control.sdoc`, its limit @reqref{CAT-CONTROL-011}; the units' in
`requirements/unit.sdoc`. The generic harness (`tests/support/catenae_test/harness.h`) drives a
stage with a key or controls through each of its checks, a key's every channel given its
function's value a frame and silent in its held comparison, and checks five things of a control's
own and one of an event's, each proven on a fixture broken in the one way it exists to find
(`tests/fixtures/catenae_fixtures/controlled.h`, @reqref{CAT-CONTROL-009}).
