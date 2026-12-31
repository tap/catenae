# The stage contract {#stage_contract}

<!-- Copyright 2026 Timothy Place -->

A stage is a configuration: a small, trivially copyable constant (D34, @reqref{CAT-STAGE-007}).
What one instance remembers is its `state`, and what one call needs is its `workspace`.
`stage_traits<T>` (`catenae/stage_traits.h`) reads the members below and fails with one
`static_assert` for each that is missing or ill-typed (@reqref{CAT-STAGE-001}); a stage opts
in through `is_stage<T>` (@reqref{CAT-STAGE-008}). The members are documented here, once, and
nowhere else (PLAN.md section 11.2, rule 2). The words are the @ref glossary "glossary"'s.

A header that defines a stage includes `catenae/stage.h`, which brings what this page names:
the chain (so that `a | b` composes the stage), the ports, the ratio, the span, these traits,
the sample formats and their datapaths (`sample_traits`), the checks and the two functions each
is written in (`check_always` and `check_audit`, @reqref{CAT-CHECK-007}), whether the thread's
flush-to-zero setting is the one the build states, which a recursive stage checks at the audit level
(`flush_to_zero_as_stated`, @reqref{CAT-COMPILER-005}; the form is below), the three conversions to
an integer type (`narrow`, `round_sat` and `clamp_sat`, `catenae/narrow.h`), the shifts of a signed
value (`shift_left` and `shift_right`, `catenae/shift.h`), a float's fields in its bits
(`ieee_fields`, `catenae/ieee_fields.h`), `held_t`, what a stage that holds another declares it as
(@reqref{CAT-STAGE-024}), `table_view` and the
macros that open and close catenae's namespace, and the standard headers a stage commonly names
(`<algorithm>`, `<array>`, `<cstddef>`, `<cstdint>`, `<cstring>`, `<limits>`, `<type_traits>`,
`<utility>`), so it lists none of those itself; one that calls the maths library includes
`<cmath>`. A program that only uses stages can include `catenae/catenae.h`, which is every
public header.

| Member | Meaning |
|---|---|
| `input_port`, `output_port` | The port types it reads and writes: `port`, `spectrum` or `wire_port`. |
| `rate_ratio` | `static constexpr ratio`: L/M, reduced, neither term 0 (@reqref{CAT-STAGE-006}). |
| `state` | Everything one instance remembers. Plain storage: trivially copyable, standard-layout, trivially default constructible, an aggregate. All zero is "not yet reset" (D49, @reqref{CAT-STAGE-002}). |
| `workspace` | What one call needs and nothing keeps; `no_workspace` for none (D50). Plain storage, never reset. |
| `reset(state&) const noexcept` or `rests_at_zero = true` | How the state comes to rest: exactly one (@reqref{CAT-STAGE-003}). A stage whose rest is all zero declares `rests_at_zero` and is zeroed in place; one whose rest depends on its configuration writes `reset`. A stage with a backing has neither, and rests by the reset below. |
| `input_group` | `static constexpr std::size_t`: with N frames in since reset and O(N) out, the smallest n with O(kn) = kn L/M for every k. 1 for a stage that keeps pace frame by frame, M for a decimator, the hop for a segmented stage. |
| `max_shortfall`, `max_lead` | `static constexpr ratio`: the most output frames by which O(N) trails N L/M, and runs ahead of it, over every N from reset. |
| `output_quantum` | `static constexpr std::size_t`: every call's output count is a multiple of it. |
| `is_in_place` | `static constexpr bool`: whether `in.data() == out.data()` is allowed. Only with one port type, `input_group` 1 and `max_outputs_for(n) == n` (@reqref{CAT-STAGE-005}). |
| `has_exact_latency`, `exact_latency` | Whether every frequency is delayed alike, and if so by how much: a reduced ratio of output frames (D39). |
| `run(state&, workspace&, in, out) const noexcept` | The work, trusted: consumes all of `in`, returns the frames written to `out`. No allocation, no failure, no boundary check. |
| `controls`, `run(state&, workspace&, in, out, c...)`, `run_held(state&, workspace&, in, out)` | A stage that takes controls lists its control ports as `controls`, has a `run` that takes each one's view after `out` and a held form that takes none, and has no `run` of four arguments; a stage with no `controls` takes none (@reqref{CAT-STAGE-020}). The held form is `run` with every control repeating its last value (@reqref{CAT-STAGE-021}). The @ref control_contract "control contract" says the rest. |
| `outputs_for(const state&, n)` | Exactly what the next call of n frames writes. |
| `frames_needed(const state&, k)` | The smallest n with `outputs_for(n) >= k`. |
| `max_outputs_for(n)` | `static constexpr`: a bound on any call of n frames from any state, non-decreasing in n. |
| `outputs_from_rest(n)` | `static constexpr`: exactly what the first n frames after reset write, O(n). Declared by a stage whose `input_group` is above 1, where `max_shortfall` and `max_lead` only bound the count; `stage_traits` derives n L/M for any other. `fed_by` sizes its one pull from it (CAT-FED-BY-003, @reqref{CAT-STAGE-013}). |
| `latency()` | `stage_latency{nominal, deviation}` in output frames. A stage's nominal latency is finite and of either sign: where it is a group delay at one frequency, a boosting bell's at DC is below 0. A holder adds, scales and compares it as it is, in `float` and in the stages' order, so what a holder reports is finite where each sum and each rate conversion along the way is representable in `float`. |
| `tail_frames()`, `practical_tail_frames()`, `flush_residue()` | Zero input frames after which the output is silence within the residue (@reqref{CAT-STAGE-019}), and the frames to -120 dB re full scale. |
| `from_spec(...)` | `static`, on a stage whose design a designer makes: the designer's spec and any other arguments in, `expected<stage, status>` out. `biquad<float, 2>::from_spec(spec)` is the biquad of `biquad_design<float>::from_spec(spec)`, or that designer's status. Outside the audio path, as the designer is (@reqref{CAT-STAGE-017}). |
| `design_type`, `design()`, `set_design(const design_type&)` | A stage whose parameters can change names what it is configured with, is made from one, returns it and takes a new one, between calls and never during one. Neither can fail and neither is synchronised. A stage with nothing to change has none of the three (@reqref{CAT-STAGE-014}). |
| `backing_value`, `backing_size()`, `reset(state&, span<backing_value>) const noexcept` | A stage whose state views storage its caller supplies, a backing (below), declares the type of one value, the values one state needs as its design asks them, and the reset that binds its state to them and brings them to rest. A stage with no `backing_value` takes none (@reqref{CAT-STAGE-025}). |

`stage_traits<T>` derives `is_frame_synchronous`, which is `input_group == 1`: every call of
n frames writes exactly n L/M. A stage never declares it (D35); a chain carries its own,
derived the same way from its composed `input_group` (@reqref{CAT-STAGE-004}).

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
stated is read from its bits, as what holds stages reads it (@reqref{CAT-CHAIN-018}), or in a
constant expression where the member is static; the library has no call that asks.

**The check of the setting.** A recursive stage's `run` checks at the audit level that its
thread's flush-to-zero setting is the build's (AOU-008, @reqref{CAT-COMPILER-005}), inside a test
of the level that is a constant expression:

```cpp
if constexpr (CATENAE_CHECKS == CATENAE_CHECKS_AUDIT) {
    catenae::check_audit(catenae::flush_to_zero_as_stated<S>(), catenae::check::flush_to_zero);
}
```

`check_audit` tests nothing in a boundary build, but its condition is an argument, evaluated at
either level (@reqref{CAT-CHECK-007}), and this one reads the control register: without the test of
the level, the read stays in a boundary build's `run` under a compiler that does not drop it, as
Clang does not. `CATENAE_CHECKS` and its two values are macros of the generated `catenae/config.h`,
which every header of catenae's brings; the library's own stages write the same test by a private
constant.

**The size.** A single stage's configuration is at most 512 bytes, and a larger table is held by
view (@reqref{CAT-STAGE-007}). What holds stages is as large as they are together, so the limit is
on each of them and not on it. `is_size_exempt<T>` says whether a type is one of these. It is
`is_chain<T>` unless its author specialises it, so it is true of a chain, `oversample` and
`planar_section` and false of a single stage. It is true of `parallel` and `each_band`, and for a
`steady`, a `named` or a `feedback_delay`, each of which holds one stage, it is that stage's. The author of a
stage that holds others specialises it in `namespace catenae`, beside `is_stage`: `std::true_type`
where it holds several, `is_size_exempt<Inner>` where it holds one. It is the author's promise,
which nothing checks, that the type reads `stage_traits` of each stage it holds, where each is held
to the 512 bytes, and keeps no table of its own beside them (AOU-026).

**A base for a frame-by-frame stage.** Most stages write one frame for each frame they read,
in the call that reads it, and would each declare the same numbers. `one_to_one`
(`catenae/one_to_one.h`, which `catenae/stage.h` brings) declares them once: `rate_ratio` 1/1,
`input_group` 1, `max_shortfall` and `max_lead` 0, `output_quantum` 1 and the three counts.
`one_to_one_immediate` adds no latency and no tail: `has_exact_latency`, `exact_latency` 0/1,
`latency()`, `tail_frames()`, `practical_tail_frames()` and `flush_residue()`. A stage
inherits one by name, `class gain : public one_to_one_immediate`, and writes its ports, its
state, `run`, how it rests and `is_in_place`; under `one_to_one` it also writes its latency
and its tail. Nothing is inferred (D35): a stage that names neither base declares every member
itself, and a member a stage declares is the one read. Both bases are empty and add no byte
(@reqref{CAT-STAGE-016}). A wrapper whose first member is itself such a stage declares the
members itself, since two bases of one type cannot share an address (@reqref{CAT-STAGE-018}, a
limit).

**Parameters.** A stage's parameters are one value, its design, and every stage that has any
reaches them the same way: `stage.set_design(stage.design().with_level(0.5f))`. What a
designer makes is a design (`biquad_design<S, Sections>::from_spec(spec)`, which can fail, off the
audio path); what is only a few numbers is an aggregate of them (`gain_design<S>`,
`mix_design<S, In, Out>`), and a stage of that kind keeps a short constructor beside the one
that takes its design (`gain<float, 2>{1.0f, 96}`). A spec, and a design that is an aggregate,
has one `with_<member>()` for each member, which returns a copy with that member replaced
(@reqref{CAT-STAGE-015}), so a spec is written by name and stays a constant:
`biquad_spec{}.with_frequency(0.01).with_q(0.7071)`. A member a spec does not name has
the default its header states, and the designer makes a design from a spec that names none
(@reqref{CAT-STAGE-027}): a frequency, a time or a rate among the defaults is a conventional value
at 48 kHz, and a member whose zero means none is zero. Both are still aggregates, so a
table of them is still written by position. Each setter is a line of `with(*this, &Spec::member,
value)` (`catenae/with.h`, @reqref{CAT-WITH-001}), the member alone naming the value's type, so
`with` takes what the setter takes (@reqref{CAT-WITH-002}); and each `from_spec()` a line of
`made<Stage>(Design::from_spec(...), more...)` (`catenae/made.h`, @reqref{CAT-MADE-001}); both are
public, and `catenae/stage.h` brings them, so a stage written outside the library has its setters
and its `from_spec()` as the library's do.

**An event.** A stage may have members that act on its state between calls, `const noexcept`,
called on the thread that runs the chain: a trigger, a phase set back. Applied after frame k, the
call split there, an event gives the same bits however the frames either side are divided into
calls (@reqref{CAT-STAGE-023}); a stage with a control computes what it determines once a frame
for every channel (@reqref{CAT-STAGE-022}). The @ref control_contract "control contract" says
where an event acts in a chain.

**A backing.** Some storage has a length that only the design gives: a delay's line, sized by
its longest time. A stage whose state needs such storage does not hold it; the caller supplies it,
a *backing*, and the state views it (D67). The stage declares `backing_value`, `backing_size()`,
the values one state needs, a member of the configuration since it comes from the design, and
`reset(state&, span<backing_value>)`, which writes the view into the state and brings the values
to rest, a delay's to zero, at a cost of the backing's length once, off the audio path. It has
neither `reset(state&)` nor `rests_at_zero`, so no state of it rests without its backing.
`stage_traits` publishes `backings`, a `backing_list` of one `backing_at<Stage, backing_value>`,
with `has_backing` and `owns_backing`; a stage that holds stages publishes its members' entries,
under its name where it has one (@reqref{CAT-NAMED-005}).
The state is still plain storage, all zero still "not yet reset", but a copy of it views the same
values: a second instance is a second state reset with a backing of its own (AOU-018), and a
backing lives and serves nothing else while its state runs (AOU-019). The generic harness fills
each backing as it fills the state, so a reset that leaves its values as they were is found
(@reqref{CAT-STAGE-026}). The @ref chain_contract "chain contract" says how a chain is reset with
each. A stage that keeps frames on its backing keeps them as a *line*, `line<S, Ch>`
(`catenae/line.h`): the frames, their count and the write point, the newest frame written over the
oldest, read at any time it holds through a fixed filter of one, two or four weights
(@reqref{CAT-LINE-001}, @reqref{CAT-LINE-005}). `delay_line` and `feedback_delay` keep theirs so.
The line checks its indices at the audit level alone; a stage holds each time it reads to the
line, between `line_least_frames` and `line_most_frames` (@reqref{CAT-LINE-006}), or reads outside
its backing (AOU-024).

**The law.** When frames reach a stage in whole multiples of q, it trails or leads by at most
its `max_shortfall` or `max_lead` scaled by (group - gcd(q, group)) / (group - 1), and by
nothing when q is a whole number of groups (PLAN.md section 3.2, @reqref{CAT-STAGE-010}).

## Requirements

The stage contract's requirements are in `requirements/stage.sdoc`, from @reqref{CAT-STAGE-001},
and those of the bases for a frame-by-frame stage, @reqref{CAT-STAGE-016} and its limit
@reqref{CAT-STAGE-018}, in `requirements/one_to_one.sdoc`. The battery checks four with its
generic tests (`tests/support/catenae_test/harness.h`), which every stage and chain runs: the
counts (@reqref{CAT-STAGE-009}), the arrival numbers (@reqref{CAT-STAGE-010}), a reset over any
bytes (@reqref{CAT-STAGE-011}) and any split into calls (@reqref{CAT-STAGE-012}). Each test proves
itself on the fixture stages and on a stage broken in the one way it exists to find
(`tests/test_harness.cpp`). A stage with controls is driven with them through each, and the
control contract's checks are its own (@reqref{CAT-CONTROL-009}). A stage with a backing is driven with one of
its `backing_size()` values, or a holder's `backing_sizes()`, filled as the state is
(@reqref{CAT-STAGE-026}).
