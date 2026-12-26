<!-- Copyright 2026 Timothy Place -->

# A generator's type names what holds it: a design note

**Status: decided by the maintainer on 2026-12-17. A draft of that day over a sketch of the
same day, it was revised by his answers to it (section 1) and by two reviewers' findings, the
second a reader of the revision alone (`docs/audits/2026-12-17-generator-name-design.md`: 4
major among 9, then 2 among 8, each answered there); he then kept every row of section 8, what
the revisions decided that no answer covered, and decided the design. Reading the change's pull
request the same day he replaced one of those rows, R9, by R11 and R12 (section 8): a type that
would find two stages is refused, and none comes first.** `PLAN.md`'s *Getting
started* chose
that a control, or `stage<T>()`, that names a generator's type finds the `emit` or `overlay`
that holds it, "by a short design of its own first, since it changes D61's rule of which stage
a control names". This is that design. The decision it belongs to is that row of `PLAN.md`,
and the change is written as section 7 lists it.

It is written over the library at `b81cc52`. Each fact comes from a throwaway sketch,
`docs/sketches/generator-name/`, whose `README.md` gives every command in full. A name in
parentheses is the program that shows the fact beside it: (`host_check`) is
`build-generator-name/host_check`, built against a checkout with `generator_name.patch`
applied; (`refusals`, n) is case n of `docs/sketches/generator-name/refusals.sh`, which prints
the first message each case gives, against that checkout and against the library as it is;
(`shapes`) is `shapes.sh` beside it, the second reviewer's 42 shapes of chain, each built both
ways; (`clash_pairs`) and (`design_conversion`) are that reviewer's programs, built with
`host_check`; (`battery`) is the library's own battery, built and run over that checkout.
The patch is the design as R9 had it. What R11 and R12 changed is in the library alone, and a
fact marked (`shapes`, branch) is `shapes.sh` run over the branch that carries them, as the
sketch's `README.md` gives it.

## 1. What was settled on 2026-12-17

| | The maintainer's answer |
|---|---|
| N1 | `stage<saw_t>()` gives the `emit` that holds the oscillator, a member of the chain as every lookup gives; `generator()` reaches the oscillator. |
| N2 | An `emit` and an `overlay` take `design_type`, `design()` and `set_design()` from a generator that has them, so that `apply_design<saw_t>(chain, design)` sets the generator's design. In the same pull request. |
| N3 | The mechanism is private: specialisations in `detail` for the library's own holders, and no public member for an outside one, which is given a name. |
| N4 | A `tap` answers to its analyzer's type the same way. In the same pull request. |
| N5 | A chain with an `emit` and an `overlay` of one controlled generator type, which compiles today, is refused: a name on one of them is the remedy. |
| N6 | The refusals that say "no stage of type T" and "more than one stage of type T" are reworded to speak of what holds a T. |
| N7 | A `tap` takes its analyzer's design as an `emit` takes its generator's (4.2), which the first revision had added unasked. Kept. |
| N8 | Every chain that compiles today in which one type would find two controlled stages is refused, the review having found N5's to be one kind among several (section 5, rows 1, 9, 11 and 12). A fifth kind he accepted, in `latency_before<T>()`, is no longer refused: its answer does not move, by R9 and by R11 after it (section 5, row 10). |

He asked for one reviewer before deciding, then for a second reader of the revision, and for
the change to be written on the branch once the note is settled. With the second review
answered he kept section 8's rows, R2 to R10, each as written, and decided the design.

## 2. What stood in the way

The spike's second program (`docs/sketches/getting-started/`, finding G3) puts a saw in a chain
and sets its pitch a frame at a time. Its first try named the control by the oscillator:

```cpp
using saw_t = catenae::oscillator<float, 2, catenae::oscillator_control::frequency>;
auto synth  = catenae::emit{saw_t{design}} | *lowpass;

synth.process(memory, sound, sound, catenae::control<saw_t, catenae::unit::frequency>(pitch));
```

It is refused: "catenae: a control names no one controlled stage of this chain" (`refusals`,
5). The message is right by the rule and no help to a newcomer, who wrote `saw_t` once and sees
it in the chain. The stage of the chain is `emit<2, saw_t>`, a type the program never wrote,
`emit{...}` having deduced it. What compiles is a name declared for the purpose,
`struct voice;` at file scope and `catenae::name<voice>(catenae::emit{...})`: two lines and a
third concept, on the page where a reader first meets a control.

## 3. The rule as it reads

A control is named by the stage it drives (D61; `docs/design/control.md`, S13 and S25), and a
generator is not a stage. The generator contract says so in as many words: "At the call a
control is named by the stage that holds the generator, by its type or by a name on it, `named`
and `emit` being stages" (`docs/contracts/generator.md`).

Three private templates of `chain.h` carry the rule. `answers_to<T, Member>` says whether a
member of a chain is what `T` asks for: it is of type `T`, or it is `named<T, Stage>`. Every
lookup by type goes through it: `stage<T>()`, `stage_state<T>(state)`, `apply_design<T>()`, the
call's `control<T, Unit>()` and `key<T>()`, a reset's `backing<T>()`, and `latency_before<T>()`.
`entry_key<Stage>` says what a published control is found by, the name of a `named` stage and
otherwise the stage's type; and `entries_clash` refuses, where a chain's type is formed, two
entries of one key (CAT-CONTROL-004).

## 4. The change

### 4.1 What answers to a held type

An `emit`, an `overlay` and a `tap` with no name answer to the type of what they hold (N1,
N4), and an `emit`'s or an `overlay`'s controls are found by it:

```cpp
template <std::size_t Ch, typename Generator>
struct holds_a<Generator, emit<Ch, Generator>> : std::true_type {};

template <std::size_t Ch, typename Generator>
struct entry_key<emit<Ch, Generator>> {
    using type = Generator;
};
```

with the same two for `overlay<Ch, Generator, Chunk>` and the first for `tap<Ch, Analyzer>`,
each in its stage's header, in `detail` (N3). With them the program of section 2 compiles
(`refusals`, 5), and:

| What is written | What it finds | Shown by |
|---|---|---|
| `control<saw_t, unit::frequency>(pitch)` | the control of the `emit` that holds a `saw_t`, the same bits as `control<emit<2, saw_t>, ...>` and as a named emit's | `host_check` |
| `stage<saw_t>()`, `catenae::stage<saw_t>(chain)` | the `emit`, the member `stage<emit<2, saw_t>>()` and `stage<0>()` find; its `generator()` is the `saw_t` | `host_check` |
| `stage_state<saw_t>(state)` | the generator's state, which is the `emit`'s | `host_check` |
| `latency_before<saw_t>()` | the latency ahead of the holder, 7 frames behind a `delay` of 7 | `host_check` |
| the same, of an `overlay` in a chain of its own chunk | the `overlay`, through the holders that carry a control | `host_check` |
| `stage<meter_t>()` | the `tap` that holds a `meter_t` | `host_check` |

**A type finds one stage, or is refused.** Among a chain's members a lookup asks for a stage
of type `T` or named `T`, and where there is none for a holder of a `T`. Where it would find
one of each, a stage named `T` beside a holder of a `T` with no name, `stage<T>()`,
`stage_state<T>()`, `apply_design<T>()` and `latency_before<T>()` are refused, and the message
says to name the holder (R11). Neither comes first. R9 had the name come first, so that no
lookup that compiles today would be refused; the price was that a name given later, beside a
holder that lookups already found by what it holds, took those lookups without a word.
`emit{tone}` with `apply_design<tone_t>(chain, design)`, and then a second voice added as
`name<tone_t>(overlay{tone})`: both take the design's type, the call still compiles, and it
tunes the other voice. Refused, the same edit is an error that names its remedy. The rule
reads only the chain's own members, so a chain with no such holder is as it was.

**The type a call reaches is the type a lookup finds.** A call's `control<T, Unit>` or `key<T>`
reaches the one stage with a control or a key that answers to `T`, through every holder that
carries one (4.3). Where that stage is not the holder, as with an `emit` of a generator with
no control beside a chain that holds a controlled stage named by the generator's type, the
holder is not found by what it holds: `stage<T>()` is refused, and says to name the holder
(R12). The call and `latency_before<T>()` reach the controlled stage, as they do today. This
refuses no lookup that compiles today, since no holder answers to what it holds today.

The second reviewer's 42 shapes of chain, names that are held types among them, were run over
the branch and over the library as it is: 22 give the same answer, 12 that were refused now
compile, 4 are refused with a longer message, 4 that compile are refused, each a stage named
by a held type beside the holder of it with no name (shapes 21, 22, 23 and 40), and none gives
another answer (`shapes`, branch). Under R9 the four gave what they give today.

**A name hides the type.** `name<voice>(emit{saw})` answers to `voice`, and to its own whole
type as every stage does, and not to `saw_t`: `control<saw_t, ...>` on it is refused with the
message of section 2 (`refusals`, 3). That is how two voices of one oscillator type are told
apart. `named.h` says it in prose and no requirement does; the pull request adds the sentence
to CAT-NAMED-002 and CAT-NAMED-004.

### 4.2 A holder's design

A holder takes the design of what it holds, whole or not at all (N2, N7). Where the held type
has the whole of a design's surface, as CAT-STAGE-014 and the battery's own predicate have it
(it names a `design_type`, is made from one, returns it from `design()` and takes it in a
`set_design()` that returns nothing, neither able to fail), the holder names that
`design_type`, is made from one, and has `design()` and `set_design()` that call the held
thing's; where any part is missing it has none of them. So `apply_design<tone_t>(chain,
design)` is the tone's `set_design(design)`, an `emit<2, tone_t>{design}` is the emit of the
tone that design makes, bit for bit (`host_check`), and the holder meets CAT-STAGE-014 as what
it holds does. Of the library's own, `tone`, `noise`, `pink_noise`, `impulse_train`,
`oscillator` and `phasor` give their holders the surface, and of the analyzers the PPM alone;
a `tap` of the loudness meter, whose `design_type` is its K-weighting's, has none.

The `design_type` comes through a base, `held_design<Held, one_to_one_immediate>`, that stands
where `one_to_one_immediate` stood, a chain of single bases, so a holder stays the size of what
it holds, trivially copyable and of standard layout (`host_check` asserts the sizes; the
second review tabulated every holder).

Three things about it are stated on the cards:

- **The design is given as its own type.** The constructor takes exactly `design_type`, with no
  conversion, so it never competes with a constructor of the held thing's own (the second
  review's finding 2: `design_conversion` prints the same with the change and without). A
  braced list of a design's members is not one, with the change or without.
- **A holder made from a design is at the default seed.** It holds the generator its own
  constructor makes from that design alone, so a `noise` or a `pink_noise` at its default
  seed. `set_design()` is the generator's own, which keeps a seed.
- **The two members cannot be asked of another type.** Their template argument is the held
  type and nothing else.

### 4.3 One type finds one controlled stage

With a second type to answer to, the rule that refuses two stages under one name has to ask
about every type a stage answers to. It did not, and the first review found the hole: a
controlled stage *named by an emit's own type*, beside that emit, was two entries under two
keys, and one `control<emit_t, unit::level>(values)` drove both (`refusals`, 8: refused by the
library as it is, compiled by the patch as first written). The same hole stands in the library
today for a name that is a named stage's whole type (`refusals`, 9, which compiles as the
library is).

So two entries now clash when one type finds both: either stage's own type, or its key,
answers for the other.

```cpp
template <typename SA, typename SB>
inline constexpr bool k_found_alike =
    answers_to<SA, SB>::value || answers_to<SB, SA>::value
    || answers_to<typename entry_key<SA>::type, SB>::value || answers_to<typename entry_key<SB>::type, SA>::value;
```

Cases 8 and 9 are then both refused where the chain's type is formed, and the library's hole
closes with the new one. The second review compared the rule with its definition, that some
type finds both stages, over 676 ordered pairs of 26 stage types: no mismatch, symmetric, and
nothing the old rule caught is lost; the only pairs it adds beyond equal keys are a stage named
by another's whole type (`clash_pairs`).

A call's control is matched against every entry of the chain at once, and a type that found
two would be given to both. So a controlled stage named by a held type, beside the controlled
holder of it, is refused where the chain's type is formed (section 5, row 12). Among a chain's
members the same pair, with no control, forms a chain, and it is the lookup by that type that
is refused (4.1): either way one type is never two stages.

### 4.4 `latency_before<T>()`

`latency_before<T>()` asked among a chain's direct members and then among its controls. It now
asks, in order: a direct member of type `T` or named `T`; a controlled stage that answers to
`T`, through every holder that carries one; a direct member that holds a `T`. The first two
are what it asked before, in the order it asked them (`refusals`, 10: 7 frames with the change
and without; the first revision refused that chain, and the first patch answered 0). The third
is new, and is where an `emit` or a `tap` with no control is found.

Before the first it asks 4.1's question: a direct member of type `T` or named `T` beside a
direct holder of a `T` with no name is refused, in `latency_before`'s own words and once
(R11). Where the stage it finds is inside a holder, it asks that holder's chain, where the
same rule holds. So its answers are the ones it gave, less those 4.1 refuses.

One order is left, and is the library's as it is: a direct member of type `T` is found ahead
of a controlled stage named `T` inside a holder, by `stage<T>()` and by `latency_before<T>()`,
while a call's control reaches the second. No holder of a `T` is in that chain, and this note
does not change it.

### 4.5 The messages

| Asked | Printed |
|---|---|
| `stage<T>()`, none answers | "this chain has no stage of type T, none named T, and no emit, overlay or tap without a name that holds a T" |
| `stage<T>()`, more than one answers | "this chain has more than one stage of type T, named T or holding a T: reach it by position, or give each a name (catenae/named.h)" |
| `latency_before<T>()`, none answers | "this chain has no stage of type T, none named T and no emit, overlay or tap without a name that holds a T, among its members or its controls" |
| `stage<T>()`, a stage named `T` beside a holder of a `T` | "T is the type or the name of one stage of this chain, and an emit, overlay or tap without a name holds a T: give the holder a name (catenae/named.h)" |
| `latency_before<T>()`, the same | the same words, after "latency_before<T>():" |
| `stage<T>()`, a holder of a `T` where a call's `T` reaches another stage | "an emit, overlay or tap without a name holds a T, and a control or a key named T reaches another stage of this chain: give the holder a name (catenae/named.h)" |
| a chain's type, two controlled stages one type finds | "a stage with a control or a key has one type or name in its chain, and an emit or an overlay its generator's type too: give one of the two a name of its own (catenae/named.h)" |

The first, second, third and last each open as they did, so the compile-fail cases that pin the
openings still pass; the pull request pins the tails with cases of their own. The other three
are R11's and R12's, each printed alone: where two stages are of type `T` or named `T` beside a
holder, "more than one" is what is said. "Without a name" is there because a named
holder of a `T` does not answer to `T` (4.1). The last is what `emit{saw} | overlay{saw}`
prints, two stages of different types and no names, which the old text did not explain.

### 4.6 What does not move

The published entry is still `control_at<emit<2, saw_t>, Port>` (`host_check` asserts it), so
no chain's type and no state's layout changes. Each reviewer compared objects built with the
patch it read and without it, five and then nine of them, from `capi/`, the examples and the
bench: the same disassembly and the same symbols. A chain that names its emit keeps working,
and so does one that names the `emit`'s own type (`tests/test_control_holders.cpp` does). The
library's whole battery passes over the patch with no test changed (`battery`).

## 5. What it refuses

Each row is (`refusals`) by its number, with the change and as the library is.

| | Case | With the change | As the library is |
|---|---|---|---|
| 1 | an `emit` and an `overlay` of one controlled generator type | refused, by 4.5's last message | compiles |
| 2 | `stage<tone_t>()` where an `emit` and an `overlay` hold a `tone_t` | "more than one stage of type T, named T or holding a T" | "no stage of type T, and none named T" |
| 3 | `control<saw_t, ...>` on a named emit | "a control names no one controlled stage of this chain" | the same |
| 4 | `stage<tone_t>()` where nothing holds one | "no stage of type T, none named T, and no emit, overlay or tap without a name that holds a T" | "no stage of type T, and none named T" |
| 5 | section 2's program | compiles | "a control names no one controlled stage of this chain" |
| 6 | `stage<meter_t>()` where two taps hold a `meter_t` | "more than one stage of type T, named T or holding a T" | "no stage of type T, and none named T" |
| 7 | `apply_design<G>()` where `G` has no design | the compiler's own: the emit has no `set_design` | "no stage of type T, and none named T" |
| 8 | an emit beside a controlled stage named by the emit's own type | refused, by 4.5's last message | refused, in its older words |
| 9 | a controlled stage named by a named stage's whole type | refused, by 4.5's last message | compiles, and one control drives both |
| 10 | `latency_before<G>()` where `G` is held by an emit and names a controlled stage inside another member | compiles: 7 frames | compiles: 7 frames |
| 11 | two overlays of one controlled generator type, of different chunks | refused, by 4.5's last message | compiles |
| 12 | an emit beside a controlled stage named by its generator's type | refused, by 4.5's last message | compiles |
| 13 | `stage<T>()` or `apply_design<T>()` where a stage is named `T` and a holder with no name holds a `T` (`shapes`, 21 and 22) | refused: "T is the type or the name of one stage of this chain, and an emit, overlay or tap without a name holds a T" | compiles: the stage named `T` |
| 14 | `latency_before<T>()` in such a chain, or where the chain it asks is one (`shapes`, 23 and 40) | refused, in the same words | compiles: the stage named `T` |
| 15 | `stage<G>()` in row 10's chain | refused: "an emit, overlay or tap without a name holds a T, and a control or a key named T reaches another stage of this chain" | "no stage of type T, and none named T" |

Rows 13 to 15 are R11's and R12's, shown by the pull request's compile-fail cases and by
(`shapes`, branch); `refusals.sh` stops at row 12.

**The rule, of which the rows are examples and not a list.** A chain compiles today and is
refused with the change where, and only where, one type would find two of its *controlled*
stages: two unnamed holders of one generator type (1, 11); a holder and a stage named by its
generator's type (12); or, the hole the library has, a stage named by another's whole type (9).
Each is remedied by a name (N8). None is in the tree (`battery`; the first reviewer searched
the tests, the examples, the bench, `capi/` and the guide for a name that is a generator's or
an analyzer's type and found none).

**The second rule, of lookups.** A chain's type is never refused by it: a lookup is, where a
stage is named by a type that a holder with no name in the same chain holds, and the lookup
asks by that type (13, 14). It compiles today and finds the named stage. It is remedied by a
name for the holder, and by that reviewer's search none is in the tree. Every other lookup is
changed only where it was refused (4.1, 4.4).

## 6. What was weighed

**A public member in place of the specialisations.** A holder could declare what it answers
for, read by `answers_to` and `entry_key`, so that a holder written outside the library gets
the same. It is more surface to freeze at C9, for a need no one has shown. Not chosen (N3).

**The call alone.** Letting `control<saw_t, ...>` find the emit and leaving `stage<saw_t>()` as
it is would be half the size and leave a reader with two rules. *Getting started* names both.

**Finding the generator, not its holder.** `stage<saw_t>()` could return the `saw_t` inside
the emit. Every other lookup returns a member of the chain. Not chosen (N1); N2 gives the
holder the design, which is what the other answer was wanted for.

**A type or a name first.** The first revision refused a type that found two members: a stage
named by a held type, beside the unnamed holder of it, made `stage<T>()` ambiguous, and
`latency_before<T>()` was refused where its answer would have moved. The second review showed
that this refused chains whose lookups compile today, some with no holder in them at all, and
R9 answered it by order: a type or a name first, a holder only where there is neither, which
refuses none of them and moves no answer. It was chosen, and then replaced. Nowhere else does
one of a chain's members come ahead of another unasked: a stage of type `T` and a stage named
`T` are "more than one". And the order's price is 4.1's, a name that takes a holder's lookups
unseen. R11 refuses again, more narrowly than the first revision did: only where a holder of a
`T` is among the chain's own members, so a chain with no holder is untouched, and with a
message of its own. What it costs is that four of the 42 shapes, which compile today, are
refused. R9 is not chosen; R11 is.

**A refusal at the call in place of 4.3's rule.** The call could refuse a control that meets
two entries, as a reset refuses a backing that "names a stage this chain has two of". It would
catch the same chains later, at each call and not once where the chain is written, and leave
CAT-CONTROL-004 saying less than the library does. Not chosen.

## 7. What the change rewords, and its pull request

One pull request, under *Getting started*'s milestone. It changes four contract headers:
`chain.h` (what answers and what is refused, the surface's traits and base, the clash rule,
`latency_before`'s order, the messages and their comments), `emit.h`, `overlay.h` and
`tap.h`, 225 lines added and 38 removed as the patch has them, written again for the library
with their cards. It brings:

- **Requirements.** New: CAT-EMIT-005, CAT-OVERLAY-005 and CAT-TAP-005, *Found by what it
  holds*; CAT-EMIT-006, CAT-OVERLAY-006 and CAT-TAP-006, *Its design is what it holds'*.
  Reworded: CAT-CHAIN-016 and CAT-CHAIN-020 (what answers to `T`, one stage or a refusal, and
  `apply_design` on a holder); CAT-CHAIN-023 (`latency_before`'s order and its refusal);
  CAT-CONTROL-003;
  CAT-CONTROL-004 (one type finds one controlled stage, by every type a stage answers to, and
  its message); CAT-NAMED-002 and CAT-NAMED-004 (a
  name hides the held type); CAT-STAGE-014's WHEN, which speaks of a stage or a generator and
  gains a holder of one.
- **Tests.** In `tests/test_held_type.cpp`, in the control contract's image, `host_check`'s
  facts, written for the battery; `tests/test_designs.cpp` gains the three holders in its rows
  of what has a design's surface, and holders of things with part of one (no `set_design()`, a
  `design()` of another type, one that can fail) that have none; the second review's shapes of
  a stage named by a held type beside its unnamed holder, each reached by position and, with
  the holder named, by the type; a holder made from a design that a conversion would reach;
  the seed. Compile-fail cases for section 5's rows 1, 2, 3, 6, 9, 11 and 12, for rows 13 to 15
  (five: a stage, a design, a latency, a latency asked through a holder, and row 15), for a
  design asked of a holder that has none, and one for each new tail of 4.5's messages.
- **Pages.** `docs/contracts/generator.md`'s paragraph quoted in section 3 and its example;
  `docs/contracts/control.md` on what a holder publishes and on one type or name;
  `docs/contracts/chain.md`'s rows for `stage<T>()`, `apply_design` and `latency_before`; the
  analyzer contract page; the glossary's *holder*, which lists `emit` and `overlay` and gains
  `tap`; the cards of `emit.h`, `overlay.h` and `tap.h`.
- **Nothing else moved.** The examples, the bench and the C ABI that name an emit
  (`examples/voice.h`'s `carrier` and `synced`, `examples/test_signals.h`'s `noise`, and nine
  places in the tests, the bench and `capi/`) keep their names: `control<carrier, ...>` reads
  as what it drives, and where one oscillator type is used twice a name is needed anyway. The
  first code written in the short form is *Getting started*'s.

No baseline and no ceiling is expected to move, since no instruction of an existing image
does; the pull request's Bench run is the proof.

## 8. What the revisions decided that no answer covers

Each is in the patch. The maintainer kept each, as written, on 2026-12-17.

| | Decided | Why |
|---|---|---|
| R2 | A holder is made from its held thing's design, `emit<2, tone_t>{design}`, given as exactly that type (4.2). | CAT-STAGE-014 asks it of whatever names a `design_type`; exact, by the second review's finding 2. |
| R3 | The surface is whole or not at all, and "whole" is the battery's own predicate (4.2). | The first review's finding 4, the second's 5. |
| R4 | The clash rule asks every type a stage answers to (4.3), which also refuses row 9, a chain that compiles today. | The first review's finding 1: it closes a hole the library has, in which one control drives two stages. |
| R7 | The four messages as 4.5 has them, the clash's among them, which N6 did not name. | N6; the first review's finding 7, the second's 3. |
| R8 | A holder's `set_design()` returns nothing, neither member can fail, and neither can be asked of another type (4.2). | The first review's findings 5 and 6, the second's 4. |
| R9 | A type or a name comes first among a chain's members, and `latency_before<T>()` asks in 4.4's order, so that no lookup's answer moves and none is newly refused. It replaces the first revision's refusal in `latency_before<T>()`, which N8 had accepted. | The second review's finding 1. |
| R10 | A holder made from a design is at the default seed, and says so (4.2). | The second review's finding 7. |

R1, a tap's design, is N7; R5 is replaced by R9, and R9 by R11, below; R6 is N8.

**What the maintainer chose on reading the pull request**, the same day. Another session's
review of the pull request put the case against R9 (4.1's example); he asked for this note's
author's own opinion, which agreed and added R12, and chose both.

| | Decided | Why |
|---|---|---|
| R11 | Where `T` is the type or the name of one stage of a chain and a holder with no name among its members holds a `T`, `stage<T>()`, `stage_state<T>()`, `apply_design<T>()` and `latency_before<T>()` are refused, and neither is preferred (4.1, 4.4). It replaces R9, whose order of `latency_before<T>()` it keeps. | A name given beside a holder took the holder's lookups unseen; nowhere else does one member come ahead of another. It refuses lookups that compile today (section 5, rows 13 and 14), none in the tree. |
| R12 | A holder with no name is not found by what it holds where a call's control or key of that type reaches another stage of the chain (4.1). | Under R9 and under R11 alone, `stage<T>()` found the holder and a call's `T` the other stage. It refuses nothing that compiles today. |

**R12 was amended on 2026-12-25** (`docs/design/steady.md`, Q3): a reset's `backing<T>` that binds
a stage of another member refuses the lookup as a control or a key does, with a message of its own.
The same note makes `steady` a fourth holder found by what it holds, and by the name of the stage
it holds, so the messages quoted here read "emit, overlay, steady or tap" and "holds a T, or a
stage named T" in the library.

## 9. What this note has not done

- **Only GCC 13 ran the whole battery.** Clang 18 compiled `host_check` at C++17, 20 and 23
  with no error. Over the first revision, the second reviewer compiled all 628 translation
  units of the tests, the bench, the examples, `capi/`, `src/` and the tools under Clang 18
  with the library's warning set as errors, and ran three of the battery's images under it.
  MSVC has compiled none of it: that a chain of single bases stays empty there, and that an
  inherited constructor template is found through two `using`s, are reasoned and not shown.
  waf, the Arm legs, Hexagon and the sanitizers have not run.
- **The second revision has had no independent reader**, but for R9, which the pull request's
  review read and R11 replaced. It is what answers the second review: `latency_before`'s
  order (4.4), the exact design and the stricter surface (4.2), the clash's message (4.5). The
  second reviewer's programs were run again over it; its 42 shapes, run over the branch, give
  what 4.1 says; the battery passes over the branch.
- **R11 and R12 are in the library and not in the sketch's patch**, which is the design as R9
  had it. `refusals.sh` and `host_check` were not run again; the pull request's test and its
  five compile-fail cases show the two rules, under GCC 13 and Clang 18.
- **No count was taken.** No instruction of an existing image is expected to move, and the
  reviewers' comparisons of objects found none; the ratchet has not run.
