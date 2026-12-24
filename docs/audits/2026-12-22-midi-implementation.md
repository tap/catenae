<!-- Copyright 2026 Timothy Place -->

# Audit of the MIDI queue's implementation

2026-12-22 and 23. D69's four pull requests are merged: the queue, the frame clock with the parser
and the translation, the helper `play`, and the harness and the pages. The maintainer asked for an
audit of what was built. This is that audit, of the library at `2c88668e`, the head of `main`:
`queue.h`, `frame_clock.h` and `src/frame_clock.cpp`, `midi.h` and `src/midi.cpp`, `play.h`, the
C ABI's `Q` row with its section and the bridge, their requirements and contract pages, their
batteries, the two UART images, the ratchet's rows and the probe set `midi`. Six independent
reviewers each read it through one lens:

- the concurrency: the queue's and the clock's orders, threads and interrupts;
- the frame clock's arithmetic and `play`;
- MIDI and the numerics: the parser, the translation and the scaling, against the specifications;
- the C ABI's row, the bridge, the notebook and the example;
- conformance with the design (`docs/design/midi.md`, M1 to M29), the plan and the requirements;
- the evidence: whether each test can fail for what it cites, and each recorded number.

Each reviewer was told that the batteries were the author's, and proved little by passing. Each had
to verify a claim before reporting it, with a program or a mutant of its own. A second reviewer for
each lens then tried to refute every finding of that lens, and a last one asked what no lens had
looked at; its five findings were tried in the same way. The six lenses and the last reviewer
reported 76 findings. One was refuted and is not here (that `byte_parser::from_spec` takes a
design: the design's 5.4 decided it in those words). Ten were corrected in part, and are given as
corrected. Merged where two or three reviewers found one thing, they are the 52 below.

The lead wrote the implementation. The lead then re-ran what stands behind every major finding with
programs of the lead's own under `docs/sketches/midi/audit-implementation/`. A line quoted below as
*lead:* is one of those programs' output, and its case is named. The reviewers' programs were under
the session's scratch directory and do not survive it.

| Written | The command |
|---|---|
| *lead (`zero_frame`)*, (`parse`), (`translate`), (`packet`), (`scale`) | `g++ -std=c++17 -O1 -fno-exceptions -fno-rtti -ffp-contract=off -Iinclude -Ibuild-midi/generated/include -Itests/fixtures docs/sketches/midi/audit-implementation/lead_check.cpp build-midi/libcatenae.a -o build-midi/lead_check`, then `build-midi/lead_check zero_frame` and so on, over a tree configured `cmake -S . -B build-midi -DCMAKE_BUILD_TYPE=Release` |
| *lead (`entry`)*, (`overlap_whole`) | the same command with `build-audit-midi` for `build-midi`, a tree configured with `-DCATENAE_CHECKS=audit`, then `build-audit-midi/lead_check entry reset play` and so on |
| *lead (`mutants`)*, (`capi_counts`) | `python3 docs/sketches/midi/audit-implementation/mutants.py`, over both trees with `catenae_tests_midi`, `catenae_c` and `catenae_capi_tests` built; it builds and runs `capi_counts.c` itself |
| *lead (`uart_late`)* | `sh docs/sketches/midi/audit-implementation/uart_late.sh`, over the M4F's tree `build-midi-m4f` with `catenae_midi_uart` built |
| *lead (`ci_uart`)* | `sh docs/sketches/midi/audit-implementation/ci_uart.sh` |

`mutants.py` makes one change of one line in a copy of the library, builds the battery's own test
source over the copy and runs it. Four of its twenty mutants are controls, which the battery is
known to catch: each was caught. For each mutant the battery passes, it prints what `lead_check`
or `capi_counts` gives over the library and over the mutant, so that the mutant is seen to change
behaviour.

Nothing is changed in this record's change but the record and the lead's programs. The choices in
the section *What is the maintainer's* are his.

## Result

The audit found 52 things. **No wrong output was found at the shipping level.** What was tried
hardest held:

- **The queue's orders** are right by an exhaustive model of the two threads, and each of its four
  orders, made weaker, is reported by GCC's and Clang 18's thread sanitizers in the battery.
- **The clock's arithmetic** agreed with floor arithmetic in 128-bit integers over 339 to 2,000
  ratios, at the wraps and at 2^31 exactly. Its seqlock of two slots is right by a model.
- **`play`** wrote the same bits, handed the same frames and counted the same items late as a
  reference written independently, over 100,000 random scenarios at the boundary level (2,147,629
  calls and 5,162,816 items, five chains) and 25,000 at the audit level.
- **The parser** agreed with a parser written independently from MIDI 1.0's rules over 400,000
  random streams, 24 million bytes. **The translation** was tried exhaustively over 5,505,024
  channel voice messages and over 17 million RPN and NRPN cases, and `min_center_max` is D.1.3's
  code over 5 million values.
- **The C ABI's row** is its chain played by `play`, bit for bit, over 20 random streams and 60,000
  calls, and returns the right status on about 70 paths.
- **The record.** The ratchet's twelve rows equal their baselines on the host and the artifacts'
  on the six keys. The notebook's printed numbers reproduce. CI is green at `2c88668e` on its push
  and its nightly.

What does not stand is in three places.

**What the tests can fail for.** Six of the seven major findings are tests that pass whatever the
library does about the sentence they cite. A `play` whose call of no frames publishes nothing, or
applies nothing, passes its battery. So does a `play` without the audit level's overlap check. The
parser's battery passes 13 mutants of its rules and the translation's 7, each wrong against a
stated clause. The C ABI's two counts are only ever read as 0. And the UART image prints "ok" with
every packet applied ten buffers late. The library is right in each case today, by the reviewers'
references and the lead's runs. Nothing would say so if it stopped being right.

**`play` at the audit level.** M23 decided that the whole call is checked once at the helper's
entry, "before any piece is cut". `play` makes the boundary checks and one audit check there. The
chain's other audit checks at its entry (a state never reset, a backing whose size moved, a backing
over the call's buffers) are made inside the first piece that reaches them, after a handler has
been called and an item taken, and a call of no frames makes none of them. This is the one major
finding of behaviour, and it is of the audit level alone.

**Edges the words do not cover.** A latency of 2^31 frames or more is taken by `from_spec` and
cannot be honoured. `min_center_max` at one bit gives half scale where its header says the largest
is the largest. One translation given two groups mixes them, and the C ABI's `_push` makes that
reachable. An item whose stamp is 16 bits wide compiles and breaks at frame 65,536. Two pages say
that no item can be due before its stamp arrived, and the design lists two ways one can.

| Severity | Count | Meaning |
|---|---:|---|
| major | 7 | behaviour that departs from a decided answer, or a test that cannot fail for the requirement it cites where that requirement's clause is then pinned by nothing |
| minor | 24 | a real point with a small fix or a narrow reach |
| note | 21 | recorded so the record is whole |

No finding contradicts any of M1 to M29 as a decision. One is a departure of the code from M23
(finding 1). Ten choices are the maintainer's (*What is the maintainer's*, below).

## Major

### The helper

**1. `play` makes three of the chain's audit checks after a handler has run, and a call of no
frames makes none.** M23: "the whole call checked once at its entry with the chain's own codes and
the audit level's overlaps, before any piece is cut". `play.h:14`: "The whole call is checked once
at its entry by the chain's own codes, before any piece runs". CAT-PLAY-002's rationale: "A check
after the first piece would leave a call half run and an item handled". `play_split`'s entry
repeats the boundary checks and one audit check, that no control or key lies over the output
(`play.h:219`). The chain's own entry makes three more at the audit level: `state_not_reset` (67),
`backing_changed` (73) and a backing over the call's buffers (`buffers_overlap`, 72). Through
`play` those are made inside `chain.process` on a piece. With an item due at frame 0 the handler
has run and the item is taken when the check stops the call. A backing over the input's later
frames is seen only by the piece that reaches them, after earlier pieces ran. A call of no frames
calls the chain for nothing, so it applies its late item and returns where `process` of no frames
stops. Two reviewers found it. CAT-PLAY-002's own list names none of the three checks: it gives
`buffers_overlap` for a control or a key over the output alone. So its letter holds; M23's words,
the header's and the rationale's do not.

*Lead (`entry reset process`):* "check 67". *Lead (`entry reset play`):* "play: handler called
with 40903C00 at frame 0", then "check 67".

*Lead (`entry changed play`):* "play: handler called with 40903C00 at frame 0", then "check 73".

*Lead (`entry over process`):* "check 72". *Lead (`entry over play`):* "play: handler called with
40903C00 at frame 10", then "check 72": ten frames ran and the handler was called first.

*Lead (`entry reset process0`):* "check 67". *Lead (`entry reset play0`):* "play of no frames:
handler called with 40903C00 at frame 0", "play of no frames: returned 0, late 1".

Q1.

**2. The test of a call of no frames has no late item in it and reads no clock after it.**
CAT-PLAY-003 ends: "A call of no frames publishes its buffer and applies only what is late".
`tests/test_play.cpp:286`, inside `play.APacketWhoseFrameHasPassedIsAppliedWhereTheCallStandsAndCounted`,
is commented "A call of no frames publishes its buffer and applies what is late at frame 0". The
two packets it gives the empty call are one due at the call's length and one far ahead; it
asserts that neither is applied, and nothing is stamped afterwards. No other test makes such a
call. Three reviewers found it. The library does what the requirement says.

*Lead (`mutants`):* "play_none_publishes_nothing (include/catenae/play.h), tests/test_play.cpp at
boundary: [  PASSED  ] 10 tests. -> SURVIVES"; and "play_none_applies_nothing ... [  PASSED  ] 10
tests. -> SURVIVES".

*Lead (`zero_frame`):* over the library, "call of no frames: handler called with 40903C00 at frame
0", "written 0, late 1, queue empty", "stamp(150) = 69". Over the first mutant the stamp is 75,
reckoned from the buffer before. Over the second, "written 0, late 0, queue still holds the item".

**3. No test pins the audit level's overlap check at `play`'s entry, and only that check sees an
overlap of the whole call.** CAT-PLAY-002: "at the audit level, that no control or key overlaps the
output (`check::buffers_overlap`)". Neither test that cites it gives a control that shares memory
with the output. The clause is not covered by the chain's own check of each piece: a control whose
later frames lie over the output's earlier frames overlaps as a call and in no piece. Three
reviewers found it.

*Lead (`mutants`):* "play_no_overlap_check (include/catenae/play.h), tests/test_play.cpp at audit:
[  PASSED  ] 10 tests. -> SURVIVES".

*Lead (`overlap_whole`):* a control of 64 values and an output that begins 36 values into it, an
item at frame 30. Over the library, "check 72" before any handler. Over the mutant, "overlap:
handler called with 40903C00 at frame 30" and "returned 64; out[10] 0.125, out[40] 0.0625 (0.125
each where the control is read as the caller gave it)": no check, and the output wrong.

### MIDI and the numerics

**4. The parser's battery passes 13 mutants of the parser's rules.** `tests/test_midi.cpp` is the
only host test of `byte_parser`: the UART images compare the interrupt's packets with the same
parser run on the main loop. Its cases cite CAT-MIDI-002 to 006 and leave these clauses untried:

- CAT-MIDI-002, "a status that comes before a message is complete cuts it short, and the part is
  dropped": tried with channel statuses only. A system common status that keeps the part passes.
- CAT-MIDI-003, "F9 and FD are undefined and dropped": tried at rest only. F9 or FD taken as a
  status, which clears running status and ends a SysEx, passes. "It leaves running status" is tried
  with F8 and FF: FE clearing it passes, and FA to FC ending a SysEx passes.
- CAT-MIDI-004: F3 as a running status passes.
- CAT-MIDI-005: F1 to F3 swallowed inside a SysEx passes, and F4 or F5 not ending one. No SysEx
  longer than six bytes is ever ended by a status, so its last piece marked complete (a start with
  no end, against M2-104-UM's 7.7) or dropped passes.
- CAT-MIDI-006: the group missing from a SysEx's later pieces, from the tune request and from F1
  to F3 passes.
- A message of one data byte carrying the message before's second byte passes
  (`src/midi.cpp:128`), SysEx data masked to 6 bits passes, and `feed` handing only the first of
  two packets passes.

Three reviewers found them, each by mutants of its own, the widest run 45 of the parser. The library is right on
each.

*Lead (`mutants`):* five of them, each "[  PASSED  ] 21 tests. -> SURVIVES", with what the library
and the mutant give:

| Mutant | Bytes | Library | Mutant |
|---|---|---|---|
| a system common status keeps the part | 90 3C F1 05 | 15F10500 | 15F13C00 |
| F9 and FD as statuses | 90 3C 64 F9 3E 5A | 25903C64 25903E5A | 25903C64 |
| a long SysEx cut by a status marked complete | F0 01 to 07, 90 3C 64 | 35160102:03040506 35310700:00000000 25903C64 | 35160102:03040506 35010700:00000000 25903C64 |
| F3 runs | F3 05 06 | 15F30500 | 15F30500 15F30600 |
| the tune request loses its group | F6 | 15F60000 | 10F60000 |

The control, a parser with no running status, fails 11 tests.

**5. The translation's and the scaling's battery passes 7 mutants, and one branch of
`min_center_max` is never run.**

- CAT-MIDI-007, "Note On and Note Off their velocity from 7 bits to 16": a Note Off is tried at
  velocities 64 and 10, at or below the centre, where Min-Center-Max is a shift. "A packet of any
  other type passes as it is": each of the four packets tried has zero third and fourth words. A type 2
  packet that is no channel voice message is tried for one opcode.
- CAT-MIDI-010, "not the null function 7F 7F": tried for an RPN. An NRPN 7F 7F sent passes, and a
  number refused for either byte 7F passes.
- CAT-MIDI-011, "an RPN whose index, its LSB, is 0 to 31": every RPN the battery sends a message for
  has an MSB of 0, so zero extension at MSB 0 alone passes. M2-115-U's 4.1 and the design's 5.3 (RP-049's 3D 00
  to 08) say the LSB alone decides.
- CAT-MIDI-008: the battery scales 7 to 16, 7 to 32 and 14 to 32 bits. The other branch
  (`midi.h:101`, where the bits added are fewer than the bits repeated) is never executed.
- CC 96 and 97 swallowed passes. Seven expected values in the tests are the library's own
  `min_center_max` and no second source.

Two reviewers found them. The library is right on each.

*Lead (`mutants`):* five of them, each "[  PASSED  ] 21 tests. -> SURVIVES":

| Mutant | Input | Library | Mutant |
|---|---|---|---|
| Note Off's velocity by a shift | 80 3C 7F | 45803C00:FFFF0000 | 45803C00:FE000000 |
| other types pass two words | D0100000 11111111 22222222 33333333 | the same four words | D0100000:11111111:00000000:00000000 |
| an NRPN's null function sent | B0 63 7F 62 7F 06 05 26 00 | nothing | 45307F7F:0A000000 |
| zero extension at MSB 0 only | B0 65 3D 64 00 06 7F 26 7F | 45203D00:FFFC0000 | 45203D00:FFFFFFFF |
| the short branch repeats nothing | 7F from 7 bits to 13 | 00001FFF | 00001FC0 |

The control, a Note On of velocity 0 as a Note Off of velocity 0, fails `translator.NotesAndPressure`.

### The C ABI

**6. `_late` and `_dropped` are only ever read as 0.** CAT-CAPI-011 ends: "`_dropped` and `_late`
read the packets the queue had no room for and those applied after their frame had passed". The
two tests that cite it read each count where it is 0 (`tests/capi/test_capi.cpp:926` and `:1015`).
No test of the C ABI drops a packet or applies one late. Two reviewers found it. The shipped
functions are right.

*Lead (`mutants`):* "capi_late_reads_0 ... [  PASSED  ] 26 tests. -> SURVIVES", and the same for
`capi_counts_exchanged` and `capi_late_never_added`.

*Lead (`capi_counts`):* over the library, "70 pushed into 64: heard 64, dropped 6, late 0" and
"one more at a reading three buffers old: heard 65, dropped 6, late 1". With the two counts
exchanged, "dropped 0, late 6" and then "dropped 1, late 6". With the late count never added,
"late 0" both times.

The control, a call refused at the latency and not above it, fails three tests.

### The evidence

**7. `catenae_midi_uart` cannot tell when a packet is applied.** Its header says "every packet is
logged in order, each at frame 0 of the buffer after its stamp's", and CLAUDE.md the same. The
image's counter is a variable the main loop advances a whole buffer of ticks at a time
(`tests/bare_metal/uart.cpp`, `s_now`). So every stamp is a buffer's first frame, every packet is
due at frame 0 of a later buffer, `play` never cuts a call there and `late` can only be 0. The log
keeps the frame a packet was handled at and not its stamp, and the pass condition asks that the
frames are whole buffers and do not fall. Nothing compares a frame with a stamp. Two more of its
terms are weaker than they read:

- `sounded == opened` holds when both are false, the case in which every note lands in one buffer,
  and the printed line does not say which case ran;
- the guide calls the file "such a driver" with "the counter a hardware timer".

The host battery does pin the latency, and it runs on the Arm legs. What is unpinned is the claim
of the image that runs `play` under a real interrupt. One reviewer found it and ran a `play` two
latencies late through it.

*Lead (`uart_late`):* the image built for the M4F over the library and over a `play.h` in which
every packet falls due 640 frames, ten buffers, after its frame, three runs each. Over the library:
"380 bytes, 92 packets of 92, 0 dropped, 0 late, 10341 buffers; 356 interrupts, at most 4 bytes in
one, at most 8 packets held of 128, 0 overruns: ok". Over the late one: "380 bytes, 92 packets of
92, 0 dropped, 0 late, 10199 buffers; 353 interrupts, at most 4 bytes in one, at most 37 packets
held of 128, 0 overruns: ok". All six runs print "ok". The packets held, 37 to 48 against 8 to 10
in these runs, are the only sign, and nothing asks about them.

Q9.

## Minor

| | Where | Finding |
|---|---|---|
| 8 | CAT-FRAME-CLOCK-004, `src/frame_clock.cpp:30`, `:76` | **No test can fail for the frame clock's six memory orders.** With the three release stores and the three acquire loads all made relaxed, the two tests that cite the requirement pass natively and under the thread sanitizer with no report. Every word the clock shares is an atomic, so the sanitizer has no plain access to report, and on x86-64 the two forms are the same instructions. A model shows each order is needed, so the code is right. The queue differs, since its ring is plain memory. The stamp's second load of the count is relaxed in the source, an order the requirement does not state. Three reviewers. |
| 9 | `tests/test_frame_clock.cpp:221` | **The torn-read test is a likelihood.** It runs 20 million stamps natively and 2 million under the sanitizer, against the design's 4.2, "a hundred million stamps by default". It asserts that more than 1,000 buffers were published, which one core gives, and nothing about the threads overlapping. With the mutant its comment names (a count moved by one accepted) it passed 1 run in 53 with the shipped object on four cores, and every run with both threads on one core, natively and under either sanitizer. A clock with no second read at all is caught on one core. Four reviewers, with different rates on a loaded machine. A count of the stamps a buffer was published under, asserted above zero, would tell a run that could fail from one that could not. |
| 10 | AOU-001, CAT-FRAME-CLOCK-004 | **No test runs the deployment in which the reader must read again on one core.** AOU-001: where the audio side is the interrupt of higher priority, a frame clock's reader reads again. Both bare-metal images make the producer the interrupt, and the threaded tests are not built on the Cortex-M legs. A reviewer's image with SysTick as the audio side passed with a clock that never reads again, under the emulator's command as CTest gives it, and failed only with `-accel tcg,one-insn-per-tb=on`: QEMU takes an interrupt between translation blocks, and the reader's two loads are in one. Q10. |
| 11 | `docs/contracts/queue.md:117`, the guide's page, `frame_clock.h:9` | **"So no item can be due before its stamp arrived" has two exceptions the design lists.** With every call at most the latency an item can still be late: its producer held between the reading and the push, or a reading taken just before a buffer began and pushed after that buffer's call looked at its queues. The design's 4.6 gives three causes; the contract page names one, a stamp below the one before, and no requirement of `play` names the others. A reviewer ran a producer on a second thread: an item due in call 1 whose push came after call 1's scan is applied at frame 0 of call 2 and counted late. It is as decided; the words overclaim. Two reviewers. |
| 12 | CAT-FRAME-CLOCK-008, `docs/contracts/queue.md`, the guide's page | **What a stall of the audio side does is not stated.** The Limit speaks of a call that begins late by d ticks moving that buffer's stamps early. The other half: stamps taken under the buffer before the stall run ahead of the frames by as far into the stall as they were taken, up to d, so each is due that long after the audio resumes, and being a front it holds every later item. A reviewer measured, after a stall of 1 s, an item that arrived 0.5 s into it handled 1.0 s after it arrived, and one that arrived 10 ms after the resume waiting 490 ms behind it. Counting the missed frames with `end(state, missed)` before the next call is the remedy the clock already has, and with it the first is handled as the audio resumes. No page names it. |
| 13 | CAT-FRAME-CLOCK-001, `play.h:141`, AOU-023 | **`from_spec` takes a latency `play` cannot honour.** It refuses a latency of 0 alone, and the battery pins that 2^32 - 1 is taken. `play` reckons `stamp + latency - first` as a signed distance of 32 bits. An item is mistimed once the latency reaches 2^31 less its stamp's distance past the first frame of the call that takes it: with a stamp ten frames past it, a latency of 2^31 - 1 applies the item at frame 0 of that call and counts it late, and one of 2^32 - 1 applies it one frame before its own stamp and does not count it. 2^31 frames are 12.4 hours at 48 kHz. Two reviewers; the C ABI's `_init` takes the same. Q2. |
| 14 | `frame_clock.h:27` | **The card's Behind row says the opposite of the code.** "A reading 2^31 ticks or more before the latest start". The code takes `since >= 2^31` as behind, and behind is 2^32 - since, so the row means a reading at most 2^31 ticks before the start. The requirement's words (CAT-FRAME-CLOCK-006, "since is 2^31 or more") are right. |
| 15 | `tests/test_frame_clock.cpp:161` | **The clock at a reading exactly 2^31 from the buffer's start is untried.** Three mutants there pass: 2^31 taken as ahead, a frame's error at exactly 2^31 behind, and a wrong `frames_until(2^31)`. The multiplier's rounding, ceil against floor plus one where the numerator divides, is asserted nowhere; it moves a published number and no stamp. Two reviewers. The library is right at the boundary by the reference. |
| 16 | CAT-PLAY-002 to 006 | **Five more promises of `play` that no test pins.** Mutants that pass all ten tests: the buffer published after the last piece and not before the first (CAT-PLAY-003); a call of the latency plus one frame taken (CAT-PLAY-002; the C ABI's case is answered by the C ABI's own comparison); the item taken before the handler is called (CAT-PLAY-006), which lets a producer overwrite the packet a handler reads; the late flag taken from any queue scanned, so one late item beside an item on time in another queue counts 2 (CAT-PLAY-004); and a late item of a higher queue ahead of a late item of a lower one (CAT-PLAY-005). Three reviewers. The library is right on each. |
| 17 | CAT-PLAY-001, CAT-PLAY-002 | **`play`'s refusals at compile time, other than the input group's, have no compile-fail case.** With its two assertions of a fixed extent removed, a fixed output too small and a fixed input that is not whole frames compile; with its branch on the controls removed, a fixed control of the wrong length compiles. One case exists, `play_input_group_above_one`. |
| 18 | CAT-PLAY-005, `play.h:141` | **`sources_of` takes an item whose stamp is of any type.** The requirement and the header say "whose item has a `stamp` and a `what`", and the contract page the same of its `T`. An item with a `std::uint16_t` stamp compiles with no diagnostic from the library, is timed rightly for 65,536 frames, and from then on is applied at frame 0 of the call that takes it and counted late. The caller's own store of the clock's stamp into 16 bits is diagnosed unless cast. Q8. |
| 19 | CAT-MIDI-008, `midi.h:85` | **`min_center_max` at one bit gives half scale.** The header gives the domain as 1 to 31 bits, "so the largest is the largest"; `min_center_max(1, 1, 16)` is 0x8000. D.1.3's code carries the precondition `srcBits > 1`, which the header dropped, and M2-115-U's 3.3, which D.1 names as authoritative, says a value of one scales to all bits set, 0xFFFF. Nothing in the library calls it at one bit. Q3. |
| 20 | `midi.h`'s card, `docs/contracts/queue.md` | **A full queue can splice two SysEx into one well-formed message.** A SysEx is several items. When the items dropped are one message's end and the next one's start, the consumer takes a start, continues and an end with nothing between, well formed by M2-104-UM's 7.7, whose payload is neither message. Only `dropped` moved. No page says a handler that gathers SysEx reads `dropped` around it. |
| 21 | CAT-MIDI-006, CAT-CAPI-011, `capi/catenae_c_definitions.h` | **One translation given two groups mixes them.** `translate` picks its state by the channel and never reads the group. "Its state is one group's" is worded as a property and is no assumption of use, and the design's 5.6 offers the translation to sources whose one stream carries sixteen groups. The C ABI makes it reachable with no translator in sight: a row has one state, `_feed` parses as group 0 into it, and `_push` translates a packet of any group through the same. An RPN selected on group 0 is completed by controllers on group 1. Two reviewers. Q4. |
| 22 | `capi/catenae_c.h:70` | **Nothing pins what a `Q` row's `_init` resets.** The header says "reset, the queue emptied and the frame clock made from its spec". The battery initialises each row once, on zeroed storage. Seven mutants that leave the queue, the parser, the translation, the late count, the clock's state or the chain as they were all pass, as does one that resets and then refuses a bad spec. The bridge's `reset()` is `_init` again and relies on it. |
| 23 | CAT-CAPI-005 | **The `Q` row's own status paths are tested nowhere.** The row repeats the storage, null, whole-frames, control-length and output checks in code of its own, and the tests of those run the strip. Nine mutants that remove one of them, or move the latency's check ahead, pass. A null `bytes` with a count, null `words` and a null `count` return status 8 and are in no requirement. The shipped row is right on each path. |
| 24 | `capi/catenae_c_definitions.h:32`, `docs/contracts/c_abi.md:98` | **At the audit level a C caller reaches the check handler.** "Its handler is never reached from C"; "a wrong call is a status, never the handler, since a notebook kernel must survive it". The row checks nothing about overlap, and `play` then stops a control over the output with `buffers_overlap`. At the boundary level the same call returns 0 with a wrong output. It is not new with this row: a row of the seventh kind does the same. CAT-CAPI-005's list does not name overlap. Q5. |
| 25 | `notebooks/catenae_py.py`, `Played` | **The bridge swallows an exception raised in a Python handler.** ctypes prints and discards what a callback raises. A failed setter or assertion inside a handler leaves the call returning its output, with a line on stderr alone. |
| 26 | `notebooks/catenae_py.py`, `Library.chain` | **`lib.chain("midi_voice")` binds a played row as a plain chain.** Its `reset` then calls `_init` with four of seven arguments and its `process` passes the controls where the reading, the handler and its pointer belong: undefined at the ABI. Only `lib.play` is right for such a row, and nothing refuses the other. |
| 27 | `tests/capi/test_capi.cpp:939`, `docs/contracts/c_abi.md` | **No test has a C handler write a control.** The contract says a handler may "write a control's values from its frame on", which is what makes the row a voice. The battery's handler logs and sets the level, over constant controls. A section that copies its controls as the call enters passes all 26 tests and prints every line of the notebook, whose numbers are computed from the arrays the Python handler wrote. |
| 28 | CAT-QUEUE-005, `queue.h:48` | **Six refusals, four messages.** "The queue does not compile, each with a message of its own". A capacity of zero prints the power-of-two message, and an item not trivially copyable shares a message with one not trivially default constructible. Those two conditions have no compile-fail case, and with them removed from the assertions the four cases still pass. Two reviewers. Q6. |
| 29 | D69's row, M12, `PLAN.md` 6.5 | **The decision's row says more than the code takes.** D69 and M12: "it carries any trivially copyable `T`". 6.5, CC's row and the code: trivially copyable, trivially default constructible, holding no view. A trivially copyable item with a default member initializer is the library's own compile-fail case. Q7. |
| 30 | `bench/probe/midi_probe.cpp`, `bench/ceilings.json` | **The probe's measured stack is of a callback with no packet due.** The probe's one callback is the first buffer, and its Note On falls due in the next, so the handler never runs in the measured call. On the M4F the callback in which the handler runs uses 352 bytes against the recorded 344, under the ceiling of 360; on the host 336 against 248. The static bound and the link gate read the whole image and cover the handler. |
| 31 | `docs/design/midi.md` 7.1, `tests/bare_metal/uart.cpp` | **On CI the UART's interrupt lands a handful of times.** The design records "375, 373, 374 and 371 interrupts, at most 4 bytes in one". On the runners the big image took the 380 bytes in 4 to 14 interrupts, 96 to 271 bytes in one, and once ran 3 buffers. Under a loaded host a reviewer reproduced it locally. Nothing sets a floor, and none can be set where the emulator's pace is the host's. The design's "21 to 45 of the 92" for the small image is the sketch's figure: the library's image waits for a drop before its first drain and kept 8 to 26 on the runners and on an idle host, once 91. *Lead (`ci_uart`):* over the push's run 50870294564 and the nightly's 51056745802, the big image's twelve lines read 4 to 14 interrupts, each "ok"; one reads "3 buffers; 6 interrupts, at most 247 bytes in one". |

## Notes

| | Where | Note |
|---|---|---|
| 32 | `docs/contracts/c_abi.md`, CAT-CAPI-011 | The page and the requirement name no thread for a `Q` row's functions. The C header does: `_process` on the audio thread, `_feed` and `_push` the producer's, `_late` read on the audio thread. `_late` is a plain word, and read from the producer's thread it races; `_dropped` is safe from either, which nothing says. Two reviewers. |
| 33 | `tests/test_play.cpp` | The host battery never runs `play` with its producer on a second thread, so the thread sanitizer never sees the composition. `catenae_midi_uart` runs it under an interrupt on one core. A reviewer's run of three threads under the sanitizer was clean. |
| 34 | `queue.h:93` | A `pop` that no `front` gave an item for moves the tail past the head, and the next item pushed is kept and never seen. The precondition is stated; nothing checks it at the audit level, where one compare would. `play` never does it. |
| 35 | `capi/catenae_c_abi.h:53`, `play.h:169` | The words a C handler is given point into the queue's ring, which the producer may write once the handler returns. No page says how long they stand. The bridge copies them. Two reviewers. |
| 36 | CAT-QUEUE-004 | On a target of 32 bits no queue of 2^31 items can be formed; the bound that binds there is the compiler's. |
| 37 | CAT-FRAME-CLOCK-006's rationale | "Due some hours later" holds for the slow counter the battery lists (11.6 hours) and overstates for the three counters the pages name: 8.9 s, 172 s and 71.6 minutes. |
| 38 | `play.h:154` | A call with no queue, `sources_of<>`, compiles with four warnings of an unused parameter under GCC's `-Wall -Wextra`, an error under a consumer's `-Werror`. The call itself works. |
| 39 | CAT-PLAY-001 | `play` refuses at compile time one mixed call that `process` checks at run time: a span of fixed extent in and a `std::array` out. Stricter and earlier, and not "as the chain's process takes them" to the letter. |
| 40 | CAT-MIDI-010 | The rationale cites D.3.3 for a change of kind dropping the half-gathered number. D.3.3 says the translation "shall hold the latest values" for CC 98 to 101. The design's section 10 lists the narrowing; the requirement does not say it is narrower. |
| 41 | CAT-MIDI-007, `midi.h`, `src/midi.cpp` | None names the version of M2-104-UM. Version 1.1.1's D.3.1 gives a Note On of velocity 0 a Note Off of velocity 0x0000 and 1.1.2's gives 0x8000, which the library rightly follows. The design says 1.1.1 "is no longer served"; it was served on 2026-12-23. |
| 42 | `capi/catenae_c_definitions.h:790` | `_late` read inside the handler does not yet count the call's own late packets, where a C++ handler's `sources::late` does. |
| 43 | the `Q` row | A row used before `_init` returns 13, `CATENAE_C_CALL_ABOVE_LATENCY`, for a call of 64 frames, since the latency reads 0: the status misnames the mistake. |
| 44 | the bridge, the notebook, the guide | `Played` inherits `Chain.process`, which runs every call at a reading of 0. The clock's spec passes through `c_uint32`, which truncates without a word. A `_push` of a type 2 packet that is no channel voice message returns 0 and queues nothing, which the row's pages do not say. The notebook's table names four Note Ons of velocity 0 "Note On" where the example and the page print "Note Off". The notebook's prose says a fiftieth of a cent and its assertion bounds 0.05. The page lists a carrier at 110.00 Hz that the example does not print. Two reviewers. |
| 45 | `docs/contracts/glossary.md` | The pages use *latency* for the clock's, a second sense with no row telling it from a stage's, and italicise *sources* with no row. |
| 46 | `tests/bare_metal/uart.cpp` | The file cites no requirement, though it alone runs a producer that interrupts the audio side on one core. |
| 47 | `tests/bare_metal/uart.cpp:338` | `s_overruns == 0` cannot fail under QEMU, whose model of the UART holds a byte back until the data register is read. |
| 48 | `bench/icount/midi_main.cpp:12`, `:173` | Two comments say what the workload does not do: the buffer's first frame is 0 and not 64,000, and the mixed stream's clock bytes each follow a complete message. |
| 49 | `guide/src/midi_voice.md:94` | "The counter a hardware timer; `tests/bare_metal/uart.cpp` is such a driver". Its counter is a variable the main loop advances (finding 7). |
| 50 | `queue.h:76`, `midi.h:143` | Two more mutants pass at corners nothing uses: the full test made on the low 16 bits of the counts, since no queue of 65,536 is ever filled, and the constructor keeping a group above 15 unmasked, which only `design().group` shows. |
| 51 | `bench/README.md` | "Each `play` row's checksum is its split's on every key" is true of the recorded run and of the host today. No gate keeps it so; the battery's own comparison of `play` with a split by hand does. |
| 52 | `tests/bare_metal/uart.cpp:205` | `catenae_midi_uart_small` cannot tell which packet a full queue drops: a queue that overwrites its newest item with the arriving one passes it on all four boards. The host's battery fails four tests on that mutant. One condition more in the image, that its first four packets are the stream's first four, would catch it under a real interrupt. |

## What held

- **The queue.** Its four orders by an exhaustive model of the two threads, and each, made weaker,
  reported by GCC 13's and Clang 18's thread sanitizers in the battery's own test. Its counts'
  wrap. A million items between two threads, whole and in order.
- **The clock.** Its conversion against floor arithmetic in 128-bit integers over 339 to 2,000
  ratios, at both wraps and at a reading exactly 2^31 from the start. Its seqlock by a model, each
  of its six orders shown needed. The same hash of stamps where `size_t` is 32 bits, on the M33
  and the M4, as on x86-64.
- **The parser and the translation.** 400,000 random streams, 24 million bytes, against a parser
  written from MIDI 1.0's rules by another hand, none differing. 5,505,024 channel voice
  messages through the translation, and 17 million RPN and NRPN cases.
  `min_center_max` equal to D.1.3's code over 5 million values at 2 bits and more, and to
  M2-115-U's tables. The address and undefined-behaviour sanitizers report nothing.
- **`play`.** 100,000 random scenarios at the boundary level and 25,000 at the audit level against
  an independent reference, over five chains, with controls and a key: the same bits, frames and
  late counts. Bit for bit a split by hand. Three threads under the thread sanitizer, clean. A
  handler setting designs and writing controls.
- **The C ABI.** The row bit for bit its chain through `play` over 20 random streams and 60,000
  calls. The right status on about 70 paths. 818 exports, as pinned. The row played from Python
  and from C.
- **The evidence.** The ratchet's twelve rows equal their baselines on the host and the artifacts'
  figures on the six keys. The notebook's printed numbers. The probe's ceilings as recorded. The
  amalgamation and waf carry the two sources. Each passage the design's section 8 rewords
  is as it words it. The repository's own checks pass, and the reviewers left the working tree as it was.
- **CI.** Green at `2c88668e`: the push's run 50870294564 and the nightly's 51056745802.

## Not checked

MSVC, Hexagon and arm64 hardware, except by reading CI. `scripts/notebooks.py check`, whose
environment is not in the container. The MIDI 1.0 Detailed Specification's own pages: the parser's
reference was written from the design's account of them and from M2-104-UM. The whole C ABI
battery at the audit level. The shared target on Windows and macOS. How often the torn-read test
could fail on CI's runners. The lead ran again what stands behind the seven major findings and
finding 31, and read the lines each minor finding and note cites; the lead did not run again the
reviewers' references, their exhaustive runs, their models, or the mutants behind findings 8 to 30
other than those named above.

## What is the maintainer's

Each choice is given with the lead's recommendation. None is acted on in this change.

| | Choice | Recommended |
|---|---|---|
| Q1 | **`play` and the chain's audit checks** (1). | `play` makes the chain's whole entry once, before it publishes the buffer: the chain offers its entry's checks as one function, `play` calls it for the whole call, a call of no frames among them, and the pieces then run trusted as far as the chain allows. M23's words then hold as decided. The other way keeps the code and narrows the words: the header and CAT-PLAY-002's rationale say that the chain's own audit checks are made in the first piece that reaches them. |
| Q2 | **A latency of 2^31 frames or more** (13). | `from_spec` refuses it with `invalid_argument`, and CAT-FRAME-CLOCK-001 says so. The other way is an assumption of use beside AOU-023. |
| Q3 | **`min_center_max` at one bit** (19). | M2-115-U's 3.3: one bit's 1 scales to all bits set, and CAT-MIDI-008 says so. The other way states D.1.3's precondition, 2 to 31 bits, in the header and the requirement. |
| Q4 | **One translation and several groups** (21). | An assumption of use: a translation's state is one group's, and a caller with several groups holds one for each. The C ABI's words say that the MIDI 1.0 packets given to `_push` are of one group. The other way gives the row, or the translation, a state for each of the sixteen groups. |
| Q5 | **A control over the output, from C** (24). | The two sentences say "at the boundary level", and the page says what the audit level adds. The other way is a status of its own, checked by every row that takes a control or a key, at both levels. |
| Q6 | **CAT-QUEUE-005's six messages** (28). | The requirement stands: the code gets a message for each of the six conditions and a compile-fail case for the two that have none. The other way rewords the requirement to four. |
| Q7 | **D69's row and M12** (29). | The row is reworded to 6.5's words: an item trivially copyable and trivially default constructible that holds no view. |
| Q8 | **The type of a stamp** (18). | `play` asserts that an item's `stamp` is a `std::uint32_t`, with a message, and CAT-PLAY-005 says so. The other way states it in words alone. |
| Q9 | **What `catenae_midi_uart` is to show** (7, 31). | The image's counter moves within a buffer, the log keeps each item's stamp, and the pass condition asks that every packet is handled at its stamp plus the latency or counted late, and that the voice sounded where a note opened it. Until then its header and CLAUDE.md say what it checks: the packets, their order, whole buffers, and none dropped. The design's 7.1 records the runners' counts beside the idle host's. The other way keeps the image as it is and rewords alone. |
| Q10 | **The audio side as the interrupt** (10). | A third bare-metal image with the audio side in SysTick's handler and the main loop stamping, run with `-accel tcg,one-insn-per-tb=on`, since without it the image cannot fail. The other way says in the requirement's rationale that the reader's second read on one core is held by argument and by the host's threads. |

The rest are corrections owed without a choice:

- a call of no frames with a late item and a stamp after it, in the battery (2);
- the audit level's overlap at `play`'s entry, by a death test of the whole-call case (3);
- the parser's cases for each surviving mutant (4), the translation's and the scaling's, with
  expected values from D.1.3's code and M2-115-U's tables (5);
- a C ABI test that drops packets and applies one late (6), one that initialises a row twice (22),
  one for each of the row's status paths (23), and a C handler that writes a control (27);
- the clock's tests: the orders said to be held by argument and the model where no leg can fail
  for them, the second load's order stated (8); the torn-read test asserting that stamps were
  taken while a buffer was published, and its count against the design's (9); the reading at
  exactly 2^31 and the multiplier (15);
- `play`'s five unpinned promises (16) and its compile-fail cases (17);
- the words: the late causes on the contract page and in a requirement of `play` (11), a stall
  and `end`'s missed frames (12), the card's Behind row (14), a spliced SysEx (20), the bridge's
  two faults (25, 26), the probe's callback (30);
- the notes (32 to 52).

## What this does to the plan

D69's four pull requests stand, and nothing built is reopened. No output changes at the shipping
level by any correction above. What changes a contract waits for its choice: Q1 (the chain offers
its entry), Q2 (`from_spec`'s refusals), Q3 (the scaling's domain), Q6 and Q8 (two refusals at
compile time). Each changes a requirement and is small, and each is better made before C9's
freeze than after it. The tests of findings 2 to 6 need no choice and change no library file. The
guide's page is reworded by an agent as D53 asks, where findings 11, 12 and 49 reach it.
