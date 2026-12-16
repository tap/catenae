<!-- Copyright 2026 Timothy Place -->

# Audit of the MIDI queue's design

2026-12-16. The design of the MIDI queue, `docs/design/midi.md`, was filled in today over a
throwaway sketch, and the maintainer answered its questions (its M1 to M21). By the method of the
earlier design audits it is audited before he decides it. This is that audit, of the document and
its sketch `docs/sketches/midi/` at `7fb7268`. Five independent reviewers each read it through
one lens:

- the concurrency and the C++;
- MIDI and the numerics;
- the sketch tried against the design's words;
- conformance with the library, the plan, the answers and the sources;
- the evidence and the counts.

Each reviewer was told that the sketch and its checks were the author's, and proved little by
agreeing with the author. Each had to verify a claim before reporting it. The lead wrote the
design. The lead then re-ran what stands behind every major finding with programs of the lead's
own under `docs/sketches/midi/audit/`: `lead_check.cpp` with its `CMakeLists.txt`,
`play_cost.py` and `torn.cpp`. A line quoted below as *lead:* is that program's output, and its
case is named. The reviewers' programs were under the session's scratch directory and do not
survive it.

| Written | The command |
|---|---|
| *lead (`boundary_control`)*, (`boundary_frames`), (`process_control`), (`stereo_key`), (`wrap`), (`backwards`), (`fine`), (`held`), (`twice`) | `cmake -S docs/sketches/midi/audit -B build-midi-audit -DMIDI_CATENAE_ROOT=$PWD -DCMAKE_BUILD_TYPE=Release && cmake --build build-midi-audit`, then `build-midi-audit/lead_check boundary_control` and so on |
| *lead (`torn`)* | `build-midi-audit/torn` and `build-midi-audit/torn_first_form`, from the same build |
| *lead (`play_cost`)* | `python3 docs/sketches/midi/audit/play_cost.py` |

Nothing of the design is built, so nothing here is a defect of the library. Every finding is of
the design or its sketch. The document is not revised in this change. The choices in the last
section are the maintainer's, and the document is revised by them.

## Result

The audit found 50 things. The queue, the clock's arithmetic, the parser and the translation held where they were tried
hardest:

- **The queue** was model-checked against a double-ended queue with drops, at capacities 1, 2, 16
  and 64, starting near the counts' wrap, with no mismatch.
- **The clock's conversion** was proved exact over all 2^32 readings at twelve ratios, from 3125 / 6 to
  ratios near 1 with a numerator near 2^32. It held over 300 random ratios at two million readings each,
  and over 4,000,000 stamps of 20,000 designs against floor arithmetic in 128-bit integers. None was
  wrong.
- **The clock's seqlock** of two slots is correct by the memory model as 4.2 argues it.
- **The parser and the translation** were run over 3,000 random streams of about 400 bytes against a
  reference written from MIDI 1.0's rules and the design's words, with no stream differing.
  `scale_up` is D.1.3's code for every input.
- **The helper** was run over 300 random scenarios of two queues against a reference cut only at
  the events' frames: latencies 1 to 100, calls of 0 frames to three buffers, frames across 2^32,
  late pushes, and a handler setting designs and writing a control. It wrote the same bits, handed
  the same frames and counted the same packets late.
- **The evidence.** Every count on the four keys reproduced to the instruction from a clean build.
  Every number `host_check`, `measure` and `uart.sh` print reproduced. QEMU 8.2.2's swapped lines
  were confirmed in its source and by running each board with one line alone ("What held",
  below).

What does not stand is in four places.

**The helper's entry.** `play` is a new place where a caller's buffers enter, and it checks none
of them. It cuts each control by frames and hands the chain pieces whose lengths agree by
construction. So a short control reads past its buffer where `process` stops with code 10, a long
one is accepted, and a stereo key is cut as if it were mono, which stops at code 11. Two of its
assumptions about the clock fail too:

- the count of buffers published wraps to the value that means none yet;
- a call that begins late makes later stamps fall below earlier ones, and the helper then hands
  the handler a frame it has already run, without counting the packet late.

**The 14-bit parameters.** A CC 38 alone, the fine adjustment MIDI 1.0's p. 12 allows after a
number's first value, is lost. A CC 6 not followed by a CC 38 is held until the next message,
without bound, and the design does not state it.

**What the evidence was read as.** Section 6.7 adds a cost per call to a cost per packet that
already contains it. Sections 4.2 and 13 say no test reaches the clock's torn read, and one does
in every run.

**The rule and the words.** The frame clock is a fourth place where two threads meet, beside the
junction, the mailbox and the queue. The design's rule names three, and its rewording leaves out
the plan's and the guide's sentences that the queue makes false. D61's rows are said to be
carried unchanged and are reworded. And M18 refuses the oscillator example's voice at twice the
rate, which S72 asked this document to place.

| Severity | Count | Meaning |
|---|---:|---|
| major | 12 | a claim that does not hold, a promise the design cannot keep, a contract it contradicts, or a settled answer it departs from |
| minor | 24 | a real point with a small fix or a narrow reach |
| note | 14 | recorded so the record is whole |

No finding of the mechanism contradicts any of M1 to M21. Three have their grounds changed:

- M2, whose "one writer on each side" does not describe a clock with any number of readers (9);
- M18, whose refusal reaches the oscillator example's voice at twice the rate (12);
- M20, whose bank stays current where MIDI 1.0's p. 12 also resets its LSB at a new MSB (20).

Eight choices are the maintainer's (the last section).

## Major

### The concurrency and the C++

**1. The helper checks none of the caller's buffers.** D27: a boundary check "exists only where
the caller's buffers enter ... is written once from the traits, and is on in every build". 6.1:
"The controls, and a key where the chain takes one, are the chain's own call's (D61, D65), cut with
the audio". The sketch's `detail::piece` cuts each control by `subspan(at, n)`. The span checks
that only at the audit level. The chain then checks each piece's n values against n frames,
which always holds. The frames are `in.size() / in_ch`, so an input that is not a whole number of
frames loses its last values where `process` stops with code 1. The output is still checked,
since each piece's remaining span is. Three reviewers found it. One ran a short control under the
address sanitizer: "heap-buffer-overflow ... READ of size 4" in `svf<...>::run` (`svf.h:442`). And
6.1 says `play` "returns the frames written", where CAT-CHAIN-015 gives a fixed extent through a
frame-synchronous chain no return. A by-value `std::array` output is copied, so the caller's
buffer is not written.

*Lead (`boundary_control`):* "play over 128 input values and a control of 32 values returned 64
frames: no check".

*Lead (`boundary_frames`):* "play over 129 input values and a control of 64 values returned 64
frames: no check".

*Lead (`process_control`):* the same control through `process`, "check_failed: code 10".

Q10.

**2. A key of more than one channel is cut by frames alone.** The same `subspan(at, n)` serves a
key, whose view has K values a frame, so a stereo key's piece is half its length. Two reviewers
found it. A mono key gave the reference's bits in all of 200 scenarios.

*Lead (`stereo_key`):* `compressor<float, 2, detect::key<2>>` with the ducking example's design,
a packet at frame 10, "check_failed: code 11".

The fix follows from finding 1's: each view is cut by its own values a frame.

**3. The count of buffers published wraps to 0, which reads as "no buffer yet".** 4.1: "All zero
is no buffer published yet, and a stamp then is 0". The helper calls `begin` on every call,
zero-length calls among them, so after 2^32 calls every stamp of that buffer is 0. That is 66.3
days at 64 frames and 48 kHz, and 8.3 days at 16 frames and 96 kHz. With calls of one size the
next frame wraps near 0 too, and the stamp is wrong by about a buffer. With calls of varied sizes
a packet's frame can be about 2^31 ahead. It then holds its queue's front for some ten hours, and
every packet behind it is dropped once the queue is full. Two reviewers found it. One printed
"call 1: published 0, stamp 0 ... after 1000 buffers: 1 handled, 991 dropped, 0 late".

*Lead (`wrap`):* "after 2^32 buffers: published 0, the buffer's first frame 12345640, a reading 10
frames in stamped 00000000".

The count is to skip 0. It goes from 2^32 - 1 to 2, so the slots still alternate. The battery
carries the wrap.

**4. A stamp can fall below the one before it, and the helper then runs a packet at a frame it
has passed, uncounted.** 4.5: "a call that begins late by d ticks moves every stamp of that buffer
d ticks early". So a packet stamped after a late call began can carry an earlier frame than one
stamped just before it. In the helper, the first packet splits the call at `done`, and the second
has its frame `at < done`. The test `if (at > done)` skips the run and the handler is told `at`,
a frame the chain has already written. 6.2: "one whose frame has passed is applied at frame 0
and counted late". A handler writing a control from its frame on writes values the chain has
consumed. Two reviewers found it. In one's threads, 148,236 of 449,603 consecutive stamps fell.
The other's real clock, with buffer 2 begun 56 frames late, printed "stamps in the queue, in
order: 163 then 129", "packet 3 handed frame 1", "late counted: 0".

*Lead (`backwards`):* "stamps: tick 140 -> 70, tick 150 -> 65", "handler at frame 6", "handler at
frame 1", "late 0".

The helper takes the larger of a packet's frame and the frame it has reached, and counts the
packet late where its frame was smaller. The same fault appears where a call is longer than the
clock's `latency_frames`. 4.1 says `latency_frames` is "the largest call's frames", and nothing
checks it. Q11.

### MIDI and the numerics

**5. A CC 38 alone, a fine adjustment, is lost.** 5.2: "A message is sent on a CC 38 (its value
the LSB), on a later CC 6, or on a CC 98 to 101 that starts a new number". The sketch clears the
held CC 6 when it sends, so a later CC 38 has no MSB and sends nothing. MIDI 1.0's p. 12: "If only
the LSB needs to be changed, ... subsequent fine adjustments only require the transmission of the
LSB". M2-104-UM's D.3.3 holds the latest CC 6 for the CC 38 that follows. One reviewer found it.

*Lead (`fine`):* "RPN 0 0, CC 6 = 2, CC 38 = 0, then CC 38 = 50 alone: 40200000 04000000, 1
packets".

A CC 6 stays valid until the parameter's number changes (p. 17's rule 6 clears it then). That is
a correction against the two documents, with no choice.

**6. A CC 6 with no CC 38 is held without bound, and the design does not say so.** By 5.2 a CC 6
is sent only on the next CC 6, a CC 38 or a new number. So a data slider moved by CC 6 alone
sends each value one message late, and its last value never. An RPN 0 0 with CC 6 = 24 and then
a program change never sends its range. D.3.3 allows the hold and warns of it. 2.1 defers "a
timeout on a held CC 6 (5.2)". But 5.2 says nothing of the hold's consequence, section 13 does
not list it, and no card's Limit states it. One reviewer found it.

*Lead (`held`):* "NRPN 1 8, CC 6 = 10, 20, 30, no CC 38: 40300108 14000000, 40300108 28000000, 2
packets", so 30 is never sent.

Q12.

### The evidence

**7. Section 6.7 adds two costs that overlap.** 6.7: "the helper adds 160 a call and 55 to 96 a
packet on the M4F beside it". 160 is `voice_play0` less `voice`: the helper with no packet,
against an unsplit `process`. The figures a packet are `(play_n_noop - split_n_noop) / n`. Each
is the helper's whole excess over the hand split divided by n, so each already holds the helper's
work a call. One reviewer found it. A `process` over spans of dynamic extent counts the unsplit
voice's 4,786 and 4,974, so the 160 is genuine; it is not to be added. "The helper is the same on
every core within the tables" does not hold either: on the M55 the marginal cost is 96 a packet
from 1 to 4 and 33.6 from 4 to 16.

*Lead (`play_cost`):*
- "1 packets: excess measured 96.0, the design's figures added 256.0 (160 + 1 x 96.0)";
- "16 packets: excess measured 887.0, the design's figures added 1047.0 (160 + 16 x 55.4)";
- "fit: 44 a call + 52.7 a packet" on the M4F, "69 a call + 44.7 a packet" on the M33;
- on the M55 "1 packets: excess measured -113.0" and "marginal 1 to 4 96.0, 4 to 16 33.6".

The table's rows stand; the sentence and the derived rows "each packet" are said again as a cost
a call and a cost a packet over the hand split.

**8. A test reaches the clock's torn read in every run.** 4.2: "Neither test caught it: the
window is a producer stalled across a whole buffer between two reads, which `queue_threads` does
not reach". 13: "The thread test does not reach the clock's torn read (4.2); its correctness is
the argument's". The window needs no stall: it needs a buffer published faster than the
producer's three reads. A loop of buffers against a loop of stamps reaches it. Three reviewers
found it, two with programs of their own. One printed 1,266, 10,576, 17,430 and 533 wrong stamps
in 200 million with the first form put back, and 0 with the shipping form.

*Lead (`torn`):* over the sketch's header "stamps 100000000, buffers 66275482, wrong 0" in each
of three runs. Over the first form "wrong 1654", "wrong 406", "wrong 2929".

The library's battery carries such a test, which fails on the first form, under the thread
sanitizer and on the arm64 leg. 4.2's account of the window is said again.

### Conformance

**9. The frame clock is a fourth meeting place, and nothing says how it meets the rule.** Section
8's rule: "two threads meet only through a junction, a mailbox, or a queue (M10)". The clock's
state is written by the audio side and read by every producer (4.2), so two threads meet in it.
M2: "Its shared words are plain 32-bit words with one writer on each side, as a junction's are
(D19)". The producer writes none of them, and several producers, one per queue (M4), read one
clock. D44's mailbox and the junction never wait. A producer's `stamp` reads again while the
audio side publishes, so it is lock-free and not wait-free. Neither the rule, D19 nor D44 says
so. `PLAN.md` section 8 asks each junction and the mailbox for "a requirement that states its
memory orders and the argument for them". 2.3 gives the clock a requirements document and no such
requirement. One reviewer found it. *Lead:* by reading, section 8 and M2 against 4.2. Q9.

**10. Section 8 leaves out sentences the queue makes false, and gives no words.** It rewords the
charter, D19 with D44, AOU-001, `control.md` 4.4, `PLAN.md` 6 and 7.5, and D61's sentence. Each
of these is left out:

- `CLAUDE.md` 780: "Two threads meet only through a junction or a mailbox, one thread per side
  (D19, D44)".
- The guide's Threads and clocks, line 82: "Two threads meet in two places only". A Fable agent
  rewords it (D53).
- `README.md` 10, the library's list: "... the *mailboxes* that carry a value between threads".
- `PLAN.md` 6.1's Cores, 709: "A junction and a mailbox need lock-free 32-bit atomic operations".
- `PLAN.md` 780's assumptions of use: "A junction and a mailbox each assume one thread per side".
- `PLAN.md` 7.3, 925 to 933: every junction and the mailbox under the thread sanitizer, on arm64,
  and in the bare-metal interrupt test.
- `PLAN.md` 8, 1032 and 1050: the register's "one thread per side of a junction or a mailbox",
  and the memory orders' requirement.
- `PLAN.md` 11.2's rule 6 and 11.3's chapter table at 1670, "Junctions and mailboxes".
- D45 and `docs/contracts/c_abi.md` with `requirements/c_abi.sdoc`, which list the C ABI's kinds
  of row. 7.5's ninth kind is named in section 8 and these are not.
- S42 names D43 with the charter's two lines. Section 8 does not say whether D43 bears on the
  queue.

`key.md`'s section 8, the form this follows, gives each passage's old words, its new words and
the pull request that changes them. Section 8 here gives a summary of each. One reviewer found
it. *Lead:* `grep -n` finds each sentence at the line given.

**11. D61's rows are said to be "carried here unchanged", and two are reworded.** Section 1: "By
D61, and carried here unchanged". `control.md`'s S11 says packets "enter the same queue". Here
they "enter the same kind of queue", which M4 and M12 need, and the transport's parenthesis is
gone. S23's "from the UART" and "32-bit values that a q31 control takes without loss" are gone,
and its "(Q10)" is "by M2-104-UM's Appendix D.3". And the opening's "where it and `control.md`
disagree, that document is right" would let S11's "the same queue" override M4 and M12. One
reviewer found it. *Lead:* by reading, section 1 against `control.md` lines 75 and 87. Q14.

**12. S72 asked this document what it does to a voice behind a rate change, and M18 refuses the
library's own.** S72: "The MIDI part's document says what that does to a voice so placed". 6.5
says the example's voice is all of ratio 1 and stops there. `examples/voice.h`'s `twice` and
`twice_iir`, the oscillator at twice the rate taken down by `down2` and `iir_down2`, are the
guide's voice with fewer aliases. They take their input in groups of 2, so M18 refuses them. A
chain M18 admits with a stage of shortfall or another ratio ahead, such as `steady` or a
resampler of input group 1, is the case S72 states as a Limit, and the design gives it no figure.
One reviewer found it.

*Lead (`twice`):* "example::twice input_group 2, example::twice_iir input_group 2, the voice 1".

Q13.

## Minor

| | Where | Finding |
|---|---|---|
| 13 | 6.1, CAT-CHAIN-019 | **The helper takes spans alone.** A `std::vector` input, or a planar chain's channels in a `std::array` of containers, does not compile: "no matching function for call to 'as_dynamic(std::array<span<float>,2>&)'". The chain's entry takes both. Two reviewers. Q10. |
| 14 | 6.1, 7.3 | **A handler that pushes to or pops the queue it is called from corrupts it.** The helper holds the front it read. The contract says only what a handler may do ("set a design ... or write a control's values"), not that it leaves the queues alone. One reviewer, by a case of its own. |
| 15 | 4.2, AOU-001 | **"On one core ... the audio side cannot run while it reads" is one arrangement.** It holds where the producer interrupts the audio. Where the audio runs in a DMA interrupt of higher priority than the UART's, it can preempt a stamp. The sketch's reader loops and is right either way, but the sentence and AOU-001's rewording (section 8) cover only the first. One reviewer. |
| 16 | 3.6, 4.2 | **`queue_threads` is weaker than 3.6 says.** Under load it can pass without the threads overlapping. A reviewer saw "64 kept, 999936 dropped" in 2 of 20 runs, each printing ok. Under GCC 13's thread sanitizer it keeps 4,700 to 113,550 of the million. 3.6's "every item taken the next the producer kept" is checked as numbers rising strictly, and the kept and the dropped adding to a million. Two reviewers. The battery asserts that the threads overlapped. |
| 17 | 5.1, 5.2 | **`host_check` does not check "each rule".** Of 37 mutations of the sketch's header it misses 15. The parser: F9 sent, FE dropped, F1 taking two bytes, F6 not sent, F5 keeping running status, an F0 that ends a SysEx not starting one. The translation: Note Off's velocity lost, the bank forgotten after a program change (M20), the group dropped, a CC 38 alone sending once a number is whole, a change of kind keeping the half-gathered number. The helper: a packet due at the call's length taken as due. The clock: the correction removed (its stamps lie within 64 frames, where the multiply alone is exact to 3,335). And two concurrency faults: the reader's check removed, and the queue's release stores made relaxed. The thread sanitizer catches the relaxed stores in `queue_threads`. A reviewer's fuzzers catch the other 13. Its comment says "F4 and F5" and checks F4 alone. Two reviewers. |
| 18 | 4.6 | **4.6's causes of a late packet are not the ones there are.** It names a producer "held between the stamp and the push for longer than the latency", or "a call ... shorter than the one before by more than the slack". A reading two frames before a buffer begins, pushed after that call has looked at its queues, is late with a hold far below the latency: "stamp 61, due at frame 125 (buffer 1 is frames 64 to 127), late 1". With the latency the largest call, the second cause does not occur: over random calls of 0 to L frames, "packets 23358, late 0". Two reviewers. |
| 19 | 5.3, M19 | **5.3 overstates where the two scalings differ.** M2-104-UM's 7.4.7.1 makes RPN 0's least significant 18 bits "undefined and shall be ignored", and RPN 2, 3, 4 and 6 read their top 7 bits only. So pitch bend range's two results differ in bits the receiver ignores. Where the difference is heard: RPN 0 1, fine tuning, 14 bits bipolar, its 0x3FFF FFFC0000 by zero extension and FFFFFFFF by Min-Center-Max; RPN 0 5 and 0 7; and RP-049's 3D 00 to 08, whose MSB is not 0 and whose LSB is within M19's 0 to 31. "From 64 semitones" is 64 semitones and 1 cent. One reviewer. M19 stands as worded; the card says where the difference is heard. |
| 20 | 5.2, M20 | **A bank's LSB survives a new MSB.** MIDI 1.0's p. 12: "When an MSB is received, the receiver should set its concept of the LSB to zero". "Bank 1/5, program 7; CC 0 = 2, program 8" carries 2/5, not 2/0. 5.2 uses p. 12 for RPN and NRPN and not here. One reviewer. A new CC 0 zeroes the held LSB, which keeps M20. |
| 21 | 3.2, 5.5 | **One byte can make two packets.** F0 01 F6 gives 30010100 and then 10F60000: the SysEx's end and the tune request. So 3.2's "a packet at least one byte" is beaten by one at a window's edge. The interrupt path's worst, 176 on the M4F, does not cover a byte that makes two. The `stamp` workload counts only a reading after the buffer's start, so the path behind it (4.3) is not counted. Three reviewers. |
| 22 | 4.3 | **"59 against 49" is an older sketch's.** 49 is in `c5dadfc`'s `counts_m4f.json`, whose `stamp` had the reader's first form too. With the correction alone removed from today's sketch, `stamp` counts 50, 57, 50 and 49, so the correction costs 9, 8, 8 and 8 (M4F, M4 in soft float, M33, M55), not 10. Two reviewers. |
| 23 | 4.1 | **`from_spec` accepts what it should refuse, and refuses a counter the design names.** A denominator of 0 is accepted, its multiplier 0. A latency of 0 is accepted, and every packet is then late. A numerator above the denominator is required, which refuses a 32.768 kHz RTC or a host's millisecond clock, against 4.4's "a host's monotonic clock in some unit". One reviewer. |
| 24 | 5.4 | **A group above 15 corrupts the message type.** A parser of group 16 sends 30903C40, a SysEx's type. The design does not refuse it. One reviewer. |
| 25 | 7.1, 13 | **The UART test exercises neither the queue's capacity nor 7.1's account.** An instrumented copy shows at most 4 packets in the queue, 375 interrupts, at most 4 bytes in one, and 61,495 to 85,249 buffers for 380 bytes. So QEMU does not hand bytes "as fast as they are read" (13), and "0 dropped" holds because 128 exceeds the stream's 92 packets. With a queue of 1, `uart.sh`'s 120 s limit stops QEMU before a line prints. Cut to 300,000 buffers it prints "84 packets of 92, 8 dropped ... FAIL". Clearing after the drain stalls at "102 bytes, 24 packets of 92", where 7.1 quotes 128, with no command. The handler never reads the overrun bit. One reviewer. |
| 26 | 3.2, 5.6, 6.1 | **`sources<Capacity, N>` takes one capacity for every queue.** 3.2: a queue fed by USB or a host "is sized by its source", and 5.6 and 6.4 merge it with a UART's. A queue of 32 and one of 128 cannot be merged. Two reviewers. Q16. |
| 27 | 6.2 | **"Falls before the call's last frame" is one frame short.** The code takes a packet due at the last frame (`d < frames`). One reviewer. |
| 28 | glossary | **Words without a row, and two with two senses.** *Queue*, *frame clock*, *packet*, *stamp* and *late* need rows. *Group* is a packet's MIDI group (5.4) beside the chain's *input group* (M18). *Handler* is the helper's callback beside the check handler. M18's "in groups of frames" is the segmented stage's sense. Rule 6 of `PLAN.md` 11.2 asks a row for each. One reviewer. |
| 29 | assumptions | **What the integrator must hold is not registered.** Readings within 2^31 ticks of the latest buffer's start (4.4). The interrupt's 320 µs (5.5). A latency of at least the largest call (4.1). A C handler's limits (7.3). And AOU-010, "A setter is called between calls, never during one": the handler sets designs inside `play`'s call, between the chain's. One reviewer. |
| 30 | 10 | **Section 10 leaves out what the draft decides.** The queue a configuration and a state where the mailbox is an object, with no reset. `from_spec`'s refusals. The latency in the clock's design. A SysEx's last packet held. The C handler's signature and the ninth kind's functions. M8 read as stamp plus latency. And it calls F4 and F5's clearing and F9 and FD's dropping the draft's, where they are MIDI 1.0's own (A-2's rule 3, p. 6). Two reviewers. |
| 31 | D4 | **The parser, the translation and the clock are not templates.** By D4 they are compiled once into `catenae`, and the interrupt's counts of 5.5, made with all of it inline, are taken again across the call. One reviewer. |
| 32 | 11 | **The second pull request's UART test runs the voice by `play`, which is the third's.** 7.1: "the main loop runs the voice by `play` and logs each packet". One reviewer. Q15. |
| 33 | 4.1, CAT-STAGE-015, 017 | **The clock's `from_spec` takes no spec, and its designs have no setters.** `from_spec` takes three integers. CAT-STAGE-017 has every `from_spec()` take a spec, and CAT-STAGE-015 gives a spec and an aggregate design their `with_` setters. The parser's design has neither either. One reviewer. |
| 34 | 2.2, 7.1 | **A quote and a commit.** "Inserted anywhere ... even between bytes of a message" is cited to p. 30 and joins words of two pages. QEMU's commit 5a558be9 is given without a source. One reviewer. |
| 35 | 6.6, M16 | **M16's q31 words meet a `float` voice.** The example's voice is `float`. Its handler takes a controller to q31 by M16 and must then convert, which 6.6 does not say. One reviewer. |
| 36 | 12 | **Section 12's second item is not a stop.** "The card states the limit and the work reports it" goes on. One reviewer. |

## Notes

| | Where | Note |
|---|---|---|
| 37 | 6.7 | "Here 284 to 372": 284 is the split at 4 a call, which `table.py` prints and the design's table leaves out. `control.md`'s 381 is `gain \| svf \| gain` split at 17 and 47, another chain. The rows "a gain set" cost the gain's ramp, 408, 823 and 142 more than the rows "nothing set" at 1, 4 and 16 packets on the M4F, and the design rightly gives them for their bits alone. |
| 38 | 6.1 | `sources`' late count is a plain word. Read from another thread it is a race; the C ABI's function reads it on the audio thread. |
| 39 | 6.4 | Late packets from two queues are applied in the queues' order, all at frame 0, not by stamp. |
| 40 | 6.2 | A call of no frames publishes a buffer and applies late packets at frame 0. |
| 41 | 3.1 | On MSVC the library's atomic loads are read-modify-writes, so a queue's or a clock's state is never in ROM. It is in `.bss` as designed. |
| 42 | 5.1 | System Reset (FF) leaves the parser's and the translation's state. MIDI 1.0's p. 33 asks a receiver to clear running status and reset its controllers; A-2's rule 4 has real-time leave running status. |
| 43 | 5.2 | CC 88 passes through, which M2-104-UM 7.4.6 does not list among the controllers a receiver ignores. A stray F7 clears running status as system common does (p. 26), which 5.1 does not say. |
| 44 | 5.5 | MIDI's 31.25 kbaud is to ±1%: a byte as short as 316.8 µs. No entry of 5.5 changes. |
| 45 | 7.1, M21 | The sketch installs the second line on the AN386 too (line 1), which M21 does not name. It is harmless: one line alone works there. |
| 46 | 2.2, 3.6 | Lamport's PUT waits while the ring is full, and the queue drops instead. The argument of 3.6 holds for the branch that drops, which writes no slot. |
| 47 | 6.3 | The helper's refusal of M18 prints alone for a chain ending in `down2`. |
| 48 | 4.2 | A reviewer's `queue_threads` with the first form failed 11 of 11 runs under GCC 13's thread sanitizer at -O1, and 1 of 15 without it. The lead's 20 runs at -O1 under the sanitizer, 15 idle and 5 under load, all passed. Recorded, and not relied on: finding 8 rests on `torn`. |
| 49 | 5.2 | The translation held against the documents' numbers by hand: 0x2001 to 0x80040020, 87 to 0xAEBA. |
| 50 | 7.1 | Each board with one line alone: the AN505 works on line 33 alone, the AN547 on line 34 alone, the AN386 on line 0 alone. With the receive line alone the M33 and M55 stop with a HardFault. |

## What held

- **The queue.** Model-checked against a double-ended queue with drops, at capacities 1, 2, 16 and
  64, from near the counts' wrap, with no mismatch. Its orders under the memory model. Its
  refusals of a capacity that is not a power of two. The library's atomic operations at every
  standard.
- **The clock.** Exact over all 2^32 readings at twelve ratios, with extremes. Exact over 300 random
  ratios of two million readings and 4,000,000 stamps of 20,000 designs, against floor arithmetic in
  128-bit integers. Readings up to 2^31 behind the buffer's start, and both wraps. The seqlock's
  current form correct by the memory model, with 2.8 rereads on average at a long stall. The
  thread sanitizer reports nothing.
- **The parser and the translation.** 3,000 random streams of about 400 bytes against a reference
  from MIDI 1.0's rules and the design's words, with none differing. Every system message, the four SysEx forms,
  220 program changes with a bank, 103 RPNs and NRPNs (19 zero-extended), and every channel voice
  message among them. `scale_up` is D.1.3's code over every input, and the tables of M2-115-U's
  3.3.3. The layouts are M2-104-UM's figures. No controller of 7.4.6's list is sent.
- **The helper.** 300 random scenarios over two chains against a reference cut at the events'
  frames, with the same bits, frames and late count. A mono key over 200. Calls of a fixed extent viewed as
  dynamic. M18's refusal alone. The frames returned are the frames written.
- **The counts.** All 20 workloads on the four keys from a clean build, mean, worst, checksum
  and `.text`, as committed. `table.py` printing the same and ending "True". Every figure of 5.5's
  and 6.7's tables. The soft-float key within 7 of the others on the producer's side. The noop
  rows' checksums equal to the unsplit voice's, so the split is bit for bit.
- **The other numbers.** `host_check` 34 of 34. `measure`'s reach, bytes and sizes. The
  arithmetic of 3.2, 4.4, 4.5 and 5.5 (4.47 s, 35.8 minutes, 46 frames, 0.0064 frames, 8,000
  cycles). `uart.sh`'s "380 bytes, 92 packets of 92, 0 dropped, 0 late" on the four boards. 92 is
  23 packets a channel, four times. The README's commands as written.
- **The record and the sources.** M1 to M21 as recorded. No breach of D2, D21, D22 or D33, and no
  "block". QEMU v8.2.2's `mps2-tz.c` swapping the two lines (its lines 450 and 451). DDI 0479's
  registers. MIDI 1.0's and M2-104-UM's pages as cited. M2-115-U's 4.1. Lamport's Fig. 6 and his
  3.1.

## Not checked

MSVC and AppleClang for anything. Hexagon, whose toolchain is not in the container. Hardware, and
MIDI at its rate. USB MIDI 2.0 and a network session. The lead did not run again the numerics
reviewer's exhaustive proof of the clock, the sketch reviewer's fuzzers and mutations (17), its
UART variants (25), or the minor findings and notes except 48. The lead read section 8's
sentences (10) and D61's rows (11) and checked each at its line.

## What is the maintainer's

Each choice is given with the lead's recommendation. None is acted on in this change. They are
numbered after the outline's questions, Q1 to Q8; the draft's own questions were 9.1 to 9.4.
The maintainer took all eight as recommended the same day; the design records them as M22 to M29.

| | Choice | Recommended |
|---|---|---|
| Q9 | **Where the frame clock stands to the rule** (9). | A section of `docs/contracts/queue.md`, the queue's companion. The rule reads: "Two threads meet only through a junction, a mailbox, or a queue and its frame clock". M2's words are said again: the audio side alone writes the clock, and any number of producers read it. The clock's `stamp` is lock-free and not wait-free: it reads again only while the audio side publishes, and on one core where the producer interrupts the audio it reads once. Its requirement states its orders and their argument, as `PLAN.md` 8 asks. The other way is a fourth primitive with a page of its own and a fourth name in every sentence of finding 10. |
| Q10 | **What the helper takes, checks and returns** (1, 13). | What `process` takes, checks and returns. The arguments are the chain's own entry's: containers and planar channels (CAT-CHAIN-019), and a fixed extent checked at compile time. The checks run once at the helper's entry over the whole call, with the chain's own codes (1, 10, 11, the output's room) and the audit level's overlaps, before any piece is cut. Each view is then cut by its own values a frame (2). The return is `process`'s with the same arguments, none for a fixed extent through a frame-synchronous chain (CAT-CHAIN-015). The other way keeps spans alone and states the helper's own checks and return on its card. |
| Q11 | **A call longer than the clock's latency** (4). | A boundary check with a code of its own, one comparison at the helper's entry, since the caller states the latency in the clock's design and the helper is where the call enters. The other way is an assumption of use, with the packets then handed at frame 0 and counted late. |
| Q12 | **A CC 6 with no CC 38** (6). | Held, as D.3.3 allows, and stated: the card's Limit says a value sent by CC 6 alone goes out with the next CC 6, CC 38 or new number, and a timeout stays later (2.1). With finding 5's correction a CC 6 stays valid until the number changes. The other way sends at once on CC 6 with an LSB of 0, and again on a CC 38. A 14-bit pair then makes two messages, the first a coarse value for an instant. |
| Q13 | **The voice at twice the rate, and S72** (12). | M18 stands, and the design says so where S72 asked: a chain of input group above 1 is not played by the helper. The guide's voice at twice the rate is given its packets at a buffer's start, or a multiple of 2 frames, by a caller that splits by hand. For a chain M18 admits with a stage of shortfall or another ratio ahead, the card's Limit states the most a packet moves, measured on a resampler and on `steady`. The other way relaxes M18 to split at the nearest multiple of the input group, each packet early by up to the group less one frame, a Limit on the card. |
| Q14 | **D61's rows and which document is right** (11). | Section 1 quotes `control.md`'s rows word for word. The opening says that `control.md` is right on the contract it built (the control port, the call, the held form), and this decision on the queue, its producers and its type, where M4 and M12 amend S11's "the same queue". The other way keeps the summaries and drops "unchanged". |
| Q15 | **The UART test's pull request** (32). | The second pull request's test drains the queue on the main loop without the helper and compares the packets. The third adds the voice by `play` to it. The other way moves the bare-metal test to the third pull request whole. |
| Q16 | **The capacity of the helper's queues** (26). | A capacity each: `sources` takes the queues it merges as references of their own types, a UART's of 32 beside a host's of 128. The other way keeps one capacity, and a queue sized by its source is sized by the largest. |

The rest are corrections the design document owes without a choice:

- the count's wrap skipping 0 (3);
- the helper's falling stamps taken as late (4);
- a CC 6 valid until the number changes (5);
- 6.7's costs said as a call and a packet (7);
- the torn read's test in the battery, and 4.2's window said again (8);
- section 8 rewritten with every passage of finding 10, its old words, its new words and its
  pull request (10);
- the handler leaving the queues alone (14);
- the one-core sentence and AOU-001 (15);
- the thread test asserting overlap (16);
- the battery's cases for each of the 15 mutations and the untested rules (17);
- 4.6's causes (18);
- 5.3's difference said where it is heard (19);
- a new MSB zeroing the bank's LSB (20);
- 3.2's bound, and the interrupt's two-packet path and the stamp's other path counted (21);
- the correction's cost (22);
- `from_spec`'s refusals, a counter slower than a frame (23), its spec and setters (33);
- the group's range (24);
- the UART test's account, a capacity it fills, and the overrun bit (25);
- 6.2's wording (27);
- the glossary's rows (28);
- the assumptions, AOU-010 among them (29);
- section 10 (30);
- D4's placement and the counts again (31);
- the quote and the commit (34);
- M16's conversion (35);
- section 12 (36);
- the notes (37 to 50).

## What this does to the plan

The pull requests of section 11 stand in their order, with Q15 deciding where the UART test goes.

- **The first, the queue,** cannot start until Q9 decides where the clock is written. The queue
  itself held.
- **The second, the clock, the parser and the translation,** needs these first: the count's wrap
  (3), the CC 6 correction (5), Q12, the bank's LSB (20), D4's placement (31), and the torn read's
  test (8).
- **The third, the helper,** waits for Q10, Q11, Q13 and Q16, and for the cuts of finding 2.
- **The fourth.** Section 8 is rewritten with every passage of finding 10 before the plan's words
  change in it.

Nothing here touches the key's work or the chain that holds the chain that makes its control.
