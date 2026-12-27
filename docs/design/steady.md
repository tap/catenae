<!-- Copyright 2026 Timothy Place -->

# `steady`'s ports, the type it holds, and a holder's name: a design note

**Status: decided on 2026-12-25, W1 to W13 of section 8 with it, and built the same day.** It is
three answers of the maintainer's of 2026-12-24, R4, R5 and R6 of `docs/design/partitioned_fir.md`
(section 1), and their answers to this note's four questions (section 9). It is one change of its
own, ahead of the partitioned convolution, whose stage and example stand on it. The draft was read
in two rounds (`docs/audits/2026-12-25-steady-design.md`, 37 findings, 8 of them major, each
answered there).

It was written over the library at `1cad1908`. Each fact comes from a throwaway sketch,
`docs/sketches/steady/`, whose `README.md` gives the commands, or, since the change was built, from
a test or a compile-fail case that is named. A name in parentheses is the sketch's program that
shows the fact beside it:

- (`host_check`) is 44 facts, built over a copy of the library with `steady.patch` applied.
- (`refusals`, n) is case n of 62, which `refusals.sh` compiles over the library as it was and over
  the patched copy, printing the messages. It takes the library as built too, `refusals.sh .`.
- (`host_writes`) is section 5's code, built both ways.
- (`harness_two_names`) is the library's test harness over two named steadys, with `harness.patch`
  and without it.
- (`battery`) is the library's own battery over the patched copy, (`compare`) and (`weigh`) compare
  objects and types, and (`mutate`) puts sixteen mistakes in the patch, each caught.

The sketch's records are of `steady.patch` alone, without what Q1 and Q3 added. Where the library
as built differs from them, the text says so.

## 1. What was settled

| | The maintainer's answer |
|---|---|
| R4 | `steady<Config>` is in place only where `Config` has one port type. Where its input and output port types differ it is out of place. |
| R5 | `steady` answers to the type it holds, for `stage<T>()`, `stage_state<T>()` and `apply_design<T>()`, and passes on `design()` and `set_design()`. |
| R6 | A holder's name binds the backing of what it holds. This rewords D67's rule and CAT-CHAIN-026. |

Those are of 2026-12-24. On 2026-12-25 they answered this note's questions, each as recommended, and
decided the note as it stood:

| | The maintainer's answer |
|---|---|
| Q1 | `steady` answers to the *name* of the stage it holds too, in this change. |
| Q2 | `control<Name>` and `key<Name>` over a named holder drive the one control or key inside, as an item of its own and not in this change (`PLAN.md` section 13). |
| Q3 | R12 of `generator_name.md` covers a backing, in this change. |
| Q4 | A `steady` has no `design()` where its design alone does not make what it holds. |

## 2. What stood in the way

This section and the next are of the library before the change.

### 2.1 Ports that differ

A region from one channel to two, a segmented stage and a `mix`, does not form a chain in `steady`
(`refusals`, 1). Nor does a `multitap` of three taps (3). Both print:

> catenae: a stage is in place only with one port type, input_group 1 and max_outputs_for(n) == n

`steady.h` said `is_in_place = true` for every configuration. The traits let a stage say so only
where its two ports are one type (CAT-STAGE-005), since a chain runs such a stage in one buffer. The
message names a mistake the reader did not make.

Nothing else is wrong. The FIFO holds frames of the output's port already. The same `steady`, run by
hand and asked for no traits, compiles (2).

### 2.2 The type it holds

```cpp
auto strip = delay_t{} | steady(k_gain);
catenae::apply_design<gain_t>(strip, gain_t::design_type{0.25f, 0});
```

It is refused, and so is `latency_before<gain_t>()` in its own words (`refusals`, 4):

> catenae: stage<T>(): this chain has no stage of type T, none named T, and no emit, overlay or tap
> without a name that holds a T

A host writes the steady's whole type and goes through `inner()`, as section 5 shows.

A control or a key does reach through, since a `steady` publishes its configuration's own entries.
`control<swept_t, unit::level>(values)` finds the `swept_t` inside one, and so does
`latency_before<swept_t>()` (36). One type is then a stage to a call and none to a lookup.

### 2.3 A name on a holder

`backing<first>` over `name<first>(steady(echo))` is refused (`refusals`, 20):

> catenae: a backing names no stage of this chain that takes one: it names the stage by its type or
> its own name, not a holder's

`backing<echo_t>` binds it. But two named steadys of one stage type cannot be reset at all. The
names find nothing (21), and the type finds two (22):

> catenae: a backing names a stage this chain has two of: give each stage a name of its own

The way out is to name the stage inside each `steady`. A host that also wants the `steady` by a name
then gives two names for one thing.

## 3. The rules as they were

- **In place** (CAT-STAGE-005): "It is in place only with one port type, `input_group` 1 and
  `max_outputs_for(n) == n`". `steady`'s card says "1:1, in place, input group 1".
- **A lookup** (CAT-CHAIN-016): a stage of type `T` or named `T` answers; "in a chain with neither,
  an `emit`, an `overlay` or a `tap` with no name that holds a `T` answers". A chain with one of
  each is refused the lookup (R11 of `generator_name.md`).
- **A backing** (D67): each is given "by the stage's type or name". CAT-CHAIN-026's reason: "A name
  on a holder names the holder, not the stages inside it".

## 4. The rules as they are

### 4.1 In place, where the ports are one type

`is_in_place` is whether the configuration's two port types are one. `run` does not change: it
reads each piece before it writes it, which is right in one buffer and in two.

`steady` then writes the configuration's bits after its priming from 1 channel to 2 and from 2
to 1. The generic tests pass over those, over interleaved to planar and back, over bytes to samples,
over octaves to a frequency, and over a `multitap` of three taps with its backing (`host_check`).
Where the ports are one type `steady` is in place, as it was, so no chain gained a buffer.

**Where they differ the output shares no memory with the input**, as for any stage that is not in
place (`PLAN.md` 3.2, `is_in_place`). No level checks it. The failure is easy to miss. A call no
longer than the chain's chunk, 64 frames by default, comes out right, because a piece is read before
it is written. A longer one can come out wrong where the output's frame is the wider, and does not
show it where the output's is the narrower. The card says it, and the battery's calls of more than
64 frames have two buffers (7.4).

### 4.2 Found by what it holds

A `steady` with no name answers to its configuration's type, and to a name on that (Q1), by the
specialisation `emit`, `overlay` and `tap` have, in `steady.h`'s `detail`:

```cpp
template <typename T, typename Config>
struct holds_a<T, steady<Config>> : is_or_named<T, Config> {};
```

| What is written | What it finds (`host_check`) |
|---|---|
| `stage<Config>()`, `catenae::stage<Config>(chain)` | the `steady`; its `inner()` is the `Config` |
| `stage_state<Config>(state)` | the steady's state, its FIFO with it; `.inner` is the `Config`'s |
| `apply_design<Config>(chain, design)` | the `Config`'s `set_design(design)` |
| `latency_before<Config>()` | the latency ahead of the `steady` |
| `control<Config, Unit>(values)`, `key<Config>(values)` | the `Config`'s control or key, as before |

**So does the name on what it holds**: over `steady(name<echo>(stage))` the four lookups take
`echo`, which `control<echo>`, `key<echo>` and `backing<echo>` took already. The name on the stage a
`steady` holds is then one word to a lookup, a call and a reset. It hides the stage's own type from
a lookup, as a name does everywhere.

**It is the holder that is found**, by N1 of `generator_name.md`: a lookup returns a member of the
chain. So R5 ends the walk through `inner()` for the design alone. Any other member of the stage,
and its part of the state, are still reached through `inner`.

**A type finds one stage, or is refused.** The rules R11 and R12 of `generator_name.md` hold: two
steadys that hold a `T` (`refusals`, 10), a `T` beside a `steady` of a `T` (5 to 9), one name on a
stage and on the stage that a `steady` holds (34), and a `steady` of a `T` where a call's control of
`T` reaches a stage inside another member. Where that stage is the one another `steady` holds, both
answer to `T` and the message is that there is more than one (17). Where it is deeper, in a chain
that the other holds, the message is R12's (`held_type_steady_beside_a_controlled_stage`). In either
chain `latency_before<T>()` is not refused. It is the latency ahead of the stage the control
reaches, 7 frames and not 0 (39), by the order `generator_name.md` gives it in its 4.4.

**R12 covers a backing** (Q3). `backing<T>` can bind a stage inside one member where a lookup would
take a holder of a `T` that is another. The lookup is refused, in words of its own (4.5), with a
`steady` (51, 57) and with an `emit` (58), `latency_before<T>()` too where it would take the holder.
It is refused only where the reset would take the backing: a `T` that finds two binds none, and
refuses no lookup by this rule (`held_type.ANameThatBindsNoBackingRefusesNoLookup`).

**It answers one level deep.** Not to a stage inside a chain it holds (12), and not through a
`steady` of a `steady` (13). A stage deeper in that has a control or a key is found by
`latency_before` alone, as a call finds it (CAT-CHAIN-023). A name on the `steady` hides what it
holds, its type and its name (11).

### 4.3 Its design

`steady` takes its configuration's design by CAT-EMIT-006's form, whole or not at all. Where the
configuration has the whole of a design's surface, the `steady` names its `design_type`, is made
from one given as exactly that type, and has `design()` and `set_design()`.

**Three kinds of configuration give it none of the four.** A chain has no design, and nor has a
stage such as `delay`. The third is a stage that its design alone does not make (Q4). The library
has one, a `feedback_delay` whose loop stage has no default constructor, such as the tape echo's,
`feedback_delay<float, 2, delay_read::hermite, svf<float, 2, 1>>`. That stage has `design()` and
`set_design()` itself, and its `steady` has neither, since "whole" counts the constructor
(`host_check`). `apply_design<Config>(chain, design)` is refused there, in words that say so
(`refusals`, 40; 4.5), and the way is `stage<Config>(chain).inner().set_design(design)`.

**What a design does not hold.** A `steady` made from a design holds the configuration that its own
constructor makes from it: an `emit` of a noise is at its default seed, whatever seed the design was
read beside. `set_design()` keeps the seed (`host_check`).

The `design_type` comes through the base that the other holders have, `held_design`, over an empty
base. That base is a type of its own for each configuration. With one for all, a `steady` of a
`steady` would have one base twice and grow (`mutate`, 6). As built, a `steady` is the size of what
it holds, trivially copyable and of standard layout, nested too (`host_check`).

### 4.4 The backing under a name

`backing<X>(values)` finds the stage with a backing that is of type `X` or named `X`, and every
stage with a backing inside a holder named `X`. It has to find one.

- **Any holder that carries a backing**: `steady`, `parallel`, a chain and a chain of its own chunk,
  through a name on a holder that has one and a holder in a holder (`host_check`).
- **A named chain that is itself the one reset** takes its own name as well:
  `c.reset(memory, backing<first>(line))`, `c` a `name<first>(gain | echo)` (`host_check`;
  `refusals`, 37 and 38).
- **Two named steadys of one stage type** are reset by the two names, in either order, each on its
  own storage (`host_check`; `refusals`, 21).
- **A name over a holder of two binds neither**, and is refused (23).
- **The stage's own type or name still binds** beside the holder's, so a reset that compiled before
  by either is not disturbed by a name on the holder (`host_check`), unless that name is also on
  another stage with a backing (section 6, 25 and 26). One backing given by both is
  "a backing is given twice" (24). It has a cost: of two steadys of one stage type, one with a name
  and one without, the type finds both, so both have to be named (46), where `stage<T>()` finds the
  one without.
- **A name on a stage that owns its backing is as it was.** It hides the stage's type and any name
  under it: over `name<first>(name<second>(echo))` only `first` binds (45). Only a name on what
  *holds* the stage adds one.
- **A holder's name binds, and its type does not.** `backing<steady<S>>` is refused (28), and so are
  the whole type of a named `steady` (47) and the type of a chain a `steady` holds (48), though each
  of the three finds the holder in a lookup.

`named` publishes its holder's entries under the name, each a private `backing_under<Name, Entry>`
that derives from the entry it was. Over a holder with a backing it has a trusted reset and a
`reset` of its own, which hand a view that names the holder on as the held stage's. Its `reset` is
no overload beside the holder's: an author's type over a chain may have one that matches a call as
well as it, hides it or is private. It hands every call to the holder, which chooses among its own.
So the name binds where an author's `reset` takes a view of any stage by value or by const
reference, and any other call reaches the author's with its arguments forwarded
(`backing.ANameLeavesAnAuthorsOwnResets`, `backing.ANameLeavesAnAuthorsOwnResetOfBackings`), which
loses the few calls that section 6 lists. The list is a
member of the named holder, so a holder written outside that publishes it again keeps the name
(61). They come by an empty base in `detail`, so a named holder is the size and the layout of what
it names (`host_check`).

### 4.5 The messages

Eight change and two are new. `stage<T>()`'s four and `latency_before<T>()`'s two say "emit,
overlay, steady or tap" where they said "emit, overlay or tap", and "holds a T, or a stage named T"
where they said "holds a T". The backings' two become:

> catenae: a backing names no stage of this chain that takes one: it names the stage by its type or
> its name, or by the name of what holds it

> catenae: a backing's type or name finds more than one stage of this chain that takes one: name
> each stage, or its holder, and write that name in the backing (catenae/named.h)

The second was "a backing names a stage this chain has two of", which is not so of a name over two
stages of two types (`refusals`, 49).

One new one is R12's for a backing (Q3), beside the one for a control or a key:

> catenae: stage<T>(): an emit, overlay, steady or tap without a name holds a T, or a stage named T,
> and a backing named T is another stage's of this chain: give the holder a name (catenae/named.h)

The other is `apply_design`'s, where the stage found has no `set_design()` that takes the design.
Before, such a call over a `steady` was refused by `stage<T>()`'s message. With R5 the `steady` is
found, and the compiler's own error would be all that is left (15, 40):

> catenae: apply_design(): the stage found has no set_design() that takes this design: an emit,
> overlay, steady or tap has one only where what it holds is made from its design alone, and is
> otherwise reached through it, as by inner() (catenae/steady.h)

It is printed for every stage, an `emit` of a generator with no design among them. GCC 13 and Clang
18 print the same text in every case, one message of catenae's each (`refusals`). A `steady` made
from what is not its configuration's design gives the compiler's own error, as an `emit` does (16,
52).

### 4.6 What does not move

These are of `steady.patch`, before Q1 and Q3 were answered; what the library as built ran is in
section 10. Those two answers add no code that runs: a trait, a count in a constant expression and
their messages.

- **Code.** Every example, the C ABI and every image of the bench, 489 targets, built without the
  patch and with it: 546 of 546 objects on the host are the same, and 517 of 517 for the M55
  (`compare`).
- **Counts.** The host's STFT, FFT FIR, `denoise`, multitap and feedback delay rows count the same,
  32 of them (`icount.py`).
- **Types.** One moves, a named holder's published `backings`, and no size (`weigh`).
- **Tests.** Every hosted image of the battery passed with none changed, 27 images and 2,015 tests.
  So did 307 of 311 compile-fail and link cases; section 7.4 names the first four of its eight
  (`battery`).

## 5. What a host writes

A long filter in `steady`, given a new design between calls:

```cpp
catenae::stage<steady<filter_t>>(strip).inner().set_design(half); // before
catenae::apply_design<filter_t>(strip, half);                     // now
```

Two echoes of one type, each ahead of that filter in a `steady` of its own:

```cpp
// before: the name goes on the stage inside
steady(name<early>(echo) | filter) | steady(name<late>(echo) | filter)
// now: on the holder, or inside still
name<early>(steady(echo | filter)) | name<late>(steady(echo | filter))

chain.reset(memory, backing<early>(a), backing<late>(b));          // either way
```

Both forms print one checksum, and the first form still compiles (`host_writes`).

## 6. What no longer compiles

Each compiled before (`refusals`, over `1cad1908` and over the library as built). None was in the
tree: every hosted image of the battery, every example, the C ABI and the bench compile.

| Case | What | The remedy |
|---|---|---|
| 5 to 8 | `stage<T>()`, `apply_design<T>()`, `stage_state<T>()` or `latency_before<T>()` where one member is a `T` and a `steady` with no name holds one | a name on the `steady` |
| 9, 56 | `stage<T>()` or `latency_before<T>()` where one member is *named* `T` and a `steady` with no name holds a `T` | the same |
| 34, 50 | a lookup by a name that is on one member and on the stage a `steady` with no name holds (Q1) | another name for either |
| 53 | `latency_before<T>()` where one of those clashes is inside a chain that a member holds | the same, on the inner `steady` (54) |
| 42 | a lookup by `T` where an `emit`, an `overlay` or a `tap` with no name holds a `T` and a `steady` with no name holds a stage *named* `T`, one with a backing or any other (Q1; `held_type_emit_beside_a_steady_of_that_name`) | a name on either |
| 58 | the same where the stage named `T` is inside a chain that the `steady` holds and has a backing (Q3) | a name on the `emit` |
| 25 | `backing<X>` where `X` names a holder of two and also one of the two inside it | another name for the holder |
| 26 | `backing<X>` where `X` names a holder over one backed stage and also another backed stage | another name for either |

**The rule, of which the rows are examples.** A lookup by `T` is refused where `T` finds a `steady`
by what it holds and another member by its type, by its name or by what it holds; and where it finds
a holder by what it holds and another member's stage by a control, a key or a backing.
`latency_before<T>()` is refused where the other member is found by its own type or name, and, where
no control or key of `T` is found, for another holder and for a backing too. It is refused by the
chain it descends into as by the one asked (CAT-CHAIN-023). A reset is refused where its `X` found
one stage and a holder's name makes it two. A chain's type is never refused by this change.

A program that spells out the published list of a named holder, `backing_list<backing_at<...>>`,
no longer has that type. And a name on an author's holder that is no stage by the traits is refused
where it is written, where before only a chain refused it.

**A name's `reset` forwards**, over an author's own holder with a backing (4.4), so a direct call of
the author's `reset` through the name loses what a forwarding reference does not carry. None of it
touches a reset through a chain, nor a name on the library's own holders. These compiled and do not:
`strip.reset(state, {pointer, count})`, a null pointer written `0`, a bit-field, an overloaded
function's name, a temporary that cannot be moved, a template argument given explicitly, a friend's
call of a private `reset`, and an author's `reset` that takes a view of the holder's own name. A
`static const` member with no definition compiles and does not link. An integer literal given for
another integer type draws `-Wsign-conversion`, and an answer that is `[[nodiscard]]` can be dropped
in silence. The remedy is the argument written out, or the author's `reset` called on the holder
before it is named.

**One name can still be two stages**, where neither is found by what a holder holds. A backing and a
control are matched apart, each against its own list, and a lookup that finds a direct member by its
own type or name asks neither. Nothing here closes these, and each is a name that is on two things:

| Case | `backing<X>` binds | And `X` is also | Before |
|---|---|---|---|
| 43 | the stage in a holder named `X` | `control<X>`: the stage named `X` in another member | refused, at the backing |
| 44 | a stage named `X` in one `steady` | `control<X>`: the stage named `X` in another | compiled |
| | a stage named `X` inside the chain a `steady` holds | `stage<X>()`: another member, named `X` itself | compiled |

43 is new with R6.

## 7. What the change reworded

One change, ahead of the partitioned convolution's. It is `chain.h`, `stage_traits.h`, `named.h` and
`steady.h`, written again from the sketch's patches line by line.

### 7.1 `PLAN.md`

- **D67's row.** "by the stage's type or name, in any order" becomes: "by the stage's type or name,
  or by the name of a holder in which it is the one stage with a backing, in any order".
- **The chain's `reset`** (section 4). "each named by its stage's type or name" becomes: "each named
  by its stage's type or name, or by the name of a holder in which it is the one stage with a
  backing".
- **D70's row**, after "made from exactly its `design_type`": "`steady` answers to its
  configuration's type or name and takes its design since, by `docs/design/steady.md`", and that R12
  has a backing in it.
- **CH's row** (section 10). "`steady` holds a multitap of one tap alone, since it runs its stage in
  place (CAT-MULTITAP-011)" gains "until `docs/design/steady.md`".
- **Section 13** has a row for Q2's item.

### 7.2 Requirements

| Requirement | Its new text |
|---|---|
| CAT-STEADY-001, added | "Its ports are the configuration's. It is in place where they are one type, and out of place where they differ." |
| CAT-STEADY-007, new, *Found by what it holds* | WHEN a chain holds a `steady` with no name over a configuration of type `Config`, and `T` is `Config` or a name on it. THEN `stage<T>()`, `stage_state<T>(state)`, `apply_design<T>()` and `latency_before<T>()` find what the steady's own type finds; one level deep, and a name hides the type under it; a named `steady` is found by its own name and type; which of the four are refused beside another member, for a type, a name, a control, a key and a backing; and where `latency_before` alone finds a stage deeper in, or through a name (`refusals`, 11, 39, 55 and 56). |
| CAT-EMIT-005, CAT-OVERLAY-005, CAT-TAP-005 | CAT-STEADY-007's words on what is refused, for their last sentence. It said that all of the lookups are refused where a call's control reaches another stage, and `latency_before` is not where that stage is inside another member, before this change as after it (`refusals`, 39). |
| CAT-STEADY-008, new, *Its configuration's design* | CAT-EMIT-006's words, with *steady* for *emit* and *configuration* for *generator*. Its clause on the seed becomes: "the configuration its own constructor makes from that design alone, what the design does not hold, a generator's seed among it, at its default". Added: "A stage that its design alone does not make, a `feedback_delay` over a loop stage with no default constructor, gives its `steady` none of the four." |
| CAT-NAMED-005, new, *A named holder's backing* | WHEN a holder that carries a backing is named. THEN "Its entries are found by the name too, beside the type or name of the stage each backs, in the reset of the chain that holds it and, where it is a chain or its reset takes a backing as a chain's does, in its own. Any other call of a reset an author's holder has reaches the holder's with its arguments forwarded, so what a forwarding reference does not carry is written out: a braced list as the span it makes, a null pointer as `nullptr`, a bit-field or a constant with no definition as a value; and such a call gives no template argument explicitly. A reset by `backing<Name>(values)` gives the one backing inside; a reset by a name over more than one does not compile (CAT-CHAIN-026). The type of a holder that carries a backing and does not own it binds nothing. A name on a stage that owns its backing hides that stage's type and any name under it." |
| CAT-CHAIN-016 | "an `emit`, an `overlay`, a `steady` or a `tap` with no name that holds a `T`, or a stage named `T`, answers"; its four messages; and R12's clause on a backing with the fifth (4.5). |
| CAT-CHAIN-020 | "of an `emit`, an `overlay`, a `steady` or a `tap` found by what it holds, the held thing's". Added: "A stage that has no `set_design()` for the design does not compile", with 4.5's message. |
| CAT-CHAIN-023 | Its message (4.5), and that a holder found by what it holds is refused where another holder answers too, or a backing of `T` is another stage's. |
| CAT-CHAIN-025 | "`Stage` the type or the name of the stage it backs, or the name of a holder in which that stage alone has a backing". |
| CAT-CHAIN-026 | Its fifth and sixth messages (4.5). The first sentence of its reason stays, on a temporary container. The second becomes: "A name on a holder finds each backing inside it, so two holders of one stage type are told apart by their names. A name that finds two is refused, since which was meant cannot be told." |
| CAT-CHAIN-031 | After "publish its entry": "(a named holder's under its name, CAT-NAMED-005)". |
| CAT-NAMED-002 | "a named `emit`, `overlay`, `steady` or `tap` answers to its name and to its own whole type, and not to the type of its generator, configuration or analyzer, nor to a name on that". |
| CAT-STAGE-014 | Its WHEN: "or a stage holds a generator, an analyzer or a stage that has, and that is made from its design alone: an `emit`, an `overlay`, a `tap`, a `steady` (CAT-EMIT-006, CAT-OVERLAY-006, CAT-TAP-006, CAT-STEADY-008)". |
| CAT-STAGE-025 | "A stage that holds stages publishes its members' entries as `backings`" gains ", a named one under its name (CAT-NAMED-005)". |
| CAT-MULTITAP-011 | "inside a chain, `named`, `parallel` and `steady`, over one tap and over several"; the clause that `steady` is in place goes. |

CAT-CONTROL-003 and 004, CAT-NAMED-004 and CAT-STAGE-005 stand as they read.

### 7.3 Pages, cards and comments

- **`steady.h`'s card.** Ratio: "1:1, input group 1, around a configuration of ratio 1:1". Rows In
  place, Found by and Design are new, with sentences for them above the table. Its requirements
  run to CAT-STEADY-008.
- **`named.h`'s card.** Backing: "its stage's, or the one a holder it names holds: a reset names it
  `backing<Name>(values)`". Its requirements run to CAT-NAMED-005.
- **`docs/contracts/stage.md`.** "a stage that holds stages publishes its members' entries" gains
  "under its name where it has one".
- **`docs/contracts/chain.md`.** `stage<T>()`'s row and `apply_design`'s gain `steady` in their
  lists of holders and its two requirements. "`Stage` the type or the name of the stage it backs"
  gains "or the name of a holder in which it is the one with a backing". "A backing names the stage,
  by its type or its own name: a name on a holder names the holder" becomes: "A name on a holder
  finds the backing inside it, and is refused where it finds two (CAT-NAMED-005)." Of the nine
  refusals, "one that names a stage the chain has two of" becomes "one whose type or name finds more
  than one stage with a backing".
- **`docs/contracts/generator.md`.** "so does one where a call's control of that type reaches
  another stage" becomes: "so do `stage`, `stage_state` and `apply_design` where a call's control of
  that type, or a reset's backing of it, reaches a stage inside another member, and `latency_before`
  where a backing does and no control or key of that type is found".
- **The glossary's *holder*.** "An `emit`, an `overlay`, a `steady` or a `tap` with no name is
  *found by what it holds*: the type of its generator, configuration or analyzer finds it, and a
  `steady` by the name of the stage it holds. Where a member of the chain has that type or name, a
  lookup by it is refused; where a call's control of it reaches a stage inside another member, all
  but `latency_before` are, and where a reset's backing of it does, `latency_before` is too, unless
  a control or a key of it is found."
- **`docs/design/caller_storage.md` 3.6.** Its paragraph "A name on a holder does not name the
  backings inside it" ends with: "Replaced for a backing by `docs/design/steady.md` 4.4: it does,
  where there is one. A control is still named by its stage, so the rule is no longer one for both
  (that note's Q2)."
- **`docs/design/generator_name.md`.** R12's row is followed by a note of its amendment (Q3).
- **`CLAUDE.md`.** "`steady` holds a multitap of one tap alone, since it runs its stage in place"
  goes.

### 7.4 Tests

- **`tests/test_steady.cpp`** has `host_check`'s R4 facts, a call of 1000 frames over a region that
  widens, with two buffers, among them, **`tests/test_held_type.cpp`** its R5 facts with Q1's, and
  **`tests/test_backing.cpp`** its R6 facts. `tests/test_designs.cpp` has a `steady` among its
  holders, one of a stage with no design and one of a stage its design alone does not make.
- **`tests/test_multitap.cpp`**: its comment that `steady` is in place is gone, and a `steady` of
  three taps is among its holders.
- **Eight compile-fail cases that existed.** `backing_names_holder` expected the refusal that R6
  takes away: what it refused is now its control, and a name over a holder of two its case.
  `backing_names_stage_twice`, `held_type_holder_beside_a_controlled_stage` and
  `held_type_design_of_a_generator_without_one` take 4.5's words, and so, since Q1, do the four that
  find more than one stage: `chain_stage_by_type_twice`, `named_twice`,
  `held_type_two_emits_by_generator` and `held_type_two_taps_by_analyzer`.
- **New compile-fail cases**, for `refusals` 5 to 11, 17, 24 to 26, 34, 38, 40 to 42, 47, 50, 51, 53
  and 56 to 58, and for 12 and 13, which stay refused. Seven more: the control deeper than 17's
  (4.2), with and without a backing on the same stage; `latency_before` by a name that is on two
  things and beside a backed stage; an `emit` beside a `steady` of a stage named by its generator's
  type; a `steady` asked for by the type of a stage that has a name; and `apply_design` by position.
  They are `tests/compile_fail/held_type_*`, `backing_*` and `apply_design_*`. The one with both a
  control and a backing has a `// Never: ` line, a regex its output must not match, which the
  compile-fail harness reads since: the control's message is printed alone. That the harness fails
  a case for it is two cases of the outside project's, `never_printed` and `never_twice`. The cases that compile,
  14, 39, 54, 55 and 59 to 62, are tests of `test_held_type.cpp` and `test_backing.cpp`.
- **The generic harness follows R6.** Its driver gave each backing by the type of the stage it
  backs. Over two named steadys of one stage type both then got one storage, and it reported a wrong
  output that was its own (`harness_two_names`). It gives each by the stage's type or name where
  that finds it alone, and otherwise by the innermost holder's name that does
  (`backing_harness.EachBackingIsGivenByANameThatFindsItAlone`, which fails without it).

No baseline and no ceiling is expected to move; the pull request's Bench run is the proof.

## 8. What this note decides that no answer covers

The maintainer decided these with the note, on 2026-12-25.

| | Decided | Why |
|---|---|---|
| W1 | `stage<T>()` and `stage_state<T>()` give the `steady` and its own state, not the `T` inside (4.2). | N1 of `generator_name.md`; one rule for the four holders. |
| W2 | `steady` answers one level deep (4.2), to its configuration's type and, by Q1, to a name on it. | An `emit` holds one thing and has no second level; a type two levels down would be found by a rule of its own. |
| W3 | `steady` is made from its configuration's design, given as exactly that type, and has no `design()` where that design alone does not make the configuration (4.3). | It is CAT-EMIT-006's form, "whole or not at all" (R3 of `generator_name.md`), which R5 does not say. Its cost is the tape echo's stage (Q4). |
| W4 | The stage's own type or name still binds beside its holder's (4.4), where a lookup's type is hidden by a name. | Hiding it would refuse resets that compiled before, `backing_names_holder`'s control among them. Its cost: beside a `steady` with a name, one of the same stage type needs a name too (46). |
| W5 | A name that finds two backings is refused, two that compiled before among them (section 6, 25 and 26). | A type or a name finds one stage or is refused, everywhere else. |
| W6 | R6 holds for every holder that carries a backing, not `steady` alone (4.4). | The answer says "a holder's name". |
| W7 | The name is a new private entry type that derives from `backing_at` (4.4). | The list is the one place where a reset reads what a name is on. |
| W8 | The messages of 4.5 that say what finds a stage or a backing. | R5 and R6 make the old ones untrue. |
| W9 | No decision of its own in `PLAN.md` section 1: D67's and D70's rows are amended (7.1). | It extends two rules that have rows. |
| W10 | `apply_design` has a message of its own where the stage found takes no such design, for every stage (4.5). | Without it R5 turns one of catenae's messages into the compiler's own error. |
| W11 | A named chain takes its own name in its own reset, by a base that `named` has over a holder with a backing (4.4). | Else the name would bind in every chain but the one that has it. |
| W12 | A holder's type binds nothing, though it finds the holder in a lookup (4.4). | R6 says "a holder's name". The stage's own type is already the type that binds. |
| W13 | `latency_before<T>()` answers as it does, and CAT-EMIT-005, CAT-OVERLAY-005 and CAT-TAP-005, which say otherwise, are corrected in this change (7.2). | It is `generator_name.md`'s 4.4, which the maintainer decided. The requirements' sentence is the slip. |

**Weighed and not chosen.** A holder's name that comes before a stage's, in place of W5's refusal,
would let 25 and 26 compile. It is the order that R11 of `generator_name.md` took from lookups.

## 9. The questions, answered

The maintainer answered the four on 2026-12-25, each with (a), as recommended.

**Q1. Does `steady` answer to the *name* of the stage it holds?** `control<echo>` and
`backing<echo>` reached into `steady(name<echo>(stage))` before (`refusals`, 36 and 50), and
`stage<echo>()` did not (14).

- **(a) It does, in this change.** Chosen, and built (4.2). It is not so of a name deeper in, on one
  stage of a chain that the `steady` holds: that one a call and a reset find and a lookup does not.
- (b) It does not. Such a `steady` would be found by the held stage's whole type,
  `stage<named<echo, S>>()`, or by a name of its own.

**Q2. Do `control<Name>` and `key<Name>` over a named holder drive the one control or key inside, as
`backing<Name>` binds the one backing?** `control<Name>` is refused, before this change and with it:
"a control names no one controlled stage of this chain" (`refusals`, 19).

- **(a) They do, as an item of its own.** Chosen, and not built: it is a row of `PLAN.md` section
  13. Until then `steady(name<sweep>(filter))` serves both a lookup and a call, by Q1, and
  `name<sweep>(steady(filter))` a lookup alone. The item rewords D61, CAT-CONTROL-004 and
  CAT-NAMED-004, and one name over two controls is to be refused as W5 is.
- (b) They do not. A control would still name the stage inside.

**Q3. Does R12 cover a backing?** R12 refused `stage<T>()` where it would find a holder by what it
holds and a call's control or key of `T` reaches another stage. It said nothing of a reset's
`backing<T>`.

- **(a) It does, in this change.** Chosen, and built (4.2, 4.5). With Q1 it refuses 51, 57 and 58;
  41 and 42 are refused by Q1 already, in the words for more than one stage.
- (b) It does not. Those three chains would compile, each with one name on two things.

**Q4. Does a `steady` have `design()` and `set_design()` where only the constructor is missing?**
The tape echo's stage has both, and its design alone does not make it (4.3).

- **(a) It does not.** Chosen, and what is built. It is one rule for the four holders, and the one
  stage it leaves out writes a frame for each frame, so it has no need of a `steady`. The refusal
  says the way (40).
- (b) It does, and `design_type` with them. "Whole or not at all" would go from CAT-EMIT-006,
  CAT-OVERLAY-006 and CAT-TAP-006.

V23 of `docs/design/partitioned_fir.md`, whether `steady` passes on `settled(state)`, was answered
there the same day: it does, where the held stage has it. That document reads it as landing with the
exchange, and it is not built here.

## 10. What has run, and what has not

Over the library as built, on 2026-12-25:

- **GCC 13, C++17, `boundary`**: the whole build and `ctest`, 2,451 tests, the compile-fail and link
  cases, the consumer's project and the tutorial among them.
- **GCC 13, `audit`**: `catenae_tests`, the images of the controls, the surface, the multitap, the
  delay line, the FFT lengths and the feedback delay, and every compile-fail and link case, 339.
- **Clang 18, `boundary`**: the same seven images and every compile-fail case. Clang prints a second
  error of its own after catenae's one where a lookup is refused, as it did.
- **C++20 and 23**: the five touched test files and the touched cases, under both compilers.
- **The boards under QEMU**: the first, second and fourth of those images, on the M55 at `audit`,
  whose main image has 1.83 MB of code of its 2, and on the M4F at `boundary`.
- **Code**: `compare.sh` over the 489 host targets, 546 of 546 objects the same as at `1cad1908`.
- **Mutations**: the sketch's sixteen and seven more, put in the library's headers and the harness,
  each caught by a test or a case.
- **After two readers had read what was built**, and what they found was mended the same day: the
  same seven images under GCC 13 at both levels and under Clang 18, every compile-fail and link case
  under GCC 13 at both levels, 343, the compile-fail cases under Clang 18, 320, and the consumer's
  project. The three touched test files compile at C++20 and 23 under both. The lines above are of
  the change before that.
- **After a second reading**, which found a name's `reset` breaking four forms of an author's own
  and nothing that failed a case for a `// Never: ` line, both mended the same day: nine
  images, each whose sources include `named.h` among them, under GCC 13 at both levels and under
  Clang 18, and the same cases, links and project as after the first. `tests/test_backing.cpp`
  compiles at C++20 and 23 under both.
- **After a third reading**, of `named`'s `reset` alone, which found that it loses more of an author's
  calls than section 6 said, and two that it need not: a reset that is not const, by the name, and a
  trusted reset that takes its views by reference. Both are mended and the rest is listed in section
  6. Over the library as it then stood: the nine images, 1,114 tests, and the cases as after the
  second; the four images of the boards' line and the delay line's, on the M55 at `audit` and on the
  M4F at `boundary` under QEMU, the M55's main image still at 1,830,404 bytes of code; those four
  under CI's Clang 18 with its address and undefined-behaviour sanitizers, at both levels; and the
  objects of the core, the examples, the C ABI and the bench, each compared with `1cad1908`'s: 605 of
  605 the same for the M55, and 605 of 606 for the host, the one a test of the C ABI that has its
  build directory's path in it.
- **Before that third reading, and not since**: waf's whole battery under GCC 13 at `boundary`, the
  amalgamation with the controls' image, the C ABI's tests and its bridge, and the site.

- **In CI, on the pull request that brought it** (174, at `ef30163c`, run 51884288480, and Bench run
  51884288447): every leg a pull request builds, at C++17. AppleClang and Hexagon's clang refused a
  test's lambda with no return type written, and MSVC refused `held::backings::size` over an author's
  stage that is a chain in private, which it holds to that class's access; both are mended, the
  second in `named.h`, which now chooses a named holder's base by its list. With them the battery and
  the cases pass everywhere, MSVC's 2,444 tests at each level among them, and no baseline or ceiling
  moved. That `steady`'s empty base takes no room, nor `named`'s, is so under MSVC too:
  `tests/test_backing.cpp` asserts the size of a name over a `steady`.

What has not:

- **C++20 and 23 but for the touched files, and `audit` on the legs that build it at night alone.**
  The nightly runs both.
- **No independent reader has read the last mends**, those after the third reading. Two rounds of
  reviewers read the draft and the sketch's patch, and three what was built.
