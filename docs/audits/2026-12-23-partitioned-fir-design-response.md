<!-- Copyright 2026 Timothy Place -->

# The response to the audit of the design of the partitioned FIR and its exchange

The audit is `2026-12-23-partitioned-fir-design.md`: 66 findings, 3 of them major, and 14 questions
on the draft of `docs/design/partitioned_fir.md` and its sketches. This file records what was done
about it. It is a record: it is not kept up to date with the design, and where the two differ the
design is right, and `PLAN.md` over both. Nothing of the stage or the exchange is built and no
contract header has changed. The maintainer decided the design on 2026-12-25, after this file was
written (D74).

"Design" below is `docs/design/partitioned_fir.md` at the commit that adds this file, and a number
one of its sections. The maintainer changed the stage's structure after the audit, so the design was
written again and not amended, over three new sketches under `docs/sketches/partitioned_fir/`:
`fourth/`, the stage; `exchange4/`, the exchange; and `together4/`, the two together. A program
named below is one of theirs unless its directory is given, and each directory's `README.md` has the
command. `structures/` holds the comparison the structure was chosen from.

What was audited is kept as it was: the draft's sketches are the directory's own files, `second/`,
`third/`, `exchange/`, `together/` and `check/`, and the lead's programs are in `audit/`.

## The decisions

The maintainer answered between 2026-12-23 and 2026-12-25. The first table is the audit's
questions, the second the draft's, the third what the draft raised for the owners of other
contracts, and the fourth what came after. Each answer was the one recommended when it was asked,
but where the row says otherwise.

| Question | The problem | Decided | Design |
|---|---|---|---|
| Q1 (finding 1) | Nothing refuses a `take_into()` whose conditions do not hold. | Words, as assumptions of use, and a form of the call that names every state. | 6.1, 7.4, 10.1 |
| Q2 (2) | What the card promises of the worst callback under `Spread`. | Superseded: there is no `Spread` (V8). | 3.9 |
| Q3 (3) | The check of a design made for another bound. | The precedent: nothing at the boundary level, code 73 at audit in a chain, the cut a Limit. | 4.5 |
| Q4 (15) | The fade's weight. | (n + 1)(1 / `Hop`), and the last frame is the new output itself. | 7.2 |
| Q5 (16) | The fade's length. | One hop, by the stage's argument `Change`; a step by default. | 7.2 |
| Q6 (6) | What the exchange is built over. | The mailbox's triple buffer, factored out. Nothing lands over a wrapper. | 6.3 |
| Q7 (18, 19) | The sources, none of which had been read. | The design cites only what was read, and drops the rest. The audit had recommended that all be read first; nothing waits on that. | 2.2 |
| Q8 (9) | A spec that holds views of the taps. | It stays a view and is marked as one. | 4.3 |
| Q9 (10) | Where the designer lives. | A template in the header; one compiled unit, the kernel. | 4.3, 10.4 |
| Q10 (11) | No way into the view for constant storage. | `sized_table_view<T>` gains `over()` and `operator[]`. | 4.2 |
| Q11 (23, 26) | The exchange's names collide with the memory orders'. | Other names: `retired(g)`, `writable_slot(designs)`, `elsewhere`. `release`, `released`, `acquire`, `take`, `taken` and `posted` are gone, and the audio side's notice is private. | 6.1, 6.2 |
| Q12 (24) | The spectra are a table, where the issue has a backing. | A table the design views, recorded as a departure from the issue's words. | 4.1 |
| Q13 (58) | Five of section 13's items were choices. | `from_table()` returns the design or a status. The hops the transform takes, a `T` that must hold a view, and no exception for a table written in place are kept. The statuses are finding 13's correction. | 3.4, 4.6, 5.3, 6.1 |
| Q14 (62, 65) | The milestone and its label. | CV, before C9. | 15 |

| Row | Decided | Design |
|---|---|---|
| V1, V2 | A matrix of paths; the stage, then the exchange as a library type. Answered before the draft. | 3.1, 6 |
| V3 | `partitioned_fir`. | 3.1 |
| V4 | The sum is oldest partition first, input by input. The draft had every input's older partitions first and then each input's first. | 3.2 |
| V5 | The history is a backing of bins. | 3.3 |
| V6 | `sized_table_view<T>`, with the entry of Q10. | 4.2 |
| V7 | The designer works in the stage's own type alone. | 4.3 |
| V8 | No `Spread`: a hop's work is in the call that completes it. The draft had recommended the argument. | 2.1, 3.6 |
| V9 | A design is taken up by the hop that completes next, as `fft_fir`'s is. The draft had recommended a hop's first frame. | 5.2 |
| V10 | Q3's answer. The draft had recommended a check at the boundary level. | 4.5 |
| V11 | The kernel is scalar first; a form in two loops may follow. | 3.6 |
| V12 | `exchange<T>`, with a contract page of its own. | 6.1 |
| V13, V14 | Two of the mailbox's triple buffers (Q6), and so an object. | 6.1, 6.3 |
| V15 | Q5's answer. | 7.2 |
| V16 | A member, `take_into(stage, states...)`, called once before the run, with two tables. The card states the rate and names a second call after the run for a callback of a hop or longer. | 7.4 |
| V17 | `exchange_slots<N>`; a design of no slot may be posted, and one that views a slot goes through the slots alone. | 6.2 |
| V18 | A thirteenth kind of row, `L`. | 10.3 |
| V19 | Fixed point is a later part, after a model. | 9 |
| V20 | Q14's answer. | 15 |
| V21 | Latency {0, 0}, not exact, a response's own delay a Limit. | 3.5 |
| V22 | The default spec is silence. | 4.3, 4.5 |

| Row | Decided | Design |
|---|---|---|
| R1 | D37 gains a clause: a table the caller supplies may have its size a number. | 4.2, 11 |
| R2 | `fir_design` views no table for this work. The limit is stated and `PLAN.md` section 13 gains a row. | 8.2, 11 |
| R3 | Q6's answer. | 6.3 |
| R4, R5, R6 | `steady` is in place only where the stage it holds has one port type; it answers to that stage's type and passes on its design; and a holder's name binds the backing of what it holds. The three are one change of their own, ahead of the stage, by the note on `steady`. | 3.8, 15 |
| R7 | The exchange is a fourth place where two threads meet, and D44's rule on ownership excepts it. | 6.1, 11 |
| R8 | `settled(state)` is asked by the exchange, and is not the stage contract's. | 6.1, 7.1 |
| R9 | Not asked: the contracts answer it (note 59). | 14 |

| What came after | Decided | Design |
|---|---|---|
| The structure | On the 24th the maintainer asked for other structures to be sketched beside the draft's, and chose partitions of 3 `Hop` taps in segments of 4 `Hop` frames, the 3 fixed. The equations are Eneman and Moonen's (2003). | 3.2 |
| The tails | Two. The exact is the binding's, (3 B + 1) `Hop` - 1; the practical, a flush's default, the design's, (3 P + 1) `Hop` - 1, or `Hop` where a stage that fades goes to no path. The card says to reset before a longer response after a default flush. | 3.5 |
| The bound | Stated in taps, `longest_taps`, and rounded up to whole partitions inside. | 4.3, 4.5 |
| `fft_fir` | It gains a `settled(state)` that is always true, with the exchange. Both cards and the page say that it is the cheaper stage for a response of at most `Hop` + 1 taps, and nothing switches between the two. | 6.1, 8.1 |
| Generations | 64 bits. | 6.1 |
| The code | No library code is written until the maintainer says that a reading by someone qualified is done. | 2.2 |

## What the revision found that the audit did not have

- **What the structure costs.** Beside partitions of one hop its worst callback is 0.67 to 0.88 of
  theirs at 0.5 s and 2 s on the M4F and the M55, and it is dearer for a short response at a long
  hop: 1.13 at 0.2 s and 1.74 at 0.04 s, at Hop 512 on the M4F (`structures/table.py`; 3.9).
- **What the take-up costs is nothing in the callback, and the other rule passes fewer designs.**
  The worst callback is the same by either rule to 0.02 % (`table4.py`). A stage that fades passes
  one design a hop through two tables by the rule chosen, and one in two hops by the draft's
  (`turns4 1`; 5.2).
- **One tail was not enough.** By the design's own tail alone a longer design set after a flush
  brings the old stream back: 230 of 321 flushes with one of 4 partitions (`stage4 5`; 3.5).
- **A stage made from the default spec is bound for one partition**, and no longer response can be
  heard through it. `silence(longest_taps)` is the design such a host starts from (`bound4`; 4.5).
- **The call has to ask twice.** Without a second question after the set, 1,000 designs through two
  tables take a stage that steps 1,999 callbacks in place of 1,000 (`schedule4`; 6.1).
- **A count of 32 bits has a state that never ends.** At four bits the model finds a table that is
  never given back in 8 steps, and one given out while it is read in 13 (`model4 5`; 6.1).
- **The order of the sum is a matter of accuracy after all**, for a response that falls. Oldest
  first is nearer than the first partition first by 7.8 dB at Hop 64 and 2 s, and gives up 7.1 dB to
  the draft's order on a constant into two inputs (`accuracy4 3`; 3.2).
- **One of finding 1's four mistakes cannot be written any more**, the caller's own take that does
  not set, and neither can a notice sent by hand, since neither call is public (`refused.sh` of
  `together4/`; 7.4). A stage that steps hides some of the others: of the six forms the design's
  table lists, three harm a stage that steps and five one that fades (`mistakes4.py`).
- **`steady` would have to pass on `settled(state)`** for the call to reach a stage inside it by its
  type. No answer covers it, and it is the one question the revision raises, V23 (12).

### What reading the revision found

Three readers went through the revised design before this file was written, with programs of their
own, which are not kept. What they found is mended in the design. Two were of rules and not of
words:

- **The practical tail's second Limit was too narrow.** The revision had said that only a design of
  no path, set inside a practical flush, can leave a fade unmade. Any design shorter than the one
  that stands can, set late enough, and the old stream is then heard in the next hop. `stage4 3` had
  printed it (3.5, 3.11, 10.1).
- **`exchange::reset()` called alone, beside slots, leaves the control thread without a slot**, with
  every condition the revision stated kept. Where there are slots every reset goes through them, as
  every post does (6.2, 6.4, 7.4, N25).

The others, by what they touch:

| What | Design |
|---|---|
| Every state named in the call runs on the thread that makes it, which the revision had not said. | 7.4, 10.1, N32 |
| After the exact tail the ring's oldest spectrum can still hold the stream's end, and no later hop reads it. The revision had the whole ring silent. | 3.5 |
| Four places the work rewords: `PLAN.md` 3.3's and D37's sentence on what makes a design, 3.4's list of the headers that open the FFT namespace, code 14's words with D27's list, and the guide's "three places only". CAT-MAILBOX-002, and not the mailbox's page, says "exchanges". | 11, 10.4 |
| The ratchet's rows by pull request, so that none calls what has not landed. | 10.2 |
| Tests that no list named: code 14, rest and reset, a host with its own record, a state never reset, and three compile-fail cases. | 10.1 |
| The row of `settled(state)` in the stage's table had its sense reversed. | 3.1 |
| Figures said more than their programs: ten responses and not ten draws, 110 hops the last of a run, `fft_fir`'s mean 1.8 times over its table and not hardly more, bits shown equal on three keys and not on every one, 30 mutants that break a promise and one that costs a callback. | 3.6, 4.3, 5.1, 8.1, 10.1 |
| *Frame* for one channel's bins; rows for *term* and *ring*, and none for *history*, which the library uses in its plain sense. | 3, 11 |

## Major findings

| Finding | What was done | Design |
|---|---|---|
| 1. `take_into()` and its conditions | Q1. The call takes every state that runs through the stage, and does not compile with none. Its five rules and what breaking each does are a table, from one thread and two (`mistakes4.py`), and are assumptions of use. The caller's own take that does not set cannot be written. The two states are rows between two threads (`two_threads4`). | 6.1, 7.4, 10.1 |
| 2. The share | V8: there is no share. All of a hop's work is on the call that completes it, wherever in the hop a callback begins, and the card says so. | 3.6, 3.9 |
| 3. V10's check | Q3. Nothing is refused at the boundary level; the design says what a longer, a shorter and an unloading design then give, at each level (`bound4`), that a copied configuration goes the same way, and that the designer cannot refuse a spec that leaves the bound out. The bound compared is that of the ring, in partitions. The Limit is on the card. | 4.5, 3.11 |

## Minor findings

| Finding | What was done | Design |
|---|---|---|
| 4. A held design posted past the helper | V17. Every post goes through the slots, and a held one keeps its table with no `writable_slot()` before it (`facts4`); past them the model finds the stale read in 6 steps (`model4 4`). A host that keeps two rooms and loads a third needs a third slot, and the design says so. | 6.2 |
| 5. A third slot's lost designs | No count is quoted: how many are replaced is the threads' timing, and not a figure of the exchange. | 6.2 |
| 6. R3 unanswered | Q6. The buffer is factored out, as a patch: no instruction of `mailbox<T>` moves at `-O1` or above (`mailbox_moves.sh`), and its own tests pass (`mailbox_tests.sh`). | 6.3 |
| 7. R7 is three questions | The fourth place and the exception to ownership are R7's answer. D44's third sentence, on when a change takes effect, goes with V9. Each has its row. | 11 |
| 8. A constant design's limit | The comparisons are in line. GCC 13 makes one of 1,494 partitions at Hop 128 and Clang 18 one of 2,020 (`rom4.sh`); the card names the limit and the two flags; the battery's table is short; past the limit the same call makes the design when the program runs. | 4.6, 10.1, N18 |
| 9. The spec holds views | Q8. `holds_view` is true of it, `with_response()` refuses a temporary array, and `with_responses()`, which cannot, says so on its card. That the taps stand until the designer returns is an assumption of use. | 4.3, 10.1 |
| 10. A compiled designer | Q9. | 4.3, 10.4 |
| 11. The view of constant storage | Q10. | 4.2 |
| 12. The public surface | Listed: the stage's members, the design's, the view's, the exchange's and the slots', and N4 says that they are what C9 freezes. | 3.1, 4.1, 4.2, 6.1, 6.2 |
| 13. The status of a small table | `size_mismatch`, and `CATENAE_C_WRONG_SIZE` from C. | 4.4, 10.3 |
| 14. The designer's work | Stated against its own stage's hop: 3.6 to 4.5 of them at 0.5 s on the M4F and the M55, 3.9 to 5.2 on the host (`table4.py`). How soon a host has one ready is said to be not measured. | 4.3, 7.4 |
| 15. The fade's weight | Q4. Each rounding is named, and the form's error is beside the division's (`accuracy4 4`). | 7.2 |
| 16. The fade's length | Q5. No length of several hops is offered. | 7.2 |
| 17. A response replaced in the zero-latency composition | Its two bounds are derived for the rule now chosen, 26 and 89 frames at Hop 64 set 37 frames in, and said to be reasoned and not run, beside the 90 and 153 the lead ran for the draft's. That two designs need one `T` and an object of the caller's is said. | 8.2 |
| 18. Works and patents not named | Gardner's paper is not cited, by Q7: it was not read. Section 2.2 lists four patents by number, title, date and listed status, and nothing else of them is written. | 2.2 |
| 19. Five works cited and none read | Q7. The design cites Oppenheim and Schafer's section 8.7.3, and Eneman and Moonen (2003) as their report, which were read. | 2.2 |
| 20. Section 11's list | Complete as the readings could make it, each row with its pull request. | 11 |
| 21. The assumptions of use | Seven new ones and three that change, each listed. The one on 2^31 posts is gone with the 32-bit count. | 10.1 |
| 22. R6's wording | Answered as a rule reopened: D67's rule and CAT-CHAIN-026 are reworded by the note on `steady`. | 3.8, 11 |
| 23. The words | Q11's names. Ten glossary rows that tell each word from its other senses, *slot*, *path* and *exchange* among them, and four rows that gain one. *Share* and *spread* are gone. | 11 |
| 24. The issue's words | Q12, with the reason and what it departs from. | 4.1 |

## Notes

| Note | What was done | Design |
|---|---|---|
| 25 | Gone: 64 bits do not wrap, and a slot is given back whatever is posted meanwhile. | 6.1 |
| 26 | Gone: there is no `released()`. `retired(g)` answers for g itself. | 6.1 |
| 27 | A requirement of `exchange.sdoc` of its own, both ways. | 6.3, N31 |
| 28 | The list is in the battery. The new sketches run a stage that steps, designs of no slot among the others, and calls of 0 to 2.5 hops (`two_threads4`); a first design in no slot is in `model4`. | 6.5, 10.1 |
| 29 | By the rule chosen it does not happen: with a design of no slot ahead of every callback, four a hop, a table comes back in 4 callbacks where the stage fades and at once where it steps (`schedule4`). | 6.2 |
| 30 | Said: bare in a chain the call finds its two arguments by the stage's type. | 7.4 |
| 31 | A message of the library's, as for no state, a stage with no `settled(state)` and a `T` with no view (`refused.sh`). | 6.1, N30 |
| 32 | `check_slots.py` is named among the files. The claim is for `-O1` and above. No struct wraps a design to pass the refusal: the design and its generation are made in the buffer's slot. | 6.3, 10.4, 15 |
| 33 | R4, by the note on `steady`. CAT-MULTITAP-011 is named. | 3.8, 11 |
| 34 | The reset writes the members in place. | 3.3, N8 |
| 35 | 124 paths, refused by the count, one number on every target. | 3.1, N3 |
| 36 | The sentence is now that `fir<double, 1, 63, any>` is 512 bytes by itself (`audit/`'s `lead sizes`). | 8.2 |
| 37 | Listed: the struct, the mapping, the bridge's type and the deviation. | 10.3 |
| 38 | Not taken: V6 is a class of its own. | 4.2 |
| 39 | The fade to no path has its own practical tail, `Hop` (`stage4 3`). | 3.5 |
| 40 | The practical tail's condition is stated, and what a design set later gives is two Limits. The exact tail holds for one set at any time. | 3.5, 3.11 |
| 41 | Equal in value, a zero's sign apart, and the last frame exact. | 7.2 |
| 42 | The figures are measured again, each said to be of the responses its program names and not a bound. The dip is said to be the law's own. | 4.3, 7.2, 17 |
| 43 | The battery measures the error at one tap as well as at a long response, and the card states the worse with its hop and its reference. | 3.11, N10 |
| 44 | The hops are a table by engine, to 3,840 for D60's lengths with this structure. Fixed point is said to have none of D60's. | 3.4, 9 |
| 45 | The sizes count bytes, and a size that does not fit is refused (`backends.sh`). | 4.1, 4.4 |
| 46 | A table, from `accuracy4 3`, with one input and two. | 3.2 |
| 47 | By the rule now chosen a response lands at the next hop to complete, as the engine's does; it was not run beside the engine. | 8.4 |
| 48 | Named, each with whose it is. | 2.2, 8.4 |
| 49 | Counted again for this structure: 22.1 instructions a bin at Hop 128 and 22.0 at 512 on the M4F (`table4.py`). | 3.6 |
| 50 | Gone with the share. A faded hop's callback is 1.82 to 1.98 times the one at rest (`table4.py`). | 7.3 |
| 51 | Gone with the share. Each ratio of 7.3 is over the same stage's at rest. | 7.3 |
| 52 | Gone: the figures were the second sketch's. | 5.2 |
| 53 | Gone: the shape was of the draft's structure. | 2.1 |
| 54 | Gone with V8. The terms' part of the completing callback is given for the M4F and says so. | 3.9 |
| 55 | Gone: no stage here spreads. | 2.1 |
| 56 | The ratchet's stepped and faded rows make the three calls inside the counted region, and the design says that no sketch's did. | 10.2, 17 |
| 57 | The list is written again, with the compiler and the standard of the counts. | 17 |
| 58 | Q13, Q5 and finding 21 took the eight. Section 13 holds what no answer covers, 41 items, each the maintainer's to overturn. | 13 |
| 59 | R9 is answered by the contracts. | 1, 14 |
| 60 | The ring is said to be no `line`, and why. A ring over a `line` of spectra was not counted. | 3.3, N9 |
| 61 | The argument stays `scratch`: it is the transform's alone, where `fir_design`'s `workspace` is the designer's. | 4.3, N11 |
| 62 | Q14. The three requirement prefixes are written out. | 10.1, 15, N37 |
| 63 | The card's row takes every Limit of 3.11. | 3.1, 3.11 |
| 64 | Nothing is owed: `docs/contracts/c_abi.md` and CAT-CAPI-005 say that an audit check behind a C call reaches the handler, for every kind of row. | 14 |
| 65 | V20 is answered. | 15 |
| 66 | Kept, and the spec is refused with them. | 4.1, 4.3 |

## What stays open

- **V23**, whether `steady` passes on `settled(state)`. The design stands on the two lines through
  `inner()` and `inner_state()` until it is answered (12). Answered since, on 2026-12-25:
  `steady` passes it on.
- **The decision itself**, and section 13's 41 items. The maintainer has made it since, on
  2026-12-25: the items stand as written.
- **The code**, by section 2.2's last sentence, and `steady`'s change, by its own note.
- **What was not measured**, which section 17 lists. The first of it: no arm64 thread, no interrupt
  and no board with a back end of its own ran any of it, nothing was built by MSVC or AppleClang,
  and the vectorized kernel's figures are the first sketch's structure's.
- **What only the audit's reviewers or the draft's sketches measured** is quoted as theirs, or is
  gone: the step's and the fade's levels (5.1, 7.2), the zero-latency composition as it was built,
  and the port beside TapTools' engine.
- The audit's file stays as it was written but for finding 18, cut on 2026-12-25 to each patent's
  number, title, date and listed status, and three sentences that spoke of it.
