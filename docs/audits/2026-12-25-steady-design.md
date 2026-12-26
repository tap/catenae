<!-- Copyright 2026 Timothy Place -->

# Reviews of the steady design, 2026-12-25

Two reviewers read `docs/design/steady.md` as first drafted, side by side: one the patch and the
sketch (findings 1 to 10), the other the note against the library's documents (findings 11 to 22).
This file is their findings and, beside each, the evidence and what was done; a design this size has
one record, not an audit and a response. Each finding was checked again before anything was changed,
and every one held. Three more read what the first two's findings had made of it, below.

The patch they read is an earlier one than the sketch now holds: 145 lines added and 30 removed in
`chain.h`, `stage_traits.h`, `named.h` and `steady.h`, against 259 and 62 now. The programs that
showed a finding are carried into `docs/sketches/steady/` as refusal cases 37 to 52 or as facts of
`host_check.cpp`, and its `README.md` gives the commands. "Case n" below is `refusals.sh`'s, over
the library as it is and over the patched copy. The rest of the reviewers' programs were not kept.

None of the three answers, R4, R5 and R6, was found unbuildable or against a decision.

## Findings

The first reviewer:

| | Finding | Major | Evidence | What was done |
|---|---|---|---|---|
| 1 | **A stage with a design can lose it in `steady`.** A `feedback_delay` whose loop stage has no default constructor, the tape echo's type, has `design()` and `set_design()` and is not made from its design alone, so its `steady` has none of the four, and `apply_design` over it gave the compiler's own error. The note said only that a chain has none. | yes | Case 40; two assertions in `host_check` | `apply_design` says why and names the way, `inner()` (the note's 4.5, W10). The note's 4.3, CAT-STEADY-008 and W3 say which stages. Whether it is as wanted is Q4, with a patch of the other answer. |
| 2 | **A named chain did not answer to its own name in its own reset.** `name<first>(gain \| echo)` bound by `backing<first>` in every chain but itself. | yes | Case 37, refused by the patch as first written | Mended: `named` has the chain's `reset` over its own list, by a base with no data (4.4, W11). Cases 37 and 38 and two facts of `host_check`. |
| 3 | **CAT-STEADY-007 as drafted is untrue of `latency_before`.** It said all four lookups are refused where a call's control of `Config` reaches another stage. `latency_before<Config>()` answers there with that stage's latency. | yes, by the second reviewer (12) | Case 39 compiles, with the patch and without; `host_check` reads 7 frames | The sentence is split in two (7.2). CAT-EMIT-005, CAT-OVERLAY-005 and CAT-TAP-005 have the same slip today, and are mended with it (W13). |
| 4 | "Made from its design" leaves out what a design does not hold: an `emit` of a noise in a `steady` goes back to the default seed. | | A fact of `host_check`: `set_design()` keeps the seed, the constructor gives the default | In 4.3 and CAT-STEADY-008. |
| 5 | One name can bind a backing in one member and be a control's, or a lookup's, in another. | | Case 43 compiles with the patch and is refused today. Cases 44 and 50 compile today | Section 6 has a table of them. Q1 and Q3 would close 50 and 41. Nothing proposed closes 43 and 44, and section 6 says so. |
| 6 | Over a named `steady` of a controlled stage no one name serves the lookup and the call. | | Cases 19 and 11 | It is Q2's first reason now. |
| 7 | A name on a named stage hides the inner name and the type from a reset, where a name on a holder hides neither. The note did not say so. | | Case 45, refused with the patch and without | In 4.4 and CAT-NAMED-005. |
| 8 | "a backing names a stage this chain has two of" is not true of a name over two stages of two types, nor clear of one `steady` named and one not. | | Cases 22, 46 and 49 | Reworded (4.5). That a sibling with no name has to be given one is W4's cost, stated. `backing_names_stage_twice` pins the old words, and is a compile-fail case to change (7.4). |
| 9 | `PLAN.md`'s CH row says `steady` runs its stage in place. | | The row, read | In 7.1. |
| 10 | Nothing says that the output of a `steady` whose ports differ may not overlap its input, and a call of up to 64 frames hides the mistake. | | The reviewer's program; read again in `steady.h` | On the card, in 4.1, and an item of the battery (7.4). |

The second reviewer:

| | Finding | Major | Evidence | What was done |
|---|---|---|---|---|
| 11 | **A reset and a lookup can take one type for two stages.** `backing<T>` binds the stage named `T` in one member while `stage<T>()` finds a `steady` that holds a `T`. R12 covers a call's control and key, and no backing. | yes | Case 41 compiles with the patch and is refused today. Case 42, the same with an `emit`, compiles today | In 4.2 and section 6. Extending R12 is Q3, with a patch, `backing_lookup.patch`; it amends a rule of the maintainer's, so it is not in the change. |
| 12 | As finding 3. | yes | Case 39 | As finding 3. |
| 13 | As finding 9. | | | As finding 9. |
| 14 | Section 7 missed CAT-STAGE-025, `docs/contracts/stage.md`, and the ranges of requirements on two cards; and it replaced the whole of CAT-CHAIN-026's reason, whose first sentence is on another matter and stays. | | Each document, read | All four in 7.2 and 7.3. |
| 15 | "the `steady` with no name" is no part of today's way out: both can be named, and that is two names for one thing. | | Read | 2.3 reworded. |
| 16 | "What does not move" rested on seven images and a chosen list of targets. | | The commands of the sketch's `README.md` | Widened to every hosted image of the battery, every example, the C ABI, and every image of the bench, on the host and for the M55 (4.6). |
| 17 | CAT-NAMED-005 and `PLAN.md` section 4's words let a holder's name bind where it is over two. | | Cases 23 and 38 are refused | Both say "the one stage with a backing", and that a name over more does not compile. |
| 18 | The whole type of a holder, and the type of a chain a `steady` holds, bind nothing, though each finds the holder in a lookup. The note did not say so. | | Cases 28, 47 and 48 | In 4.4, and decided as W12. |
| 19 | As finding 8. | | | As finding 8. |
| 20 | Q1 left out its evidence and its cost: that a control and a backing reach the held name today, what the messages and requirements become, and that the page's own example, a `steady` of a chain, is not reached by it. | | Cases 14, 34, 36, 50 and 51 | Q1 rewritten. |
| 21 | `caller_storage.md` 3.6 says that controls and backings have one rule. With R6 they have not. | | Read | Its added sentence says so and names Q2 (7.3). |
| 22 | D70's row describes the three holders, and is the row to amend for a fourth. | | Read | In 7.1. |

## The second reading, the same day

Two more reviewers read the revision above and the 110 lines its patch had gained, side by side: one
the patch, with programs of its own over it and over the library (23 to 27), the other the note
against the library's documents (28 to 37). A third then tried to refute each finding by running or
reading it again. Every one held, 36 with less weight than its reviewer gave it. No wrong output was
found. "Major" is the third's word.

| | Finding | Major | Evidence | What was done |
|---|---|---|---|---|
| 23 | `latency_before<T>()` of an outer chain is refused for a clash inside a chain that a `steady` holds. It compiles today, and section 6 did not say so. | | Cases 53 and 54. The library refuses the same shape with an `emit` in place of the `steady` | In section 6's table and rule. The behaviour is CAT-CHAIN-023's. |
| 24 | A named holder had two published lists: the traits' had the name and its own member `backings` had not, so a holder written outside that publishes that member again lost the name. | | Case 61, refused by the patch the reviewers read | Mended: the member is the list with the name, and the traits' specialisation is gone. |
| 25 | `named` took `is_chain` to mean "has a chain's reset". A holder written outside may specialise it, to be exempt from the limit of 512 bytes, and then lost a reset of its own when named. | | Case 62, refused by the patch the reviewers read and compiled today | Mended: `named` asks whether the stage derives from a chain. |
| 26 | What one buffer for the input and output of a `steady` whose ports differ does was misstated: a region that narrows is never wrong, and the 64 frames are the chain's chunk. | | The reviewer's program, run again: from 1 channel to 2, 0 wrong at 64 frames and 1810 at 1000, and 34 at 64 frames in chunks of 16; from 2 to 1, none at any length | 4.1 and 7.4 reworded. |
| 27 | 4.3 counted two kinds of configuration that give a `steady` no design, and there are three: a stage that has none, such as `delay`. | | Case 15 | 4.3 reworded. |
| 28 | CAT-STEADY-007 was still untrue of `latency_before` in two shapes: a named `steady` of a stage with a control, where it answers, and a member *named* by the type with a control, where it is refused. The second was going into three more requirements. | yes | Cases 55 and 56 | Its last sentences are written again (7.2), for all four requirements. |
| 29 | Q1 and Q3 misstated what each buys when both are taken: Q1's (a) alone refuses 41 and 42, which Q3 counted as its own gain and cost. | yes | Every case over `held_name.patch`, over `backing_lookup.patch` and over both | Q1 and Q3 say what each adds beside the other. What Q3 adds in either case is 57 and 58, new. |
| 30 | R5's row held words the record of the answer does not, "`design_type`" and "whole or not at all", and Q4's recommendation rested on them. | yes | `docs/design/partitioned_fir.md` section 1, R5 | The row is that record's words. W3 and Q4 say that R5 does not speak of it. |
| 31 | CAT-STAGE-014's new WHEN took in the stage that CAT-STEADY-008 excepts. | | Read; the assertions of `host_check` | "and that is made from its design alone" (7.2). |
| 32 | 4.4 said that a name on a holder disturbs no reset that compiles today, against section 6. | | Cases 25 and 26 | 4.4 says the exception. |
| 33 | As finding 27. | | | As finding 27. |
| 34 | 7.3 missed the last sentence of the glossary's *holder*, a sentence of `docs/contracts/generator.md` and one of the nine refusals in `docs/contracts/chain.md`. | | Each document, read; cases 39 and 49 | All three in 7.3. |
| 35 | Q2 left out that one name given to the holder and to the stage serves a lookup and a call today, and that Q1's (a) needs one name alone. | | Compiled by the third | In Q2's (a). |
| 36 | `backing_lookup.patch` took the first member a backing is inside, so whether a lookup compiled hung on the order of two steadys, against 4.4. | | Cases 59 and 60, one refused by the patch the reviewers read | Mended: it takes the one member, and none where there are several. |
| 37 | Q1's (a) makes six messages untrue, not five. | | `chain.h`, read | In Q1. |

## What the revisions ran

The sketch's `README.md` has the commands and section "What was seen" what each printed, over the
patch as it now is: the 62 cases under GCC 13 and Clang 18, before the patch and with it, and with each optional patch;
`host_check` at both check levels and at C++17, 20 and 23 under both compilers; the harness over
two named steadys; every hosted image of the battery, the compile-fail and link cases; the objects
of the bench, the examples and the C ABI, on the host and for the M55; and `mutate.py`'s sixteen
mistakes.

## Not reached

MSVC, AppleClang and Hexagon's clang; any run on a board or under QEMU; the battery at the audit
level and under the sanitizers; the notebooks and the site. What was mended for findings 23 to 37 has
had no reader but its author.
