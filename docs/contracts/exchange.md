# The exchange contract {#exchange_contract}

<!-- Copyright 2026 Timothy Place -->

An exchange hands a design that views a table from one thread to one other, and says when the table
of a design before it may be written again (D74). It is how a filter whose coefficients are a table
in the caller's storage, an FFT FIR's spectrum among them, is changed while it runs. A mailbox
refuses such a design, since the audio thread may still be reading the table of the one before; an
exchange refuses a design that views nothing, which a mailbox carries in fewer instructions. It
serves a stage that answers `settled(state)`, today `fft_fir`, bare, named or in `steady<>`; the
table design of any other stage is replaced by its words crossing whole (@ref mailbox_contract).
`catenae::exchange<T>` and
`catenae::exchange_slots<N>` (`catenae/exchange.h`) are the two types; their card is on
[their header's page](exchange_8h.html), and their requirements, @reqref{CAT-EXCHANGE-001} to
@reqref{CAT-EXCHANGE-013}, are in `requirements/exchange.sdoc`. Their members are documented here,
once.

The rule they keep is one sentence:

> The storage a design posted as generation g views may be written again only once a design posted
> after g has been taken and every state that runs through the stage has settled on it.

A state has *settled* when it will read no design but the one its stage holds. Most have from the
moment a design is set. A stage that fades from one design to the next holds the older one in its
state until the fade is out, so that a later design was taken is not enough.

## `exchange<T>`

| Member | Meaning |
|---|---|
| `exchange()` | `constexpr`: at rest, all zero. An object with a constant constructor, as a mailbox is, so a static one is in `.bss` with no start-up code. The design the stage was made with is generation 0. |
| `generation` | `std::uint64_t`: the number of a post, the first 1, a later one larger. None wraps (CAT-EXCHANGE-006). |
| `post(design) noexcept` | Exactly one thread, the control thread. Hands the design over and returns its generation. A design not yet taken is replaced and never read. Never waits. |
| `retired(g) noexcept` | The control thread. Whether the storage the design of generation g views may be written, or freed, unless a design posted later views it too: a host that keeps its own record keeps each table's last post (CAT-EXCHANGE-002). Never waits. |
| `take_into(stage, states...) noexcept` | Exactly one other thread, the audio thread, between runs. If a design waits, sets it on `stage` and returns true. Where every state named has settled, retires each design posted before the one the stage holds (CAT-EXCHANGE-003). Never waits. |
| `reset() noexcept` | At rest again. Only while neither side runs, and with every state settled or reset. For a host that keeps its own record; where there are slots, theirs is the one to call (CAT-EXCHANGE-012). |
| `T` | Trivially copyable and trivially destructible, and it says it holds a view, `holds_view<T>`: each asserted by a message of its own (CAT-EXCHANGE-005). |

## `exchange_slots<N>`

The control thread's record of the N tables its designs are made in, `slot` 0 to N - 1. Nothing of it
is shared, so it is the control thread's alone. A host may keep a record of its own by `post()` and
`retired()` instead.

| Member | Meaning |
|---|---|
| `exchange_slots()` | `constexpr`: all zero. Slot 0 holds the table of the design the stage was made with, and the others are free. |
| `writable_slot(designs) noexcept` | The lowest slot that is free, or `none`: one never posted, or whose last design is retired. A design replaced before it was taken keeps its slot until a later one has been settled on (CAT-EXCHANGE-007). The slot given stays writable until a design of it is posted, so a table may be filled over several turns; asked again, the call may give a lower slot that has come free since. |
| `post(designs, slot, design) noexcept` | Posts a design that views the table of `slot`, or none of the N: `elsewhere`. A design held from before may be posted again, provided its table has not been written since. A number that is neither is `check::argument_out_of_range` (CAT-EXCHANGE-008). |
| `reset(designs, slot) noexcept` | The exchange and this at rest again, the design the stage holds viewing the table of `slot`, or `elsewhere`. When, as the exchange's own. |
| `none`, `elsewhere` | N, and N + 1. |

Two tables are enough: neither side can leave the other without one for ever (CAT-EXCHANGE-009). A
host that switches between two responses it keeps loaded and wants to load a third needs a third.

## The two sides

The control thread asks for a table, makes a design in it and posts it. Here the design is an FFT
FIR's, `tables` its spectra, two of them, and `taps` a new response:

```cpp
const std::size_t slot = slots.writable_slot(designs);
if (slot != slots.none) {
    const auto made = filter_design::from_taps(taps, tables[slot], scratch);
    if (made) {
        slots.post(designs, slot, *made);
    }
}
```

With none free it goes on to something else and asks again later. The audio thread makes one call
ahead of its run. In a chain the stage and its state are found by the stage's type or its name, and
that call is the same where the stage is in `steady<>`:

```cpp
designs.take_into(strip.stage<convolver>(), strip.stage_state<convolver>(state));
const std::size_t written = strip.process(state, workspace, in, out);
```

The chain is an object the audio thread owns and not a constant, since the call sets a design in it.

**What it asks of the stage** is two members: `set_design()` of the design, and
`settled(state) const`, true when that state will read no design but the one the stage holds. The
second is no part of @ref stage_contract. A stage no state of which holds a design answers in one line,
and `fft_fir` is one (@reqref{CAT-FFT-FIR-008}):

```cpp
static constexpr bool settled(const state&) noexcept {
    return true;
}
```

`steady<>` answers as the stage it holds does (@reqref{CAT-STEADY-009}), and a named stage as the
stage it is.

**How often a design can pass.** A stage whose states have always settled takes a design every call.
One that fades over a hop takes one every second call where a call is a hop or longer, with two
tables, since the older table is given back at the call after its fade is out; shorter calls take
two to four for a design, down to a quarter of a hop. Where a call is a hop
or longer, a second `take_into()` after the run, or a third table, gives it one a call
(CAT-EXCHANGE-011).

## How it works

Two of the mailbox's triple buffers (@ref mailbox_contract), a design with its generation one way and
a generation the other. The audio thread's call is three steps: ask the states and, if all have
settled, send back the generation the stage holds; take the design that waits and set it; and, if one
was set, ask again. An answer is good only until a design is set, which is why the three are one call
and none of them is public alone. The second question is for a stage that steps: the table before is
free in the call that replaced it.

The design's post releases what the control thread wrote in the table, and its take acquires it. The
notice's post releases the audio thread's reads of the older tables, and its take acquires them
before the table is written (CAT-EXCHANGE-004).

It is verified as the mailbox is, where a mistake would show (`tests/test_exchange_model.cpp`,
`tests/test_exchange_threads.cpp`, `tests/bare_metal/interrupt_exchange.cpp`): a search that visits
every interleaving of the two sides' steps over the code itself, two threads under the thread
sanitizer and natively on an arm64 runner, and a timer interrupt as the audio side against the main
loop on the bare-metal Cortex-M legs.

## What the compiler cannot check

Neither object sees any of these, at either check level (CAT-EXCHANGE-013).

| What a host writes | A stage that steps | A stage that fades |
|---|---|---|
| A state that runs is left out of the call (AOU-028) | no harm | a table is written while it is read |
| A state is named that has stopped (AOU-028) | no harm | no table comes back |
| A state named runs on another thread (AOU-028) | a data race | a data race |
| A copy of the stage is named, `auto` for `auto&` (AOU-029) | the design is never heard; a table is written while it is read | the design is never heard; a table is written while it is read where the copy is made in each call, and no table comes back where one is kept |
| Something else sets the stage's design too (AOU-029) | a table is written while it is read | the same |
| A design of a slot is posted by the exchange's own `post()` (AOU-030) | a table is written while it is read | the same |
| The slots are reset while a state fades (AOU-031) | no harm | a table is written while it is read |
| The exchange's own `reset()` beside slots (AOU-031) | no table comes back | the same |
| The first design views a table other than slot 0's, and nothing says so (AOU-032) | the table in use is given out | the same |

- **One thread per side** (AOU-001), an interrupt handler counting as a thread. A host that runs
  voices on several threads gives each a stage and an exchange of its own.
- **A table is written only between the `writable_slot()` that gives its slot and that slot's post.**
  Written after the post, it is the race the exchange is there to prevent.
