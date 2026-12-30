# The mailbox contract {#mailbox_contract}

<!-- Copyright 2026 Timothy Place -->

A mailbox carries one value from one thread to one other: the newest value wins, and neither
side ever waits (D44). It is how a setting reaches a chain from a thread that does not run
it. Where a junction carries a stream of frames, a mailbox carries a state: a value never
taken is replaced by the next post, not queued behind it. `catenae::mailbox<T>`
(`catenae/mailbox.h`) is the one mailbox; its card is on [its header's page](mailbox_8h.html),
and its requirements, @reqref{CAT-MAILBOX-001} to @reqref{CAT-MAILBOX-005}, are in
`requirements/mailbox.sdoc`. Its members are documented here, once.

| Member | Meaning |
|---|---|
| `mailbox()` | `constexpr`: empty. A mailbox is an object with a constant constructor, not a state, so a static one is in `.bss` and needs no start-up code. |
| `post(value) noexcept` | Exactly one thread, the poster. Never waits. Begins the value's lifetime in the poster's slot with placement new, then makes that slot the middle one. A value no take has seen is replaced. |
| `take(apply) noexcept` | Exactly one other thread, the taker. If a value has arrived since the last take, makes the middle slot its own, calls `apply(value)` once and returns true; otherwise returns false and calls nothing. Never waits. |
| `reset() noexcept` | Empty again. Only while neither side runs. |
| `T` | Trivially copyable and trivially destructible, asserted: a design, a level, a reading. It owns everything it refers to: no pointer, span or view inside it. A `T` that says it holds a view, `holds_view<T>` (a `table_view`, a table design, a chain with a stage that holds one), does not compile (CAT-MAILBOX-004). |

## How it works

Three slots of `T` and one atomic 32-bit word, a triple buffer
(`catenae/detail/triple_buffer.h`), which an exchange holds two of. Each side owns a slot; the word names the
third, the middle one, and says whether it holds a value no take has seen. A post writes its
own slot and swaps it into the middle; a take swaps the middle slot out for its own. Each
side touches only the slot it owns, so a value is never read while it is written, and two
fields posted together arrive together. The memory orders are CAT-MAILBOX-002's.

The word is a `std::atomic<std::uint32_t>`, which must be lock-free (asserted). A junction's
state cannot hold one, since it is plain storage with no constructor; a mailbox is not a
state, and its constant constructor is what puts a static one in `.bss` at every standard.

## What the compiler cannot check

- **One thread per side** (AOU-001), where an interrupt handler counts as a thread. Two
  posters, or two takers, are a data race no check can see. The mailbox is verified where a
  mistake would show: two million 64-byte values between two threads under the thread
  sanitizer and natively on an arm64 runner, and a timer interrupt as the poster against the
  main loop on the bare-metal Cortex-M legs (`tests/test_mailbox.cpp`,
  `tests/bare_metal/interrupt.cpp`).
- **A value owns what it refers to** (AOU-004). A pointer inside a posted value hands the
  race back to its two threads. A type that holds a view says so, by specialising
  `holds_view` (`catenae/table_view.h`), as a table design does, a filter bank's and a band
  meter's past 512 bytes among them; a `tap` holds one when its analyzer does
  (@reqref{CAT-TAP-008}), a chain, `steady<>`, `parallel<>` and `each_band<>` when a stage does,
  and the mailbox refuses them. A raw
  pointer says nothing, so it stays the integrator's to keep out.
- **The value's lifetime.** A post constructs with placement new and a take reads through
  `std::launder` (DEV-013). No sanitizer sees a mistake here and no constant expression can
  test it, so `scripts/check_slots.py` refuses an assignment into a slot (CAT-MAILBOX-003).

## A table design

A table design is held by view, so a mailbox carries no such design. It is replaced while the
audio thread runs in one of two ways.

- **The table crosses whole.** A type that owns the table's words, plain storage of any size,
  holds no view, and a mailbox carries it in its three slots, as it does a `filter_bank_table`.
  The audio thread copies what it takes into storage of its own, makes the design over that
  storage and sets it, all between two calls (AOU-027). The control thread never writes what the
  design views, so nothing is acknowledged.
- **The table stays where it was written, and an exchange hands the design over.** An
  `exchange<T>` (`catenae/exchange.h`, @ref exchange_contract) carries a design that holds a view,
  and tells the control thread when the table of an earlier one may be written again: once a later
  design has been taken and every state that runs has settled on it. Nothing is copied, and the
  control thread holds two tables or more. It is for a stage that answers `settled(state)`, today
  `fft_fir`, bare, named or in `steady<>`; every other table design is replaced the first way.
