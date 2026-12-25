<!-- Copyright 2026 Timothy Place -->

# `steady`'s ports, the type it holds, and a holder's name: a design note

**Status: a draft over the maintainer's three answers of 2026-12-24, revised twice by reviewers'
findings. It is not decided.** The answers are R4, R5 and R6 of `docs/design/partitioned_fir.md`
(section 1), each as recommended. They are one change of its own, ahead of the partitioned
convolution, whose stage and example stand on it. The reviews are
`docs/audits/2026-12-25-steady-design.md`, 37 findings, 8 of them major, each answered there.
Section 8 lists what this note decides that no answer covers, and section 9 asks four questions.

It is written over the library at `1cad1908`. Each fact comes
from a throwaway sketch, `docs/sketches/steady/`, whose `README.md` gives the commands. A name in
parentheses is the program that shows the fact beside it:

- (`host_check`) is 44 facts, built over a copy of the library with `steady.patch` applied.
- (`refusals`, n) is case n of 62, which `refusals.sh` compiles over the library as it is and over
  the patched copy, printing the messages.
- (`host_writes`) is section 5's code, built both ways.
- (`harness_two_names`) is the library's test harness over two named steadys, with `harness.patch`
  and without it.
- (`battery`) is the library's own battery over the patched copy, (`compare`) and (`weigh`) compare
  objects and types, and (`mutate`) puts sixteen mistakes in the patch, each caught.

## 1. What was settled on 2026-12-24

| | The maintainer's answer |
|---|---|
| R4 | `steady<Config>` is in place only where `Config` has one port type. Where its input and output port types differ it is out of place. |
| R5 | `steady` answers to the type it holds, for `stage<T>()`, `stage_state<T>()` and `apply_design<T>()`, and passes on `design()` and `set_design()`. |
| R6 | A holder's name binds the backing of what it holds. This rewords D67's rule and CAT-CHAIN-026. |

All three can be built as worded.

## 2. What stands in the way

### 2.1 Ports that differ

A region from one channel to two, a segmented stage and a `mix`, does not form a chain in `steady`
(`refusals`, 1). Nor does a `multitap` of three taps (3). Both print:

> catenae: a stage is in place only with one port type, input_group 1 and max_outputs_for(n) == n

`steady.h` says `is_in_place = true` for every configuration. The traits let a stage say so only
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

## 3. The rules as they read

- **In place** (CAT-STAGE-005): "It is in place only with one port type, `input_group` 1 and
  `max_outputs_for(n) == n`". `steady`'s card says "1:1, in place, input group 1".
- **A lookup** (CAT-CHAIN-016): a stage of type `T` or named `T` answers; "in a chain with neither,
  an `emit`, an `overlay` or a `tap` with no name that holds a `T` answers". A chain with one of
  each is refused the lookup (R11 of `generator_name.md`).
- **A backing** (D67): each is given "by the stage's type or name". CAT-CHAIN-026's reason: "A name
  on a holder names the holder, not the stages inside it".

## 4. The rules as they would read

### 4.1 In place, where the ports are one type

`is_in_place` is whether the configuration's two port types are one. `run` does not change: it
reads each piece before it writes it, which is right in one buffer and in two.

`steady` then writes the configuration's bits after its priming from 1 channel to 2 and from 2
to 1. The generic tests pass over those, over interleaved to planar and back, over bytes to samples,
over octaves to a frequency, and over a `multitap` of three taps with its backing (`host_check`).
Where the ports are one type `steady` is in place, as it was, so no chain of today's gains a buffer.

**Where they differ the output shares no memory with the input**, as for any stage that is not in
place (`PLAN.md` 3.2, `is_in_place`). No level checks it. The failure is easy to miss. A call no
longer than the chain's chunk, 64 frames by default, comes out right, because a piece is read before
it is written. A longer one can come out wrong where the output's frame is the wider, and does not
show it where the output's is the narrower. The card says it, and the battery's calls of more than
64 frames have two buffers (7.4).

### 4.2 Found by what it holds

A `steady` with no name answers to its configuration's type, by the specialisation `emit`, `overlay`
and `tap` have, in `steady.h`'s `detail`:

```cpp
template <typename Config>
struct holds_a<Config, steady<Config>> : std::true_type {};
```

| What is written | What it finds (`host_check`) |
|---|---|
| `stage<Config>()`, `catenae::stage<Config>(chain)` | the `steady`; its `inner()` is the `Config` |
| `stage_state<Config>(state)` | the steady's state, its FIFO with it; `.inner` is the `Config`'s |
| `apply_design<Config>(chain, design)` | the `Config`'s `set_design(design)` |
| `latency_before<Config>()` | the latency ahead of the `steady` |
| `control<Config, Unit>(values)`, `key<Config>(values)` | the `Config`'s control or key, as today |

**It is the holder that is found**, by N1 of `generator_name.md`: a lookup returns a member of the
chain. So R5 ends the walk through `inner()` for the design alone. Any other member of the stage,
and its part of the state, are still reached through `inner`.

**A type finds one stage, or is refused.** The rules R11 and R12 of `generator_name.md` hold with no
word of theirs changed: two steadys that hold a `T` (`refusals`, 10), a `T` beside a `steady` of a
`T` (5 to 9), and a `steady` of a `T` where a call's control of `T` reaches another stage (17). In
that last chain `latency_before<T>()` is not refused. It is the latency ahead of the stage the
control reaches, 7 frames and not 0 (39), by the order `generator_name.md` gives it in its 4.4.

**R12 does not speak of a backing.** `backing<T>` can bind the stage in one member while
`stage<T>()` and `apply_design<T>()` take a `steady` that holds a `T` (41). It takes a name that is
another stage's type. The library has the same hole for an `emit` (42). Section 9 asks whether R12
covers it, Q3.

**It answers to that one type.** Not to a stage inside a chain it holds (12), and not through a
`steady` of a `steady` (13). A name hides the type (11).

### 4.3 Its design

`steady` takes its configuration's design by CAT-EMIT-006's form, whole or not at all. Where the
configuration has the whole of a design's surface, the `steady` names its `design_type`, is made
from one given as exactly that type, and has `design()` and `set_design()`.

**Three kinds of configuration give it none of the four.** A chain has no design, and nor has a
stage such as `delay`. The third is a stage that its design alone does not make. The library has
one, a `feedback_delay` whose loop stage has no default constructor, such as the tape echo's,
`feedback_delay<float, 2, delay_read::hermite, svf<float, 2, 1>>`. That stage has `design()` and
`set_design()` itself, and its `steady` has neither, since "whole" counts the constructor
(`host_check`). `apply_design<Config>(chain, design)` is refused there, in words that say so
(`refusals`, 40; 4.5), and the way is `stage<Config>(chain).inner().set_design(design)`. Section 9
asks whether that is as wanted, Q4.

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
- **The stage's own type or name still binds** beside the holder's, so a reset that compiles today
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
that derives from the entry it was. Over a holder with a backing it has a trusted reset of its own,
which hands a view that names the holder on as the held stage's, and over a chain the caller's
`reset` too. The list is a member of the named holder, so a holder written outside that publishes it
again keeps the name (61). They come by an empty base in `detail`, so a named holder is the size and
the layout of what it names (`host_check`).

### 4.5 The messages

Seven change and one is new. `stage<T>()`'s three and `latency_before<T>()`'s two say "emit,
overlay, steady or tap" where they said "emit, overlay or tap". The backings' two become:

> catenae: a backing names no stage of this chain that takes one: it names the stage by its type or
> its name, or by the name of what holds it

> catenae: a backing's type or name finds more than one stage of this chain that takes one: name
> each stage, or its holder, and write that name in the backing (catenae/named.h)

The second was "a backing names a stage this chain has two of", which is not so of a name over two
stages of two types (`refusals`, 49).

The new one is `apply_design`'s, where the stage found has no `set_design()` that takes the design.
Today such a call over a `steady` is refused by `stage<T>()`'s message. With R5 the `steady` is
found, and the compiler's own error would be all that is left (15, 40):

> catenae: apply_design(): the stage found has no set_design() that takes this design: an emit,
> overlay, steady or tap has one only where what it holds is made from its design alone, and is
> otherwise reached through it, as by inner() (catenae/steady.h)

It is printed for every stage, an `emit` of a generator with no design among them. GCC 13 and Clang
18 print the same text in every case, one message of catenae's each (`refusals`). A `steady` made
from what is not its configuration's design gives the compiler's own error, as an `emit` does (16,
52).

### 4.6 What does not move

- **Code.** Every example, the C ABI and every image of the bench, 489 targets, built without the
  patch and with it: 546 of 546 objects on the host are the same, and 517 of 517 for the M55
  (`compare`).
- **Counts.** The host's STFT, FFT FIR, `denoise`, multitap and feedback delay rows count the same,
  32 of them (`icount.py`).
- **Types.** One moves, a named holder's published `backings`, and no size (`weigh`).
- **Tests.** Every hosted image of the battery passes with none changed, 27 images and 2,015 tests.
  So do 307 of 311 compile-fail and link cases; section 7.4 names the other four (`battery`).

## 5. What a host writes

A long filter in `steady`, given a new design between calls:

```cpp
catenae::stage<steady<filter_t>>(strip).inner().set_design(half); // today
catenae::apply_design<filter_t>(strip, half);                     // with the change
```

Two echoes of one type, each ahead of that filter in a `steady` of its own:

```cpp
// today: the name goes on the stage inside
steady(name<early>(echo) | filter) | steady(name<late>(echo) | filter)
// with the change: on the holder
name<early>(steady(echo | filter)) | name<late>(steady(echo | filter))

chain.reset(memory, backing<early>(a), backing<late>(b));          // either way
```

Both forms print one checksum, and the first form still compiles with the change (`host_writes`).

## 6. What would no longer compile

Each compiles today (`refusals`, both records). None is in the tree: every hosted image of the
battery, every example, the C ABI and the bench compile over the patch.

| Case | What | The remedy |
|---|---|---|
| 5 to 8 | `stage<T>()`, `apply_design<T>()`, `stage_state<T>()` or `latency_before<T>()` where one member is a `T` and a `steady` with no name holds one | a name on the `steady` |
| 9, 56 | `stage<T>()` or `latency_before<T>()` where one member is *named* `T` and a `steady` with no name holds a `T` | the same |
| 53 | `latency_before<T>()` where that clash is inside a chain that a member holds | the same, on the inner `steady` (54) |
| 25 | `backing<X>` where `X` names a holder of two and also one of the two inside it | another name for the holder |
| 26 | `backing<X>` where `X` names a holder over one backed stage and also another backed stage | another name for either |

**The rule, of which the rows are examples.** A lookup by `T` is refused where `T` finds one member
by its type or name and a `steady` by what it holds. `latency_before<T>()` is refused for the same
clash inside a chain it descends into, by that chain (CAT-CHAIN-023). A reset is refused where its
`X` finds one stage today and a holder's name makes it two. A chain's type is never refused by this
change.

A program that spells out the published list of a named holder, `backing_list<backing_at<...>>`,
no longer has that type.

**One name can still be two stages**, to a reset and to a call or a lookup. A backing and a control
are matched apart, each against its own list, today as with this change:

| Case | `backing<X>` binds | And `X` is also | Today |
|---|---|---|---|
| 43 | the stage in a holder named `X` | `control<X>`: the stage named `X` in another member | refused, at the backing |
| 44 | a stage named `X` in one `steady` | `control<X>`: the stage named `X` in another | compiles |
| 50 | a stage named `X` in a `steady` | `stage<X>()`: another member, named `X` | compiles |
| 41 | a stage named `X` in one `steady` | `stage<X>()`: a `steady` that holds an `X` | refused, at the lookup |

43 and 41 are new with R6 and R5, in chains that give one name to two things. Section 9's Q1 closes
41 and 50, and its Q3 41 and the deeper forms of it (57, 58). Nothing proposed here closes 43 or 44.

## 7. What the change rewords, and its pull request

One pull request, ahead of the partitioned convolution's. It changes `chain.h`, `stage_traits.h`,
`named.h` and `steady.h`: 259 lines added and 62 removed in the patch, to be written again.

### 7.1 `PLAN.md`

- **D67's row.** "by the stage's type or name, in any order" becomes: "by the stage's type or name,
  or by the name of a holder in which it is the one stage with a backing, in any order".
- **The chain's `reset`** (section 4). "each named by its stage's type or name" becomes: "each named
  by its stage's type or name, or by the name of a holder in which it is the one stage with a
  backing".
- **D70's row**, after "made from exactly its `design_type`": "`steady` answers to its
  configuration's type and takes its design since, by `docs/design/steady.md`."
- **CH's row** (section 10). "`steady` holds a multitap of one tap alone, since it runs its stage in
  place (CAT-MULTITAP-011)" gains "until `docs/design/steady.md`".

### 7.2 Requirements

| Requirement | Its new text |
|---|---|
| CAT-STEADY-001, added | "Its ports are the configuration's. It is in place where they are one type, and out of place where they differ." |
| CAT-STEADY-007, new, *Found by what it holds* | WHEN a chain holds a `steady` with no name over a configuration of type `Config`. THEN "`stage<Config>()`, `stage_state<Config>(state)`, `apply_design<Config>()` and `latency_before<Config>()` find what the steady's own type finds. `inner()` reaches the `Config`, and `inner` its part of the state. A named `steady` answers to its name and to its own type, and `stage`, `stage_state` and `apply_design` do not find it by `Config`; `latency_before<Config>()` does where `Config` has a control or a key, whose entry it publishes. Where another member of the chain is of type `Config` or named `Config`, the four are refused and none is preferred. Where none is, and a call's control or key of `Config` reaches a stage inside another member, the first three are refused, and `latency_before<Config>()` is that stage's (CAT-CHAIN-016, CAT-CHAIN-023)." (`refusals`, 11, 39, 55 and 56) |
| CAT-EMIT-005, CAT-OVERLAY-005, CAT-TAP-005 | The same last two sentences, for their last one. It says that all of the lookups are refused where a call's control reaches another stage, and `latency_before` is not where that stage is inside another member, today as with this change (`refusals`, 39). |
| CAT-STEADY-008, new, *Its configuration's design* | CAT-EMIT-006's words, with *steady* for *emit* and *configuration* for *generator*. Its clause on the seed becomes: "the configuration its own constructor makes from that design alone, what the design does not hold, a generator's seed among it, at its default". Added: "A stage that its design alone does not make, a `feedback_delay` over a loop stage with no default constructor, gives its `steady` none of the four." |
| CAT-NAMED-005, new, *A named holder's backing* | WHEN a holder that carries a backing is named. THEN "Its entries are found by the name too, beside the type or name of the stage each backs, in the reset of the chain that holds it and, where it is a chain, in its own. A reset by `backing<Name>(values)` gives the one backing inside; a reset by a name over more than one does not compile (CAT-CHAIN-026). A name on a stage that owns its backing hides that stage's type and any name under it." |
| CAT-CHAIN-016 | "an `emit`, an `overlay`, a `steady` or a `tap` with no name that holds a `T` answers", and its three messages (4.5). |
| CAT-CHAIN-020 | "of an `emit`, an `overlay`, a `steady` or a `tap` found by what it holds, the held thing's". Added: "A stage that has no `set_design()` for the design does not compile", with 4.5's message. |
| CAT-CHAIN-023 | Its message (4.5). |
| CAT-CHAIN-025 | "`Stage` the type or the name of the stage it backs, or the name of a holder in which that stage alone has a backing". |
| CAT-CHAIN-026 | Its fifth and sixth messages (4.5). The first sentence of its reason stays, on a temporary container. The second becomes: "A name on a holder finds each backing inside it, so two holders of one stage type are told apart by their names. A name that finds two is refused, since which was meant cannot be told." |
| CAT-CHAIN-031 | After "publish its entry": "(a named holder's under its name, CAT-NAMED-005)". |
| CAT-NAMED-002 | "a named `emit`, `overlay`, `steady` or `tap` answers to its name and to its own whole type, and not to the type of its generator, configuration or analyzer". |
| CAT-STAGE-014 | Its WHEN: "or a stage holds a generator, an analyzer or a stage that has, and that is made from its design alone: an `emit`, an `overlay`, a `tap`, a `steady` (CAT-EMIT-006, CAT-OVERLAY-006, CAT-TAP-006, CAT-STEADY-008)". |
| CAT-STAGE-025 | "A stage that holds stages publishes its members' entries as `backings`" gains ", a named one under its name (CAT-NAMED-005)". |
| CAT-MULTITAP-011 | "inside a chain, `named`, `parallel` and `steady`, over one tap and over several"; the clause that `steady` is in place goes. |

CAT-CONTROL-003 and 004, CAT-NAMED-004 and CAT-STAGE-005 stand as they read.

### 7.3 Pages, cards and comments

- **`steady.h`'s card.** Ratio: "1:1, input group 1, around a configuration of ratio 1:1". In place:
  "only where the configuration's two ports are one type; else the output is a buffer apart".
  Configured: "by the configuration it wraps, or its design where it has one; `inner()` reaches it".
  Found by: "its own type, or the configuration's where it has no name: `stage<Config>(chain)`". Its
  requirements run to CAT-STEADY-008.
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
  that type reaches a stage inside another member".
- **The glossary's *holder*.** "An `emit`, an `overlay`, a `steady` or a `tap` with no name is
  *found by what it holds*: the type of its generator, configuration or analyzer finds it. Where a
  member of the chain has that type or name, a lookup by the type is refused; where a call's control
  of that type reaches a stage inside another member, all but `latency_before` are."
- **`docs/design/caller_storage.md` 3.6.** Its paragraph "A name on a holder does not name the
  backings inside it" ends with: "Replaced for a backing by `docs/design/steady.md` 4.4: it does,
  where there is one. A control is still named by its stage, so the rule is no longer one for both
  (that note's Q2)."
- **`CLAUDE.md`.** "`steady` holds a multitap of one tap alone, since it runs its stage in place"
  goes.

### 7.4 Tests

- **`tests/test_steady.cpp`** gains `host_check`'s R4 facts, a call of 1000 frames over a region
  that widens, with two buffers, among them, **`tests/test_held_type.cpp`** its R5 facts and
  **`tests/test_backing.cpp`** its R6 facts, written for the battery. `tests/test_designs.cpp` gains
  a `steady` among its holders, one of a stage with no design and one of a stage its design alone
  does not make.
- **`tests/test_multitap.cpp`**: its comment that `steady` is in place goes, and three taps join.
- **Four compile-fail cases that exist** (`battery`). `backing_names_holder` expects the refusal
  that R6 takes away: what it refuses becomes its control, and a name over a holder of two its
  case. `backing_names_stage_twice`, `held_type_holder_beside_a_controlled_stage` and
  `held_type_design_of_a_generator_without_one` pin words that 4.5 changes, and take the new ones.
- **New compile-fail cases**: `refusals` 5 to 11, 17, 23 to 26, 38, 40, 47, 53 and 56.
- **The generic harness has to follow R6.** Its driver gives each backing by the type of the stage
  it backs. Over two named steadys of one stage type both then get one storage, and it reports a
  wrong output that is its own, where a caller's reset by the two names is right
  (`harness_two_names`). `harness.patch` gives each by the stage's type or name where that finds it
  alone, and otherwise by the innermost holder's name that does. With it the harness passes over
  the two, alone and inside a third name, and three of the battery's images still pass.

No baseline and no ceiling is expected to move; the pull request's Bench run is the proof.

## 8. What this note decides that no answer covers

Each is the maintainer's to overturn. W1 to W8 and W10 to W12 are in the patch.

| | Decided | Why |
|---|---|---|
| W1 | `stage<T>()` and `stage_state<T>()` give the `steady` and its own state, not the `T` inside (4.2). | N1 of `generator_name.md`; one rule for the four holders. |
| W2 | `steady` answers one level deep (4.2). | An `emit` holds one thing and has no second level; a type two levels down would be found by a rule of its own. |
| W3 | `steady` is made from its configuration's design, given as exactly that type, and has no `design()` where that design alone does not make the configuration (4.3). | It is CAT-EMIT-006's form, "whole or not at all" (R3 of `generator_name.md`), which R5 does not say. Its cost is the tape echo's stage, Q4. |
| W4 | The stage's own type or name still binds beside its holder's (4.4), where a lookup's type is hidden by a name. | Hiding it would refuse resets that compile today, `backing_names_holder`'s control among them. Its cost: beside a `steady` with a name, one of the same stage type needs a name too (46). |
| W5 | A name that finds two backings is refused, two that compile today among them (section 6, 25 and 26). | A type or a name finds one stage or is refused, everywhere else. |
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

## 9. Questions

**Q1. Does `steady` answer to the *name* of the stage it holds?** `control<echo>` and
`backing<echo>` reach into `steady(name<echo>(stage))` today (`refusals`, 36 and 50), and
`stage<echo>()` does not (14).

- **(a) It does, in this change. Recommended.** The name on the stage a `steady` holds is then the
  same to a lookup, a call and a reset. It is not so of a name deeper in, on one stage of a chain
  that the `steady` holds: that one a call and a reset find and a lookup does not (51). It is one
  line, `held_name.patch`. "Holds a T" in five messages, "holding a T" in a sixth and the words of
  four requirements become "holds a T, or a stage named T". 14 compiles. Three lookups that compile
  today are refused, each a name that is on two things (34, 42, 50), and so is 41, which this change
  opens. It opens 51, where the lookup takes one stage and the backing another, unless Q3 is (a)
  too.
- **(b) It does not.** Such a `steady` is found by the held stage's whole type,
  `stage<named<echo, S>>()`, or by a name of its own.

**Q2. Do `control<Name>` and `key<Name>` over a named holder drive the one control or key inside, as
`backing<Name>` binds the one backing?** `control<Name>` is refused, today and with the patch: "a
control names no one controlled stage of this chain" (`refusals`, 19).

- **(a) They do, as an item of its own. Recommended.** Over `name<sweep>(steady(filter))` nothing
  serves both a lookup and a call today: `stage<sweep>()` finds it and `control<sweep>` does not,
  and the filter's type drives it and does not find it. One name given to both,
  `name<sweep>(steady(name<sweep>(filter)))`, serves both today, and with Q1's (a)
  `steady(name<sweep>(filter))` does. What is left for this is the name on the holder alone, as
  `backing<Name>` takes it. An `emit` has no such split, its name being on the entry itself. It
  rewords D61, CAT-CONTROL-004 and CAT-NAMED-004, and one name over two controls is refused as W5
  is, so it is not this change's. It was not built.
- **(b) They do not.** A control still names the stage inside, and `caller_storage.md`'s one rule
  for controls and backings has become two.

**Q3. Does R12 cover a backing?** R12 refuses `stage<T>()` where it would find a holder by what it
holds and a call's control or key of `T` reaches another stage. It says nothing of a reset's
`backing<T>` (4.2).

- **(a) It does, in this change. Recommended.** One type or name is then not two stages to a reset
  and to a lookup that finds a holder by what it holds. It is `backing_lookup.patch`, 32 lines added
  and 3 removed, and a message beside R12's. What it adds depends on Q1. With Q1's (b) it refuses
  41, and 42, which compiles today. With Q1's (a) those are refused already, and it adds 51. Either
  way it adds the name inside a chain that a `steady` holds, beside a `steady` of that type (57) or
  an `emit` of it (58, which compiles today). It amends R12, which is the maintainer's, so it is not
  in the patch.
- **(b) It does not.** With Q1's (b) the chains of section 6's second table stand, each with one
  name on two things, and 57 and 58. With Q1's (a) 43, 44, 51, 57 and 58 do. CAT-CHAIN-016 says so.

**Q4. Does a `steady` have `design()` and `set_design()` where only the constructor is missing?**
The tape echo's stage has both, and its design alone does not make it (4.3).

- **(a) It does not. Recommended.** R5 names `design()` and `set_design()` and does not speak of a
  stage that its design alone does not make. It is one rule for the four holders, and the one stage
  it leaves out writes a frame for each frame, so it has no need of a `steady`. The
  stage the answer was given for is made from its design, as the FFT FIR is. The refusal says the
  way (40).
- **(b) It does, and `design_type` with them; only the constructor is left out.** It is
  `design_alone.patch`, in the trait that all four holders read. 40 compiles and no other case
  moves. "Whole or not at all" goes from CAT-EMIT-006, CAT-OVERLAY-006 and CAT-TAP-006, and
  CAT-STAGE-014, by which a stage that names a `design_type` is made from one, has to say what such
  a holder is.

V23 of `docs/design/partitioned_fir.md`, whether `steady` passes on `settled(state)`, stays there.

## 10. What this note has not done

- **MSVC, AppleClang and Hexagon's clang have compiled none of it.** That `steady`'s empty base
  takes no room under MSVC, nor `named`'s, is reasoned from `emit`'s, which has the same form, and
  not shown. `named` inherits its constructors through one more `using` than it did.
- **The library's battery ran at `boundary` alone**, its hosted images and the compile-fail and
  link cases, under GCC 13. `host_check` ran at both levels. Clang 18 compiled the cases.
- **Nothing ran on a board or under QEMU.** The M55's objects were compared alone.
- **What was mended last has had no reader but its author.** Two reviewers read the first draft and
  two more the revision and its patch, and a fifth tried to refute what the second two found. The
  mends for those, a few lines of `named.h` and of `backing_lookup.patch` and the words here, came
  after.
