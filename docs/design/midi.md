<!-- Copyright 2026 Timothy Place -->

# The MIDI queue: its design

**Status: decided on 2026-12-16 as D69, numbered when it lands. A draft of that day, filled in
over a sketch the same day, its four questions answered the same day (M18 to M21), audited the
same day (`docs/audits/2026-12-16-midi-design.md`, 50 findings, 12 major), and revised by the
audit's eight choices, M22 to M29, and by every finding
(`docs/audits/2026-12-16-midi-design-response.md` says what was done for each).** This is
the design of
the queue that carries MIDI from a UART, and from any other source, in Universal MIDI Packets. It
carries them from the thread or interrupt that receives them to the thread that runs a chain,
where each packet is applied at an exact frame. D61 left it to a design and a decision of its own
(`docs/design/control.md`, S3, S11, S22, S23, S42, S43 and S72, and its section 8.2), and `PLAN.md`
section 13 lists it among the deferred designs.

Section 1 is what the maintainer settled with the author on 2026-12-16: M1 to M9 before anything
was written, M10 to M17, his answers the same day to the eight questions the outline put, and M18
to M21, his answers to the four that filling it in raised, and M22 to M29, his choices of the
audit's record (`docs/audits/2026-12-16-midi-design.md`).
Sections 2 to 8 are the design, each choice he made marked with its row, as (M6). Section 9 puts
the questions that filling it in raised, section 10 says what the draft decides that no answer
covers, and sections 11 to 13 the pull requests, what would stop the work, and what this design
has not done. With section 9 answered and the audit's choices made, he decided it the same day as
one decision of `PLAN.md` section 1, D69, numbered when it lands, a part of CC. Where this document and `PLAN.md`
disagree, `PLAN.md` is right. Where it and `control.md` disagree, `control.md` is right on the
contract it built (the control port, the call, the held form), and this document on the queue,
its producers and its type, where M4 and M12 amend S11's "the same queue" (M27).

Each number here comes from the throwaway sketch `docs/sketches/midi/` (its `README.md` lists its
files and the commands), built against `main` at `eeb3dd9` with no patch to the library, and is
quoted with the command that prints it. The sketch as it was audited is kept in
`docs/sketches/midi/audit/as_audited/`, where the audit's own checks build it. `S` below is the sketch's build directory, made by the
README's first two commands; a key's counts are in `counts_<key>.json`, written by `count.py` and
printed by `python3 docs/sketches/midi/table.py`.


## 1. What was settled

**By D61**, its rows quoted from `docs/design/control.md` word for word (M27):

| | Settled |
|---|---|
| S3 | MIDI from a UART is part of the plan, as a later milestone of this work (section 8). |
| S11 | The MIDI queue carries Universal MIDI Packets, MIDI 2.0's format (M2-104-UM). A UART carries MIDI 1.0's byte stream (M2-104-UM defines no transport of its own, and names 5-pin DIN only as a MIDI 1.0 byte-stream port), so its parser turns those bytes into packets; USB MIDI 2.0, a network session or a host's own packets enter the same queue. A packet is 32 to 128 bits, so a queue of fixed capacity holds any message, SysEx in 64-bit pieces. |
| S22 | A MIDI packet from the UART is applied one block after its stamp (Q9): no jitter, and a block's latency, 64 frames being 1.33 ms at 48 kHz. *S43: at its stamp and a block exactly, which splits the call.* *S72 bears on a voice behind a stage that bursts or changes rate.* |
| S23 | A MIDI 1.0 message from the UART is translated into the MIDI 2.0 protocol on arrival, by M2-104-UM's rules (Q10), so every stage reads one protocol, its controllers and pitch bend 32-bit values that a q31 control takes without loss. |
| S43 | S22 stands as settled, no jitter (Q29): a packet is applied at its stamp and a block, which splits the call, and the MIDI part carries the split's price. |
| S72 | S2's exactness is stated for a stage with only frame-synchronous stages of ratio 1 ahead of it, which is 3.6's condition (Q46). Behind a stage that bursts or changes rate it is a Limit: the event is early by up to the shortfall ahead. The MIDI part's document says what that does to a voice so placed (4.2). |
| 8.2 | "A primitive beside the mailbox: ordered, of a fixed capacity, never waiting. Until it is full it loses nothing; when it is full it drops the packet that arrives and counts it. What it carries is a Universal MIDI Packet (S11), whatever the source." |

M4 and M12 amend S11's "the same queue": each source has a queue of its own, of any type, and the
helper merges them (M27). S23's "without loss" holds for a MIDI 1.0 source's 7 and 14 bits, and
a MIDI 2.0 source's 32 lose their lowest in a q31 control (6.6). Where these rows say a block,
this document says a buffer (D64).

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
| M17 | The C ABI gains a ninth kind of row (the tenth, D67's backing having taken the ninth first), a chain driven by a queue and a handler given as a C function, so the helper itself is reached from C, beside the queue's and the parser's functions. The notebook plays the example's voice from a stored byte stream through it (Q8). |

**On 2026-12-16, the draft's questions:**

| | Settled |
|---|---|
| M18 | The helper refuses a chain whose `input_group` is above 1, which takes its input in groups of frames and so cannot be cut at a packet's frame, with a message of its own. A buffer of fixed extent, its count of frames in its type, it takes by viewing its frames as a span of dynamic extent and splits as any other. This replaces M15's wording (9.1). |
| M19 | The translation takes an RPN whose index, its LSB, is 0 to 31 (pitch bend range, the tunings) from 14 bits to 32 by zero extension, as M2-115-U's 4.1 says, and every other value by Min-Center-Max; the card names both documents and where they differ (9.2). |
| M20 | A bank select stays current after a program change carries it, until a new CC 0 or 32, so later program changes carry it too, as MIDI 1.0's p. 13 says single program changes select within the bank (9.3). |
| M21 | The bare-metal test points VTOR at a vector table of its own in RAM, so the startup stays as it is, and on the AN505 and AN547 installs its receive handler on both the documented receive line and the transmit line, with a comment naming QEMU's commit 5a558be9, so it runs on CI's QEMU 8.2.2 and on one with the fix (9.4). |

**On 2026-12-16, the audit's choices** (`docs/audits/2026-12-16-midi-design.md`, each as recommended):

| | Settled |
|---|---|
| M22 | The frame clock is the queue's companion, a section of `docs/contracts/queue.md`. The rule reads "Two threads meet only through a junction, a mailbox, or a queue and its frame clock". The audio side alone writes the clock and any number of producers read it, which rewords M2's "one writer on each side". `stamp` is lock-free and not wait-free: it reads again only while the audio side publishes, and once on one core where the producer interrupts the audio. Its requirement states its orders and their argument (Q9). |
| M23 | The helper takes, checks and returns what `process` does: the chain's own entry's arguments, containers and planar channels among them and a fixed extent checked at compile time; the whole call checked once at its entry with the chain's own codes and the audit level's overlaps, before any piece is cut; each view cut by its own values a frame; and `process`'s return with the same arguments (Q10). |
| M24 | A call longer than the clock's `latency_frames` is a boundary check at the helper's entry, with a code of its own (Q11). |
| M25 | A CC 6 with no CC 38 is held, as D.3.3 allows, and the card states it as a Limit: a value sent by CC 6 alone goes out with the next CC 6, CC 38 or new number. A timeout stays later. A CC 6 stays valid until the number changes (Q12). |
| M26 | M18 stands, and the design says so where S72 asked: the helper does not play a chain of input group above 1, and such a voice is given its packets at a buffer's start or at a multiple of its group by a caller who splits by hand. For a chain M18 admits with a stage of shortfall or another ratio ahead, the card's Limit states the most a packet moves, measured on a resampler and on `steady` (Q13). |
| M27 | Section 1 quotes `control.md`'s rows word for word. `control.md` is right on the contract it built (the control port, the call, the held form), and this decision on the queue, its producers and its type, where M4 and M12 amend S11 (Q14). |
| M28 | The second pull request's UART test drains the queue on the main loop without the helper and compares the packets; the third adds the voice by `play` to it (Q15). |
| M29 | `sources` takes the queues it merges as references of their own types, each of its own capacity (Q16). |


## 2. Scope, sources, and what the work changes

### 2.1 Scope

**In.** The queue (section 3), the frame clock (section 4), the parser and the translation
(section 5), the helper (section 6), and the harness's rows, an example, the C ABI's section, a
notebook and a guide page, as for every milestone (section 7). What the plan says that this
decision rewords (section 8).

**Later, each by a design of its own.** Sending (M3). A stage, or a generator, that reads MIDI
itself, and mappings from messages to controls (M1). An envelope generator, which the example
does without (M5). Polyphony and voice allocation. A timeout on a held CC 6 (M25, 5.2).

**Out.** MIDI-CI and UMP stream messages (M7). A queue with more than one producer (M4). A
packet inside a call, which D61 keeps out: the helper splits the call instead. A chain whose
`input_group` is above 1, which the helper does not play (M18, M26, 6.5). M2-104-UM's
jitter-reduction timestamps (its 4.1 and 7.2.2): they are negotiated by stream messages, which
M7 leaves out, and its 4.1.1 lets a translator make its own from the time of reception, which the
frame clock does.

### 2.2 Sources

Each was read on 2026-12-16 at the place cited. A page is the document's own printed number.

- MIDI Manufacturers Association, *MIDI 1.0 Detailed Specification*, document version 4.2.1,
  revised February 1996 (the 1996 revision, the newest the MIDI Association lists): the
  interface's 31.25 kbaud, ten bits a byte, 320 µs a byte (p. 1); status and data bytes, running
  status, a status byte that cuts a message short, and a real-time message "even between bytes of
  a message which has a different status" (p. 5); unimplemented and undefined status, and data
  bytes with no status (p. 6); the running status buffer (A-1, A-2); a Note On of velocity 0
  (p. 10); the 14-bit controllers, and "When an MSB is received, the receiver should set its
  concept of the LSB to zero" (p. 12); bank select (p. 13); RPN and NRPN, and their rule 6 (p. 17);
  pitch bend (p. 19); EOX (p. 26); system common and SysEx (pp. 27 to 29); system real-time, which
  "may be inserted anywhere in a MIDI data stream" (p. 30); System Reset (p. 33). It is also the
  electrical specification's rate, which `control.md` meant to read separately: the rate is on
  its p. 1.
- MIDI Association and AMEI, M2-104-UM, *Universal MIDI Packet (UMP) Format and MIDI 2.0
  Protocol*, version 1.1.2 (published 2023-11-10). Version 1.1.1, which `control.md` read, is the
  earlier one; 1.1.2 is the one followed, and its Table 1 names its changes, among them D.3.1: a
  Note On of velocity 0 becomes a Note Off of velocity 0x8000, where version 1.1.1's became one of
  velocity 0. Read:
  a packet's words by its message type (2.1, 2.1.4, Table 4); the group in each packet's first
  word (2.1.2, Appendix F); the layouts of message types 1 to 4 (7.3, 7.4, 7.6, 7.7, Tables 27 to
  30); SysEx 7 in 64-bit packets, a real-time message allowed between them (7.7, 7.7.1); the
  receiver's rule to ignore CC 0, 6, 32, 38 and 98 to 101 (7.4.6); the registered controllers'
  bits that a receiver ignores (7.4.7.1); and Appendix D's translation (D.1 to D.3, pp. 94 to
  107), with D.1.3's Min-Center-Max code and its printed examples.
- MIDI Association and AMEI, M2-115-U, *MIDI 2.0 Bit Scaling and Resolution*, version 1.0.1, which
  M2-104-UM's D.1 names as authoritative on a discrepancy: its tables of the same scaling (3.3.3)
  and its zero extension for RPN indexes 0 to 31 (4.1), on which the two documents disagree (5.3).
- Arm, *Cortex-M System Design Kit Technical Reference Manual* r1p1, DDI 0479 revision D, the APB
  UART (its Table 4.7, the registers; its one-byte receive buffer and shift register; BAUDDIV,
  INTCLEAR, and STATE's overrun bit). QEMU's model cites revision C, which was not reachable.
- QEMU at its master of 2026-12-16 and at v8.2.2, the version Ubuntu 24.04 ships and CI installs:
  `hw/arm/mps2.c`, `hw/arm/mps2-tz.c`, `hw/char/cmsdk-apb-uart.c`, `chardev/`, and
  `qemu-options.hx`; its commit 5a558be93ad628e5bed6e0ee062870f49251725c, "hw/arm/mps2-tz.c: fix
  RX/TX interrupts order", of 2024-08-01, read at gitlab.com/qemu-project/qemu, which is in v9.1.0
  and v8.2.7 (that tag's `mps2-tz.c`, lines 450 and 451) and not in v8.2.2; and Arm's application
  notes AN386, AN505 and AN547 for the boards' UART bases and interrupt numbers, which agree with
  QEMU's master (section 7.1 says where v8.2.2 does not).
- L. Lamport, "Specifying Concurrent Program Modules", *ACM TOPLAS* 5(2), April 1983, pp. 190 to
  222, DOI 10.1145/69624.357207: the queue of section 3.4 and its Fig. 6 (p. 205), a ring and two
  counters with no lock, one invocation of each subroutine at a time (3.1, p. 196). The paper does
  not use the words "single producer"; that its queue is one is read from 3.1. Its PUT waits while
  the ring is full, where this queue drops (3.6).

### 2.3 What the work changes

One contract header gains a value: `catenae/check.h`'s code 13, `call_above_latency` (M24), in
the helper's pull request, as D61's and D65's work gave it 10 and 11 and D67's 12. The design was
written as code 12 and the C ABI's ninth kind of row; D67's backing reached main first and took
both, so this work's are code 13 and the next kind free, the maintainer's choice of 2026-12-17;
D68's feedback delay then took the tenth, so the row is the eleventh. The work adds headers:
`catenae/queue.h` (the queue, M10, M12), `catenae/frame_clock.h` (M2, M13), `catenae/midi.h` (the
packet, the MIDI queue's slot, the parser and the translation, M11, M14), and `catenae/play.h`
(the helper, M1). By D4 the templates are headers, the queue and the helper, and the rest is
compiled once into `catenae`: the clock's conversion and its two sides, the parser and the
translation (`src/frame_clock.cpp`, `src/midi.cpp`), so the interrupt's path calls across the
library where the sketch's counts had it inline, and its counts are taken again there (5.5). A
contract page, `docs/contracts/queue.md`, holds the queue and, as its companion, the frame clock
(M10, M22). Requirements are in `requirements/queue.sdoc`, `frame_clock.sdoc`, `midi.sdoc` and
`play.sdoc`, among them the memory orders' requirement of the queue's and of the clock's, each
with its argument (M22). A battery is in an image of its own, with a bare-metal test beside the
timer interrupt's (M6, M21, M28), and the C ABI gains its eleventh kind of row (M17). The names are
the draft's (section 10). What the plan says that the work makes false is reworded, each passage
in the pull request named for it (section 8).


## 3. The queue

### 3.1 What it is

`queue<T, Capacity>` is a third primitive beside the mailbox and the junction, with a contract
page of its own (M10). It carries any trivially copyable `T` (M12) from one producer to one
consumer (M4), keeps every item in order until it is full, never waits on either side, and drops
and counts the item that arrives when it is full (8.2). It joins no chain, so it is not a
junction; it keeps every item, so it is not a mailbox, which keeps the newest.

As every configuration is (D34, D50), the queue is a small constant, here empty, and its state a
plain aggregate in `.bss`, where the mailbox is an object with a constant constructor (section 10):

```cpp
template <typename T, std::size_t Capacity>
class queue {
  public:
    struct state {
        std::array<T, Capacity> ring;
        std::uint32_t           head;    // the producer's count of items pushed
        std::uint32_t           tail;    // the consumer's count of items taken
        std::uint32_t           dropped; // the producer's count of items dropped, full
    };
    bool     push(state&, const T&) const noexcept; // the producer's
    const T* front(state&) const noexcept;          // the consumer's: the oldest, or null
    void     pop(state&) const noexcept;            // the consumer's, after front gave one
    std::uint32_t dropped(state&) const noexcept;   // either side
};
```

All zero is empty, so a static queue needs no start-up code and no reset (D49: `rests_at_zero`).
`Capacity` is a power of two, at most 2^31, so that a count taken modulo 2^32 is also one modulo
the capacity, and an item's slot is its count's low bits: Lamport's Fig. 6 with HEAD and TAIL as
"integers modulo 2m" (p. 205), here modulo 2^32. A capacity that is not a power of two does not
compile, with a message of its own. On MSVC the library's atomic loads are read-modify-writes, so
a queue's state is never in read-only memory; it is in `.bss`, as designed.

### 3.2 The MIDI queue

`midi_queue<Capacity>` is `queue<stamped, Capacity>`, a slot four words of a packet and the stamp
the frame clock gave it, 20 bytes whatever the packet's size (M11). Its capacity is counted in
packets; no packet is cut by the ring's wrap. A SysEx of 40 bytes is seven packets of type 3.

| | Bytes | Printed by |
|---|--:|---|
| A slot | 20 | `S/measure`, "sizes" |
| The queue of 8 | 172 | the same |
| The queue of 32 | 652 | the same |
| The parser's state | 14 | the same |
| The translation's state | 160 | the same |
| The frame clock's state | 24 | the same |

How many a UART can need: a byte takes 320 µs (MIDI 1.0, p. 1), and a packet waits in the queue
from the buffer it arrives in to the end of the next one's call (6.2). A packet completes at a
byte, and one byte completes two only where an F6 ends a SysEx: the SysEx's end and the tune
request (F0 01 F6 gives 30010100 and 10F60000; `S/host_check`, "one byte, two packets"). The F0 of
that SysEx came before, so a window's packets are at most its bytes and one. `S/measure`'s "bytes"
lines give the most bytes that end in a window:

| Window | At 44.1 kHz | At 48 kHz | At 96 kHz |
|---|--:|--:|--:|
| 64 frames | 5 | 5 | 3 |
| 128 frames | 10 | 9 | 5 |
| 256 frames | 19 | 17 | 9 |
| 512 frames | 37 | 34 | 17 |

So two buffers of 64 frames at 48 kHz hold at most 9 bytes and 10 packets, and a queue of 16
serves a UART there with room for the audio thread to be a buffer late; two of 256 frames at 44.1
kHz hold 37 bytes and 38 packets, and need a queue of 64. The example's queue is 32. A queue fed
by USB or a host (5.6) is sized by its source, each queue at its own capacity (M29).

### 3.3 An event from another thread

`control.md` 4.4 left an event from another thread to this decision: it needs a queue that keeps
every event in order until it is full, which the mailbox is not. The general queue is that queue
(M12): a control thread pushes its own events, and the helper (section 6) takes a queue of any `T`
whose item has a stamp, so a caller's events are applied at their frames as packets are. The
sketch's helper takes MIDI queues alone; that it takes any stamped item is the draft's
(section 10).

### 3.4 The producer's side

`push` reads its own `head` and the consumer's `tail` (acquire), and if `head - tail` is the
capacity it adds one to `dropped` and returns false; otherwise it writes the item to slot
`head mod Capacity` and publishes `head + 1` (release). It never waits and never loops. In the
UART's receive interrupt it is part of the path a byte takes, counted in section 5.5.

### 3.5 The consumer's side

`front` reads its own `tail` and the producer's `head` (acquire), and gives the oldest item or
null; `pop` publishes `tail + 1` (release). The consumer takes items in order and only from the
front: an item that is not yet due holds those behind it, which keeps the order (M8). `dropped` is
the producer's word and the consumer reads it; nothing clears it, so a caller that wants a rate
reads it twice and subtracts, which a wrap of 2^32 leaves right. The count of packets applied
late is the consumer's, a plain word kept beside the queues by the helper (6.2) and read on the
audio thread: read from another thread it is a race, so the C ABI's function that reads it is
called on the audio thread (7.3).

### 3.6 Its correctness

The argument is Lamport's for Fig. 6. One invocation of each side at a time (his 3.1); the
producer writes only `ring[head]`, `head` and `dropped`, the consumer only `tail`; the producer
writes a slot only while `head - tail` is below the capacity, so the slot is not one the consumer
can read; it publishes `head` with release after the slot, and the consumer reads `head` with
acquire before the slot, so a slot it reads is whole; the same holds the other way for `tail`, so
a slot the producer rewrites is one the consumer has finished with. Where his PUT waits while the
ring is full, `push` drops, and the branch that drops writes no slot, so the argument holds for
it. The words are plain 32-bit words through the library's atomic operations
(`catenae/compiler.h`), as `handoff`'s are (D19). On one core, with the producer an interrupt,
the interrupt runs whole between two of the consumer's instructions, which is the case the orders
above cover; that deployment is AOU-001's, reworded (section 8).

Tested: `S/host_check`'s queue cases (order, a full queue's drop and count, the counts' wrap
through 2^32), and `S/queue_threads`, a million items from one thread into a queue of 64 while
another drains it and publishes buffers. The producer waits for a new buffer every thousand items,
so the two threads overlap over a thousand buffers whatever the machine's load, and the program
fails unless they did and more than 64 items were kept. Each item carries the producer's count of
those kept before it, so the consumer checks that every item it takes is the next kept, and the
kept and the dropped add to a million. A run prints "961928 kept, 38072 dropped, 11775634
buffers, 1000 of them waited for by the producer as it ran ... ok"; it is built under GCC 13's
thread sanitizer too, which reports nothing. A release store made relaxed on either side is a
race that sanitizer reports (`mutate.py`'s `pop_releases_relaxed`, `push_publishes_relaxed`,
5.1). On the bare-metal boards, the UART's receive interrupt pushes and the main loop drains
(7.1).


## 4. The frame clock

### 4.1 What it is

A packet's stamp is the frame it arrived in (M2). The audio side publishes each buffer's first
frame and the reading of a counter the caller names when that buffer began; a producer reads the
same counter when a packet arrives, and the clock turns the reading into a frame by the ratio of
ticks to frames its spec states as integers (M13). It is the queue's companion, a section of the
queue's contract page (M22). Its spec and design:

```cpp
struct frame_clock_spec {
    std::uint32_t ticks_numerator;     // ticks in ticks_denominator frames: 25 MHz at 48 kHz is 3125 / 6
    std::uint32_t ticks_denominator;
    std::uint32_t latency_frames;      // at least the largest call's frames (4.6, M24), and at most 2^31 - 1
    // with_ticks_numerator(), with_ticks_denominator(), with_latency_frames()
};
struct frame_clock_design {
    std::uint32_t ticks_numerator, ticks_denominator, latency_frames;   // the spec's
    std::uint32_t whole_frames_per_tick;  // q = d / n, d the denominator and n the numerator
    std::uint32_t fraction_numerator;     // r = d mod n
    std::uint32_t frames_per_tick_q32;    // ceil(2^32 r / n)
};
```

`frame_clock::from_spec(spec)` and `frame_clock_design::from_spec(spec)` refuse a numerator, a
denominator or a latency of 0 and, since the audit of the implementation, a latency of 2^31 frames
or more (`invalid_argument`), and accept any other ratio: a tick shorter than a frame (a cycle
counter, q = 0), one of a frame, or one longer (a 1 kHz host clock or a 32.768 kHz RTC at 48 kHz, q
of 48 or 1). The spec has the `with_` setters (CAT-STAGE-015) and `from_spec` takes it
(CAT-STAGE-017). A 1 MHz timer at 48 kHz is 125 / 6.

Its state is 24 bytes: two slots of a frame and a reading, the count of buffers published, whose
low bit names the slot of the latest, and the audio side's next frame. All zero is no buffer
published yet, and a stamp then is 0. The count skips 0 when it wraps, from 2^32 - 1 to 2, so it
never reads as no buffer again and its low bit still alternates (`S/host_check`, "its count skips
0 after 2^32 buffers"): 2^32 calls is 66.3 days at 64 frames and 48 kHz.

### 4.2 The two sides

The audio side alone writes the clock, and any number of producers read it, one for each queue
(M22, which rewords M2's "one writer on each side"). Its `begin(ticks)`, at a buffer's start,
writes the slot the latest buffer does not name, with release, then publishes the count plus one,
with release; `end(frames)` adds the buffer's frames to its next frame. The helper calls both
(section 6).

A producer's `stamp(ticks)` reads the count (acquire), the slot it names (acquire), and the count
again, relaxed, and uses the slot only if the count has not moved; otherwise it reads again. The
audio side rewrites a slot two buffers after it was published, and begins to only after it has
published the buffer in between: so a producer that read a word of that rewrite (a release store,
read by an acquire load) has seen the count move. It is a seqlock of two slots, ordered by release
and acquire on the words themselves and no fence, which the thread sanitizer does not model (GCC's
`-Wtsan` warns at a fence). No test fails for the six orders made relaxed; they are held by the
argument in CAT-FRAME-CLOCK-004's rationale. So `stamp` is lock-free and not wait-free: it reads
again only while the audio side publishes. Where the producer interrupts the audio on one core, the
audio side cannot run while it reads, and it reads once. Where the audio side can run while a
producer reads, on another core or in an interrupt of higher priority than the producer's (an audio
DMA's above the UART's), the loop is what makes it right, and it is right either way.

The window the second read guards is a buffer published while a producer makes its three reads;
it needs no stall, only buffers published as fast as stamps are taken. `S/clock_threads` publishes
buffers of 64 frames in a tight loop against a thread that stamps in another and checks each stamp
against its reading's frame, a hundred million stamps by default, built under the thread
sanitizer too: over the sketch's header three runs printed "100000000 stamps over 142696416
buffers, 0 not their reading's frame: ok" and the like. With the sketch's first form of the second
read put back (it accepted a count that had moved by less than two, so a slot the audio side had
begun to rewrite once it had published the buffer in between), seven runs alone counted 158, 19,
120, 31, 90, 58 and 27 wrong stamps in a hundred million, as the audit's `torn` did ("wrong 1654",
"wrong 406", "wrong 2929"). The window is narrow: at five million stamps a run can count none, and
where the machine is shared by other jobs the two threads may not run at once, so `mutate.py`
runs a hundred million beside `queue_threads`, which reached it too: its `seqlock_first_form` was
caught by `queue_threads` in one full run and by the sanitizer's `queue_threads` in another, and
`seqlock_no_recheck` by `clock_threads` each time (5.1).

The battery's test (`frame_clock.ATornReadIsReadAgain`, `tests/test_frame_clock.cpp`) was written
again after the audit of the implementation, which found that it asked nothing of the two threads
overlapping: with both on one processor it passed over a clock whose second read accepted a count
moved by one. It makes a hundred million stamps natively, two million under the thread sanitizer and
twenty million under Hexagon's emulator, counts the stamps made while the audio side ran beside
them, stamps on until those are a tenth of its count, for at most half a minute, and with two
processors or more fails where they are under a hundredth. With `stamp`'s second read made to accept
a count that had moved by one (`- count < 2u` for `== count` in `src/frame_clock.cpp`) it failed in
5 of 5 native runs, by 1 to 3 wrong stamps among 1.3 to 2.5 million beside the audio side, each run
its full half minute on a host of four processors at a load average of 12 to 18; with the six orders
made relaxed all the clock's tests passed in 3 of 3 (`./build/tests/catenae_tests_midi
--gtest_filter='frame_clock.*'` over each change, GCC 13, Release). So the test is a likelihood, as
the sketch's was, and what it shows is the second read, not the orders.

### 4.3 The conversion

The frames since a buffer began are floor(since × d / n). With d = q n + r, that is since × q
plus floor(since × r / n). The producer takes the second by multiplying by the ceiling's
multiplier, which gives that or one more (the multiplier's error is below 2^-32 a tick, so below
one frame over 2^32 ticks), and tells one more by comparing two products of the integers,
`frames × n > since × r`, taking one back. So a stamp is exact over the counter's whole range,
with no division. `S/measure`'s "clock" lines check it at every frame's last tick and first over
2^32 ticks, and give how far the multiply alone would have been exact:

| Counter and rate | The multiply alone exact to | Corrected, exact over 2^32 ticks |
|---|--:|---|
| 25 MHz at 48 kHz | 3,335 frames, 52 buffers of 64 | yes |
| 25 MHz at 44.1 kHz | 197 frames, 3 buffers | yes |
| 150 MHz at 48 kHz | 946 frames, 15 buffers | yes |
| 168 MHz at 44.1 kHz | 170 frames, 3 buffers | yes |
| 480 MHz at 48 kHz | 159 frames, 2 buffers | yes |
| 1 MHz timer at 48 kHz | 2,082,413 frames | yes |

`S/host_check` checks the slower counters and the extremes against 64-bit floor and ceiling,
stamps ahead of and behind a buffer's start every 7,919 ticks to 2^31: 1000 / 48000 (a 1 kHz
clock), 32768 / 48000 and 32768 / 44100 (an RTC), 6 / 6, 1 / 1, 3 / 4294967291 and 4294967291 /
4294967279 ("a counter slower than the frames ... exact either way").

The correction costs a stamp 9 instructions on the M4F, 8 on the M4 in soft float, the M33 and
the M55, the difference between the audit's count with the correction alone removed (50, 57, 50
and 49) and `stamp` in `counts_<key>.json` (59, 65, 58 and 57).

A reading taken before the latest buffer began, which a producer can stamp after the audio side
has published that buffer, would make `since` wrap to nearly 2^32 and the packet due some hours
later. The clock takes a `since` of 2^31 or more as a reading that far behind the buffer's start,
and stamps it ceil(behind × d / n) frames before that buffer's first frame, by the same
correction. `S/host_check` stamps readings 1, 520 and 521 ticks behind (frames 63, 63 and 62 at
3125 / 6), `queue_threads` stamps readings from a counter the audio side may have passed, every
stamp checked against its reading's frame, and the workload `stamp_behind` counts that path: 64,
74, 66 and 66 instructions (M4F, M4 in soft float, M33, M55).

### 4.4 The counter

The counter is the caller's, 32 bits, its wrap taken by the subtraction: a reading must be less
than 2^31 ticks after the latest buffer's start or at most 2^31 before it, 4.47 s at 480 MHz and
35.8 minutes for a 1 MHz timer, an assumption of use (section 8). A cycle counter (DWT's on a
Cortex-M), a timer or a host's monotonic clock in some unit is named by the caller; the clock
reads nothing itself. `S/host_check` stamps across the counter's wrap.

### 4.5 The stamp's error

A stamp is the frame the reading falls in, exactly (4.3). What stands between that frame and the
moment a message was sent is outside the clock and is stated as a Limit on its card:

- **The wire.** A UART's message is stamped when its last byte arrives: a Note On of three bytes
  ends 960 µs after it began (MIDI 1.0, p. 1), 46 frames at 48 kHz, and a running status's two
  bytes 640 µs. A real-time byte inside it comes out first (5.1). This is the wire's, and the same
  for every receiver. MIDI's rate is to ±1 %, a byte as short as 316.8 µs.
- **The interrupt's latency.** A byte is read when its interrupt runs, and the stamp is taken
  then.
- **The buffer's start.** The audio side's reading is taken when its call begins, not when its
  first frame is heard; a call that begins late by d ticks moves every stamp of that buffer d
  ticks early, relative to the frames. So a stamp can fall below the one before it, which the
  helper takes as late (6.2).
- **The ratio.** The stated ratio is the counter's and the audio clock's nominal rates. Where
  their clocks differ by a part in 10^4, a stamp moves by 0.0064 frames over a buffer of 64,
  because only the time since the latest buffer's start is converted (M13).

### 4.6 Its latency

A packet is applied at its stamp plus `latency_frames` (S22). With buffers of one size,
`latency_frames` is that size, and a packet stamped during buffer k falls in buffer k + 1, at the
same offset. A host whose calls vary in size states the largest, and its packets come later than
a buffer by the difference. A call longer than `latency_frames` is refused at the helper's entry
by a boundary check of its own code, 13 (M24), so the latency is at least every call.

A packet whose frame has passed when the helper reaches it is late (M8, 6.2). With the latency at
least every call, that happens for three reasons: a producer held between the stamp and the push
past the frame (an interrupt of higher priority, a host thread descheduled); a reading taken just
before a buffer began and pushed after that buffer's call looked at its queue (stamped 61 and due
at 125 when buffer 1 is frames 64 to 127, the audit's case, a hold far below the latency); and a
stamp below the one before it (4.5). Calls of varied sizes are not a reason: the audit's random
calls of 0 to L frames gave "packets 23358, late 0".


## 5. The parser and the translation

### 5.1 The byte stream

`byte_parser` turns MIDI 1.0's bytes into packets of the MIDI 1.0 protocol: message type 1 for
system common and real-time, 2 for channel voice, 3 for SysEx, the group its design names (M14,
5.4). `feed(state, byte, emit)` calls `emit` with each packet it completes, at most two (3.2). Its
state is 14 bytes. The rules, each from MIDI 1.0's pages:

- **Real-time**, F8 and above, is sent at once wherever it comes, inside another message or
  inside SysEx, which it leaves as it was (pp. 5 and 30; M2-104-UM 7.7.1 allows a real-time
  packet between SysEx packets), and leaves running status (A-2, rule 4). F9 and FD are undefined
  and dropped (p. 6). System Reset, FF, is sent as any real-time message and leaves the parser's
  and the translation's state; what p. 33 asks of a receiver, to clear running status and reset
  its controllers, is the handler's (section 10).
- **A channel status**, 80 to EF, starts a message and is the running status (p. 5): its data
  bytes follow, one for C0 and D0, two for the rest, and further data bytes under it start the
  next message.
- **A status byte that comes before a message is complete** cuts it short, and the part is
  dropped (p. 5, "STATUS BYTES").
- **System common**, F1 to F6, clears running status (A-2, rule 3): F1 and F3 take one data byte,
  F2 two, F6 none. F4 and F5 are undefined and dropped (p. 6), and clear running status too, as
  A-2's rule 3 says of any system common status. An F7 clears it as well (p. 26).
- **SysEx**, from F0 to F7 or to any status byte but real-time (p. 29), is sent in packets of up
  to six bytes, the F0 and F7 discarded (M2-104-UM D.3.7): complete, start, continue and end, the
  last held until the SysEx ends so that it can be marked an end. An F0 inside a SysEx ends it and
  starts another. An F7 with no SysEx open is dropped.
- **A data byte with no status** to run is dropped (p. 6, "DATA BYTES").

`S/host_check` checks each rule, a case each: running status; a clock inside a note; a status
cutting a message; F2's two bytes clearing running status; F1 and F3 taking one byte; F4 and F5
ignored and clearing running status; F6 sent; F9 and FD dropped; FE sent; SysEx of 0 to 13 bytes;
a clock inside SysEx; a SysEx ended by a status byte, and by an F0 that starts another; one byte
making two packets; a stray F7 and stray data; and the group and its range. Each of the audit's
mutations is caught (`mutate.py`, below). The UART battery (7.1) runs a stream of 380 bytes
through it on each board, the packets compared with the same stream parsed on the main loop.

`mutate.py` breaks the sketch's header one way at a time, a passage at a time, builds
`host_check`, `trap_check`, `clock_threads` and `queue_threads` over it (the last two under the
thread sanitizer too) and prints which caught it: the audit's fifteen that `host_check` missed,
each rule above, the translation's rules (5.2), the clock's, the queue's and the helper's, 51 in
all. It prints "mutate: 51 of 51 caught", in about nine minutes at three jobs (README).

### 5.2 The translation

`translator` turns a packet of type 2 into the MIDI 2.0 protocol's type 4, by M2-104-UM's Appendix
D.3 (S23), and passes any other type through. Its state is 160 bytes: for each of a group's
sixteen channels, the parameter number being gathered, the latest CC 6 and whether it is valid and
held, and the bank.

- **Note On and Note Off** (D.3.1): the velocity from 7 bits to 16 by D.1.3, a Note On of
  velocity 0 a Note Off of velocity 0x8000, attribute type and value 0.
- **Poly pressure, a controller's value and channel pressure** (D.3.2, D.3.3, D.3.5): 7 bits to
  32. A 14-bit controller, an MSB of 1 to 31 and its LSB of 33 to 63, stays two messages, as D.3.3
  says it "should". CC 88 passes through as any controller does; M2-104-UM 7.4.6 does not list it
  among those a receiver ignores.
- **Pitch bend** (D.3.6): its two bytes, LSB first, made 14 bits and then 32, centre 0x2000 to
  0x80000000.
- **Bank select and program change** (D.3.4): CC 0 and 32 are held and not sent; a program change
  carries the held bank with its Bank Valid bit set, or 0 and zeros where none has come. The bank
  stays current for later program changes until a new CC 0 or 32 (M20), and a new CC 0 sets the
  held LSB to 0, as MIDI 1.0's p. 12 says of any MSB.
- **RPN and NRPN** (D.3.3): CC 6, 98, 99, 100 and 101 are held and not sent alone. A message is
  sent on a CC 38 (its value the LSB), on a later CC 6, or on a CC 98 to 101 that starts a new
  number (each of the last two with an LSB of 0, which MIDI 1.0's p. 12 gives a new MSB), and only
  where the number is whole, both its bytes of one kind (101 and 100, or 99 and 98), and not the
  null function 7F 7F. The value is 14 bits taken to 32 (5.3). A CC 6 stays valid until the number
  changes (p. 17's rule 6 clears it then), so a CC 38 alone after a value is sent is a fine
  adjustment (p. 12) and sends the message again, with the held MSB and its LSB. A CC 38 with no
  valid CC 6 sends nothing, and a change of kind drops the half-gathered number.

A CC 6 with no CC 38 is held, as D.3.3 allows: a value sent by CC 6 alone goes out with the next
CC 6, CC 38 or new number, so a data slider moved by CC 6 alone sends each value one message late
and its last value not until another comes. That is a Limit on the card; a timeout stays later
(M25, 2.1).

`S/host_check` checks each against the documents' own numbers: D.1's 10 to 0x1400 and 87 to
0xAEBA (16 bits), M2-115-U's 70 to 0x8C30C30C and 96 to 0xC1041041 (32 bits), D.1.3's code run on
14 bits (0x2001 to 0x80040020, 0x3FFF to 0xFFFFFFFF), the scaling rising over every input; a
note, a Note On of 0, a Note Off keeping its velocity, a controller, pitch bend at its centre and
top, a program change with a bank, the bank kept after it and its LSB set to 0 by a new MSB, an
RPN and an NRPN by CC 38, a later CC 6 and a new number each sending the one held, a CC 38 alone
sent as a fine adjustment, a CC 38 after a new number sending nothing, a change of kind, CC 6 alone
three times sending two, the null function and stray CC 6 and 38 sending nothing, a 14-bit pair
staying two, SysEx passing and the group kept.

### 5.3 The scaling

D.1.3's Min-Center-Max: a value at or below the centre is shifted up; above it, the bits below
the top one are repeated to fill the bits below, so the largest value is the largest. The sketch
writes it as D.1.3's code does, a shift and a repeat (`scale_up`), and its results are the
documents' printed ones above.

M2-115-U, which D.1 names as authoritative, says a translator uses zero extension, a shift alone,
for an RPN whose index, its LSB, is 0 to 31 (its 4.1); but its 1.3 defers to M2-104-UM's own rules
where they are special, and D.3.3 says only "upscaled 14 -> 32 bit", so each document defers to
the other. The translation uses zero extension there and Min-Center-Max for every other value,
the card naming both documents (M19). The two agree at and below the centre, where Min-Center-Max
shifts alone, and differ above it. Where the difference is heard: M2-104-UM 7.4.7.1 makes RPN 0
0's lowest 18 bits undefined and ignored, and RPN 0 2, 0 3, 0 4 and 0 6 read their top 7 bits
alone, so for those the two results differ in bits a receiver ignores (pitch bend range's from 64
semitones and 1 cent). It is heard on RPN 0 1, fine tuning, 14 bits about a centre, whose 0x3FFF
is FFFC0000 by zero extension and FFFFFFFF by Min-Center-Max; on RPN 0 5 and 0 7; and on RP-049's
3D 00 to 08, whose LSB is within M19's 0 to 31. `S/host_check` sends 0x3F80 by RPN 0 0, by RPN
index 32 and by an NRPN, the first shifted and the other two by Min-Center-Max, and the two results
differ.

### 5.4 The group

A packet's group, its first word's bits 24 to 27, is the parser's design's, the first by default
(M14). `byte_parser::from_spec` refuses a group above 15 (`invalid_argument`), which would write
into the message type (a group of 16 sent 30903C40, a SysEx's type); the parser's spec is its
design, one word with its `with_group` setter. Two UARTs, each with a parser of its own group and
a queue of its own, stay apart when the helper merges them, and a handler reads the group from the
packet. The translation keeps the group, and its state is one group's; a caller with two parsers
has two translations.

### 5.5 Where it runs

On arrival (S23): in the producer, which for a UART is its receive interrupt. Per byte, the
interrupt reads it, parses it, translates and stamps each packet it completes, and pushes it.
`midi_main.cpp`'s workloads count each piece on its own and the whole path (`count.py`;
`table.py` prints them), over a mixed stream of notes under running status, controllers, pitch
bend, an RPN, clocks inside messages and a short SysEx, and over F0 01 F6 repeated, where a byte
makes two packets. They were made with all of it inline; the library compiles the parser, the
translation and the clock into `catenae` (2.3), and its ratchet counts them across the call.

| Instructions | M4F | M4, soft float | M33 | M55 |
|---|--:|--:|--:|--:|
| Parse a byte, mean | 40.3 | 42.0 | 40.3 | 40.9 |
| Parse a byte, worst | 101 | 105 | 103 | 95 |
| Parse a byte of a long SysEx, mean | 32.8 | 33.5 | 36.0 | 32.8 |
| Translate a packet, mean | 72.2 | 73.9 | 72.2 | 69.2 |
| Translate a packet, worst | 123 | 117 | 123 | 112 |
| Stamp | 59 | 65 | 58 | 57 |
| Stamp a reading behind the buffer's start | 64 | 74 | 66 | 66 |
| A byte: parse, translate, stamp, push, mean | 71.3 | 71.9 | 70.1 | 68.7 |
| A byte: parse, translate, stamp, push, worst | 180 | 180 | 177 | 174 |
| A byte of F0 01 F6, mean | 86.4 | 86.7 | 85.7 | 85.1 |
| A byte of F0 01 F6, worst, two packets | 213 | 212 | 211 | 208 |

A byte comes every 320 µs at most, 8,000 cycles of the boards' 25 MHz, so the worst path is a
small part of the interrupt's time, and nothing in it is floating point (the soft-float key
counts the same within 10). The UART's receive buffer holds one byte while the shift register
takes the next (DDI 0479, Figure 4.5), so the interrupt must read a byte within a byte's time,
316.8 µs at MIDI's rate less 1 %, of its arrival, or the next is overrun; that is the caller's
interrupt's priority, an assumption of use (section 8), and the battery reads STATE's overrun bit
(7.1).

### 5.6 Other sources of packets

USB MIDI 2.0, a network session or a host's own packets enter a queue of their own (M4), stamped
by the same clock, without the parser. A packet of type 2 among them is translated as the UART's
are where the caller runs the translation over it; the translation takes a packet, so it serves
any source. The helper merges such a queue with a UART's by stamp, each at its own capacity (6.4,
M29).


## 6. The helper

### 6.1 Its form

```cpp
template <std::size_t... Capacities>
struct sources {
    const frame_clock* clock;
    frame_clock_state* clock_state;
    std::tuple<typename midi_queue<Capacities>::state*...> queues;   // each its own capacity (M29)
    std::uint32_t      late;                                         // packets applied after their frame
};

template <typename Chain, typename State, typename Workspace, typename In, typename Out,
          std::size_t... Caps, typename Handle, typename... Controls>
decltype(auto) play(const Chain& chain, State& st, Workspace& ws, const In& in, Out&& out,
                    sources<Caps...>& src, std::uint32_t ticks, Handle&& handle,
                    const Controls&... controls) noexcept;
```

It takes, checks and returns what `process` does (M23):

- **Its arguments** are the chain's own entry's: an input and an output as `process` takes them,
  a container, a span of either extent, or a planar chain's channels in the caller's own
  containers (CAT-CHAIN-019), an output written in place and never copied; and the controls, and
  a key where the chain takes one, the chain's own call's (D61, D65).
- **Its checks** run once at its entry over the whole call, before any piece is cut, with the
  chain's own codes: the input a whole number of frames (1), each control's length (10) and the
  key's (11), each by its own values a frame, and the output's room (2), with the audit level's
  overlaps; and a call longer than the clock's `latency_frames`, code 13 (M24). A buffer of fixed
  extent, input and output, is checked by the compiler, as the chain's fixed entry is.
- **Each view is cut by its own values a frame**: a control by one, a key by its channels, the
  audio by its port's.
- **Its return** is `process`'s with the same arguments: nothing for a buffer of fixed extent
  through a frame-synchronous chain (CAT-CHAIN-015), else the frames written.

`sources` names the frame clock, its state, and the consumer's side of each queue, of its own
capacity, with the count of packets applied late. `ticks` is the counter's reading when this
buffer began; the helper publishes it to the clock (4.2). `handle(packet, frame)` is called
between the pieces of the call, `frame` the packet's within it, on the audio thread: what a packet
does (retune, set a design, write a control from its frame on) is the handler's (M1). The handler
does not touch the queues, which the helper alone drains: it holds the front it read across the
call. A design set in the handler is set between two of the chain's calls, which AOU-010 asks,
reworded to say so (section 8).

`S/trap_check` runs each refusal in a child whose check handler exits with 100 and the code, each
call carrying a packet due at frame 10 whose handler exits with 50, so a check made after the
first piece shows as 50: a control of 32 and of 65 values for 64 frames (110), 129 values of a
stereo input (101), a stereo key of 127 values (111), an output of 126 values (102), a call of 64
frames at a latency of 32 (112), and the same calls whole and keyed (50). It prints "trap_check:
8 of 8 passed".

### 6.2 What is due

A packet is due in this call if its stamp plus the latency falls at or before the call's last
frame. Its frame in the call is that less the call's first frame. One whose frame has passed,
before the call or before the frame the helper has reached, is applied at the frame the helper
has reached, frame 0 before any piece, and counted late (M8): a stamp below the one before it
(4.5) is one. One not yet due stays at the front of its queue, holding those behind it, for a
later call; one due at the call's length is the next call's frame 0, and not late. A call of no
frames publishes a buffer and applies the late packets at frame 0.

### 6.3 The split

The helper runs the chain from where it has reached to the next due packet's frame, calls the
handler, pops the packet, and goes on; after the last, it runs the rest of the call. Several
packets at one frame make one split, the handler called for each in turn. There is one call of
the chain in the helper's source, so the chain is compiled once.

A packet at an exact frame needs a chain that can be cut at any frame. The helper refuses a chain
whose `input_group` is above 1, which takes its input a group of frames at a time, with a message
of its own, which prints alone (for a chain ending in `down2` among them); a buffer of fixed
extent (CAT-CHAIN-015), whose count of frames is in its type, it views as a span of dynamic extent
and splits as any other (M18, which replaces M15's wording: writing it out found that the call's
extent was not what stood in the way).

`S/host_check` plays 11 packets from two queues through a chain of `gain<float, 2>` and the LFO
example's `svf` (its cutoff a control), every other call of a fixed extent, the handler setting
the gain's design at each controller and writing the cutoff control from a note's frame on,
against the same calls split by hand at the same frames: the same bits. It plays a stereo key
through the ducking example's compressor and a planar chain's channels in the caller's own
containers the same way, and checks that a fixed extent returns nothing and writes the caller's
array in place where a vector returns the frames. The counted workloads compare the same way on
every key (6.7).

### 6.4 Two queues

The helper looks at the front of each queue and takes the earliest due packet; at one frame, the
queue of the lower index first (section 10). Each queue's own order is kept, since only fronts are
taken. Late packets of two queues are all at the frame the helper has reached, so they too are
taken the lower queue first, not by stamp. `S/host_check` merges two queues of interleaved
stamps, and applies a packet pushed after its frame has passed at frame 0, counted late.

### 6.5 Where it is exact

S72: a packet is applied at its frame exactly for a stage with only frame-synchronous stages of
ratio 1 ahead of it, since every stage gives the same bits however its input is cut into calls.
The example's voice is oscillator, filter and gain, all frame-synchronous and of ratio 1, so a
note lands on its frame.

What S72 asked of this document, a voice behind a stage that bursts or changes rate, falls in two
cases.

- **A chain M18 admits**, of input group 1, with a stage of shortfall or another ratio ahead of the
  stage a packet acts on. The chain's composed input group is 1, so every stage ahead receives f R
  frames for the call's f, R the rate ahead, an integer, and writes them whole; a segmented stage
  inside `steady` declares its shortfall to the chain as 0. So a packet at frame f of the call acts
  at frame f R of the stage, exactly. `S/limit_check` plays a packet at every frame of buffers of
  64, 37 and 1 frames, after buffers that fill the stages, into an `offset` whose design the
  handler sets from 0 to 1, behind `up2`, `up3`, `up2 | down2`, `steady<segmented_region<16>>`,
  `up2 | segmented_region<2>` and `up2 | steady<segmented_region<8>>`, and finds the first frame of
  1 at f R for all 102 packets of each: "limit_check: every packet landed at f R". The card's Limit
  states that and its condition, the chain's input group 1 (M26).
- **A chain M18 refuses**, of input group above 1, such as `examples/voice.h`'s `twice` and
  `twice_iir`, the oscillator at twice the rate taken down by `down2` and `iir_down2`, of input
  group 2. The helper does not play it (M18, M26). A caller gives such a voice its packets at a
  buffer's start, or at a multiple of its group, by splitting by hand, and the guide's page says
  so.

### 6.6 A controller's value

The example's handler takes a controller's 32 bits to a q31 control on [0, 1) by its top 31 bits,
and pitch bend's to a signed q31 word on [-1, 1) by flipping its top bit (M16; `control.md`'s
finding 64). The first keeps every bit a MIDI 1.0 controller had (7 bits, or 14 as a pair stays
two, 5.2) and all but the lowest of a MIDI 2.0 one; the second keeps every bit and puts the centre
0x80000000 at 0. The example's voice is `float`, so its handler then takes the q31 word to a
float by `convert`'s rule, the integer's conversion to `float` and a multiply by 2^-31, one
rounding to nearest, none for a word of at most 24 significant bits. The page states both steps, and the library gives no mapping (M1).

### 6.7 Its price

The voice of the workloads is `gain<float, 2>` then `svf<float, 2, 1, frequency>`, a call of 64
frames. The rows "nothing set" have a handler that does nothing, so the difference to a split by
hand is the helper's own; the rows "a gain set" set the gain's design at each packet, which starts
its ramp, and are given for their bits, which equal the hand split's on every key at 1, 4 and 16
packets (`table.py`'s last line). Instructions, from `table.py`:

| A call of 64 frames | M4F | M4, soft float | M33 | M55 |
|---|--:|--:|--:|--:|
| The voice, `process()` | 4,786 | 154,995 | 4,662 | 4,974 |
| By `play()`, no packet | 4,943 | 155,486 | 4,820 | 5,150 |
| By `play()`, two empty queues | 4,953 | 155,253 | 4,833 | 5,160 |
| 1 packet, split by hand | 5,158 | 155,746 | 5,032 | 5,587 |
| 1 packet, by `play()` | 5,245 | 155,840 | 5,124 | 5,476 |
| 4 packets, split by hand | 5,922 | 156,676 | 5,818 | 6,280 |
| 4 packets, by `play()` | 6,147 | 156,905 | 6,029 | 6,447 |
| 16 packets, split by hand | 9,730 | 160,899 | 9,726 | 9,807 |
| 16 packets, by `play()` | 10,485 | 161,685 | 10,380 | 10,358 |

| Derived | M4F | M4, soft float | M33 | M55 |
|---|--:|--:|--:|--:|
| `play()` over `process()`, no packet | 157 | 491 | 158 | 176 |
| A split's own, 1 a call | 372 | 751 | 370 | 613 |
| A split's own, 4 a call, each | 284 | 420 | 289 | 326 |
| A split's own, 16 a call, each | 309 | 369 | 316 | 302 |
| `play()` over the hand split, 1 packet | 87 | 94 | 92 | -111 |
| `play()` over the hand split, 4 packets | 225 | 229 | 211 | 167 |
| `play()` over the hand split, 16 packets | 755 | 786 | 654 | 551 |
| That excess fitted: a call | 45 | 46 | 58 | -82 |
| That excess fitted: a packet | 44.4 | 46.2 | 37.3 | 40.7 |
| `.text`, `play()` over the hand split, 1 packet (bytes) | 448 | 384 | 424 | 272 |

A split is `control.md` 4.3's call, there about 381 on the M4F for another chain (`gain | svf |
gain` split at 17 and 47), here 284 to 372. Beside it the helper's whole excess is fitted by least
squares over 1, 4 and 16 packets as a cost a call and a cost a packet, the two not to be added to
the rows above them: on the M4F 45 a call and 44.4 a packet, the clock's publishing, the entry's
checks, each queue's front, the subtraction that finds a packet's frame, and the late count. The
157 of the first derived row is the helper with no packet against an unsplit `process`, a
different comparison, and holds the clock and the checks too. On the M55 the compiler inlined the
helper and the hand split differently, so its excess at one packet is below the hand split's and
its fit's cost a call negative; its cost a packet is the others'. The rows "a gain set" cost the
gain's ramp beside these and are not part of the helper's price.


## 7. The harness, the C ABI and the pages

### 7.1 The battery

In an image of its own, `catenae_tests_midi`: the parser over MIDI 1.0's cases byte by byte, the
translation against the documents' numbers, the queue and the frame clock on the host and under
two threads (the thread sanitizer's leg and the arm64 leg run them), the clock's torn read as
`S/clock_threads` reaches it, and the helper against the same packets applied by hand at the same
frames, bit for bit, with its refusals as `S/trap_check` runs them, as `S/host_check`,
`S/queue_threads` and `S/clock_threads` do. Its cases include one for each of `mutate.py`'s
mutations, so the battery catches each (5.1).

On the bare-metal legs, beside the timer interrupt's test (M6): `uart_main.cpp` enables the
board's first CMSDK UART's receive interrupt, which parses, translates, stamps and pushes each
byte; the main loop drains the queue and logs each packet, then compares the log with the same
stream parsed on the main loop. In the second pull request it drains without the helper; the
third adds the voice played by `play` (M28). QEMU feeds it a file through a character device
(`uart.sh`: `-chardev file,id=midi,path=...,input-path=midi_stream.bin -serial chardev:midi`).

The test accounts for what it ran: the interrupts taken, the most bytes read in one, the most
packets held in the queue, and the overruns (STATE's bit 3, cleared by writing 1). With a queue of
128, `docs/sketches/midi/uart.sh KEY S-KEY` prints "380 bytes, 92 packets of 92, 0 dropped, 0
late" and "0 overruns: ok" on each board, with 375, 373, 374 and 371 interrupts, at most 4 bytes
in one, and at most 4, 13, 9 and 7 packets held (M4F, M4 in soft float, M33, M55). A second image,
`midi_uart_small` (`uart.sh KEY S-KEY midi_uart_small`), has a queue of 4 and a drain that waits
100,000 iterations after each, so the queue fills: it checks that the packets logged and dropped
add to 92 and that the log is the stream's packets in order with some left out, and needs at
least one dropped and the queue held full. Two runs on each board kept 21 to 45 of the 92, at most
4 held, 0 overruns: ok. QEMU's timing on the host sets how many, so the test checks the account and
not a count.

Those counts are an idle host's, and the sketch's. On CI's runners the library's images ran at
another pace (runs 50870294564 and 51056745802, each leg's lines read by
`sh docs/sketches/midi/audit-implementation/ci_uart.sh`): with a queue of 128 the 380 bytes came in
4 to 14 interrupts, 96 to 271 bytes in one, and one run was 3 buffers in all; with a queue of 4 the
image kept 8 to 26 of the 92, and once 91. The 21 to 45 above was the sketch's figure, not the
library's image's.

The library's images were then rewritten to ask nothing of the pace (`tests/bare_metal/uart.cpp`,
the counter SysTick; and a third image, `tests/bare_metal/frame_clock_interrupt.cpp`, in which
SysTick's handler is the clock's audio side and the main loop its reader, run with
`-accel tcg,one-insn-per-tb=on`). Their lines over five runs on each of the four boards and on the
M55 at the audit level
(`ctest --test-dir BUILD -R 'midi_uart|frame_clock_interrupt' -V --repeat until-fail:5` in each
leg's tree, QEMU 8.2.2; the host's four cores had a load average of 10, other builds running beside
it, so these are not an idle host's): `catenae_midi_uart` printed
"380 bytes, 92 packets of 92, 0 dropped" in every run, with 13 to 81 packets on their frame, 11 to
79 later and as many counted late, 0 early, and the voice from the frame its first open note was
handed at, in 79 to 506 buffers and 4 to 377 interrupts, 3 to 366 bytes in one, at most 7 to 92
packets held, in 0.4 to 1.0 s; `catenae_midi_uart_small` drained 4 to 29 of the 92, the fifth packet
the first dropped and 0 differing in every run, in 1 to 9 buffers and 2 to 373 interrupts, in 0.1 to
1.0 s; `catenae_frame_clock_interrupt` took 50,996 to 524,627 stamps, 0 wrong, over 618 to 3,917
interrupts, 16 turns split between two adjacent instructions in every run, in 0.5 to 2.8 s.

Writing it found four things the library's test must carry:

- **The vector table.** `platform/cortexm_startup.c` has the 16 core vectors and no external
  interrupt's. The test points VTOR at a table of its own in RAM, as the sketch does, and the
  startup stays as it is (M21).
- **QEMU 8.2.2 swaps the receive and transmit interrupts** of the AN505 and AN547's UARTs, so the
  receive interrupt arrives on the documented transmit line (33 on the M33, 34 on the M55). It
  was fixed by commit 5a558be9 (2.2), in QEMU 9.1.0 and 8.2.7; Ubuntu 24.04's 8.2.2, which CI
  installs, does not have it. The test installs its handler on both lines on those two boards,
  with a comment naming the commit, which is right on either QEMU (M21). The audit ran each board
  with one line alone: the AN505 works on line 33 alone and the AN547 on line 34 alone, and on the
  receive line alone each stops with a HardFault. The sketch installs the second line on the AN386
  too, which M21 does not name and which is harmless there.
- **The order of the clear.** QEMU's model takes the next byte as soon as the data register is
  read, so a handler that reads and then clears the interrupt can clear the next byte's and lose
  it. The handler clears first, then reads while the receive buffer is full (DDI 0479: INTCLEAR's
  bit 1, STATE's bit 1). On the hardware a byte arriving between a read and a clear would be lost
  the same way, so the test's handler is the example a reader's driver follows.
- **No pacing.** QEMU's model ignores BAUDDIV and hands a byte when the buffer is empty and its
  character device is read, so the test asks nothing of when a byte arrives: it checks what
  arrives, in what order and with what account, and, since the audit of the implementation, each
  packet's frame against its own stamp; the stamp itself is the frame clock's tests', and a
  byte's cost the counts' (5.5).

### 7.2 The ratchet and the probes

The ratchet's rows are the workloads above that a change would move: a byte through the
interrupt's path (`midi_isr_f32`, the mixed stream, and `midi_isr_two_f32`, F0 01 F6), a
translation, a stamp and a stamp behind, and the voice by `play()` with none, 1 and 16 packets
beside its hand split (`midi_play*`); a probe set `midi`, the voice played from a queue, with its
link gate, which holds it to no software double. Their baselines and ceilings are a Bench run's,
copied from its artifacts.

### 7.3 The C ABI

An eleventh kind of row (M17): a chain driven by a queue and a handler given as a C function, so the
helper itself is reached from C, beside the queue's push, the parser's feed and the translation's.
The handler is `void (*)(void* user, const uint32_t words[4], size_t frame)`; it runs on the audio
thread inside the call and may set a design through the section's own functions or write a
control's values from its frame on, and nothing else: it does not push, pop or read the queues
through the section's functions, and it does not call the row's `_process` again. The status
codes are the existing ones and code 13 for a call longer than the latency
(`CATENAE_C_CALL_ABOVE_LATENCY`); a queue's drops and the late count are read by functions of
their own, the late count on the audio thread.

### 7.4 The example, its notebook and the guide's page

The voice of M5: a note's number and pitch bend to octaves (`offset` of the note's octaves from a
reference, pitch bend's word by a range, through `octaves_to_frequency`) as the oscillator's
frequency control; a controller to `svf`'s cutoff as a control (6.6); and the level opened and
closed by the handler setting a ramped `gain`'s design at Note On and Note Off. It needs no new
stage. The notebook plays it from a stored byte stream through the C ABI (M17) and draws the notes
against their frames; the guide's page, after *A key* (placed after *A voice*, which landed since),
is written by a spawned agent (D53), and
says how a voice M18 refuses is given its packets (6.5).


## 8. What this decision rewords

Each passage keeps its words until the pull request that changes what it describes: the first
pull request rewords what the queue makes false (the rule, the cores, the assumptions, the
sanitizers, the register and the orders), the second what the clock adds to them, the third
AOU-010 and the check code, and the fourth the rest (the charter's lists, the C ABI's kinds,
the chapter table, the guide and D61's sentences). Where a sentence already names the queue, the
second adds "and its frame clock".

- **D19** (`PLAN.md` section 1), first pull request. It gains a last sentence: "Two threads meet
  only through a junction, a mailbox, or a queue and its frame clock (D44, D69); the queue and the clock are configurations and states as a junction is, and join no
  chain." The second pull request adds "and its frame clock" where the first wrote "a queue".
- **D44**, first pull request. "A *mailbox* carries one value between two threads: one poster,
  one taker, the newest wins, nobody waits." gains: "A *queue* carries every item, in order, from
  one producer to one consumer, never waiting, and drops and counts an item that arrives when it
  is full; a frame clock beside it stamps an item from any number of producers, which read it while
  the audio side alone writes it, lock-free and not wait-free (D69)."
- **D43**, no change: the queue is not a stage, and S42 named D43 only for the key.
- **D45**, fourth pull request, no change: its words say what a row is and not how many kinds
  there are.
- **The charter** (`PLAN.md` section 2), fourth pull request. "junctions; mailboxes; and the
  measurement harness" becomes "junctions; mailboxes; queues and their frame clock, with MIDI's
  input (the parser, the translation into the MIDI 2.0 protocol, and the helper that plays a chain
  from queues); and the measurement harness".
- **`PLAN.md`'s opening line 6, `README.md` line 10 and `CLAUDE.md` line 9**, fourth pull request.
  "and the *mailboxes* that carry a value between threads" becomes "the *mailboxes* that carry a
  value between threads, and the *queues* that carry every item".
- **`CLAUDE.md`, the rules that bind**, first pull request, then the second. "Two threads meet
  only through a junction or a mailbox, one thread per side (D19, D44)." becomes "Two threads meet
  only through a junction, a mailbox, or a queue and its frame clock, one thread per side, the
  clock's producers any number (D19, D44)."
- **`PLAN.md` 6.1, Cores**, first pull request. "A junction and a mailbox need lock-free 32-bit
  atomic operations (asserted)" becomes "A junction, a mailbox, a queue and a frame clock need
  lock-free 32-bit atomic operations (asserted)".
- **`PLAN.md` section 6** gains a section on queues and their frame clock, as 6.3 is on mailboxes,
  the contract page's summary, its title "Junctions, analyzers, mailboxes, queues and generators";
  the first pull request writes the queue's part and the second the clock's.
- **`PLAN.md` 6.3's assumptions of use**, first pull request. "A junction and a mailbox each
  assume one thread per side, where an interrupt handler counts as a thread." becomes "A junction,
  a mailbox and a queue each assume one thread per side, where an interrupt handler counts as a
  thread, and a frame clock one writer and any number of readers." Its "where a timer interrupt is
  the poster and the producer" gains ", and a UART's receive interrupt a queue's producer".
- **`PLAN.md` 7.3, Sanitizers**, first pull request. "Every junction and the mailbox run under the
  thread sanitizer" becomes "Every junction, the mailbox, the queue and the frame clock run under
  the thread sanitizer"; "One bare-metal QEMU test makes a timer interrupt the poster and the
  producer" gains "and another a UART's receive interrupt a queue's producer"; and "the
  junctions' and the mailbox's tests their audio-side calls" becomes "the junctions', the
  mailbox's and the queue's tests their audio-side calls".
- **`PLAN.md` 7.5, the C ABI**, fourth pull request. After the tenth kind: "An eleventh came with the
  MIDI queue (D69): a chain driven by queues and a handler given as a C function, the
  helper reached from C, a call longer than the frame clock's latency the status
  `CATENAE_C_CALL_ABOVE_LATENCY` (13)."
- **`docs/contracts/c_abi.md` and `requirements/c_abi.sdoc`**, fourth pull request. The page gains,
  after the `BK` row's description, the eleventh kind's: its `_process`, its handler and what the
  handler may do, and its status 13; the requirements gain one for it.
- **`PLAN.md` section 8, the register**, first pull request. "One thread per side of a junction or
  a mailbox" becomes "One thread per side of a junction, a mailbox or a queue, and one writer of a
  frame clock". "Each junction and the mailbox carries a requirement that states its memory orders
  and the argument for them" becomes "Each junction, the mailbox, the queue and the frame clock
  carries ...".
- **AOU-001** (`docs/assumptions.md`), first pull request, then the second. "One thread per side of
  a junction or a mailbox." becomes "One thread per side of a junction, a mailbox or a queue; one
  writer of a frame clock and any number of readers. On one core an interrupt counts as a thread,
  and runs whole between two of the other side's instructions where it preempts them; where the
  audio side is the interrupt of higher priority, a frame clock's reader reads again."
- **New assumptions**, the second and third pull requests: a reading less than 2^31 ticks after
  the latest buffer's start or at most 2^31 before it (4.4); the receive interrupt reading a byte
  within a byte's time at MIDI's rate (5.5); and a C handler's limits (7.3). A latency at least
  every call is a check (M24), not an assumption.
- **AOU-010**, third pull request. "A setter is called between calls, never during one." gains:
  "A handler `play` calls is between two of the chain's calls, and may set a design."
- **`PLAN.md` 11.2's rule 6**, fourth pull request. Its list of a chain's words "(chain, strip,
  generator, analyzer, tap, junction, mailbox)" gains "queue, frame clock"; and the glossary
  gains rows for *queue*, *frame clock*, *packet*, *stamp* and *late*, and tells apart a packet's
  *group* from a chain's *input group* and the helper's *handler* from the check handler, each in
  the pull request that brings the word.
- **`PLAN.md` 11.3's chapter table**, fourth pull request. "| Threads and clocks | Two call sites
  that cannot share a lock | Junctions and mailboxes |" becomes "... | Junctions, mailboxes and
  queues |".
- **The guide's Threads and clocks**, fourth pull request, by a spawned agent (D53). "Two threads
  meet in two places only: a *mailbox*, which carries one value, and a *junction*, which carries
  frames." is reworded to name the queue, which carries every item, and its frame clock, with a
  pointer to the MIDI page.
- **`docs/design/control.md` 4.4**, fourth pull request. "That is 8.2's, and by S42 a design and a
  decision of its own." becomes "D69 answers it: a `queue<T, Capacity>` of the
  caller's stamped events, played by the helper (M12)."
- **D61**, fourth pull request. "Later: the key (D65), and, by a design document and a decision of
  its own, the UART's MIDI queue of Universal MIDI Packets." becomes "Later: the key (D65) and the
  UART's MIDI queue of Universal MIDI Packets (D69)."; and "It amends neither the
  charter nor D19, D43 and D44, which the key's and the queue's decisions reword." stays, being
  true.
- **CC's row** (`PLAN.md` section 10), fourth pull request. "Then, each after a design document
  and a decision of its own, the key and the UART's MIDI queue;" becomes "Then the key (D65) and
  the UART's MIDI queue (D69);".
- **`PLAN.md` section 13**. "the UART's MIDI queue, which D61 leaves to a design and a decision of
  its own;" is struck in the fourth pull request, and the list gains "sending MIDI, a timeout on
  a held CC 6, and a stage that reads MIDI (D69);".
- **`check.h`**, third pull request: `call_above_latency`, code 13, beside `backing_length` (2.3).


## 9. Questions for the maintainer

None is open. Writing the design out raised four, answered on 2026-12-16 by M18 to M21, and the
audit put eight, answered the same day by M22 to M29:

- **9.1 What M15 refuses.** What cannot be split at a packet's frame is a chain whose
  `input_group` is above 1; a buffer of fixed extent is a call's, and can be viewed as a span of
  dynamic extent. Answered by M18, and by M26 where S72 asked.
- **9.2 The scaling of an RPN of index 0 to 31**, on which M2-115-U and M2-104-UM each defer to
  the other (5.3). Answered by M19.
- **9.3 A bank after a program change**, which D.3.4 does not say. Answered by M20.
- **9.4 The bare-metal test's two workarounds**, the startup's missing external vectors and QEMU
  8.2.2's swapped interrupts (7.1). Answered by M21.


## 10. What the draft decides that no answer covers

- The names: `queue.h`, `frame_clock.h`, `midi.h`, `play.h`, `play`, `sources`, `stamped`,
  `midi_queue`, `byte_parser`, `translator`, `frame_clock_spec`, `call_above_latency`, `CATENAE_C_CALL_ABOVE_LATENCY`.
- The queue a configuration and a state, as a junction is, where the mailbox is an object with a
  constant constructor; no reset, all zero being empty (3.1).
- A queue's capacity is a power of two, at most 2^31 (3.1).
- `dropped` is the producer's and is never cleared; the late count is the consumer's, read on the
  audio thread (3.5).
- The clock's seqlock of two slots by release and acquire, no fence (4.2); the count skipping 0
  (4.1); the conversion as whole frames and a fraction with its correction (4.3); a reading before
  the latest buffer's start stamped behind it (4.3).
- The latency in the clock's spec, and `from_spec`'s refusals of a 0 (4.1).
- M8 read as a packet's stamp plus the latency; a packet due at the call's length is the next
  call's; a packet whose frame has passed applied where the helper has reached (6.2).
- A real-time byte inside SysEx is sent at once, before the SysEx's later packets; a SysEx's last
  packet held until it ends; an F0 inside a SysEx ending it and starting another (5.1).
- System Reset sent as a packet, leaving the parser's and the translation's state (5.1).
- An RPN or NRPN sent without a CC 38 takes an LSB of 0; a number whose two bytes are of different
  kinds is not whole and sends nothing; a CC 38 with no valid CC 6 sends nothing (5.2).
- The translation's state is one group's (5.4).
- At one frame, the lower queue's packet first, late packets among them (6.4).
- The helper takes any queue whose item has a stamp (3.3); the sketch's takes MIDI queues.
- The C handler's signature and what it may do, the eleventh kind's functions and status 13 (7.3).

F9 and FD dropped and F4 and F5 dropped and clearing running status are MIDI 1.0's own (p. 6 and
A-2's rule 3), not the draft's.


## 11. Pull requests

Each with its battery, requirements and ratchet rows, in CC's row after the key's and before the
chain that holds the chain that makes its control (M9), and each with the passages of section 8
named for it:

1. **The queue.** `catenae/queue.h`, the queue's part of `docs/contracts/queue.md`, its
   requirements with its memory orders' argument, its battery under two threads, the sanitizer
   and the arm64 leg, and the rule, the cores, the assumptions, the sanitizers and the register
   reworded.
2. **The frame clock, the parser and the translation.** `frame_clock.h` and `midi.h`, compiled
   in `catenae` (`src/frame_clock.cpp`, `src/midi.cpp`), the clock's section of `queue.md` and its
   orders' requirement (M22), their batteries in the image `catenae_tests_midi` with the torn
   read's test, the bare-metal UART test draining without the helper (M6, M21, M28), the
   ratchet's producer rows counted across the call, and the clock added to the rule's words.
3. **The helper.** `play.h` and `check.h`'s code 13, its battery against splits by hand and its
   refusals at the entry, its refusal of M18 as a compile-fail case, the UART test playing the
   voice (M28), its ratchet rows, AOU-010 and the assumptions it brings.
4. **The harness and the pages.** The probe set `midi` and its link gate, the example, the C ABI's
   eleventh kind and its section, the notebook, the guide's page and Threads and clocks' rewording,
   and the rest of section 8.


## 12. What would stop the work

- A core on which the queue's or the clock's orders cannot be had from the library's atomic
  operations (`compiler.h`): the work stops and reports it.
- A QEMU on CI that delivers neither line of M21: the bare-metal test is reported, not skipped.

A key on which a byte's worst path through the interrupt passes what a byte's time allows at that
core's clock does not stop the work: the card states the limit and the work reports it.


## 13. What this design has not done

- It has not run on hardware, nor at MIDI's rate: QEMU's model hands a byte when its buffer is
  empty and does not pace it (7.1).
- It has not counted Hexagon: its toolchain is not in the sketch's container, and the UART is the
  Cortex-M boards'.
- Its counts are of the parser, the translation and the clock inline, where the library compiles
  them into `catenae` (5.5).
- It has not read the MIDI 1.0 electrical specification as a document of its own; the rate it
  uses is the Detailed Specification's p. 1.
- It has not tried USB MIDI 2.0 or a network session (5.6).
- It uses no jitter-reduction timestamps (2.1).
- It has not built on MSVC or AppleClang; the audit did not either.
