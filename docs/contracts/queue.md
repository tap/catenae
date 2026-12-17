# The queue contract {#queue_contract}

<!-- Copyright 2026 Timothy Place -->

A queue carries every item, in order, from one thread to one other: one producer, one consumer,
neither ever waiting (D44, D69). It is how a stream of events reaches the thread that runs a
chain when every event matters: MIDI's packets from a receive interrupt, a control thread's
notes. Where a mailbox carries a state, the newest value replacing one never taken, a queue keeps
each item until the consumer takes it, and when it is full it drops the item that arrives and
counts it. It joins no chain, so it is not a junction. `catenae::queue<T, Capacity>`
(`catenae/queue.h`) is the one queue; its card is on [its header's page](queue_8h.html), and its
requirements, @reqref{CAT-QUEUE-001} to @reqref{CAT-QUEUE-006}, are in `requirements/queue.sdoc`.
Its members are documented here, once.

| Member | Meaning |
|---|---|
| `queue<T, Capacity>` | The configuration: empty, trivially copyable, `constexpr`. `Capacity` is a power of two, at most 2^31, and a queue of any other does not compile (CAT-QUEUE-005). |
| `state` | The ring of `Capacity` items and three 32-bit words, the producer's count of items kept, the consumer's of items taken and the producer's of items dropped. A plain aggregate: all zero is empty, so a static one is in `.bss` and needs no start-up code and no reset. |
| `push(state, item) noexcept` | Exactly one thread, the producer. Keeps `item` and returns true, or, when `Capacity` items are held, writes nothing, counts a drop and returns false. Never waits. |
| `front(state) noexcept` | Exactly one other thread, the consumer. The oldest item not yet taken, or null when there is none. It stays the front, its slot the consumer's, until `pop`. Never waits. |
| `pop(state) noexcept` | The consumer, after `front` gave an item: that item is gone and its slot the producer's again. |
| `dropped(state) noexcept` | Either thread: the items dropped so far, modulo 2^32. Nothing clears it, so a rate is the difference of two readings. |
| `capacity`, `value_type` | `Capacity` and `T`. |
| `T` | Trivially copyable and trivially default constructible, asserted, so that the state holding it is plain storage: a packet and its stamp, a note and its frame. It owns everything it refers to: a `T` that says it holds a view, `holds_view<T>`, does not compile (CAT-QUEUE-005), as a mailbox's value does not. |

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

## What the compiler cannot check

- **One thread per side** (AOU-001), where an interrupt handler counts as a thread. Two producers,
  or two consumers, are a data race no check can see. On one core with the producer an interrupt,
  the interrupt runs whole between two of the consumer's instructions, a case the orders cover.
  The queue is verified where a mistake would show: a million items between two threads under the
  thread sanitizer and natively on an arm64 runner, with each memory order made weaker reported
  by the sanitizer, and a timer interrupt as the producer against the main loop on the bare-metal
  Cortex-M legs (`tests/test_queue.cpp`, `tests/bare_metal/interrupt.cpp`).
- **An item owns what it refers to** (AOU-004, CAT-QUEUE-006). A pointer inside an item hands the
  race back to its two threads. A type that holds a view says so by specialising `holds_view`
  (`catenae/table_view.h`), and the queue refuses it; a raw pointer says nothing, so it stays the
  integrator's to keep out.
