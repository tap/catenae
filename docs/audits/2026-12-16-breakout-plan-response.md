<!-- Copyright 2026 Timothy Place -->

# The response to the audit of the breakout's plan

The audit is `2026-12-16-breakout-plan.md`: 46 findings, 17 of them major, on
`docs/design/breakout.md`, its sketch and the seam's change at commit `376f516`. This file
records what was done about it. It is a record: it is not kept up to date with the plan, and
where the two differ the plan is right, and `PLAN.md` over both.

"Plan" below is `docs/design/breakout.md` at the commit that adds this file, and a number one
of its sections. The seam was corrected in the same change, in catenae's headers, requirements
and tests; nothing else of the plan is built, and nothing has been written to catedyn. The
sketch's two spikes were left as they were: by E20 a carry script is written for the seed, over
the sketch's, and the sketch stays throwaway evidence of what it showed. The lead's checks under
`docs/sketches/breakout/audit/` were left as they were too, and print what they printed, but
that `words` no longer finds the lines finding 31 changed and `focus` counts the three
requirements the seam's corrections add.

## The decisions

The audit left thirteen choices to the maintainer, Q13 to Q25, each with the lead's
recommendation. He answered them on 2026-12-16, in an interview of four rounds, twelve as
recommended. On Q13 he corrected the record: of the rows E4 to E7 as the plan had worded them he
confirmed E4 alone. They are the plan's E10 to E22, in order.

| Choice | The problem | Decided | Where |
|---|---|---|---|
| Q13 (finding 9) | E4 to E8 rested on one sentence of his, their detail the lead's. | E10. "The 4" were the four stages, and "Yes" agreed to the four changes in substance. He confirmed E4 as worded and none of E5 to E7; E5 to E8 are withdrawn, and E13, E16, E19 and E11 are his in their place. | plan 1 |
| Q14 (1, 13) | The gate to be written new is `expander` but for hysteresis, and one pull request where a stage takes a design. | E11. The gate, said to be what it is, by catedyn's first design, audit and decision, after the seed; and a compressor of two bands composed as a test in the seed's battery. | plan 5.1 (CB5, G), 8 |
| Q15 (2) | A band split was asked of catenae; what is missing is a key in a band. | E12. L9 withdrawn. A split is catedyn's composition; `parallel`'s key is raised with D65 when the multiband compressor's design needs it. | plan 2 (rule 6), 3.3, 4.1 (F13), 8 |
| Q16 (3) | "The stages stay" left catedyn's stages needing what is private to catenae. | E13. The decision is a way out: if the proof fails the removal stops, and catedyn keeps only what composes catenae's public stages. | plan 5.2 |
| Q17 (4) | The alternative inside catenae's tree was never set beside the plan. | E14. `tap/catedyn` stays; the plan says what it buys and costs, with the figures. | plan 1.1 |
| Q18 (5) | The check level does not reach a function of a library outside. | E15. A public word, the macro `CATENAE_CHECKS_NAMESPACE`, his choice of name, which a library outside spells into an inline namespace of its own. | plan 4.1 (F3), 5.1 (CB2, CB5) |
| Q19 (6, 7) | The source checks and the harness do not take a second tree. | E16. One pull request in catenae before the seed teaches the source checks and the ratchet a tree's names from a file at its root; the ceilings, the manifest and the bridge after the decision. Promised to no one. | plan 4.2, 5.1 (CB4), 5.3 (CB7) |
| Q20 (8) | What CB2 offers was incomplete, and its standing to C9 unasked. | E17. A target for the test support, the image function, the flags' targets and the case functions, public and provisional, outside C9's freeze; the fixtures stay catenae's. | plan 4.1 (F4 to F6), 5.1 (CB2), 7 (Q7) |
| Q21 (10) | D66 amended rows it did not name and said two things of the order. | E18. D66 names them, each keeps its words until the removal, and the order is said once. `PLAN.md`'s D66 and CB rows are rewritten in this change. | `PLAN.md`; plan 5.3 (CB9) |
| Q22 (11, 18) | Part of the key's fourth pull request had no home, and CB's place to CC was unasked. | E19. catenae's half (the harness's checks, the keyed example with its battery, page and notebook, the eighth kind of row, the probe set `key`) is CB3, now, ahead of the MIDI queue; catedyn's (ducking, the de-esser, Leveling in the `detect` form) is CB8. | plan 3.1, 3.3 (L8), 5.1 (CB3), 5.3 (CB8) |
| Q23 (14) | The rule for the time two copies exist could not be kept. | E20. catenae's copy is the source until the removal; catedyn's is a script's output at the pin. | plan 5.1 (CB4, CB5), 5.2, 6 |
| Q24 (15, 16) | "The same cost" named no record and allowed 3 %. | E21. Exact, against catenae measured in the same job. | plan 5.1 (CB6), 6 |
| Q25 (24) | The second test's letter missed the keyed stages and caught things that stay. | E22. The test reworded; `limiter` and `agc` go with the other two by his recorded choice. | plan 2 |

## What the revision found that the audit did not have

**The script changes what the seed is.** With E20 the carried files are never edited by hand,
so each thing the audit found the script leaving undone (33, 34, and F7's two names) is either
mended in catenae first or made a rule of the script. The plan puts the catenae side of that in
CB4 with the workshop's change, which the audit's recommendation for Q19 did not have, and says
the seed's pull request lists which was done where.

**The key's client needs a latency, not a release.** Finding 26 said the example needs "a
release, or a look-ahead" for its held form to be seen. A release gives a gain stage no tail:
with its input ended its output is silence whatever its gain. L8 now reads a look-ahead alone.

**A count without a command was dropped.** The audit corrected "35 of the 784 lines" to 93
exports (22). No one command prints 93, a row's exports carrying the row's name and not its
section's, so the plan states no count and says the exports go with the rows, which
`capi.TheExportListIsTheManifests` holds.

**The log domain's zero.** Stating the edges (30) meant reading them: `leading_zeros(0)` is 31
and `log2_q7_24(0)` is 0, the values at v = 1, by the code as it stands, and CAT-LOG-DOMAIN-008
promises them. An exponent of 4 bits or more is an audit check, which costs a boundary build
nothing, so no count of the ratchet moves.

## Major findings

| | Finding | What was done |
|---|---|---|
| 1 | The stage written new is `expander` | E11. Section 8's first row says what `expander` already is, quoting its header, and claims of the gate only what it shows. |
| 2 | A multiband compressor needs no band split | E12. L9 is gone; F13 records the composition and the refusal with the lead's output; section 8's third row asks for a key in a band, when its design needs one. |
| 3 | The second answer at 5.2 was unsound | E13. 5.2 has one expected answer and a way out, and says what the way out leaves each library. |
| 4 | Focus unmeasured, the alternative unstated | E14. 1.1 gives the figures with their command and says what the repository buys and costs. |
| 5 | The check level in a library outside | E15. F3 is rewritten around the five functions and the lead's two links; CB2 publishes the word and holds a link test in its consumer project; CB5's namespace macros use it. |
| 6 | Five source checks fail on a second tree | E16. F8 lists each check and what it writes in; CB4 makes them read a tree's file. Q9 gains `.clang-tidy`. Section 6's first test is worded for the check as CB4 leaves it. |
| 7 | The harness and the bridge need changes no pull request carried | E16. F9 and F11 say where each is written to catenae's names; the ratchet's part is CB4, the rest CB7, after the decision; CB6 is the rows alone and the probes are CB8's. |
| 8 | CB2's list was not what the battery takes | E17. F4 lists the whole of it; CB2 offers the support, the image function, the flags and the case functions, with the calling project's directories (F6); catedyn writes its fixture and its two example helpers. |
| 9 | E4 to E8 rested on one sentence | E10. Section 1 says what he said, what was read out of it, and what he confirmed; the rows he did not confirm are withdrawn. |
| 10 | D66 named none of what it amends | E18. `PLAN.md`'s D66 names the charter's line, D59 and section 3.5, D65 and section 3.3, the rows of C3, C6 and CC and section 13, says each keeps its words until the removal, and says the order once; the CB row follows it. |
| 11 | The key's fourth part, a third placed | E19. CB3 and CB8 list every piece of `key.md`'s fourth item between them. |
| 12 | The seed could not be built in the plan's order | No choice. The examples' table headers are carried with the seed (CB5), and their programs, pages and notebooks stay CB8's. |
| 13 | The gate as one pull request | E11. The gate is row G of 5.1: a design, an audit, a decision, then its pull requests; 5.2 waits for the first. |
| 14 | The two-copy rule | E20. 5.1 says catenae is the source; 5.2 says when catedyn's copy becomes it. |
| 15 | A checksum the baseline does not record | E21. Section 6's second test compares with catenae measured in the same job. |
| 16 | 3 % is too loose and at its edge | E21. The third test is exact, on each key for the rows the key has. |
| 17 | `dynamics_fixed` holds `gain`'s and `mix`'s ceilings | No choice. 3.1 and L7 split the set; CB9 measures catenae's half again. |

## Minor findings

| | Finding | What was done |
|---|---|---|
| 18 | CB's place to CC unasked | E19: CB3 is taken up now, ahead of the MIDI queue. |
| 19 | Tests 4 and 5 are judgments; "every leg" undefined | Section 6 names catedyn's legs and says the maintainer judges the two at 5.2, reading section 4's list. |
| 20 | Test 6's search | Reworded: the whole tree, the names it is for, and a list checked in beside it of the lines that stay, each with its reason. |
| 21 | What section 3 did not list | Each is a row or a clause of 3.1 or 3.3 now: AOU-016 and AOU-007, `control.md:107`, `log_domain.sdoc:11`, `about.md`, `SUMMARY.md`, the figures, the manifest's rows, `ceilings.py`, `wscript`, `with.h`, `short_writer`. The spectral gate is in section 2. |
| 22 | Three counts | The exports' count is dropped (above); the batteries' images are said as they are; the glossary's seven rows are a row of 3.1. |
| 23 | Fixed point is more than a page | L2 lists the example, its C ABI section, its notebook, `wscript` and the test, and has them rewritten in the removal's own pull request. |
| 24 | The second test's letter | E22. Section 2 is rewritten around the new test and says how `limiter` and `agc` were placed. |
| 25 | Rule 3 and `\|` | Rule 3 says what the language asks; F12 records it; CB5's namespace header holds the using-declaration. |
| 26 | The key's client showed little | L8 is a gain under a key with a look-ahead (above). |
| 27 | Four published names with no caller | 3.2 says which names keep a caller and which are held by their tests and their stated accuracy. |
| 28 | `check_audit`'s card | Corrected in the seam: `check.h`'s paragraph and the function's comment say the condition is an argument evaluated at either level; CAT-CHECK-007 promises it; `check.AnAuditChecksConditionIsEvaluatedAtEitherLevel` pins it. |
| 29 | The log domain named no number | Corrected in the seam: CAT-LOG-DOMAIN-006 and 007, Limits, state 1.01 of Q7.24's last bit and half of Q4.27's with 7e-9 of the value, the bounds `test_log_domain.cpp` held already; the card's row says them. |
| 30 | Outside its domain | Corrected in the seam: CAT-LOG-DOMAIN-008. A zero reads as one; `exp2_q4_27` checks its exponent at the audit level; `apply_q4_27` refuses a sample that is not a signed integer of 32 bits at most, with the compile-fail case `apply_q4_27_wide_sample`. |
| 31 | Words the seam left behind | Changed: `PLAN.md` section 3.3's sentence on the shifts, DEV-007's place, `test_convert_shift.cpp`'s brief, `NOTICE.md`'s row, and `check.h`'s heading of the audit codes, which now reads a library's own promises. |
| 32 | "the twelve names public" | Section 1 and CB1's row say eleven and the twelfth's callers. |
| 33 | Seven expected messages | F2 records it; by E20 it is a rule of the carry script. |
| 34 | "Mechanical" | F2's title and words: the move builds by a script, and the script leaves things undone, each named. |
| 35 | Q8's reason | Q8's recommendation stands on its cost and says what rule 7 would allow. |
| 36 | Numbers with no command | 3.1 and 3.2 give each count its command. The sketch's `README.md` is left as it was: section 9 says what was run with what. |
| 37 | `check_links.py` | F8 says it takes the site and no root. |
| 38 | waf | 3.1 and CB9 name `wscript`. |
| 39 | Which rules bind catedyn | Q9 asks that catedyn's `PLAN.md` adopt each by name or say which it does not. |

## Notes

40 (the two names beyond the twelve) and 43 (`leading_zeros` beside the FFT's) stand as they
are: each is general and none collides. 41 is in section 8's fourth row. 42, that `held_t` takes
a type that is no stage, is left: it is a spelling of a type, and what holds a stage asks
`is_stage` itself. 44 is cited by 1.1 and by Q8. 45 is why E20 can keep two copies in one
account without a clash. 46 is in F3's reasoning.

## What stands

The line's first test and its seven rules, with rule 3's sentence corrected. E1 to E4. The
seam's eleven names and their spellings (Q1 is still his to confirm). The findings F1, F5, F6,
F7 and F10 as they were stated. The plan's own Q1 to Q3 and Q5 to Q12, still open, each with
its recommendation. And what the audit found sound: the dynamics build, pass and print the same
bits outside catenae on its public surface.

The plan's own questions were answered later the same day, and the plan holds the answers (its
E23 to E34): the spellings stand, and none of Q1 to Q12 is open.
