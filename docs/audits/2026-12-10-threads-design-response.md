<!-- Copyright 2026 Timothy Place -->

# The response to the audit of the threads design notebook

The audit is `2026-12-10-threads-design.md`: 52 findings, 7 of them major, on `design/threads.md`
and its bridge at `f9e7990`. This file records what was done about it. It is a record: it is not
kept up to date with the notebook, and where the two differ the notebook is right, and `PLAN.md`
over both.

"The notebook" below is `design/threads.md` at the commit that adds this file, and a number is one
of its sections; every number it quotes is printed by its cells, executed by
`python3 scripts/notebooks.py execute design/threads` with the design bridge built
(`-DCATENAE_BUILD_DESIGN=ON`). The audit's checks, `docs/sketches/threads/checks.sh`, print each
line the record quotes as *lead:*.

No header's contract changed. Each of the four cards gained the line naming its detailed design
(PLAN.md 11.2 rule 2), and `handoff.h`'s card cites Lamport for its method; neither is a change of
contract.

## For the maintainer

Four things the audit found were not this pull request's to settle. The maintainer answered them
on 2026-12-10, each as recommended, and they were done in the same pull request.

| Question | The problem | Answered | Done |
|---|---|---|---|
| Q1 (A2) | CAT-HANDOFF-012 and `handoff.h`'s comment say the report's fill can only over-estimate. That holds while fewer than 2^32 - `Capacity` frames pass between its two loads; a report preempted for about 24.8 hours at 48 kHz reads 0 where 64 frames are held. | State the bound in the requirement's WHEN and in the comment. The code does not change. | CAT-HANDOFF-012's WHEN and the comment on `report` state it; no Limit is added. |
| Q2 (A9) | CAT-JUNCTION-005 calls a junction's push and pull wait-free. On MSVC for x86-64 a load is a compare-and-exchange loop, and the mailbox's exchange is a load-linked loop on Cortex-M and on AArch64 without its atomics: each may retry while the other side writes. | Amend the contract's word to "lock-free, and never blocking", which every target meets, rather than change the code. | `docs/contracts/junction.md`'s push row and `PLAN.md`'s junction table say it; CAT-JUNCTION-005's own text never said wait-free. |
| Q3 (B1) | Where-it-sits outputs are executed and not compared (the plan's finding 12), so a change to the model leaves the committed outputs stale on the site until the notebook is executed again. | Have `scripts/notebooks.py check` compare them too, and fail with "execute again" where they differ; the plan's reason for not comparing (a title that changes asks for a new execution) is the cost this buys. | `compare()` compares them and names the cell and the command; its test changes a title and sees that message, then executes again and sees the check pass. The plan's section 6 and its O5 say so. |
| Q4 (B11) | The mailbox's triple buffer cites nothing (D12; the audit of 2026-12-01, finding 30). Simpson's four-slot mechanism (1990) and Chen and Burns' three-slot one (1997) were named and have not been read. | Read both, and cite on `mailbox.h`'s card the one whose method it is; if neither is, say so. | Neither is. Chen and Burns' mechanism, read in Huang, Pillai and Shin's account (USENIX ATC 2002, section 3.1), is P + 2 buffers with an index of the latest and a compare-and-swap entry per reader, the writer scanning for a free buffer; their three-slot report (YCS-186) is not described there and was not read. Simpson's has four slots by its title; its text could not be obtained (the IET's page refused the fetch). No published source for the exchange on one word was found: the card says so, the notebook's 3.4 compares the methods, and whether D12 asks for more is section 8's one open item. |

## What was done for each finding

### The major findings

| Finding | Done | Where |
|---|---|---|
| A1, B10 | The sentence keeps the definition of a data race and says what it buys: every read of a frame or a slot sees the write that put it there. It then says the orders are acquire and release, not sequentially consistent, with [intro.races]/20's note: each side may see the other's index late, never early, so a push and a pull close together can each act on the other's previous index and an overrun and an underrun be counted in one moment, as no interleaving gives. A subsection, "What one thread cannot show", quotes the store-buffering count and says the models of 3.3 and 3.4 are of whole calls in sequence. | 3.2 |
| A2 | The bound is stated where the report's argument is made, and the cell that crosses the wrap says the sides' differences are bounded and the report's is not. The requirement and the comment are Q1. | 2 (U03), 3.1, 3.2, 8 |
| B1 | Executed again: the cell prints the four parts, each detailed by this notebook. A cell prints the junction's two threads from `models/threads.sysml` too (B25). Such outputs are compared since Q3. | 1, 8 |
| B2 | An assert cell cites U03: on each chain it runs requests, then flushes until `flushed`, and asserts that the flush pulls nothing, that what is delivered is the chain alone over the input and then zeros, and that the holdover stays at or under its bound throughout. Section 5 draws `fed_by` on the 128-frame block chain: each request's pull, the holdover, and the flush. Section 3.5 says why the flush pulls nothing and can be resumed (F9). | 2, 3.5, 5 |
| B3 | Section 7 decides: none of the three is a Constraint, since none fixes an output's bits or how the library is built (D63, the glossary's row); each stays a Promise. Section 8's item is gone. | 7 |
| B4 | The bridge returns the bound (`catenae_design_chain_bound_pull`, `most_frames_in`), and a cell prints it beside the exact pull, labelled as the alternative F10 set aside, and asserts the bound is never below it: 128 against 191 and 256 against 383 behind the block, 512 against 513 behind a decimator by 2, 1024 against 1027 behind two. | 3.5 |
| B5 | Each card has the line under its requirements line, linked to the rendered page. | `handoff.h`, `mailbox.h`, `feeding.h`, `fed_by.h` |

### The minor findings

| Finding | Done | Where |
|---|---|---|
| A3, B19 | "One writer" is said of the stores, and on MSVC every load is a read-modify-write that puts back what it read, which continues a release sequence ([intro.races]/5); `reset` writes every word, while neither side runs, ordered by the caller. The two coherence steps are added: a side's relaxed load of its own index returns its last store, and the consumer's loads of `head` do not go back. | 3.2 |
| A4 | The Win32 page is quoted and cited, and the notebook says MSVC is tested natively on x86-64 alone, which tests the compiler's ordering and not the hardware's, and never on ARM64. | 3.2, references |
| A5 | "What tests it" names the native legs, says they alone can show weak ordering, and says the report's order is argued, not tested, since the test's check holds by the clamp. | 3.2 |
| A6 | "Sequences of whole calls", in the introduction and at each model. | intro, 3.3, 3.4 |
| A7, B20 | Paragraph numbers throughout; synchronizes-with is [atomics.order]/2; GCC's "approximately match" is quoted; Lamport's section, figure, page and range are given, with his indices "integers modulo 2m", his HEAD the consumer's, and his proof under interleaving, so [1] supports the algorithm and not the orders. | 3.1, 3.2, references |
| B6 | CAT-MAILBOX-005 is a cell: a pointer posted while its storage holds 0.25, the storage written 0.5, and the take reads 0.5. CAT-FED-BY-005's evidence is its compile-fail case, whose expected message a cell prints. The section 1 claim is gone. | 6 |
| B7 | Each alternative on record is named where its method is: the cached index (the reason not recorded), placement new over assignment, a compare over a division. The ring without a resync is run on `RingModel` with a high water past the capacity, labelled, and its 15 overruns and 960 frames printed before the C++ resyncs to the target. | 3.1, 3.3, 3.4 |
| B8, C4 | The reference is to 3.5; every software unit has its ranges and what it keeps. | 2 |
| B9 | Each cell prints what it ran; "at each ring that serves its pulls", with ring 5 printed as not run; the band is printed both sides of the target. | 3.1, 3.3 |
| B11 | Q4. | 3.4, 8 |
| B12 | "Software units". | 2 |
| B13 | "(d) and (e)". | intro |
| B14 | Section 4 is a table of the comparisons, each with its section and its tolerance, all exact. | 4 |
| B15 | `model_inputs_reaching`, labelled a model in its docstring. | 3.5 |
| B16 | The band and `serves`' inequality are derived: the pushes and pulls fall on multiples of their common divisor g, so what is held at the pull instants spans at most P - g, a late pull finds at most Target + 2P - g, and there is no underrun when Target + g ≥ P + Q. The cells then check the derivation. | 3.3 |
| B17 | `design/README.md` says the notebook is written. | `design/README.md` |
| C1 | Reworded to every frame paid out after the start following the one before it, none repeated or skipped, across the wrap; the cell asserts the first frame is the oldest the start keeps and that every pull is contiguous with the one before (a ninth word the bridge returns). | 3.1, bridge |
| C2, A10 | The bridge constructs the mailbox by default-initialisation over zeros and over ones and returns the bytes that agree and those not zero; the cell asserts every byte agrees and is zero. | 3.4, bridge |
| C3 | Fixed requests on each chain: 37, then 1, a request reaching the largest pull, 256, and then 40 drawn; the cell asserts the holdover never passes its bound, the largest pull is reached, a request the holdover covers pulls nothing, and `feeding` pushes once a block. | 3.5 |
| C5 | "After a start or a trim made on time". | 3.3 |
| C6 | `latency()` returns `{Target, 2 Push}`, the junction contract reads the range either side, and a cell prints the on-time band at `±(P - g)` on five rings. | 2, 3.3 |
| C7 | `overruns`, written by the producer alone, is in U01. | 2 |
| C8 | The cell says why five latenesses suffice on ring 1: a later pull finds at least as much, and without a resync the state after it is the on-time state; rings 0 and 4 run every lateness. | 3.3 |

### The notes

| Finding | Done |
|---|---|
| A8, C14 | "The slot the previous take read". The take's first load is left as it is: `mailbox.h`'s code is not this notebook's to change. |
| A9 | Q2. |
| A11 | A sentence: a report during a reset may read old and new words. |
| B18 | The cell prints the least target that serves from `serves`' formula, 64 + 480 - 32. |
| B21 | The introduction gives the command and the bridge's option. |
| B22 | "What the argument rests on". |
| B23, C13 | 010 is drawn as the frames kept and the frames dropped; 009 asserts every pull after the stall finds 128 above the target; section 5's x-axis is the clock's pull number. |
| B24 | Section 8 says where the seeded change is recorded, `docs/sketches/models-and-design/findings.md`, made with the pull request. |
| B25 | `handoff.h`'s card cites Lamport; a where-it-sits cell prints `HandoffThreads`' four calls and their pins. |
| C9 | The introduction says a number is from the C++ or from a labelled model, and the 17 frames are both (*lead (lateness)*). |
| C10 | "A third thread reading the report". |
| C11 | Asserted: pushes equal blocks, and each call keeps what it pushed. |
| C12 | Two chains more: a 128-frame block, and two decimators by 2 in series. |
| C15 | `span<const storage_t<S>>`; `copy_out` is U02's. |
| C16 | The bridge fills the ring with -1 before each run and the output with -2 before each pull; the mailbox's schedules hold resets. |
