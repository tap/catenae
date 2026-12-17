<!-- Copyright 2026 Timothy Place -->

# A generator's type names what holds it: a design note

**Status: a draft, of 2026-12-17, over a sketch of the same day. Not audited, and not decided:
section 7's questions are the maintainer's.** `PLAN.md`'s *Getting started* chose that a control,
or `stage<T>()`, that names a generator's type finds the `emit` or `overlay` that holds it, "by a
short design of its own first, since it changes D61's rule of which stage a control names". This
is that design. It is short because the change is: two specialisations for each of two stages,
30 lines, and no type of any chain moves.

It is written over the library at `b81cc52`. Each fact comes from a throwaway sketch,
`docs/sketches/generator-name/`, whose `README.md` gives every command in full. A name in
parentheses is the program that shows the fact beside it: (`host_check`) is
`build-generator-name/host_check`, built against a checkout with `generator_name.patch`
applied; (`refusals`, n) is case n of `docs/sketches/generator-name/refusals.sh`, which prints
the first message each case gives, against that checkout and against the library as it is;
(`battery`) is the part of the library's own battery that was built and run over that
checkout, which section 8 lists.

## 1. What stood in the way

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

## 2. The rule as it reads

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
entries that one key would find (CAT-CONTROL-004).

## 3. The change

An `emit` or an `overlay` answers to its generator's type as well as to its own, and its
controls are found by that type:

```cpp
template <std::size_t Ch, typename Generator>
struct answers_to<Generator, emit<Ch, Generator>> : std::true_type {};

template <std::size_t Ch, typename Generator>
struct entry_key<emit<Ch, Generator>> {
    using type = Generator;
};
```

and the same two for `overlay<Ch, Generator, Chunk>`, each in its stage's header, in `detail`
(`generator_name.patch`, 30 lines added and none changed). With it the program of section 1
compiles (`refusals`, 5), and:

| What is written | What it finds | Shown by |
|---|---|---|
| `control<saw_t, unit::frequency>(pitch)` | the control of the `emit` that holds a `saw_t`, the same bits as `control<emit<2, saw_t>, ...>` and as a named emit's | `host_check` |
| `stage<saw_t>()`, `catenae::stage<saw_t>(chain)` | the `emit`, the member `stage<emit<2, saw_t>>()` and `stage<0>()` find; its `generator()` is the `saw_t` | `host_check` |
| `stage_state<saw_t>(state)` | the generator's state, which is the `emit`'s | `host_check` |
| `latency_before<saw_t>()` | the latency ahead of the holder, 7 frames behind a `delay` of 7 | `host_check` |
| the same, of an `overlay` in a chain of its own chunk | the `overlay`, through the holders that carry a control | `host_check` |

**What does not move.** The published entry is still `control_at<emit<2, saw_t>, Port>`
(`host_check` asserts it), so no chain's type, no state's layout, no symbol and no row of the C
ABI changes: only what finds an entry does. A chain that names its emit keeps working, and so
does one that names the `emit`'s own type (`tests/test_control_holders.cpp` does). The
library's tests of controls and of the oscillator pass over the patch with no test changed
(`battery`).

**A name hides the type.** `name<voice>(emit{saw})` answers to `voice` and to nothing else,
as a named stage does today: `control<saw_t, ...>` on it is refused with the message of
section 1 (`refusals`, 3). That is how two voices of one oscillator type are told apart, and it
is CAT-NAMED-004 as it reads.

## 4. What it refuses

| Case | With the change | As the library is |
|---|---|---|
| 1. An `emit` and an `overlay` of one controlled generator type in one chain | refused where the chain's type is formed: "a stage with a control or a key has one type or name in its chain" | compiles, each control named by its holder's type |
| 2. `stage<tone_t>()` where an `emit` and an `overlay` hold a `tone_t`, with no control | "this chain has more than one stage of type T: reach it by position, or give each a name" | "this chain has no stage of type T, and none named T" |
| 3. `control<saw_t, ...>` on a named emit | "a control names no one controlled stage of this chain" | the same |
| 4. `stage<tone_t>()` where no emit holds one | "this chain has no stage of type T, and none named T" | the same |

Each is (`refusals`) by its number. Case 1 is the one chain that compiles today and would not:
a generator type held twice with a control each, once to make and once to add. None was met
in what was built over the patch (`battery`). Its remedy is the
one the message of case 2 gives and CAT-CONTROL-004 already states, a name on one of them; and
case 2's chain itself still compiles, each holder found by its own type (`host_check`).

Two messages now say less than they could. Case 2's "more than one stage of type T" is true of
holders of a `T`; and case 4's "no stage of type T" would read better with "and no emit or
overlay of a generator of type T". Rewording a message changes no behaviour, and each has a
compile-fail case that pins its text, so the pull request would reword both and their cases
(section 6).

## 5. What was weighed

**A public member in place of the specialisations.** A holder could declare what it answers
for, `using found_by = Generator;`, read by `answers_to` and `entry_key`, so that a holder
written outside the library gets the same. It is more surface to freeze at C9, for a need no
one has shown: the library has two holders of a generator, an outside holder can be named, and
a member can be added later without moving what the specialisations do. Not proposed; question
Q3 asks.

**The call alone.** Letting `control<saw_t, ...>` find the emit and leaving `stage<saw_t>()` as
it is would be half the size and leave a reader with two rules. The maintainer's choice names
both.

**Finding the generator, not its holder.** `stage<saw_t>()` could return the `saw_t` inside
the emit, so that what is asked for by type is of that type. Every other lookup returns a
member of the chain, `stage_state<saw_t>()` is the generator's state either way, and
`generator()` is one call away. Not proposed; question Q1 asks, since it decides what
`apply_design<saw_t>()` would mean.

## 6. What the change rewords, and its pull request

One pull request, under *Getting started*'s milestone. It changes two contract headers,
`emit.h` and `overlay.h`, by the 30 lines of the patch, written again for the library with
their comments. It brings:

- **Requirements.** A new CAT-EMIT-005 and CAT-OVERLAY-005, *Found by its generator's type*:
  WHEN a chain's lookup by type names the type of the generator an `emit` holds, THEN it finds
  that `emit`, as its own type does. CAT-CHAIN-016, CAT-CONTROL-003 and CAT-CONTROL-004 gain
  "or the type of the generator it holds" where they say what a stage is found by.
- **Tests.** In `tests/test_generator_controls.cpp`, `host_check`'s five facts, written for the
  battery. Three compile-fail cases: section 4's case 1, case 2 and case 3.
- **Pages.** `docs/contracts/generator.md`'s paragraph quoted in section 2 and its example;
  `docs/contracts/control.md`'s sentence on what a holder publishes; the cards of `emit.h` and
  `overlay.h`.
- **Nothing else moved.** The examples, the bench and the C ABI that name an emit
  (`examples/voice.h`'s `carrier` and `synced`, `examples/test_signals.h`'s `noise`, and nine
  places in the tests, the bench and `capi/`) keep their names: `control<carrier, ...>` reads
  as what it drives, and where one oscillator type is used twice a name is needed anyway. The
  first code written in the short form is *Getting started*'s.

No baseline and no ceiling moves, since no instruction does: the change is to which entry a
type finds, when a chain's type is formed.

## 7. Questions for the maintainer

| | Question | Proposed |
|---|---|---|
| Q1 | What does `stage<saw_t>()` give: the `emit` that holds the oscillator, or the oscillator? | The `emit`, as the sketch has it: every lookup gives a member of the chain, and `generator()` reaches the oscillator. |
| Q2 | `apply_design<saw_t>(chain, design)` is then `emit.set_design(design)`, which an `emit` does not have, so it is refused by the compiler in its own words. Should `emit` and `overlay` take `design_type`, `design()` and `set_design()` from a generator that has them, so that the call sets the generator's design? | Yes, in the same pull request: it is what a reader who has just written `control<saw_t, ...>` writes next, and a chain's own `apply_design` is otherwise of no use on a generator. It is not in the sketch. |
| Q3 | Are the specialisations private, for the library's two holders, or is there a public member an outside holder declares? | Private. |
| Q4 | Does a `tap` answer to its analyzer's type the same way, so that `stage<meter_t>()` finds the `tap` that holds a meter? It is the same two lines, with no control to find. The guide's Meters page names each tap, having two of one meter. | Yes, for one rule across the three stages that hold something that is not a stage; in the same pull request. It is not in the sketch. |
| Q5 | Section 4's case 1, a chain that compiles today and would be refused. Accepted? | Yes: a name on one of the two is the remedy the library already gives for two stages of one type. |
| Q6 | The two messages of section 4 are reworded to speak of a generator's holder. | Yes. |

## 8. What this note has not done

- **The whole battery was not run over the patch.** What was: the images
  `catenae_tests_control` (57 tests) and `catenae_tests_oscillator` (55), each passing; the 102
  compile-fail cases whose names speak of a generator, a control, a key, a name, a stage, an
  emit or an overlay, each still failing as it should; the examples `voice`, `test_signals` and
  `lfo_sweep`, which hold an emit, and the shared target `catenae_c`, each building with no
  warning. The other images, waf and every other leg were not. The change is to templates that
  only a chain holding an `emit` or an `overlay` instantiates with a generator's type, so
  nothing else is expected to move; CI is the proof.
- **Only GCC 13 compiled it.** Partial specialisations of this shape are ordinary C++17, and
  `named`'s is the same shape; Clang and MSVC have not seen these.
- **Q2 and Q4 are not prototyped.** Each is a proposal read off the headers.
- **It was not audited.** The maintainer asked for a short design; whether it is reviewed
  before he decides is his to say.
