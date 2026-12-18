<!-- Copyright 2026 Timothy Place -->

# Reviews of the generator-name design, 2026-12-17

Two reviewers read the design, one after the other, each at the maintainer's word: "one
reviewer, then decide", and then, the first's findings answered, "a second reader of the
revision first". This file is each one's findings and, beside each, what was done; a design this
size has one record, not an audit and a response. The note as it now reads answers both, and its
second revision, which answers the second review, has had no reader but its author.

## The first review

The first reviewer read
`docs/design/generator_name.md` as first drafted, the maintainer's six answers to it, and the
change as then written for all six (`docs/sketches/generator-name/generator_name.patch` at that
time: 87 lines added and 9 removed in `chain.h`, `emit.h`, `overlay.h` and `tap.h`). It worked
in a checkout of its own with the patch applied, under GCC 13 and Clang 18.

Its programs were small sources of its own, each built against a checkout with or without the
patch. The ones that showed a finding are carried into the sketch as refusal cases, where
`docs/sketches/generator-name/refusals.sh` prints what each gives; the others are described
here and were not kept.

### Findings

| | Finding | Major | What was done |
|---|---|---|---|
| 1 | **One control argument drives two stages.** An emit answers to two types and `entry_key` recorded one, so a controlled stage *named by the emit's own type*, beside that emit, was not seen as a clash: the library as it is refuses the chain, the patch compiled it, and one `control<emit_t, unit::level>` set both. The same hole is in the library today for a name that is a named stage's whole type. | yes | Two entries now clash when one type finds both, by either stage's own type or its key (the note's 4.3). Refusal cases 8 and 9: both refused with the change; 9 compiles as the library is. |
| 2 | **`latency_before<T>()` changes its answer in silence.** Direct members are tried first, and an emit or a tap with no control now answers there: where the held type is also the name of a controlled stage inside another member, 7 frames became 0. | yes | First refused, with a message of its own. The second review found that refusal to reach chains with no holder in them (its finding 1), and it is gone: `latency_before<T>()` asks in an order that keeps every answer it gave (the note's 4.4). Refusal case 10 prints 7 with the change and without. |
| 3 | **"The one chain that compiles today and would not" is false.** Four more shapes compile without the patch and are refused with it: two overlays of one controlled generator type of different chunks; an emit beside a controlled stage named by its generator's type; and a named holder beside an unnamed one of the same type, asked for by `stage<T>()`, of a generator and of an analyzer. None is in the tree. | yes | The note's section 5 lists the rows and states the rule they are examples of; the maintainer accepted every such chain being refused (N8). Refusal cases 11 and 12. The last two shapes are no longer refused: a type or a name comes first (the second review's finding 1). |
| 4 | **`tap`'s design, as written, breaks CAT-STAGE-014.** The base copied `design_type` on its presence alone: a `tap` of the PPM named a design and was not made from one, and a `tap` of the loudness meter, whose `design_type` is its K-weighting's, named one it could neither return nor take. The constructor given to `emit` and `overlay` is right, and needed once `design_type` is named. | yes | The surface is whole or not at all, by one trait (4.2), and a `tap` has the constructor too. Whether a `tap` has a design at all was put to the maintainer, who kept it (N7). |
| 5 | The forwarded `set_design()` declared the held thing's return type and returned nothing: a hard error under GCC, a warning and undefined behaviour under Clang, for a generator whose `set_design` returns a value. No library generator's does. | | It returns `void` (R8). |
| 6 | `noexcept` was unconditional on the constructor, `design()` and `set_design()`. | | Each is `noexcept` where the held thing's is (R8). |
| 7 | The reworded messages were not true in every case: "none that holds a generator or an analyzer of type T" is printed for a chain whose named emit holds one; "more than one stage of type T, or that holds a T" fits neither clause for a stage named T beside a holder of T. The four cases that pin them match on their openings, so nothing pinned the new tails. Five comments in `chain.h` still said "of type `T` or named `T`". | | Reworded again (4.5), the comments with them; the pull request pins the tails. |
| 8 | The note was stale against the patch: its counts of lines, headers, cases and facts; "Q2 and Q4 are not prototyped"; "only GCC 13 compiled it"; and it cited CAT-NAMED-004 for "a name hides the type", which only `named.h`'s prose says. | | The note is rewritten; CAT-NAMED-002 and 004 gain the sentence (4.1, section 7). |
| 9 | Section 6 missed requirements (a CAT-TAP-005; the holders' design surface and CAT-STAGE-014's WHEN; CAT-CHAIN-020 and 023; CAT-NAMED-002 and 004; CAT-CONTROL-004's rule), tests (cases for the sketch's 6 and 7 and for finding 1; a row of `test_designs.cpp`), pages (`chain.md`, `control.md`, the analyzer page, the glossary's *holder*), and the decision the change belongs to. | | Section 7 lists them; the status names the decision. |

### Tried and found sound

Over the patch as first written: no ambiguity among the partial specialisations, `named<G,
emit<2, G>>` and `named<emit_t, emit_t>` included, under GCC 13 and Clang 18 at C++17, 20 and
23. `stage<T>()`, `stage_state<T>()` and `control<T, Unit>()` cannot change their answer in
silence: what found one stage finds it or is refused. `key<T>()` and `backing<T>()` are
untouched, no holder being a keyed or a backed stage. Each control reached its one stage
through two units on one generator, two generator types, `with_chunk`, `steady`, a named chain
around an emit, and a named overlay beside an inner emit. With a generator made from many
things, none explicit, every construction expression the reviewer tried picks the constructor it
picked (the second review found one that did not, its finding 2). A
holder's size is its held thing's, and it stays trivially copyable and of standard layout.
Construction from a design and `apply_design` work in a constant expression. The objects of
three files of `capi/` and two examples are the same instructions and symbols with the patch
and without. `catenae_tests_control`, `catenae_tests_oscillator`, `catenae_tests_generators`
and `catenae_tests_analyzers` pass, and all 271 compile-fail cases; `clang-format`, the layout,
guard, budget, umbrella, detail and requirement checks, and clang-tidy on the four headers, are
clean.

### Not reached

MSVC, waf, the Arm and Hexagon legs and the sanitizers; the main image and the rest of the
battery (run since, the note's `battery`); linking `catenae_c` and its exports test; the
notebooks and the site; `scripts/tidy.sh` over the whole library, `check_naming` and
`check_shifts`; a type that is both a stage and a generator.

## The second review

The second reviewer read the first revision alone: the note as revised, this record as it then
stood, and the patch as it then was (152 lines added and 18 removed in the same four headers),
in a checkout of its own, under GCC 13 and Clang 18. Its result: "the revised mechanism holds",
with no chain in which one control or key reaches two entries, no silent move of a lookup's
answer, and no chain in the tree newly refused; what was wrong was two claims false as written
and six smaller things.

Three of its programs are carried into the sketch, where its `README.md` gives their commands:
`shapes.cpp` with `shapes.sh` (42 shapes of chain, each built with the change and without),
`clash_pairs.cpp` (the clash rule against its definition) and `design_conversion.cpp` (its
finding 2). The others are described here and were not kept.

### Findings

| | Finding | Major | What was done |
|---|---|---|---|
| 1 | **The list of what compiles today and is refused was still incomplete.** Any stage *named by a held type*, beside the unnamed holder of that type, made `stage<T>()` and `latency_before<T>()` ambiguous, so lookups that compile today were refused: `tap{meter} \| name<meter_t>(swept{})` asked for `stage<meter_t>()`, and the like for an `emit`. And the refusal added to `latency_before<T>()` for the first review's finding 2 reached a chain with no holder in it at all, whose answer would not have moved. | yes | **A type or a name comes first** (the note's 4.1): among a chain's members a held type finds its unnamed holder only where no stage has that type or name, and `latency_before<T>()` asks in an order that keeps every answer it gave (4.4), its refusal gone. Over the reviewer's 42 shapes, with the change and without: 26 the same, 12 newly compile, 4 refused in other words, none newly refused and none with another answer (`shapes.sh`). What is still newly refused is a chain in which one type finds two *controlled* stages, where no order can be given, a call's control being matched against every entry at once (4.3, and section 5's rule). This goes beyond what the reviewer proposed, which was to correct the list; it is put to the maintainer as R9. He kept it, and then replaced it: see "What the pull request's review changed", below. |
| 2 | **The design constructor could take over an existing construction.** Its parameter took a conversion to the design, and a standard conversion to the design beats a user conversion to the generator: for a generator whose design is an `int` and which is made from an `int` or a `double`, neither explicit, `emit<1, g>(5.0)` picked another constructor with the patch, and `emit<1, g>{5.0}` became a narrowing error. No generator in the tree is so made. | yes, by the letter | The constructor takes exactly `design_type`, deduced, with no conversion (4.2, R2). `design_conversion.cpp` prints `2 2 2 1` with the change and without. |
| 3 | The refusal that `emit{saw} \| overlay{saw}` prints was not reworded: "a stage with a control or a key has one type or name in its chain", of two stages of different types and no names. | | Reworded (4.5, R7): it adds "and an emit or an overlay its generator's type too: give one of the two a name of its own (catenae/named.h)". It opens as it did. |
| 4 | "Whole or not at all" could be bypassed by naming the member's template argument: `emit<1, g_half>{}.design<g_other>()` compiled. | | The argument is the held type and nothing else (4.2, R8). The reviewer's program that showed it no longer compiles. |
| 5 | The trait asked less than the note said and less than the battery's own predicate (`tests/test_designs.cpp`): a `design()` of another type passed. | | The trait is that predicate: the return types, `void`, and that neither can fail (4.2, R3). The reviewer's program that showed it no longer compiles. |
| 6 | Stale comments: the const `stage<T>()`, `control_view`, `control()` and `key()` still said "of type or name"; and the note said a named emit answers "to nothing else", where it also answers to its own whole type. | | Reworded, the note with them (4.1). |
| 7 | The seed was unstated: a holder made from a design is at the generator's default seed, and `emit{seeded.design()}` loses a seed as the generator's own constructor does. | | Stated on the cards and in the note (4.2, R10). |
| 8 | A braced list of a design's members does not reach the new constructor; the same refusal with the patch and without. | | Stated (4.2). |

### Tried and found sound

Over the first revision. The clash rule equals its definition, that some type answers for both
stages, over 676 ordered pairs of 26 stage types (named, nested names, names that are stage
types, holder types or generator types, holders of two chunks, keyed stages), symmetric, with
nothing the old rule caught lost; the pairs it adds are a stage named by another's whole type
(`clash_pairs`, run again over the second revision: 676 pairs, 0 mismatches). A type cannot be
both a stage and a generator, the generator traits refusing an `input_port`, which closes what
the first reviewer did not reach. `latency_before<T>()` gave the library's number in every
shape tried. The surface: `tone`, `noise`, `pink_noise`, `impulse_train`, `oscillator`, `phasor`
and the PPM give their holders one that passes the battery's predicate, the other analyzers
none; every holder is the size of what it holds, trivially copyable, of standard layout and a
literal type; construction from a design, `design()`, `set_design()` and `apply_design` work in
constant expressions at C++17, 20 and 23 under both compilers. All 628 translation units of the
tests, the bench, the examples, `capi/`, `src/` and the tools compile under Clang 18 with the
library's warning set as errors; `catenae_tests_control`, `catenae_tests_generators` and
`catenae_tests_analyzers` pass under it (57, 48 and 122 tests), and all 271 compile-fail cases
under Clang at C++17 and GCC at C++23. Nine objects of the examples, `capi/` and the bench are
the same disassembly and symbols with the patch and without. The format, layout, guard, budget,
umbrella, detail, FFT-namespace and suppression checks are clean.

Two caveats it left, neither changed: `entry_key` is not specialised for `tap`, which is right
only while no analyzer takes a control (the patch's comment says so); and where
`latency_before<T>()` finds two direct members its refusal is `stage<T>()`'s, opening
"stage<T>():" and advising "by position", which predates the change and now also prints for two
unnamed holders of one type.

### Not reached

MSVC (an inherited constructor template found through two `using`s; the empty base), waf, the
Arm and Hexagon legs, the sanitizers; C++23's deduction from inherited constructors on GCC 14 or
Clang 19 and later; `check_naming`, `check_shifts`, `check_requirements`, the notebooks, the
site and `tests/consumer` by its own run.

## The second revision

It is the answers in the table above, written by the note's author and read by no one else. Run
over it: the sketch's `host_check`, `refusals.sh`, `shapes.sh`, `clash_pairs` and
`design_conversion`, whose outputs the sketch's `README.md` prints; `host_check.cpp` under Clang
18 at C++17, 20 and 23; and the library's whole battery under GCC 13, built with no warning: 2,277 tests of 2,277
passed.

## What the pull request's review changed

The change was written by the second revision and opened as pull request 137. Another session,
reviewing the open pull requests, put a case against R9, the answer to the second review's
finding 1, and the maintainer chose by it the same day (the note's R11 and R12).

**The case.** By R9 a name comes first. So a name given later, beside a holder that lookups
already found by what it holds, takes those lookups unseen: `emit{tone}` with
`apply_design<tone_t>(chain, design)`, then a second voice added as
`name<tone_t>(overlay{tone})`, and the call still compiles and tunes the other voice. The
session proposed a refusal in place of the order, with a patch of 18 lines.

**The author's reading of it**, which the maintainer asked for before choosing. The rule is the
better one: nowhere else among a chain's members does one come ahead of another unasked, and
what R9 bought, that no lookup which compiles today is refused, is worth little before the
freeze with no such chain in the tree. Recommending R9, the author had weighed that above the
hazard, the wrong way round. The patch as proposed was tried on a copy of the branch under GCC
13, a syntax-only compile of `tests/test_held_type.cpp`, and three things were found in it:

| | Found | What was done |
|---|---|---|
| 1 | It refused four of that test's shapes where its author counted three: the one asked through a holder, `latency_before<T>()` of a chain whose inner chain has the tap and the stage named by its analyzer's type, is refused inside that chain. | Kept, as the same rule one chain down, and counted: the note's section 5, row 14, and a compile-fail case of its own. |
| 2 | `latency_before<T>()` printed two refusals, its own and `stage<T>()`'s. | Each prints alone: `latency_before<T>()` asks the question before it asks for the member, and where two stages are of type `T` or named `T` beside a holder the older "more than one" is what is said. |
| 3 | One chain was left in which `T` is two stages: an `emit` of a generator with no control, beside a chain that holds a controlled stage named by the generator's type. `stage<T>()` found the emit, and a call's control and `latency_before<T>()` the other. | The holder is not found by what it holds there (R12, the maintainer's choice with R11). It refuses nothing that compiles today. |

One order is left as the library has it and is not this change's: a direct member of type `T`
is found ahead of a controlled stage named `T` inside a holder, which a call's control reaches
(the note's 4.4). No holder of a `T` is in such a chain.

**What it costs.** Over the second reviewer's 42 shapes, the branch against the library as it
is: 22 the same, 12 newly compile, 4 refused in other words, 4 newly refused (shapes 21, 22, 23
and 40, each a stage named by a held type beside the holder of it with no name) and none with
another answer (`shapes.sh`, by the command in the sketch's `README.md`). The first reviewer's
search found no such name in the tree.

**Run over it.** The library's whole battery under GCC 13, and the changed test with the five
new compile-fail cases and their controls under Clang 18, as the pull request reports them.
R11 and R12 have had no reader but their author.
