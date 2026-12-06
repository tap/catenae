# The stage contract {#stage_contract}

<!-- Copyright 2026 Timothy Place -->

A stage is a configuration: a small, trivially copyable constant (D34). What one instance
remembers is its `state`, and what one call needs is its `workspace`. `stage_traits<T>`
(`catenae/stage_traits.h`) reads the members below and fails with one `static_assert` for
each that is missing or ill-typed; a stage opts in through `is_stage<T>`. The members are
documented here, once, and nowhere else (PLAN.md section 11.2, rule 2). The words are the
@ref glossary "glossary"'s.

A header that defines a stage includes `catenae/stage.h`, which brings what this page names:
the chain (so that `a | b` composes the stage), the ports, the ratio, the span, these traits,
the sample formats and their datapaths (`sample_traits`), the checks, the three conversions to
an integer type (`narrow`, `round_sat` and `clamp_sat`, `catenae/narrow.h`), `table_view` and the
macros that open and close catenae's namespace, and the standard headers a stage commonly names
(`<algorithm>`, `<array>`, `<cstddef>`, `<cstdint>`, `<cstring>`, `<limits>`, `<type_traits>`,
`<utility>`), so it lists none of those itself; one that calls the maths library includes
`<cmath>`. A program that only uses stages can include `catenae/catenae.h`, which is every
public header.

| Member | Meaning |
|---|---|
| `input_port`, `output_port` | The port types it reads and writes: `port`, `spectrum` or `wire_port`. |
| `rate_ratio` | `static constexpr ratio`: L/M, reduced, neither term 0. |
| `state` | Everything one instance remembers. Plain storage: trivially copyable, standard-layout, trivially default constructible, an aggregate. All zero is "not yet reset" (D49). |
| `workspace` | What one call needs and nothing keeps; `no_workspace` for none (D50). Plain storage, never reset. |
| `reset(state&) const noexcept` or `rests_at_zero = true` | How the state comes to rest: exactly one. A stage whose rest is all zero declares `rests_at_zero` and is zeroed in place; one whose rest depends on its configuration writes `reset`. |
| `input_group` | `static constexpr std::size_t`: with N frames in since reset and O(N) out, the smallest n with O(kn) = kn L/M for every k. 1 for a stage that keeps pace frame by frame, M for a decimator, the hop for a block stage. |
| `max_shortfall`, `max_lead` | `static constexpr ratio`: the most output frames by which O(N) trails N L/M, and runs ahead of it, over every N from reset. |
| `output_quantum` | `static constexpr std::size_t`: every call's output count is a multiple of it. |
| `is_in_place` | `static constexpr bool`: whether `in.data() == out.data()` is allowed. Only with one port type, `input_group` 1 and `max_outputs_for(n) == n`. |
| `has_exact_latency`, `exact_latency` | Whether every frequency is delayed alike, and if so by how much: a reduced ratio of output frames (D39). |
| `run(state&, workspace&, in, out) const noexcept` | The work, trusted: consumes all of `in`, returns the frames written to `out`. No allocation, no failure, no boundary check. |
| `outputs_for(const state&, n)` | Exactly what the next call of n frames writes. |
| `frames_needed(const state&, k)` | The smallest n with `outputs_for(n) >= k`. |
| `max_outputs_for(n)` | `static constexpr`: a bound on any call of n frames from any state, non-decreasing in n. |
| `outputs_from_rest(n)` | `static constexpr`: exactly what the first n frames after reset write, O(n). Declared by a stage whose `input_group` is above 1, where `max_shortfall` and `max_lead` only bound the count; `stage_traits` derives n L/M for any other. `fed_by` sizes its one pull from it (CAT-FED-BY-003). |
| `latency()` | `stage_latency{nominal, deviation}` in output frames. |
| `tail_frames()`, `practical_tail_frames()`, `flush_residue()` | Zero input frames after which the output is silence within the residue, and the frames to -120 dB re full scale. |
| `make(...)` | `static`, on a stage whose design a designer makes: the designer's arguments in, `expected<stage, status>` out. `compressor<float, 2>::make(spec)` is the compressor of `compressor_design<float>::make(spec)`, or that designer's status. Outside the audio path, as the designer is. |
| `design_type`, `design()`, `set_design(const design_type&)` | A stage whose parameters can change names what it is configured with, is made from one, returns it and takes a new one, between calls and never during one. Neither can fail and neither is synchronised. A stage with nothing to change has none of the three. |

`stage_traits<T>` derives `is_frame_synchronous`, which is `input_group == 1`: every call of
n frames writes exactly n L/M. A stage never declares it (D35); a chain carries its own,
derived the same way from its composed `input_group`.

**Name.** A stage is one template, and its sample type is the first template argument, always
written: `gain<float, 2>`, `gain<double, 2>`, `gain<q31, 2>`. No argument has a default that
stands for a format, and no name does (D24). What follows the sample type is the stage's own.

**The residue.** `flush_residue()` is a `float` whatever the stage's sample type, and 0 where the
output after the tail is silence exactly. A `double` stage's bound, a small multiple of double's
smallest normal or subnormal value, is below anything a float holds, and is stated as float's
smallest positive value, a subnormal: that says a residue is stated, and is not the bound, which
the stage's card or its designer's states. On a thread that flushes to zero (AOU-008) the
floating-point unit reads a subnormal as zero, so a comparison a caller writes with that value is
not to be relied on there: `stage.flush_residue() > 0.0f` is false where the unit makes it and
true where the compiler made it first, which is the compiler's choice. Whether a residue is
stated is read from its bits, as what holds stages reads it (CAT-CHAIN-018), or in a constant
expression where the member is static; the library has no call that asks.

**A base for a frame-by-frame stage.** Most stages write one frame for each frame they read,
in the call that reads it, and would each declare the same numbers. `one_to_one`
(`catenae/one_to_one.h`, which `catenae/stage.h` brings) declares them once: `rate_ratio` 1/1,
`input_group` 1, `max_shortfall` and `max_lead` 0, `output_quantum` 1 and the three counts.
`one_to_one_immediate` adds no latency and no tail: `has_exact_latency`, `exact_latency` 0/1,
`latency()`, `tail_frames()`, `practical_tail_frames()` and `flush_residue()`. A stage
inherits one by name, `class gain : public one_to_one_immediate`, and writes its ports, its
state, `run`, how it rests and `is_in_place`; under `one_to_one` it also writes its latency
and its tail. Nothing is inferred (D35): a stage that names neither base declares every member
itself, and a member a stage declares is the one read. Both bases are empty and add no byte. A
wrapper whose first member is itself such a stage declares the members itself, since two
bases of one type cannot share an address.

**Parameters.** A stage's parameters are one value, its design, and every stage that has any
reaches them the same way: `stage.set_design(stage.design().with_level(0.5f))`. What a
designer makes is a design (`biquad_design<S, Sections>::make(spec)`, which can fail, off the
audio path); what is only a few numbers is an aggregate of them (`gain_design<S>`,
`mix_design<S, In, Out>`), and a stage of that kind keeps a short constructor beside the one
that takes its design (`gain<float, 2>{1.0f, 96}`). A spec, and a design that is an aggregate,
has one `with_<member>()` for each member, which returns a copy with that member replaced, so a
spec is written by name and stays a constant: `compressor_spec{}.with_threshold_db(-18.0)
.with_ratio(4.0)`. Both are still aggregates, so a table of them is still written by position.

**The law.** When frames reach a stage in whole multiples of q, it trails or leads by at most
its `max_shortfall` or `max_lead` scaled by (group - gcd(q, group)) / (group - 1), and by
nothing when q is a whole number of groups (PLAN.md section 3.2).

## Requirements

@req{CAT-STAGE-001} `stage_traits<T>` reads each member of the table, and a member that is
missing or of the wrong type fails to compile with one `static_assert` whose message names it.

@req{CAT-STAGE-002} A state and a workspace are plain storage; one with a constructor or a
default member initialiser fails to compile.

@req{CAT-STAGE-003} A stage declares exactly one way to rest: neither, both, or
`rests_at_zero = false` fails to compile. `stage_traits<T>::reset` zeroes the state of one
that rests at zero and calls the other's `reset`, whatever the storage held.

@req{CAT-STAGE-004} `is_frame_synchronous` is `input_group == 1`; a stage that declares it
fails to compile, unless it is a chain, which derives its own from its composed group.

@req{CAT-STAGE-005} A stage is in place only with one port type, `input_group` 1 and
`max_outputs_for(n) == n` (read at fourteen values of n from 0 to 4096); any other in-place
stage fails to compile.

@req{CAT-STAGE-006} `rate_ratio` is reduced and neither term is 0, and `input_group` and
`output_quantum` are at least 1; any other value fails to compile.

@req{CAT-STAGE-007} A configuration is trivially copyable and, unless `is_chain<T>` says it is
a chain, at most `max_configuration_bytes` (512) bytes: 512 compiles, 516 does not (D54).

@req{CAT-STAGE-008} A stage opts in through `is_stage<T>`, false unless its author
specialises it; `stage_traits<T>::opted_in` reads it.

@req{CAT-STAGE-009} The counts are true of `run`: from every state a call reaches,
`outputs_for(n)` is what a call of n frames writes, `frames_needed(k)` is the smallest such n,
and no call writes more than `max_outputs_for(n)`; and the frames written since reset, after
n frames in, are `outputs_from_rest(n)`.

@req{CAT-STAGE-010} The arrival numbers are true of `run`: counting from reset, the smallest
n that keeps pace is `input_group`, the output never trails or leads by more than
`max_shortfall` and `max_lead` and, fed frame by frame, reaches each of them; every call's
count is a multiple of `output_quantum`; and the law holds for every divisor of the group.

@req{CAT-STAGE-011} A state reset over any bytes (0xA5, 0x5A, 0xFF) and one reset over zero
give bit-identical output (D49).

@req{CAT-STAGE-012} Any division of one input into calls, sizes 0 included, gives
bit-identical output.

@req{CAT-STAGE-014} A stage or a generator whose parameters can change names a `design_type`,
is constructible from one (together with the stage it holds, where it holds one: an `agc` and
its weighting), returns it from `design()` and takes it in `set_design()`, both `noexcept`, so
one piece of generic code changes a parameter of any of them.

@req{CAT-STAGE-015} A spec, and a design that is an aggregate of numbers, has a `constexpr`
`with_<member>()` for each member that returns a copy with that member replaced, every other
member as it was and the object it was called on unchanged.

@req{CAT-STAGE-017} A stage, a generator or an analyzer whose design a designer makes has a
static `make()` that takes the designer's arguments and returns `expected<T, status>`: the
one constructed from the designer's design, bit for bit in what it writes, or the designer's
status when the designer refuses.

@req{CAT-STAGE-013} A stage whose `input_group` is above 1 declares
`static constexpr std::size_t outputs_from_rest(std::size_t)`, and one that does not fails
with that message. `stage_traits<T>::outputs_from_rest(n)` is the stage's own, or n L/M for a
stage whose `input_group` is 1; a chain's is its stages' composed, exactly.

The battery checks CAT-STAGE-009 to 012 with its generic tests
(`tests/support/catenae_test/harness.h`), which every stage and chain runs. Each test proves
itself on the fixture stages and on a stage broken in the one way it exists to find
(`tests/test_harness.cpp`).
