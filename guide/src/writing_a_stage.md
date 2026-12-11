<!-- Copyright 2026 Timothy Place -->

# Writing a stage

A stage of your own is a class that declares a fixed set of members, carries a card at the
top of its header, and passes the same four generic tests the library's stages pass.

This chapter writes one stage: the first difference, `y[n] = x[n] - x[n - 1]`, per
channel. It lives in a namespace of its own, `example`, as yours will. Each member is
documented on [the stage contract's page](api/stage_contract.html); this chapter says why
each group exists.

## The contract

Here is the whole stage.

```cpp
{{#include ../../examples/difference.h:stage}}
```

The class is the stage's *configuration*: a small constant that can be copied freely. This
one has no data members: a first difference has nothing to configure. What an instance
remembers is in `state`, not the class. The members fall into five groups.

**The ports and the arrival numbers.** `input_port` and `output_port` say what the stage
reads and writes: here `float` samples, `Ch` channels to a frame. `rate_ratio` says how
many frames come out for the frames that go in. Four more say how the output arrives. A
segmented stage writes nothing until a group of frames is whole, so its output trails its
input and then catches up. `input_group`, `max_shortfall`, `max_lead` and
`output_quantum` publish that pattern as numbers a chain can compose when it is compiled.

The class writes none of those five numbers: its base, `catenae::one_to_one`, declares
them for a stage that keeps pace frame by frame: 1:1, a group of 1, no shortfall, no lead,
a quantum of 1. They are still the stage's numbers, so nothing is inferred from a missing
member. A stage that names no base declares each itself, and a member a stage declares is
the one read.

`is_in_place` says the output buffer may be the input buffer. That is why `run` reads
each sample before it writes one.

**Latency.** `has_exact_latency` says every frequency is delayed alike, and
`exact_latency` says by how much, as a ratio of output frames. Here it is half a frame.
The run-time `latency()` carries the same fact as a nominal value and a deviation from it,
for stages whose delay varies with frequency.

**The state and how it rests.** `state` is everything one instance remembers: here the
last frame. It is plain storage, with no constructor and no default member initialiser, so
a static one costs no start-up code. All-zero storage means "not yet reset". The stage
says how its state comes to rest, in exactly one of two ways. One whose rest is all zero
declares `rests_at_zero`, as this one does, and is zeroed in place. One whose rest depends
on its configuration writes a `reset` member. `workspace` is what one call needs and
nothing keeps. This stage needs none: `no_workspace`.

**The work and the counts.** `run` does the arithmetic. It is trusted: it consumes all its
input, returns the frames it wrote, checks nothing, and cannot fail. A caller's buffers
are checked once, where they enter the chain. Three count functions tell the chain what
`run` will do before calling it. `outputs_for` is exactly what the next call of n frames
writes. `frames_needed` is the smallest input that writes k frames. `max_outputs_for` is a
bound from any state. For a stage that keeps pace all three are the identity, and
`one_to_one` declares them too. For a segmented stage, a decimator among them, the first
two depend on the state, so they take it. A stage whose input group is above 1 also
declares `static constexpr std::size_t outputs_from_rest(std::size_t n)`, exactly what its
first n frames write after reset. Here `stage_traits` derives it: n frames write n.

**The tails.** When the input ends, a stage with memory still has output to give.
`tail_frames()` is the number of zero input frames after which the output is silence
within `flush_residue()`. The first difference remembers one frame, so its tail is one
frame, and a finite impulse response leaves no residue. `practical_tail_frames()` is the
frames to -120 dB re full scale. A stage with no latency and no tail names
`catenae::one_to_one_immediate` instead, which declares those too.

### What the compiler does for you

`catenae::stage_traits` reads each of these members. A missing member, or one of the wrong
type, fails to compile with one `static_assert` whose message names it. So do the rules
between members: a state with a constructor, a stage that declares both ways to rest or
neither, an in-place stage whose counts do not allow it.

The traits check a class's shape. A class becomes a stage when its author says so, by
specialising `catenae::is_stage`:

```cpp
{{#include ../../examples/difference.h:opt_in}}
```

### Joining a chain

The stage now joins a chain beside the library's own.

```cpp
{{#include ../../examples/writing_a_stage.cpp:chain}}
```

First, the stage stands bare on the left of `|`. The `|` that builds a chain is declared
in the `catenae` namespace, and the compiler finds an operator through the namespaces of
its operands: here through `gain`'s. Two stages of your own namespace find nothing, and
that expression does not compile. `catenae::chain(first) | second` makes the left operand
the library's, a chain of one, and every `|` after it has a chain on its left.
`using catenae::operator|;` in your own scope also works.

Second, the `static_assert`. A chain's joints are formed when its type is formed. Each
output port is matched against the next stage's input port, and a mismatch fails to
compile with a message saying how they differ. The composed numbers are formed then too,
so the chain's `exact_latency` can be asserted before it runs: the difference's half
frame, and nothing from the gain. The details are on
[the chain contract's page](api/chain_contract.html).

## The card

The compiler reads the members. A person reads the card at the top of the header: a
paragraph, then a table of fixed fields in a fixed order, each row one line.

```cpp
{{#include ../../examples/difference.h:card}}
```

The paragraph says what the stage does, the method it uses, cited where it is published,
and what it assumes of its caller: here, nothing beyond the stage contract.

The table's fields follow the groups above: the ports and the ratio, what configures the
stage, its state and workspace, latency and tail. Two more say what the members cannot.
`Formats` lists the sample formats the stage is written for. `Limits` lists each known
failure mode. The first difference has two: at Nyquist a full-scale input comes out at
twice full scale, and a NaN or an infinity spoils its own frame and the next. A card
states the present. [The conventions page](api/conventions.html) lists the fields and
their order.

![The card measured through the example's chain: a click comes out as 0.5 and -0.5, the gain reaches 1 at Nyquist, a NaN in frame 3 spoils frames 3 and 4.](figures/writing_a_stage/card.svg)

The chain's gain halves everything: the difference's 2 at Nyquist reads 1.00. The click's
two frames are antisymmetric about half a frame, the card's latency.

A library stage's promises are its requirements, a StrictDoc document:
`requirements/gain.sdoc` for `gain.h`. A requirement is one promise with one identifier,
a title, a kind, a `WHEN` and a `THEN`, which name their boundary values, and a
`RATIONALE` where the reason is not plain. Its kind is `Promise`, or `Limit`: each limit
on a card is such a requirement, pinned by a test. The card's last line links them, each
as `@reqref{CAT-GAIN-002}`.

A library test cites what it pins with a marker on the comment line above it, `//
@relation(CAT-GAIN-002, scope=function)`, any prose above the marker. A compile-fail case
writes `scope=line` in its opening comment. A script fails the build when a requirement is
cited by no test, or a test cites none. StrictDoc lists each requirement with its tests,
and on the site with their results.

The example declares no requirements, so its card ends at the table, and, outside the
library, that script does not read it. Its generic test's marker cites the stage
contract's `CAT-STAGE-009` to `012`, which those four functions check. The tests after it
are named for the promise on the card they pin, as every test is:
`PeaksAtTwiceItsInputAtNyquist`, `NonFiniteInputSpoilsTwoFrames`.

## The battery

The compiler proves the members exist and have the right types. It cannot prove they are
true.

```cpp
{{#include ../../examples/difference_battery.cpp:battery}}
```

The first test runs the four generic tests. Each takes the stage's configuration, drives
its `run` with a deterministic pseudo-random signal, and returns a result naming what
broke.

- **`reset_ignores_storage`** fills the state with garbage, resets it, and compares the
  output bit for bit with a state reset over zero. It uses three garbage patterns, because
  one can hide a forgotten member. It catches a `reset` that misses a field.
- **`counts_are_exact`** checks, before each call, that `outputs_for` and `frames_needed`
  are exact and that no call exceeds `max_outputs_for`. After each call, the frames
  written since reset must be `outputs_from_rest` of the frames given. It catches a count
  function that has drifted from the work.
- **`arrival_numbers_hold`** feeds the stage from reset, counts what comes out, and
  compares the count with the four published arrival numbers. With its second argument
  true, as here, they must be the tightest true values, not only bounds.
- **`chunking_is_bit_exact`** feeds one input in one call and again in several random
  divisions, calls of zero frames included, and requires bit-identical output. It catches
  a stage whose result depends on how its caller's buffers fall.

Every stage and chain in the library runs these tests, and yours is held to the same
contract.

The generic tests know nothing about what a stage computes. A stage that wrote silence
could pass all four. So the battery ends with the stage's arithmetic and its two limits,
each a known input and a known output. This is the part only you can write.

[Its notebook](https://github.com/tap/catenae/blob/main/notebooks/writing_a_stage.ipynb) measures this page's numbers again, on the shipping code.
