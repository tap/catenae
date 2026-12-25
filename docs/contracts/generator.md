# The generator contract {#generator_contract}

<!-- Copyright 2026 Timothy Place -->

A generator writes a signal and reads no audio: a tone, a noise, a click (D55). Like a stage
it is a configuration, a small constant, and a state, plain storage. Unlike a stage it has
no input port, so it has no ratio, no latency and no tail: it is asked for frames and writes
exactly that many, any number, every call (@reqref{CAT-GENERATOR-003}). It may take controls,
as a stage may (the @ref control_contract "control contract"): one value a frame in a stated
unit, beside the frames it writes. `generator_traits<T>` (`catenae/generator_traits.h`) reads
the members below and fails with one `static_assert` for each that is missing or ill-typed
(@reqref{CAT-GENERATOR-001}); a generator opts in through `is_generator<T>`. The members are
documented here, once.

| Member | Meaning |
|---|---|
| `output_port` | What it writes. It has no input port, and a control port is not one. |
| `state` | As a stage's: plain storage. |
| `reset(state&) const noexcept` or `rests_at_zero = true` | As a stage's: exactly one (@reqref{CAT-GENERATOR-002}). |
| `generate(state&, out) const noexcept` | Fills all of `out`, the port's output view, with the next frames. Trusted, as a stage's `run`: no allocation, no failure, no check. A generator with controls has none of this form. |
| `design_type`, `design()`, `set_design(const design_type&)` | As a stage's: a generator whose parameters can change is configured with one design, set between calls, never during one (@reqref{CAT-STAGE-014}). |

## A generator with controls

A generator that takes controls declares what a stage with controls does, under its own names
(@reqref{CAT-GENERATOR-004}):

| Member | Meaning |
|---|---|
| `controls` | `control_list<control_port<...>...>`, in the order `generate` takes their views, each of a unit of its own and in the format `control_port_for<S, Unit>` names. A generator with no `controls` member takes none. |
| `generate(state&, out, c...) const noexcept` | Fills all of `out`, with each control's view after it: one value for each frame of `out`. |
| `generate_held(state&, out) const noexcept` | The same with every control held at its last value, or its rest value before any frame: the bits `generate` gives with each control repeating it. What a flush runs (@reqref{CAT-GENERATOR-005}). |

It has no `generate` of two arguments, so a holder written before controls does not compile
around it, and each of the traits' five refusals prints a message of its own: a `controls` that
is not a list of control ports, a `generate` that does not take the list's views, a missing
`generate_held`, a `generate` of two arguments beside a list, and two controls of one unit. What
a control determines is computed once a frame, for every channel.

A control's rest is the generator's to say, from its design, and it is a value the control can
hold: the held form from a reset is then `generate` with that value repeating. A generator whose
design holds a parameter more finely than its control can puts the rest where the control's own
conversion of that parameter puts it, and its card says how far that is from the free generator
of its design. A design set after a reset and before any frame is the one whose rest the held
frames take (@reqref{CAT-GENERATOR-006}). When a control takes effect is the generator's card's
to say; a generator has no latency, and a control gives it none.

## Why the held form has its own name

The two forms could have shared the name `generate`, told apart by their arguments. They do not,
for the reasons a stage's `run_held` has its own (the control contract's "Why the held form has
its own name"). A holder that knows nothing of controls calls `generate` of two arguments on
what it holds: were that the held form, such a holder would compile around a generator with a
control and run it held for every frame, its control never asked for. Named apart, that holder
does not compile, and whoever wrote it carries the controls or refuses them. And the held form
is not the free generator: after a call with controls it carries on at the last value each
control had, so it is the generator as its design has it only before any frame.

## In a chain

Two stages put a generator in a chain. Both are 1:1, in place, with no latency and no tail,
and the generator's state is their state. A generator's controls are theirs, as a stage's that
runs (@reqref{CAT-EMIT-004}, @reqref{CAT-OVERLAY-004}): `run` takes each control's view after
`out` and passes it on, `run_held` calls `generate_held`, and with a generator that has none,
neither has a `controls` member or a second form.

| Stage | Its output |
|---|---|
| `emit<Ch, Generator>` | The generator's frames, one for each frame that arrives. The input is counted and never read: it is the generator's clock. |
| `overlay<Ch, Generator, Chunk>` | The input plus the generator's frames: a pilot tone, a noise floor, a test signal under a programme. Saturating in a fixed format. Each chunk of its workspace is given its part of every control. |

At the call a control is named by the generator's own type, which finds the `emit` or the
`overlay` that holds it (@reqref{CAT-EMIT-005}, @reqref{CAT-OVERLAY-005}):

```cpp
constexpr auto voice = chain(emit{generator_t{}});

voice.process(memory, buffer, buffer, control<generator_t, unit::level>(levels));
```

`voice.stage<generator_t>()` is that `emit`, whose `generator()` is the generator, and
`stage_state<generator_t>(state)` its state; the holder's own type, `emit<Ch, generator_t>`,
finds the same stage. A name hides what its stage holds: `name<lead>(emit{generator})` answers
to `lead` and not to the generator's type, which is how two voices of one generator type are
told apart, `control<lead, unit::level>(levels)` driving the one. Two holders with no name over
one generator type that takes a control do not form a chain, nor does such a holder beside a
controlled stage named by its generator's type (@reqref{CAT-CONTROL-004}): one of the two is
given a name. Among a chain's members a holder is found by what it holds where no stage is of
that type or of that name. Where one is, a lookup by the type finds neither and does not
compile, and its message says to give the holder a name; so do `stage`, `stage_state` and
`apply_design` where a call's control of that type, or a reset's backing of it, reaches a stage
inside another member, and `latency_before` where a backing does and no control or key of that
type is found (@reqref{CAT-CHAIN-016}, @reqref{CAT-CHAIN-023}).

A holder has its generator's design, whole or not at all (@reqref{CAT-EMIT-006},
@reqref{CAT-OVERLAY-006}). Where the generator names a `design_type`, is made from one, returns
it from `design()` and takes it in a `set_design()` that returns nothing, neither able to fail,
the holder names that `design_type` and has the two members, which are the generator's, so
`apply_design<generator_t>(chain, design)` gives the generator a design. It is made from one
too, `emit<2, tone<float, 2>>{design}`, the design given as its own type and by no conversion,
and then holds the generator that design alone makes: a `noise` or a `pink_noise` at its
default seed, where `set_design()` keeps the seed a generator has. A generator with part of the
surface, or none, gives its holder none of it.

A chain that an `emit` heads has nothing ahead of it, so the rule of where a control may enter
holds there by having nothing to check.

A chain headed by an `emit` whose stages are all in place is run over the buffer it fills,
`chain.process(memory, buffer, buffer)`: what the buffer held is not read. A chain that
changes the rate after an `emit` is given `frames_needed(state, k)` frames of any content
for k frames out; a pull entry that hides that is deferred (PLAN.md section 13).

The library's test signals are generators, each with its card: `tone`, `noise`, `pink_noise`
(at a set crest factor) and `impulse_train`. They take no control, and are in `float` and
`double`; a fixed format is reached through `convert` after the `emit`.

An oscillator whose pitch is a signal is a generator with a control port, and a voice is
triggered by an event (the control contract's "Events").

## Requirements

The generator contract's requirements, @reqref{CAT-GENERATOR-001} to
@reqref{CAT-GENERATOR-006}, are in `requirements/generator.sdoc`.
