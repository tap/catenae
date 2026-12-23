# The queue contract {#queue_contract}

<!-- Copyright 2026 Timothy Place -->

A queue carries every item, in order, from one thread to one other: one producer, one consumer,
neither ever waiting (D44, D69), and its frame clock stamps each with the frame it arrived in. It
is how a stream of events reaches the thread that runs a chain when every event matters: MIDI's
packets from a receive interrupt, a control thread's notes. Where a mailbox carries a state, the
newest value replacing one never taken, a queue keeps each item until the consumer takes it, and
when it is full it drops the item that arrives and counts it. It joins no chain, so it is not a
junction. `catenae::queue<T, Capacity>` (`catenae/queue.h`) is the one queue; its card is on
[its header's page](queue_8h.html), and its requirements, @reqref{CAT-QUEUE-001} to
@reqref{CAT-QUEUE-008}, are in `requirements/queue.sdoc`. Its members are documented here, once.

| Member | Meaning |
|---|---|
| `queue<T, Capacity>` | The configuration: empty, trivially copyable, `constexpr`. `Capacity` is a power of two, at least 1 and at most 2^31: a queue of no items, of a capacity that is no power of two or of more than 2^31 does not compile, each by a message of its own (CAT-QUEUE-005). Where `std::size_t` is 32 bits the compiler's bound binds first: a state of 2^31 items is past its largest object and does not form (CAT-QUEUE-004). |
| `state` | The ring of `Capacity` items and three 32-bit words, the producer's count of items kept, the consumer's of items taken and the producer's of items dropped. A plain aggregate: all zero is empty, so a static one is in `.bss` and needs no start-up code and no reset. |
| `push(state, item) noexcept` | Exactly one thread, the producer. Keeps `item` and returns true, or, when `Capacity` items are held, writes nothing, counts a drop and returns false. Never waits. |
| `front(state) noexcept` | Exactly one other thread, the consumer. The oldest item not yet taken, or null when there is none. It stays the front, its slot the consumer's, until `pop`. Never waits. |
| `pop(state) noexcept` | The consumer, after `front` gave an item, once for that item: the item is gone and its slot the producer's again. Nothing checks that a `front` came first, at either check level (CAT-QUEUE-007, below). |
| `dropped(state) noexcept` | Either thread: the items dropped so far, modulo 2^32. Nothing clears it, so a rate is the difference of two readings. |
| `capacity`, `value_type` | `Capacity` and `T`. |
| `T` | Trivially copyable and trivially default constructible, each asserted by a message of its own, so that the state holding it is plain storage: a packet and its stamp, a note and its frame. It owns everything it refers to: a `T` that says it holds a view, `holds_view<T>`, does not compile, by a third message (CAT-QUEUE-005), as a mailbox's value does not. |

## How it works

A ring of `Capacity` slots and two counts that wrap, the queue of one producer and one consumer
of L. Lamport, "Specifying Concurrent Program Modules", *ACM TOPLAS* 5(2), 1983, its section 3.4
and Fig. 6. An item's slot is its count's low bits, and the items held are the difference of the
two counts, both modulo 2^32: a capacity that is a power of two at most 2^31 makes both right
through the counts' wrap (CAT-QUEUE-004). The producer writes a slot and then publishes its count
with release; the consumer reads that count with acquire before the slot, and publishes its own
with release once it has read it. Each side writes only its own words, and the producer writes a
slot only while the queue is not full, so never the one the consumer reads. Where Lamport's PUT
waits for room, a push drops its item, and the branch that drops writes no slot. The memory
orders and their argument are CAT-QUEUE-003's.

The words are plain 32-bit words in the state, read and written through the library's atomic
operations (`catenae/compiler.h`), which are lock-free on every target (asserted), as a
junction's are. On MSVC those operations are read-modify-writes, so a queue's state is never in
read-only memory.

An item that is not yet due holds those behind it: the consumer takes items only from the front,
so the order is kept. Sizing the queue is the integrator's: a queue fed by a UART needs the bytes
that can arrive between two drains, and one fed by a host or a USB source what that source can
send in that time.

A full queue drops items, never messages, and a message can be several items: a System Exclusive
message is a packet for each six bytes. When the items dropped are the end of one SysEx and the
start of the next, the consumer takes a start, continues and an end with nothing between them:
well formed, and neither message. A continue dropped from the middle of one leaves the same, a
message shorter than the one sent. No item says so. Only `dropped` moved, and it moved when the
drop happened, while the items either side of the drop are taken later, so the count read when
such a sequence's start is handled and again at its end can be the same (CAT-QUEUE-008). What
bounds it is that a queue that drops is full: the items kept before a drop and not yet taken are
the `Capacity` it then held, the item before the drop the last of them. A consumer that gathers
SysEx reads `dropped` at each item while that item is the front, before its `pop`, as a handler
of `play` is given it, and compares the count with its reading at the item before, its first
reading with 0, the count of a queue at rest. Where the count differs it holds in doubt the
message it is gathering and each one that starts at that item or among the `Capacity` - 1 taken
after it. Each condition binds: a count read after an item's `pop` puts one item more in doubt,
the `Capacity` taken after it; a first reading compared with a count read later than rest, the
drop already made, shows no difference; and the count is modulo 2^32, so 2^32 drops between two
readings read as none. For a MIDI queue and its SysEx the Limit is CAT-MIDI-013's, with the same
rule. The producer knows at once, by `push`'s return.

## The frame clock

A *frame clock* is the queue's companion: it stamps an item with the frame it arrived in, so the
audio thread can apply it there (D69). `catenae::frame_clock` (`catenae/frame_clock.h`) is the one
clock; its card is on [its header's page](frame__clock_8h.html), and its requirements, from
@reqref{CAT-FRAME-CLOCK-001}, are in `requirements/frame_clock.sdoc`. Its sides and its conversion
are compiled once (`src/frame_clock.cpp`).

| Member | Meaning |
|---|---|
| `frame_clock_spec` | The counter's ticks in frames as two integers, `ticks_numerator` ticks in `ticks_denominator` frames (25 MHz at 48 kHz is 3125 in 6, a 1 MHz timer 125 in 6), and `latency_frames`, the clock's *latency*: the frames after its stamp an item is applied, at least the largest call's, from 1 to 2^31 - 1. A `with_` setter for each. |
| `frame_clock_design` | The spec, and with d = q n + r what a producer converts by: q, r and the multiplier ceil(2^32 r / n). `from_spec` refuses a numerator or a denominator of 0, a latency of 0 and a latency of 2^31 frames or more, each with `invalid_argument` (CAT-FRAME-CLOCK-001), and takes any other ratio, a counter slower than the frames among them. |
| `frame_clock` | The configuration: its design, `from_spec(spec)`, `design()` and `latency_frames()`, each a constant expression where the spec is one. |
| `frame_clock_state` | 24 bytes: two slots of a buffer's first frame and the counter's reading when it began, the count of buffers published, whose low bit names the latest's slot, and the audio side's next frame. All zero is no buffer yet. |
| `begin(state, ticks) noexcept` | The audio side, and only it, as a buffer begins: publishes the buffer with the counter's reading and returns its first frame. |
| `end(state, frames) noexcept` | The audio side, after the buffer: its frames counted, so the next buffer's first frame follows them. A second call before the next `begin` counts the frames a stall missed (below). |
| `stamp(state, ticks) noexcept` | Any producer, on any thread: the frame its reading falls in, 0 before any buffer. |
| `frames_since(ticks)`, `frames_until(ticks)` | floor(ticks d / n) and ceil(ticks d / n), modulo 2^32: the conversion `stamp` makes either side of a buffer's start. |

The frames since a buffer began are floor(since d / n), which with d = q n + r is since q plus
floor(since r / n). A producer takes the second by multiplying by the ceiling's multiplier, which
gives that or one more, and tells one more by comparing two products of the integers, so a stamp
is exact over the counter's whole range and divides nothing (CAT-FRAME-CLOCK-005). A reading taken
before the latest buffer began, which a producer can stamp after the audio side has published
that buffer, is read as behind it: a `since` of 2^31 or more is stamped ceil(behind d / n) frames
before the buffer's first (CAT-FRAME-CLOCK-006). The count of buffers skips 0 when it wraps, from
2^32 - 1 to 2, so it never reads as no buffer again (CAT-FRAME-CLOCK-003).

The audio side alone writes the state, and any number of producers read it. `begin` writes the
slot the latest buffer does not name, each word with release, then publishes the count with
release; `stamp` loads the count with acquire, the slot it names with acquire and the count again,
relaxed, and uses the slot only if the count has not moved. The audio side rewrites a slot two
buffers after it was published, and begins to only after it has published the buffer in between,
so a producer that read a word of that rewrite has seen the count move, which is why its second
load of the count needs no order. It is a seqlock of two slots ordered by release and acquire on
the words themselves and no fence, which the thread sanitizer does not model; it is lock-free and
not wait-free, reading again only while a buffer is published under it. Where the producer
interrupts the audio side on one core, it reads once (CAT-FRAME-CLOCK-004). The three release
stores and the three acquire loads are held by the argument in that requirement's rationale and by
no test: every word the two sides share is read and written by an atomic operation, so the thread
sanitizer has no plain access to report where an order is made relaxed, and the battery has no
test that fails for it.

A latency of 0 is refused, and so is one of 2^31 frames or more: the audio thread reckons an
item's frame as a signed distance of 32 bits from its call's first frame, which so long a latency
would wrap; 2^31 frames are 12.4 hours at 48 kHz. The distance is of the stamp plus the latency,
so a latency taken leaves the stamp that much less: an item stamped k frames after a call's first
frame is read as passed once k plus the latency reaches 2^31 (AOU-023).

What lies between a stamp and the moment a message was sent is outside the clock and is its
Limit (CAT-FRAME-CLOCK-008): the wire (a UART's message is read at its last byte), the interrupt's
latency, a call that begins late, a stall of the audio side whose frames are not counted, and the
two clocks' nominal ratio, converted only from the latest buffer's start.

A stall of the audio side, a call that begins d ticks late, does two things. It moves the late
buffer's stamps early by d ticks, relative to the frames, so a stamp can fall below the one before
it. And the stamps taken while the stall lasted were reckoned from the buffer before it: each runs
ahead of the frames by as far into the stall as it was taken, up to d. Its item is then due that
long after the audio resumes, and the latency more, and being a front until then it holds every
later item behind it, each whose frame has passed by then applied late when it goes. The clock
has the remedy: the audio side counts the frames it missed, `end(state, missed)`, before its next
`begin`. The frames then keep step with the counter, and an item stamped during the stall is
applied at its frame, the latency after its stamp, or, where the frames counted have passed that
frame, where the call that resumes stands, frame 0 before any piece, and counted late.

## Playing a chain from queues

`play` (`catenae/play.h`) is how the audio thread applies what the queues carry: it takes a
chain's call as the chain's `process` takes it, with the call's *sources* (the frame clock, its
state and the consumer's side of each queue) and the counter's reading when the buffer began. It
publishes the buffer to the clock, runs the chain up to the frame the earliest due item falls on,
calls the caller's *handler*, `handle(what, frame)`, takes the item and goes on, and runs the
rest after the last; its output is bit for bit the same calls split by hand at the same frames.
Its card is on [its header's page](play_8h.html), and its requirements, from
@reqref{CAT-PLAY-001}, are in `requirements/play.sdoc`.

| Member | Meaning |
|---|---|
| `sources_of<Queues...>` | The clock, its state, a pointer to each queue's state and `late`, the count of items applied after their frame, the consumer's, a plain word read on the audio thread. Each queue is a `queue<T, Capacity>` whose `T` has a `stamp`, a `std::uint32_t`, which `play` asserts at compile time, and a `what`. |
| `sources<Capacities...>` | `sources_of` over MIDI queues, each of its own capacity. |
| `play(chain, state, workspace, in, out, sources, ticks, handle, controls...)` | The chain's call, split at each due item. Also with the chain's `memory` in place of the state and the workspace. Returns what `process` returns. |

`play` checks the whole call once, at its entry, a call of no frames too, before it publishes
the buffer, before any piece runs and before any item is handled or taken (CAT-PLAY-002). The
checks are the chain's own, made by its `check_call` (CAT-CHAIN-032) with the chain's codes and in
its order: in every build whole frames in, each control's and the key's length and the output's
room, and at the audit level the state, the backings and each overlap. Then a call longer than
the clock's latency is refused with `call_above_latency`, code 13. So a call that is refused has
run no frame, handled no item and published no buffer. The pieces run by the chain's `run_call`
(CAT-CHAIN-033), which trusts that check for the caller's buffers. A chain whose `input_group` is
above 1 takes its input a group of frames at a time, cannot be cut at an item's frame, and does
not compile; nor does a queue whose item's `stamp` is not a `std::uint32_t`, since a narrower
stamp would be timed rightly only until the frames passed its width.

An item is due when its stamp plus the clock's latency, counted from the buffer's first frame,
falls inside the call; its frame within the call is that count. One due at the call's length is
the next call's first frame. One whose frame has passed, before the call or before the frame the
helper has reached, is applied where the call stands, frame 0 before any piece, and counted late
(CAT-PLAY-004). At one frame the lower queue in `sources` goes first; each queue's order is
kept, since only fronts are taken. A call of no frames publishes its buffer and applies only
what is late.

No call being longer than the latency, an item stamped during one buffer is due after it: in the
next, at the same offset, where every call is the latency's length. An item can still be late,
for one of four reasons, none of them a call's length (CAT-PLAY-009): its producer was held
between its reading and its push, past its frame; its reading was taken just before a buffer
began and it was pushed after that buffer's call looked at its queue; its stamp is below the one
before it in its queue, as a call that began late gives; or the audio side counted frames it
missed, `end(state, missed)` after a stall, past the item's frame, so that no call held that
frame and the item is applied where the call that resumes stands. Such an item is applied where
its call stands, frame 0 before any piece, and counted late. Pushed before the call its frame
falls in looks at its queue, in stamp order, with no frames counted past it, an item is on time.

The `what` a handler is given is the queue's own item, in its slot. It stands until the handler
returns: `play` then takes the item, and the producer may write that slot again. A handler that
keeps what it was given copies it.

One audio thread runs `play` over a set of sources: it is the clock's one writer and the
consumer of every queue in them, and `late` is its own. Each queue has one producer thread, any
number of producers stamp, and `dropped` is read from either side.

## What the compiler cannot check

- **One thread per side** (AOU-001), where an interrupt handler counts as a thread. Two producers,
  or two consumers, are a data race no check can see. On one core with the producer an interrupt,
  the interrupt runs whole between two of the consumer's instructions, a case the orders cover.
  The queue is verified where a mistake would show: a million items between two threads under the
  thread sanitizer and natively on an arm64 runner, with each memory order made weaker reported
  by the sanitizer, and a timer interrupt as the producer against the main loop on the bare-metal
  Cortex-M legs (`tests/test_queue.cpp`, `tests/bare_metal/interrupt.cpp`).
- **One writer of a frame clock** (AOU-001): the audio side alone calls `begin` and `end`. Any
  number of producers stamp; where the audio side is an interrupt of higher priority than a
  producer, the producer reads again. The torn read, a buffer published while a producer makes its
  three reads, is reached by a test that publishes buffers in a tight loop against a thread that
  stamps in another, each stamp checked against its reading's frame, under the thread sanitizer
  and natively (`tests/test_frame_clock.cpp`). The test counts the stamps made while the audio
  side ran beside them and, with two processors or more, fails unless they are a hundredth of the
  stamps it sets out to make. It shows the reading again and not the memory orders, which are
  held by argument. On the bare-metal Cortex-M legs a timer interrupt is the audio side and the
  main loop stamps, the emulator run so that it takes an interrupt after any instruction, between
  the reader's two loads of a slot too (`tests/bare_metal/frame_clock_interrupt.cpp`).
- **A reading less than 2^31 ticks after the latest buffer's start, or at most 2^31 before it**
  (AOU-021): 4.47 s at 480 MHz, 35.8 minutes for a 1 MHz timer. A reading further behind is taken
  as ahead, and one further ahead as behind. The counter is the caller's; the clock reads none.
- **An item owns what it refers to** (AOU-004, CAT-QUEUE-006). A pointer inside an item hands the
  race back to its two threads. A type that holds a view says so by specialising `holds_view`
  (`catenae/table_view.h`), and the queue refuses it; a raw pointer says nothing, so it stays the
  integrator's to keep out.
- **A `pop` for each front, and no other** (CAT-QUEUE-007). A `pop` that no `front` gave an item
  for discards an item unread where one is held. On an empty queue it takes the count of items
  taken past the count kept, and the next item pushed is kept and never seen. Nothing checks it
  at either check level. One compare at the audit level would catch the empty case, and not a
  second `pop` for one front while another item is held; it is not made, the audit having left
  the precondition stated. `play` pops only the front it has just read.
- **A handler that leaves the queues alone** (AOU-023). `play` holds the front it read across a
  piece of the call: a handler that takes from a queue, pushes into one as its consumer, or calls
  `play` again on the same sources is a race with the helper no check can see. A handler sets a
  design between two of the chain's calls (AOU-010) and writes a control's values from its frame
  on; one audio thread runs `play` over a set of sources; and a stamp plus the clock's latency
  stands less than 2^31 frames after the first frame of the call that takes it, and at most 2^31
  before it.
- **A translation's state given one group's packets** (AOU-025). `translate` (`catenae/midi.h`)
  finds its state by a packet's channel and does not read its group: a caller whose packets are
  of several groups holds a `translator_state` for each, or one state completes on one group the
  RPN, the NRPN or the bank that the other half gathered (CAT-MIDI-006).
