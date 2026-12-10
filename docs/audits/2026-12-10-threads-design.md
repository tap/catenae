<!-- Copyright 2026 Timothy Place -->

# Audit of the threads design notebook

2026-12-10. `design/threads.md` is the detailed design of `handoff`, `mailbox`, `feeding` and
`fed_by`, written from the code in CA's third pull request (`docs/sketches/models-and-design/plan.md`
section 6) and executed against the C++ through the design bridge. This is its audit, of the
notebook, its bridge (`design/bridge/threads.cpp`, `design/catenae_design_py.py`) and the model's
family as they stood at `f9e7990`. Three independent reviewers each read it through one lens: the
memory model (A), the plan's section 6 and the rules the notebook answers to (B), and each claim
against the code, the requirements and the battery (C). Each was told the notebook was the
author's and proved little by agreeing with him, and each was required to verify a claim before
reporting it. The lead, who wrote the notebook, then ran again what stands behind every major
finding, and behind the minor ones whose evidence was a program. The three programs that needed
one are kept, as the reviewers ran them, in `docs/sketches/threads/` with the patches that give
them a copy of the library's headers; a line quoted below as *lead:* is the output of
`docs/sketches/threads/checks.sh` with its section named. The reviewers' other probes were under
the session's scratch directory and do not survive it.

No finding is a defect of the ring or the mailbox: each is race-free as written, and every
pairing of release and acquire the notebook names holds against the headers (A, "Checked and
found right"). The findings are of the notebook's argument, its checks and its form, and two are
of what a requirement states.

## Result

52 findings. The notebook has the plan's form, its trace and pairing pass, its two models are
labelled and equal the C++ word for word, and almost every number is printed by a cell. What does
not stand is in three places.

**The memory model.** Section 3.2 said a program with no data race "behaves as if its threads'
actions were interleaved", citing Boehm and Adve and [intro.races]. That holds for sequentially
consistent atomics only, and `handoff` uses acquire, release and relaxed. On the C++ ring two
threads produce, in about half of two million rounds, an outcome no interleaving gives. The
interleaving models of sections 3.3 and 3.4 cannot stand for two threads on that sentence. And the
report's "never under-estimates" needs a bound the notebook did not state: the report owns neither
index it reads, so the difference can wrap.

**The plan's rules.** The committed where-it-sits output contradicted the model the same commit
changed; `fed_by`'s end of the stream was declared a software unit and never run; the
constraints were handed to the maintainer where the plan makes them this pull request's to label;
an alternative measured in `docs/fit.md` was called unrecorded; and no card carried the line that
names its detailed design.

**Checks narrower than their prose.** Several cells test less than the sentence above them says:
the wrap cell checks contiguity and not arrival, the lateness cell runs five latenesses on one ring
and says "from any phase", the mailbox's rest probe zero-fills before the constructor runs, and
`fed_by`'s random requests never reach the two edge cases.

| Severity | Count | Meaning |
|---|---:|---|
| major | 7 | a claim that does not hold, or a rule of the plan the notebook does not meet |
| minor | 25 | a real point with a small fix or a narrow reach |
| note | 20 | wording, a figure, or a check that could be wider |

Six pairs are one finding seen by two reviewers: A1 and B10, A3 and B19, A8 and C14, A10 and C2,
B8 and C4, and B23 with part of C13. B9 overlaps C1, C5 and C8.

## The major findings

**A1. Sequential consistency is claimed for a program that uses acquire, release and relaxed.**
Section 3.2. N4659 [intro.races]/20's note gives the interleaving guarantee to "programs that
correctly use mutexes and memory_order_seq_cst operations … and use no other synchronization
operations"; Boehm and Adve's section 3 assumes "only a single flavor of atomics", the sequentially
consistent ones. `handoff.h` loads a side's own index relaxed, the other's with acquire, and
stores with release. The reviewer's program puts a ring of 256 frames running with 192 held and
has each thread make two calls a round: push 64 twice, pull 128 twice. Under any interleaving
push 1's store of `head` precedes push 2's load of `tail` and pull 1's store of `tail` precedes
pull 2's load of `head`, so push 2 overrunning and pull 2 underrunning in one round is impossible.
It is the store-buffering pattern. The outcome is benign: no frame is torn or reordered.

*lead (store_buffering):* `rounds 2000000: push2 overran and pull2 underran in the same round:
959443; overrun alone 621597; underrun alone 418804; resynced rounds 0`, and over
`seq_cst.patch`, `… in the same round: 0; overrun alone 998669; underrun alone 881031`. The count
moves from run to run (845,915 on another); it is never 0 as shipped and always 0 sequentially
consistent. The reviewer saw 0 of 200,000 under Clang 18's thread sanitizer, which cannot produce
weak-memory outcomes.

**A2. The report can under-estimate.** Section 2's U03 and section 3.2, inherited from
CAT-HANDOFF-012 and `handoff.h`'s comment: "`head - tail` is never negative, and the fill never
under-estimates". The argument holds while fewer than 2^32 - `Capacity` frames pass between the
report's two loads. Section 3.1's premise bounds a side's difference because each side's own
index is current; the report owns neither. A report preempted between its loads while the sides
move about 2^32 frames computes a wrapped difference, and the C++ model alone also lets its
acquire load return an old `tail` ([atomics.order]/12's visibility is a "should").

*lead (report_wrap):* `before: head 192 tail 128, true fill 64, report 64` and `after: head 128
tail 64, true fill 64; the preempted report said 0 (underruns 0 resyncs 0 overruns 0)`. The hook
between the loads runs 2^26 - 1 pushes and pulls of 64 frames; at 48 kHz that is a stall of
about 24.8 hours.

**B1. The committed where-it-sits output showed one of the family's four parts, each "detailed by
nothing".** Plan section 6.3 item 1 and 6.7: the site renders the committed `.ipynb` without
executing it. `f9e7990` added `Mailbox`, `Feeding`, `FedBy` and `@Detailed` to the family after
the notebook was executed, and `scripts/notebooks.py check` does not compare where-it-sits
outputs, so it passed. *lead:* `git show f9e7990:design/threads.ipynb` holds
`ThreadsAndClocksFamily, 1 parts` and `detailed by nothing` once; executed again, the notebook
prints `4 parts`, each `detailed by design/threads.md`.

**B2. CAT-FED-BY-U03, the end of the stream, is never run, and `fed_by` has no behaviour in
time.** Plan section 6.3 items 4 and 5. No assert cell cited U03, though the bridge returned
`held` and `flushed`; U02's holdover bound was not asserted; section 5 showed `handoff` alone.
*lead:* `git show f9e7990:design/threads.md | grep -c "@design(CAT-FED-BY-U03)"` prints 0.

**B3. The constraints are not labelled.** Section 7 named CAT-HANDOFF-005, CAT-MAILBOX-002 and
CAT-MAILBOX-003 and said "Whether they are Constraints is the maintainer's call", where the plan
(section 7, and the pull request's row: "Each notebook's constraints labelled") and D63 make it
the notebook's author's, reviewed with it. *lead:* line 705 at `f9e7990` reads "maintainer's call
(section 8)".

**B4. A measured alternative for the largest pull is not shown.** Section 3.5 said "No other
alternative is recorded". `docs/fit.md` F10 measured the bound the exact pull replaced (389 sized,
384 reached behind a decimator by 6 at 64-frame requests; 128, not 191, behind a 128-frame block),
and the bound is still in the C++ as `reachable_pull`'s fallback, `most_frames_in`. *lead:* F10 is
`docs/fit.md` line 110.

**B5. No card carries the detailed-design line.** PLAN.md 11.2 rule 2: a component with a design
notebook has "Its detailed design is `design/<name>.md`." under its requirements line. *lead:*
`git grep -c "Its detailed design" f9e7990 -- include/catenae/{handoff,mailbox,feeding,fed_by}.h`
finds nothing.

## The minor findings

| Finding | Where | What |
|---|---|---|
| A3 | 2, 3.2 | "Each word has one writer" is false on MSVC, where every load is `_InterlockedOr(word, 0)`, a read-modify-write that puts back what it read, and for `reset`, which writes all six words; the argument then rests on a read-modify-write continuing a release sequence ([intro.races]/5), unsaid. It also omits that a side's relaxed load of its own index returns its last store (write-read coherence) and that the consumer's loads of `head` are monotone (read-read coherence). |
| A4 | 3.2 | "MSVC's interlocked intrinsics, each a full barrier" rests on the Win32 `InterlockedExchange` page, not the intrinsics'; MSVC is tested on x86-64 alone, whose store order would hide a missing fence, and never on ARM64. |
| A5 | 3.2 | "What tests it" names the two sanitizer runs and not the native ones (Linux arm64 GCC, macOS arm64 AppleClang, Windows MSVC), the only runs where weak ordering can show; and the two-thread test's check on the report holds by the clamp, so the report's order is argued, not tested. |
| A6 | intro, 3.3, 3.4 | The one-thread checks are sequences of whole calls; no call falls inside another, and two threads have outcomes beyond them (A1). |
| A7 | references | Synchronizes-with is [atomics.order]/2; the paragraphs should be numbered; GCC's manual says its built-ins "approximately match" the C++11 model; Lamport's queue is section 3.4.2, Fig. 6, p. 205, with indices "integers modulo 2m" in "a more realistic implementation", his HEAD the consumer's, his proof under interleaving. |
| B6 | 6, 8 | CAT-MAILBOX-005 and CAT-FED-BY-005 have no figure; MAILBOX-005's own test is a sequence in time, and section 1 does not print them as the text said. |
| B7 | 3.1, 3.3, 3.4 | Alternatives on record called unrecorded: the carried ring's cached index (`NOTICE.md`), assignment into a slot (CAT-MAILBOX-003, DEV-013), a compare for a division (`mailbox.h`), and the ring without a resync (the audit of 2026-12-01, finding 4: 960 frames and 15 overruns after one stall). |
| B8 | 2 | U01 of `fed_by` referred to section 3.4 for its arithmetic, which is 3.5's; U03 of `handoff` and U01 of `fed_by` had no ranges, and two units no "what it keeps". |
| B9 | 3.1, 3.3, 5 | Prose wider than its cells: "from any phase" on five latenesses, "at each ring" with ring 5 skipped, "either way" with only the band above the target printed. |
| B10 | 3.2 | A1 as a plan reviewer saw it: the attribution to Boehm and Adve. |
| B11 | 3.4, 8 | The mailbox's method cites no literature (D12; the audit of 2026-12-01, finding 30), and section 8 does not list it. |
| B12 | 2 | "Units" alone, where the glossary asks for *software unit* in full. |
| B13 | intro | "Its fourth and fifth tests" for the depth rule's (d) and (e). |
| B14 | 4 | Section 4 holds no comparison of its own; it summarises section 3's cells. |
| B15 | 3.5 | A Python reference, `inputs_reaching`, has the C++'s name and is not labelled a model. |
| B16 | 3.3 | The band and `serves`' inequality are swept, not derived. |
| B17 | `design/README.md` | It still says no notebook is written. |
| C1 | 3.1 | "Every frame pushed arrives once and in order, at each ring": the start discards the oldest above the target (448 frames at ring 1), ring 5 was skipped, and the cell checks only that pulls are contiguous. |
| C2 | 3.4 | A10 as the code reviewer saw it. |
| C3 | 3.5 | The random requests never pull nothing and never reach `largest_pull` (127, 510 and 171 against 128, 512 and 171). |
| C4 | 2 | B8's cross-reference. |
| C5 | 3.3 | "No pull late by a push or less is a resync" needs CAT-HANDOFF-014's "after a start or a trim made on time"; section 6's own 008 cell resyncs such a pull after a stall. |
| C6 | 2, 5 | `latency()`'s range is "either side" by the junction contract, and on time the fill moves `Push - gcd` below the target as well as above (-32 to 32 on ring 4, -448 to 448 on ring 1). |
| C7 | 2 | `overruns`, the producer's word, is in no unit's "what it keeps". |
| C8 | 3.3 | Ring 1's cell runs five latenesses and does not say why five suffice. |

*lead (lateness),* for C8, C9 and the 17 frames of PLAN.md 9.3: `clocks 48/64: 13824 runs, 0 bad,
first bad late 0, most late found 80 (2P-g 80)`; `480/64 all lates: 6912000 runs, 0 bad, first
bad late 0, most late found 928 (2P-g 928)`; `64/63: 524288 runs, 0 bad, first bad late 0, most
late found 127 (2P-g 127)`; `clocks 48/64 to 2 pushes: 27648 runs, 800 bad, first bad late 65,
most late found 128 (2P-g 80)`; and over `high_water_one.patch`, `hw=T+P, clocks 48/64: 13824
runs, 800 bad, first bad late 17, most late found 80 (2P-g 80)`. No pull late by a push or less
resyncs or underruns on any ring tried, the most it finds is 2P - g, and the old high water first
fails at 17 frames late on the C++ as on the model.

## The notes

| Finding | What |
|---|---|
| A8 | A take's exchange releases the slot the *previous* take read; its first load could be relaxed, harmlessly as written. |
| A9 | On MSVC for x86-64 `_InterlockedOr` with its result used is a compare-and-exchange loop, and the mailbox's exchange is a load-linked loop on Cortex-M and on AArch64 without its atomics: lock-free, not wait-free, against CAT-JUNCTION-005's "Wait-free". |
| A10 | The mailbox's rest probe built with `mailbox_type()`, which zero-fills before the constructor runs. |
| A11 | A report on a third thread during `reset` sees old and new words, usually clamped to the capacity. |
| B18 | "Need 512" is derived from a cell that shows 512 serves and 480 does not. |
| B19 | A3 as a plan reviewer saw it. |
| B20 | Check whether Lamport counts freely or reduces his indices; give [1]'s pages. |
| B21 | The introduction names the bridge and not the command that reproduces the numbers. |
| B22 | "Its limit" in section 3.2 uses the word in another sense than section 6's kind. |
| B23 | 010's bar chart has no y-axis label. |
| B24 | The seeded change of method is recorded nowhere yet. |
| B25 | `handoff.h`'s card cites nothing for its method; the where-it-sits cells could print the junction's two threads from `models/threads.sysml`. |
| C9 | "Every number below is printed by a cell, from the C++": the 17 is the model's (and, *lead (lateness)* above, the C++'s too). |
| C10 | The handoff's two-thread test runs a third thread reading the report. |
| C11 | `feeding`'s "one block's" push is not asserted, nor `kept`. |
| C12 | The three chains are single stages, where the bound equals or nearly equals the exact pull; F10's cases are in the battery alone. |
| C13 | 010's panel does not show the frames dropped; 009's "stays 128 above" is a maximum, not asserted per pull; section 5's x-axis is pulls made, so the stall's trace runs behind. |
| C14 | A8 as the code reviewer saw it. |
| C15 | `push` takes `span<const storage_t<S>>`; `copy_out` is named in U01 and used by U02. |
| C16 | The bridge's ring is not cleared between runs, so a read of an unwritten slot could return a stale frame; the mailbox's reset is never in a schedule. |

## What held

Of the ring: each frame's write happens before its read through `head`'s release and acquire, and
each read before the slot's reuse through `tail`'s; a stale `tail` only shrinks the room; the
start, a resync and `restart` only skip frames; every comparison in `handoff.h` is on a difference
bounded by the capacity, and the high water fits in 32 bits. Of the report, apart from A2: the
acquire on `tail` is the one that bears the load, and the clamp makes the cap unconditional. Of
the mailbox: the encoding, the rest at all zero, that a fresh flag is set only by posts and
cleared only by takes, that the three slots stay a permutation, and that the taker never reads a
slot the poster writes. Of the notebook: the model equals the C++ word for word over 144,000
events, resyncs, overruns and restarts among them; 2P - g and the 17 frames, each confirmed
exhaustively on the C++; `serves` at 512 and not 480, at every phase and with 0, 1 and 3 pushes
ahead; `reachable_pull` against the search at every request to 300; the eight software units well
formed, every name in their `Where:` lines in the headers, each cited by the battery; and the 29
tests of the four components passing.
