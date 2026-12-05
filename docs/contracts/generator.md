# The generator contract {#generator_contract}

<!-- Copyright 2026 Timothy Place -->

A generator writes a signal and reads nothing: a tone, a noise, a click (D55). Like a stage
it is a configuration, a small constant, and a state, plain storage. Unlike a stage it has
no input, so it has no ratio, no latency and no tail: it is asked for frames and writes
exactly that many, any number, every call (@reqref{CAT-GENERATOR-003}). `generator_traits<T>`
(`catenae/generator_traits.h`) reads the members below and fails with one `static_assert`
for each that is missing or ill-typed (@reqref{CAT-GENERATOR-001}); a generator opts in
through `is_generator<T>`. The members are documented here, once.

| Member | Meaning |
|---|---|
| `output_port` | What it writes. It has no input port. |
| `state` | As a stage's: plain storage. |
| `reset(state&) const noexcept` or `rests_at_zero = true` | As a stage's: exactly one (@reqref{CAT-GENERATOR-002}). |
| `generate(state&, out) const noexcept` | Fills all of `out`, the port's output view, with the next frames. Trusted, as a stage's `run`: no allocation, no failure, no check. |
| `design_type`, `design()`, `set_design(const design_type&)` | As a stage's: a generator whose parameters can change is configured with one design, set between calls, never during one (@reqref{CAT-STAGE-014}). |

Two stages put a generator in a chain. Both are 1:1, in place, with no latency and no tail,
and the generator's state is their state.

| Stage | Its output |
|---|---|
| `emit<Ch, Generator>` | The generator's frames, one for each frame that arrives. The input is counted and never read: it is the generator's clock. |
| `inject<Ch, Generator, Block>` | The input plus the generator's frames: a pilot tone, a noise floor, a test signal under a programme. Saturating in a fixed format. |

A chain headed by an `emit` whose stages are all in place is run over the buffer it fills,
`chain.process(memory, buffer, buffer)`: what the buffer held is not read. A chain that
changes the rate after an `emit` is given `frames_needed(state, k)` frames of any content
for k frames out; a pull entry that hides that is deferred (PLAN.md section 13).

The generators the library ships are test signals, each with its card: `tone`, `noise`,
`pink_noise` (at a set crest factor) and `impulse_train`. They are in `float` and `double`;
a fixed format is reached through `convert` after the `emit`.

A voice that is triggered, or an oscillator whose pitch is a signal, is not a generator: it
has an input, so it is a stage whose input port carries its control.

## Requirements

The generator contract's requirements, @reqref{CAT-GENERATOR-001} to
@reqref{CAT-GENERATOR-003}, are in `requirements/generator.sdoc`.
