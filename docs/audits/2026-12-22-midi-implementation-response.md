<!-- Copyright 2026 Timothy Place -->

# The response to the audit of what was built for MIDI

The audit is `2026-12-22-midi-implementation.md`: 52 findings, 7 of them major, on the queue, the
frame clock, the parser and the translation, `play`, the C ABI's `Q` row and the harness and pages
around them, at `main`'s `2c88668e`. This file records what was done about each. It is a record:
where it and the code differ later, the code and its requirements are right.

No output moved at the shipping level. What changed in a contract is what the choices below decide:
two members of `chain` that `play` uses (Q1), a latency refused (Q2), one value of
`min_center_max` (Q3), and refusals at compile time (Q6, Q8). The rest is tests, requirements and
words. Three passes were made: the corrections; a review of them by eight readers, whose 66
confirmed points are named below where they changed something; and the corrections of those.

A mutant named here is one line of the library changed in a copy, with the battery's own test built
and run over it. The audit's twenty run by
`python3 docs/sketches/midi/audit-implementation/mutants.py`, over the two trees its opening comment
builds; at `4d50f86e` 16 of them survived.

## The decisions

The maintainer accepted each recommendation on 2026-12-23.

| Choice | Decided | What was built |
|---|---|---|
| Q1 (finding 1) | `play` makes the chain's whole entry once, before it publishes the buffer, and the pieces run trusted. | `chain::check_call`, every check `process` makes and nothing run (CAT-CHAIN-033), and `chain::run_call`, a call so checked or a part of one (CAT-CHAIN-034). `play` calls the first for the whole call, a call of no frames among them, then refuses a call above the latency, then publishes. CAT-PLAY-002 says so. At the audit level a piece makes the checks of the state, the backings and a control over the output again, since a handler can change a design between two pieces. |
| Q2 (13) | `from_spec` refuses a latency of 2^31 frames or more. | `invalid_argument` from the clock's and its design's `from_spec`, and so from the C ABI's `_init`; CAT-FRAME-CLOCK-001. |
| Q3 (19) | One bit's 1 scales to all bits set. | `min_center_max` by M2-115-U 3.3; CAT-MIDI-008. No other value moved: the old function and the new agree from two bits up, and the battery checks each width against D.1.3's code written again. |
| Q4 (21) | One translation is one group's, an assumption of use. | AOU-025, `midi.h`'s card, CAT-MIDI-006, and the C ABI's words at `_feed` and `_push`. |
| Q5 (24) | The two sentences say "at the boundary level", and the page says what the audit level adds. | `capi/catenae_c.h`, `capi/catenae_c_definitions.h`, `docs/contracts/c_abi.md` and CAT-CAPI-005. |
| Q6 (28) | A message for each of the six conditions. | Six assertions in `queue.h` and a compile-fail case for each, `queue_capacity_zero` and `queue_item_not_trivially_copyable` new. |
| Q7 (29) | D69's row says what the code takes. | `PLAN.md` section 1. |
| Q8 (18) | `play` asserts that a stamp is a `std::uint32_t`. | `play.h`, CAT-PLAY-005, and the cases `play_stamp_not_32_bits` and `play_stamp_missing`. |
| Q9 (7, 31) | The UART image shows when a packet is applied. | `tests/bare_metal/uart.cpp` rewritten; finding 7 below. |
| Q10 (10) | A third bare-metal image, the audio side an interrupt. | `tests/bare_metal/frame_clock_interrupt.cpp`; finding 10 below. |

## What the correction found that the audit did not have

- **Reading `dropped` around a SysEx is not enough.** Finding 20 proposed that a handler that gathers
  SysEx reads the count before its start and after its end. A splice can show the same count at
  both, the drops having been made before its start was taken. The sound rule is CAT-QUEUE-008's:
  read the count at each item while it is the front, the first reading compared with 0, and where
  it moved doubt the message being gathered and each that starts at that item or among the
  `Capacity` - 1 taken after it. The first pass wrote the insufficient rule in `midi.h` and the
  sound one in the queue's; the review found the two and there is one now (CAT-MIDI-013).
- **An item can be late for a fourth reason.** The design's 4.6 and the audit give three. The audio
  side that counts the frames a stall missed, `end(state, missed)`, passes the frame of an item due in
  them. CAT-PLAY-009 has the four, and three tests
  pin them.
- **Q2 leaves an edge.** The largest latency taken, 2^31 - 1, is still misread for a stamp a frame
  or more past the first frame of the call that takes it. It is stated as a Limit, CAT-PLAY-010, and pinned on both
  sides of the edge.
- **The first corrected tree did not build on a Cortex-M.** One test's braced list mixed `unsigned`
  with newlib's `std::uint32_t`, an `unsigned long`, and two test bodies passed clang-tidy's limit
  of complexity. Both were found before anything was offered, and are mended.
- **The two threads' test of `play` could stall.** Its counter took each refused push up to seven ticks
  further with no end, so a producer that tried faster than the calls ran stamped items ever further
  ahead, and none came due. CI's Hexagon leg met it once, at the test's limit of 120 s (run
  [51430608154](https://github.com/tap/catenae/actions/runs/51430608154)), where the two runs before
  took about a second or less. With 2 microseconds added to each call the old test stalled on Linux each time it
  was tried. The counter now stays within the buffer being played, as a device's does; nothing in the
  library was at fault or changed.
- **What Q1 costs.** The callback that calls `play` got shorter by 46 to 54 bytes on the Cortex-M
  keys, and the ratchet's three `play` rows still rose on four keys of six: with no packet by 2.4 %
  on the M33, 2.3 % on the M4F, 1.2 % on the host and 0.1 % on the soft-float M4, where the M55 did
  not move and Hexagon fell 0.1 %. With no packet `play` on the M33 now stands 494 instructions a
  call over `process`, where it stood 311. The compiler inlines the helper into the workload's one
  function and allocates that function's own loops otherwise. No checksum moved. The counts and
  their runs are in `bench/README.md`, "The helper".

## Major findings

| Finding | What was done | Where |
|---|---|---|
| 1. `play` makes three audit checks after a handler has run. | By Q1. Tests: the state, the backing's size and a backing over the input stop the call before any handler, for 64 frames and for none, for a chain with a control and one without, the item kept and the buffer not published; a handler that asks another backing stops the call in the piece after it. A mutant that removes any one of the three from `check_call`'s branch for a chain with controls fails in both batteries. | `play.h`, `chain.h`; `tests/test_play.cpp`, `tests/test_chain.cpp`; `docs/contracts/chain.md`, "A call run in parts" |
| 2. A call of no frames is untested. | A call of no frames with a late item, and a stamp taken after it. Both of the audit's mutants fail. | `play.ACallOfNoFramesPublishesItsBufferAndAppliesWhatIsLate` |
| 3. The audit level's overlap at `play`'s entry is untested. | A control and an output that overlap as a call and in neither piece, stopped before any handler. The audit's mutant fails, made in `check_call` now. | `play.AControlOverTheOutputAsAWholeCallIsCaughtAtTheAuditLevel` |
| 4. The parser's battery passes 13 mutants. | A case for each clause the audit lists, every expected packet written by hand from the documents. The 13 and the review's own fail; those that still pass were each shown to be equivalent. | `tests/test_midi.cpp`; CAT-MIDI-001 to 006 |
| 5. The translation's and the scaling's battery passes 7. | The same, with `min_center_max`'s branch that was never run, and the seven expected values that were the library's own replaced by values worked by hand. The review added what comes between the parts of a gathered message, and a new number of the other kind sending the CC 6 held: 27 mutants of these, 24 of the 25 tried over the tests before them passing there, fail. | `tests/test_midi.cpp`; CAT-MIDI-007 to 011 |
| 6. `_late` and `_dropped` are only read as 0. | 70 packets into the queue of 64, and packets applied late, each count read after each call against the timeline. The three mutants fail. | `capi.APlayedEntryCountsWhatItDropsAndWhatItAppliesLate` |
| 7. `catenae_midi_uart` cannot tell when a packet is applied. | By Q9. Its counter is SysTick, which moves within a buffer. It asks that each stamp is its reading's frame, by two products and no call of the clock; that each packet is handed over at its stamp plus the latency, or later, where the call stood, and counted late; that a late one has a cause; that the chain had written the frames before each packet and not its own, read in the caller's output; and that the voice sounds from the frame its first open note was handed at. A `play` ten buffers late, one frame late, one early, one that never cuts a call, one that hands over only a call's first packet on its frame, and a clock one frame off each fail every run. | `tests/bare_metal/uart.cpp`; design 7.1 has the lines it prints and their command |

## Minor findings

| Finding | What was done | Where |
|---|---|---|
| 8. No test can fail for the clock's six orders. | Said, with the argument for each and why the seventh load is relaxed. It was tried on x86-64 alone, where the ordered forms are the same instructions; on arm64 they are not, and the battery was not run there with them relaxed. | CAT-FRAME-CLOCK-004, `src/frame_clock.cpp` |
| 9. The torn-read test is a likelihood. | It counts the stamps made while the audio side ran, keeps its two threads to two processors where the host lets it, stamps on until a tenth of a hundred million were beside it, and fails under a hundredth: a run that passes could have failed. On a host with more threads to run than processors it goes on for the hundredth for up to five minutes. `catenae_tests_midi --gtest_filter=frame_clock.ATornReadIsReadAgain` on four processors passed 20 of 20 beside 16 busy loops and 10 of 10 beside 24, each run in 30 s, with 1,155,371 to 3,895,832 stamps beside the audio side where the floor is 1,000,000. | `frame_clock.ATornReadIsReadAgain` |
| 10. The reader interrupted on one core is untested. | By Q10. SysTick's handler is the audio side, the main loop stamps, and the image fails unless the interrupt fell between two adjacent instructions 16 times. Run with `-accel tcg,one-insn-per-tb=on`. A clock that never reads again fails it on each of the four boards; without the flag the image fails on its own count. | `tests/bare_metal/frame_clock_interrupt.cpp` |
| 11. "No item can be due before its stamp arrived". | The contract page, the header and the guide's page say when an item is on time and what makes one late. | `docs/contracts/queue.md`, CAT-PLAY-009, `guide/src/midi_voice.md` |
| 12. A stall is not stated. | Both halves and the remedy, with worked figures, measured by a test. | CAT-FRAME-CLOCK-008, `docs/contracts/queue.md` |
| 13. `from_spec` takes a latency `play` cannot honour. | By Q2, and CAT-PLAY-010 for the edge that is left. | `frame_clock.h`, `play.h` |
| 14. The card's Behind row is reversed. | Corrected, with the range in the same words everywhere it is given: less than 2^31 ticks after the latest start, or at most 2^31 before it. | `frame_clock.h`, AOU-021 |
| 15. A reading exactly 2^31 away, and the multiplier. | Both tried at ratios where floor and ceiling differ there; each of the four mutants fails. | `tests/test_frame_clock.cpp` |
| 16. Five promises of `play` unpinned. | A test for each, and a mutant for each that fails. The review added when the frames are counted and which check comes first. | `tests/test_play.cpp` |
| 17. `play`'s refusals at compile time. | Four cases: a fixed output too small, a fixed input that is not whole frames, a fixed control of another length, and the mixed call of finding 39. | `tests/compile_fail/play_fixed_*` |
| 18. A stamp of any type. | By Q8. | `play.h` |
| 19. `min_center_max` at one bit. | By Q3. | `midi.h` |
| 20. A full queue can splice two SysEx. | One rule, above, in the queue's requirement, MIDI's, the header and the page, with tests of what each of its conditions holds off. | CAT-QUEUE-008, CAT-MIDI-013 |
| 21. One translation given two groups. | By Q4, with a test of what the assumption guards. | AOU-025 |
| 22. Nothing pins what `_init` resets. | A row used until every part is away from rest, then given a refused spec, after which it goes on unchanged, then a good one, after which it is bit for bit a new one. | `capi.AnInitOfAPlayedEntryResetsEveryPartOfItsState` |
| 23. The `Q` row's own status paths. | Each, on the row itself, with the order where two faults meet; the null statuses are in the requirement. | `capi.APlayedEntrysWrongStorageAndBuffersAreEachAStatus`, CAT-CAPI-005 |
| 24. The handler reached from C at the audit level. | By Q5. | `docs/contracts/c_abi.md` |
| 25. The bridge swallows a handler's exception. | The first of a call is raised when the C call has returned. | `notebooks/catenae_py.py` |
| 26. `lib.chain` binds a played row. | Refused, naming `lib.play`. The bridge's checks are a script CI's notebooks job runs. | `notebooks/catenae_py.py`, `tests/capi/bridge.py` |
| 27. No C handler writes a control. | One does, over the example's phrase, bit for bit against `play` in C++. | `capi.APlayedEntrysHandlerWritesAControlFromItsFrameOn` |
| 28. Six refusals, four messages. | By Q6. No case can fail for a second message printed beside the one it expects, and the requirement no longer says one would. | `queue.h`, CAT-QUEUE-005 |
| 29. D69's row. | By Q7. | `PLAN.md` |
| 30. The probe's stack is of a callback with no packet due. | Said, in the probe and beside its figures; the static bound covers the handler. The probe is unchanged. | `bench/probe/midi_probe.cpp`, `bench/README.md` |
| 31. The interrupts on CI. | The runners' counts are beside the sketch's, and nothing the images ask depends on the emulator's pace. | design 7.1 |

## Notes

| Note | What was done |
|---|---|
| 32 | The page and CAT-CAPI-011 name each function's thread. |
| 33 | `play` runs with its producer on a second thread, in the battery and so under the thread sanitizer. |
| 34 | The precondition is stated where `pop` is and as a Limit, CAT-QUEUE-007, with a test of both effects. No check was added: that would change what the audit level does to a caller's call, and no choice decided it. It would be one line, `check_audit` that the head is not the tail, with `check::invariant`, and would catch a `pop` of an empty queue and not a second `pop` for one front. |
| 35 | A packet's words stand until the handler returns, said in the C header, the page and the queue's page. |
| 36 | CAT-QUEUE-004's rationale says which bound binds on a target of 32 bits. |
| 37 | The times are those of the counters the pages name. |
| 38 | A call with no queue compiles without a warning, and a test makes one. |
| 39 | CAT-PLAY-001 says which mixed call `play` refuses at compile time, and a case pins it. |
| 40 | CAT-MIDI-010 says where it is narrower than D.3.3. |
| 41 | The requirement, the header and the source name M2-104-UM 1.1.2 and M2-115-U 1.0.1. |
| 42 | `_late` moves when `_process` returns, said and pinned. Counting inside the call would store at each packet on the audio path. |
| 43 | A row is given its `_init` before any other call, said; no status names the mistake. |
| 44 | `Played.process` is refused and `call_once` asks for its reading; each word is checked to 32 bits; a type 2 packet that is no message queues nothing, said and pinned; the notebook's table and its bound are corrected and it was executed again; the guide's page gives each number to what prints it. |
| 45 | The glossary has the clock's latency and *sources*. |
| 46 | The images cite the requirements they are evidence for, each with a mutant that fails. |
| 47 | The overrun bit is read for a board, and the file says that the emulator never sets it. |
| 48 | The two comments of the workload are corrected. |
| 49 | The guide's sentence is true of the image as it now is. |
| 50 | A queue of 65,536 items is filled, across both wraps, and the constructor's group is read. |
| 51 | `bench/README.md` says what the battery compares and the ratchet does not. |
| 52 | The small image compares what it drained with what the interrupt's pushes kept: a queue that overwrites its newest item fails it. |

## What is left to the maintainer

None blocks anything, and nothing was changed for the first two.

- Whether `pop` gets the audit check of note 34.
- Whether the compile-fail judge learns a `// Refuse:` line, a message that must not print, which
  would pin that one broken condition prints one message (finding 28). The judge is offered to
  projects outside (`docs/contracts/outside.md`).
- What the guide's page says of the helper's cost, 311.0, 100.5 and 10.5 instructions on the M33, is
  the earlier run's. The new figures are 494.0, 278.9 and 6.1. The page is written by D53's agent,
  which could not run when this was recorded, so the page is owed the change.
