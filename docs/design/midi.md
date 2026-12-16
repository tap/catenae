<!-- Copyright 2026 Timothy Place -->

# The MIDI queue: its design

**An outline.** This is the shape of the design of the UART's MIDI queue. D61 left it to a design
and a decision of its own (`docs/design/control.md`, S3, S11, S22, S23, S42, S43 and S72, and its
section 8.2), and `PLAN.md` section 13 lists it among the deferred designs. What it carries is
MIDI from a UART and from any other source, in Universal MIDI Packets. It carries them from the
thread or interrupt that receives them to the thread that runs a chain, where each packet is
applied at an exact frame.

Section 1 is what the maintainer settled with the author on 2026-12-16, before anything was
written, beside what D61 had already settled: M1 to M9 before the outline, and M10 to M17, his
answers the same day to the eight questions it put. Sections 2 to 8 list what each will say once
filled in, and section 9 has no question open. He reads this outline before it is
filled in. Once filled in, it is audited as `control.md` and `key.md` were, and then he decides it
as one decision of `PLAN.md` section 1, numbered when it lands, a part of CC. Where this document
and `PLAN.md` disagree, `PLAN.md` is right.

Each number the filled document quotes will come from a throwaway sketch, `docs/sketches/midi/`,
and be quoted with the command that prints it. This outline quotes none.


## 1. What was settled

**By D61**, and carried here unchanged:

| | Settled |
|---|---|
| S3 | MIDI from a UART is part of the plan, a later part of CC. |
| S11 | The queue carries Universal MIDI Packets, MIDI 2.0's format (M2-104-UM). A UART carries MIDI 1.0's byte stream, so its parser turns those bytes into packets; USB MIDI 2.0, a network session or a host's own packets enter the same kind of queue. A packet is 32 to 128 bits, so a queue of fixed capacity holds any message, SysEx in 64-bit pieces. |
| S22, S43 | A packet is applied at its stamp and one buffer exactly, which splits the call: no jitter, and a buffer's latency. |
| S23 | A MIDI 1.0 message is translated into the MIDI 2.0 protocol on arrival, by M2-104-UM's Appendix D.3, so every stage reads one protocol. |
| S72 | That exactness holds for a stage with only frame-synchronous stages of ratio 1 ahead of it. Behind any other it is a Limit: the event is early by up to the shortfall ahead. This document says what that does to a voice so placed. |
| 8.2 | The queue is ordered, of a fixed capacity, and never waits. Until it is full it loses nothing; when it is full it drops the packet that arrives and counts it. |

**On 2026-12-16:**

| | Settled |
|---|---|
| M1 | The library gives four things: the queue; the UART's parser, from MIDI 1.0's bytes to packets; the translation into the MIDI 2.0 protocol; and one helper. The helper takes a chain's call and the queue, splits the call at each packet due in it, and calls the caller's handler between the pieces, cutting the controls and the key with the audio. What a packet does (retune an oscillator, set a design) is the handler's. This work adds no stage that reads MIDI and no mapping from a message to a control. |
| M2 | A packet's stamp comes from a frame clock the library gives. The audio side publishes each buffer's first frame and the time that buffer began, read from a counter the caller names (a cycle counter, a timer). The producer reads the same counter when a packet arrives, and the clock turns that reading into a frame. Its shared words are plain 32-bit words with one writer on each side, as a junction's are (D19). |
| M3 | This work receives only. Sending, from packets back to MIDI 1.0's bytes for a UART's transmitter, is deferred to a design of its own. |
| M4 | A queue has one producer and one consumer, as a mailbox has one poster and one taker (D44). Two sources are two queues, and the helper merges them by stamp. |
| M5 | The example is one monophonic voice: the oscillator's frequency from the note and pitch bend, through octaves; `svf`'s cutoff from a controller; and the level opened and closed by the handler setting a ramped `gain`'s design at Note On and Note Off. It needs no new stage. |
| M6 | On the bare-metal legs the battery feeds bytes through the MPS2 board's emulated CMSDK UART, its receive interrupt the producer, from a file through QEMU's character device, beside the timer interrupt's test (`tests/bare_metal/interrupt.cpp`). |
| M7 | In: packets, the MIDI 2.0 protocol's channel voice messages, SysEx 7 in 64-bit packets, and system real-time and common messages. Out: MIDI-CI (capability inquiry, profiles, property exchange) and UMP stream messages, which need a reply where this work only receives (M3). |
| M8 | A packet whose stamp has passed when the audio thread drains it is applied at the first frame of the buffer it is drained in, and counted as late, beside the count of packets dropped when full. The order of packets is kept. |
| M9 | The queue is a part of CC by a design document and a decision of its own, its pull requests listed in CC's row after the key's and before the chain that holds the chain that makes its control. |

**On 2026-12-16, the outline's questions:**

| | Settled |
|---|---|
| M10 | The queue is a third primitive beside the mailbox and the junction, with a contract page of its own, `docs/contracts/queue.md`: one producer, one consumer, every item kept in order until it is full. It joins no chains, so it is not a junction. D19 with D44 is reworded to name it (Q1). |
| M11 | A slot of the MIDI queue holds four words and a stamp, whatever the packet's size, and its capacity is counted in packets. A push is one slot, and no packet is cut by the ring's wrap (Q2). |
| M12 | The queue is general: `queue<T, Capacity>` of any trivially copyable `T`, the MIDI queue a use of it, a packet and its stamp. It answers `control.md` 4.4's event from another thread too (Q3). |
| M13 | The frame clock takes the counter's ticks to a frame from a ratio its design states, as integers (a CPU clock over a sample rate). It converts only the time since the latest buffer began, so a ratio's error moves a stamp little; that error is a Limit its card states (Q4). |
| M14 | The parser's design names the group its packets carry, the first by default, so two UARTs merged by the helper stay apart (Q5). |
| M15 | The helper refuses a chain of a fixed extent, whose count of frames is its type's: such a call does not compile, with a message of its own, since a packet at an exact frame needs a chain that takes any count of frames (Q6). |
| M16 | The example's handler takes a controller's 32 bits to a q31 control on [0, 1) by its top 31 bits, and pitch bend's to a signed q31 word on [-1, 1) by flipping its top bit, and the page states the rule. The library gives no mapping (M1, Q7). |
| M17 | The C ABI gains a ninth kind of row, a chain driven by a queue and a handler given as a C function, so the helper itself is reached from C, beside the queue's and the parser's functions. The notebook plays the example's voice from a stored byte stream through it (Q8). |


## 2. Scope and sources

**In.** The queue (section 3), the frame clock (section 4), the parser and the translation
(section 5), and the helper (section 6). What the plan says that this decision rewords
(section 8). And the harness's rows, an example, the C ABI's section, a notebook and a guide
page, as for every milestone (section 7).

**Later, each by a design of its own.** Sending (M3). A stage, or a generator, that reads MIDI
itself, and mappings from messages to controls (M1). An envelope generator, which the example
does without (M5). Polyphony and voice allocation.

**Out.** MIDI-CI and UMP stream messages (M7). A queue with more than one producer (M4). A
packet inside a call, which D61 keeps out: the helper splits the call instead.

**Sources.** Each is read before it is cited, and one that is not read is not cited. Read for
`control.md`:
- MIDI Association and AMEI, M2-104-UM, *Universal MIDI Packet (UMP) Format and MIDI 2.0
  Protocol*, version 1.1.1 (2023-07-19): the packet's sizes by message type (2.1.4), SysEx in
  64-bit packets (7.7), the jitter-reduction timestamps (7.2.2, 4.1.1), and Appendix D.3's
  translation.

To be read:
- MIDI Association, *MIDI 1.0 Detailed Specification*: the byte stream the parser reads (running
  status, real-time bytes inside a message, SysEx, undefined status bytes), which `control.md`
  names and did not read.
- MIDI Association, the MIDI 1.0 electrical specification: the UART's 31,250 baud, and so how
  many bytes can arrive in one buffer.
- Arm, *CMSDK APB UART* in the Cortex-M System Design Kit's technical reference manual: the
  registers the battery's driver reads (M6).
- QEMU's documentation of the MPS2 boards and their UART: how a file reaches the receive
  interrupt.
- L. Lamport, "Specifying Concurrent Program Modules", ACM TOPLAS 5(2), 1983: the queue of one
  producer and one consumer that needs no lock, the form the queue's correctness argument takes.


## 3. The queue

1. **What it is.** `queue<T, Capacity>`, a third primitive beside the mailbox and the junction
   (M10, M12), its contract page `docs/contracts/queue.md`. Its configuration, its state in
   `.bss` with no start-up code, and its two sides, each owned by one thread (M4). Its capacity,
   in the type, and what it must be (a power of two or any count).
2. **The MIDI queue.** A use of it: a slot of four words and a stamp (M11), capacity in packets,
   and the bytes it costs at the capacities the example and the battery use.
3. **An event from another thread.** `control.md` 4.4's case, a queue of a caller's own events,
   which the helper takes as it takes packets (M12).
4. **The producer's side.** What a push costs, that it never waits, and what it does when the
   queue is full: drops the arriving packet and counts it (8.2).
5. **The consumer's side.** Draining the packets due before a frame, in order, and the counts of
   packets dropped and late (M8), and how a caller reads and clears them.
6. **Its correctness.** The order of its reads and writes, as acquire and release on plain words
   (D19), and on a single core with the producer an interrupt (AOU-001's deployment). The
   thread sanitizer's battery, and the bare-metal one (M6).


## 4. The frame clock

1. **What the audio side publishes.** Each buffer's first frame and the counter's reading when
   it began, written so that a producer never reads one buffer's frame with another's time.
2. **What the producer reads.** The counter, on a packet's arrival, and the clock's conversion
   into a frame: from the latest buffer's start, by the ratio of ticks to a frame its design
   states as integers (M13), and how the division is done in an interrupt.
3. **The counter.** Its width and its wrap, and what the caller names (a cycle counter, a
   timer, a host's monotonic clock).
4. **The stamp's error.** How far a stamp can be from the frame the packet arrived in: the
   counter's resolution, a buffer that began late, and the stated ratio's error over one buffer
   (M13). Stated as a Limit and pinned by a test.
5. **Its latency.** One buffer exactly (S22): the frame a packet is applied at is its stamp plus
   the buffer's length, and so never before the buffer that holds it has begun.


## 5. The parser and the translation

1. **The byte stream.** MIDI 1.0's status and data bytes, running status, a real-time byte
   inside a message, a status byte that cuts a message short, undefined status bytes, and SysEx,
   cut into 64-bit packets of up to six bytes (M2-104-UM 7.7). Each as a state of the parser.
2. **The translation** (S23, Appendix D.3): a velocity from 7 bits to 16, a controller from 7 to
   32, pitch bend from 14 to 32, a Note On of velocity 0 as a Note Off, RPN and NRPN gathered
   from their four controllers into one message, the pair of controllers that make a 14-bit value
   not merged ("should not be merged"), and bank select held until a program change carries it.
   The scaling Appendix D.3 gives, measured against its own examples.
3. **The group.** The parser's design names the group its packets carry, the first by default
   (M14).
4. **Where it runs.** On arrival (S23), so in the producer, often an interrupt: what one byte
   costs there at its worst, counted on the Cortex-M keys.
5. **A source of packets.** USB MIDI 2.0, a network session or a host's own packets enter a
   queue of their own (M4), without the parser; whether a MIDI 1.0 protocol packet among them is
   translated as the UART's are.


## 6. The helper

1. **Its form.** What it takes: the chain, its state and workspace, the call's input, output,
   controls and key, one or more queues (M4), and the handler. What the handler receives: the
   packet and its frame, between the pieces of the call.
2. **What is due.** The packets whose frame falls in this call, a late one at the first frame
   (M8); those beyond it left in the queue for the next call.
3. **The split.** The call cut at each due packet's frame, the controls and the key cut with the
   audio, every piece a call of the chain; several packets at one frame, one split. A chain of a
   fixed extent is refused, with a message of its own (M15).
4. **Two queues.** Merged by stamp; at one frame, by a stated order.
5. **Where it is exact.** S72: behind a stage that bursts or changes rate, the event is early by
   up to the shortfall ahead. What that does to a voice so placed, measured.
6. **A controller's value.** The example's handler takes a controller's top 31 bits, a q31
   control on [0, 1), and pitch bend's 32 bits with the top one flipped, a signed q31 word on
   [-1, 1) (M16; `control.md`'s finding 64). What each keeps and loses of the value, stated.
7. **Its price.** Each split is 4.3's call; what a packet costs the audio thread, parsed and
   translated elsewhere, counted on the keys.


## 7. The harness, the C ABI and the pages

1. **The battery.** The parser over the MIDI 1.0 specification's cases, byte by byte; the
   translation against Appendix D.3's examples; the queue on the host with two threads under the
   thread sanitizer, and the frame clock with a simulated counter; the helper's split against the
   same packets applied by hand at the same frames, bit for bit; and on the bare-metal legs bytes
   through the emulated UART's receive interrupt (M6). In an image of its own.
2. **The ratchet and the probes.** The parser's cost a byte, the translation's a message, and the
   helper's a packet on the audio thread; a probe set and its link gate.
3. **The C ABI.** A ninth kind of row, a chain driven by a queue and a handler given as a C
   function (M17), with the queue's and the parser's functions; its status codes, and what a
   handler may and may not do.
4. **An example**, its notebook and the guide's page (D53): the voice of M5, played by a stored
   byte stream.


## 8. What this decision rewords

- `PLAN.md` section 2, the charter: its list gains the queue beside the mailboxes.
- D19 with D44 (two threads meet only through a junction or a mailbox), which `control.md` S42
  leaves to this decision: they meet through a queue too (M10).
- `control.md` 4.4, an event from another thread, which the general queue answers (M12).
- `PLAN.md` section 7.5, the C ABI's kinds of row, which gains a ninth (M17).
- AOU-001, the single-core deployment, where an interrupt is the producer.
- D61's sentence that the MIDI queue is left to a design and a decision of its own, and section
  13's entry for it.


## 9. Questions for the maintainer

None is open. The outline's eight, Q1 to Q8, are answered by M10 to M17. Writing the design out
will raise others, which are put here as they arise.
