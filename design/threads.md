<!-- Copyright 2026 Timothy Place -->
# Threads and clocks: the junctions and the mailbox

This is the detailed design of the four components that join two threads of one clock:
`handoff`, the ring that carries frames from a producer thread to a consumer thread and fills
to a target before it pays out; `mailbox`, which carries one value from one thread to another,
the newest winning; and `feeding` and `fed_by`, which put a chain on either side of a junction.
They meet the depth rule (`design/README.md`) by (d) and (e): two threads share their state, and
`handoff`'s ring was carried from SampleRateTap's `spsc_ring` with no literature cited (the audit
of 2026-12-01, finding 30).

It is a backfill. The code came first, from C1's third pull request, the audit's findings and
the maintainer's choices since; this notebook was written from the code and from what the plan,
the audits and the commits record of why. Where an alternative was measured, it is shown on a
model labelled as one, or on the C++ where a configuration shows it; where none was recorded,
the notebook says so and invents none. It was audited on 2026-12-10
(`docs/audits/2026-12-10-threads-design.md`), and revised by what that record's response says.

Every number below is printed by a cell: from the C++ through the design bridge
(`design/bridge/threads.cpp`), or, where a cell says so, from a model labelled as one. The bridge
drives each component call by call on one thread, so what a cell runs is a sequence of whole
calls; two threads have outcomes no such sequence gives, and section 3.2 argues what orders them
and says what tests it. `python3 scripts/notebooks.py execute design/threads` reproduces every
output, building the bridge (`-DCATENAE_BUILD_DESIGN=ON`) into `build-design/` on first use.

```{code-cell} ipython3
import math
import random

import matplotlib.pyplot as plt
import numpy as np

import catenae_design_py as design
import figures

lib = design.load()
figures.install("threads")
rings = {c: lib.handoff_shape(c) for c in design.HANDOFF_CONFIGS}
for c, s in rings.items():
    print(f"ring {c}: capacity {s['capacity']:5}, target {s['target']:4}, largest push {s['push']:4}, "
          f"high water {s['high_water']:5}  ({design.HANDOFF_CONFIGS[c]})")
```

## 1. Where it sits

The family's parts, as the model holds them. The drawn view is the site's, at
`/architecture/families.svg`.

```{code-cell} ipython3
:tags: [where-it-sits]
import where_it_sits as where

where.family("models/families/threads_and_clocks.sysml", "ThreadsAndClocksFamily")
```

The junction's two threads, as the model holds them (`models/threads.sysml`, `HandoffThreads`):
which side calls each member function, and the requirements whose tests pin the call.

```{code-cell} ipython3
:tags: [where-it-sits]
import re

threads = (where.ROOT / "models/threads.sysml").read_text()
calls = re.findall(r"message (\w+) of \w+ from (\w+) to \w+ \{\s*@Pinned \{ requirements = \(?([^;]*?)\)?; \}",
                   threads)
for member, side, pins in calls:
    print(f"  {side:<9} calls {member:<8} pinned by {pins.replace(chr(34), '')}")
assert {member for member, _, _ in calls} == {"push", "pull", "restart", "report"}
```

Each component's requirements, each with the tests whose markers cite it.

```{code-cell} ipython3
:tags: [where-it-sits]
for stem in ("handoff", "mailbox", "feeding", "fed_by"):
    where.requirements(stem)
    print()
```

Each component's card, from its header.

```{code-cell} ipython3
:tags: [where-it-sits]
for header in ("include/catenae/handoff.h", "include/catenae/mailbox.h", "include/catenae/feeding.h",
               "include/catenae/fed_by.h"):
    where.card(header)
    print()
```

## 2. The software units

Eight software units. A frame is one sample of each channel; every length and time below is
counted in frames. An index is a `std::uint32_t` that counts frames modulo 2^32.

<a id="CAT-HANDOFF-U01"></a>
### The ring (CAT-HANDOFF-U01)

Where: `include/catenae/handoff.h` `handoff::push` `handoff::state` `handoff::reset` `copy_in`

- **Interface.** `push(state&, span<const storage_t<S>>)` on the producer's thread, up to `Push`
  frames (raw words in a fixed-point format), returns the frames kept; `pull`'s copy out
  (CAT-HANDOFF-U02) on the consumer's. `reset(state&)` while neither side runs.
- **Ranges.** `Capacity` a power of two, at most 2^31 frames; `Target` and `Push` not zero, and
  `Target + Push <= Capacity` (each a `static_assert`).
- **What it keeps.** `Capacity * Ch` samples, and two indices: `head`, the frames pushed, stored
  by the producer alone; `tail`, the frames pulled or discarded, stored by the consumer alone; and
  `overruns`, stored by the producer alone. Frame `f` stands at `f % Capacity`. The fill is
  `head - tail`, modulo 2^32. `reset` writes every word.
- **Its arithmetic.** A push keeps `min(asked, Capacity - (head - tail))` frames, the oldest of
  those offered, copies them in at most two runs, and then publishes `head`; the rest, the
  newest, are dropped and counted as one overrun.

<a id="CAT-HANDOFF-U02"></a>
### The fill policy (CAT-HANDOFF-U02)

Where: `include/catenae/handoff.h` `handoff::pull` `handoff::restart` `handoff::serves` `high_water_frames` `copy_out`

- **Interface.** `pull(state&, span<storage_t<S>>)` on the consumer's thread, up to `Target`
  frames: always fills its output, silence for what it could not supply, and returns the real
  frames. `restart(state&)` on the consumer's thread discards what is held. `serves(largest_pull,
  quantum)` is a constant expression.
- **Ranges.** A pull of at most `Target` frames, whole frames (checked at the boundary).
- **What it keeps.** `running`, 1 while it pays out, and the counts `underruns` and `resyncs`,
  each stored by the consumer alone.
- **Its arithmetic.** Not running, a pull that finds fewer than `Target` frames returns silence;
  one that finds `Target` or more discards the oldest above `Target` and starts. Running, a pull
  that finds more than the high water, `Target + 2 Push`, discards the oldest above `Target` and
  counts a resync. A pull that cannot fill its output pays out what there is, pads with silence,
  counts an underrun and stops running, so the ring fills to its target again.

<a id="CAT-HANDOFF-U03"></a>
### The report (CAT-HANDOFF-U03)

Where: `include/catenae/handoff.h` `handoff::report` `handoff::latency` `handoff_report`

- **Interface.** `report(const state&)` on any thread: `running`, `fill_frames`, `underruns`,
  `overruns`, `resyncs`, each one word read on its own. `latency(const state&)` returns
  `{Target, 2 Push}`: the junction contract reads a range as how far the delay moves either side
  of the nominal, and `handoff`'s comment as how far above it a stall leaves it.
- **Ranges.** `fill_frames` from 0 to `Capacity`; each count modulo 2^32.
- **What it keeps.** Nothing of its own.
- **Its arithmetic.** It loads `tail` with acquire, then `head`, and clamps their difference to
  the capacity. It is the acquire on `tail` that keeps the fill from under-estimating, and only
  while the report is not held between its two loads for as long as 2^32 - `Capacity` frames
  pass (section 3.2).

<a id="CAT-MAILBOX-U01"></a>
### The triple buffer (CAT-MAILBOX-U01)

Where: `include/catenae/mailbox.h` `mailbox::post` `mailbox::take` `mailbox::reset` `middle_of`

- **Interface.** `post(const T&)` on the poster's thread; `take(apply)` on the taker's, which
  calls `apply(value)` and returns true when a value has arrived since the last take, and
  returns false otherwise. Neither blocks on the other side.
- **Ranges.** `T` trivially copyable and trivially destructible, and not a type that holds a view
  (each a `static_assert`).
- **What it keeps.** Three slots of `T`; one atomic word, the middle slot's index and a bit that
  says it holds a value no take has seen; the poster's slot index, touched by the poster alone,
  and the taker's, touched by the taker alone. Each index is stored so that all zero is the
  arrangement at rest: the poster's slot 0, the middle 1, the taker's 2.
- **Its arithmetic.** A post constructs its value in its own slot and exchanges that slot into
  the middle, taking the old middle slot as its own. A take that sees the bit exchanges its own
  slot into the middle and reads the newest value from the slot it receives.

<a id="CAT-FEEDING-U01"></a>
### The chunk loop (CAT-FEEDING-U01)

Where: `include/catenae/feeding.h` `feeding` `feeding_scratch`

- **Interface.** `feeding(junction, junction_state, chain, st, ws, in)` on the junction's
  producer thread: runs the chain over `in` a chunk at a time and pushes each chunk's output, one
  push a chunk. Returns the frames the junction kept.
- **Ranges.** The most frames one chunk writes, `max_outputs_for(chunk)`, at most the junction's
  largest push (a `static_assert`).
- **What it keeps.** The chain's state; one chunk's output in transit, in its workspace.

<a id="CAT-FED-BY-U01"></a>
### The largest pull (CAT-FED-BY-U01)

Where: `include/catenae/fed_by.h` `detail::reachable_pull` `detail::inputs_reaching` `fed_by_scratch`

- **Interface.** `reachable_pull<Chain>(k)`, a constant expression: the most input frames a
  request of `k` frames can need, from the states `fed_by` reaches. `fed_by_scratch`'s
  `largest_pull` is it at `MaxRequest`, and sizes the pull's staging.
- **Ranges.** `k` from 1 to `MaxRequest` frames.
- **What it keeps.** Nothing: it is a constant of the chain's type.
- **Its arithmetic.** Section 3.5.

<a id="CAT-FED-BY-U02"></a>
### A request (CAT-FED-BY-U02)

Where: `include/catenae/fed_by.h` `fed_by` `detail::from_holdover` `fed_by_memory`

- **Interface.** `fed_by(junction, junction_state, chain, st, ws, out)` on the junction's
  consumer thread: fills `out` with exactly the frames asked for, and returns that count.
- **Ranges.** A request of whole frames, at most `MaxRequest` (checked at the boundary); the
  junction serves `largest_pull` at a quantum of 1 (a `static_assert`).
- **What it keeps.** The chain's state; the holdover, what a request's last chunk wrote beyond
  it, at most `max_outputs_for(1) - 1` frames; `starved`, the input frames the junction
  supplied as silence.
- **Its arithmetic.** The holdover first; then, if the request is not yet met, one pull of the
  fewest input frames that reach the rest, `frames_needed`, run through the chain, all but the
  last chunk straight to `out` and the last into the workspace, from which the overshoot waits
  in the holdover.

<a id="CAT-FED-BY-U03"></a>
### The end of the stream (CAT-FED-BY-U03)

Where: `include/catenae/fed_by.h` `flush` `flushed`

- **Interface.** `flush(chain, st, ws, out, which)` on the consumer's thread, resumable: the
  holdover, then the chain's tail of zeros, pulling nothing. `flushed(chain, st, which)`: nothing
  held and the chain's tail fed.
- **Ranges.** `out` holds at least `max_outputs_for(1)` frames (checked at the boundary).
- **What it keeps.** Nothing of its own: CAT-FED-BY-U02's holdover and the chain's state.

## 3. The design and why

The schedules below are the battery's (`on_a_clock` in `tests/test_handoff.cpp`): both
sides on one clock of frames, a push due every `Push` frames from a phase, after some pushes made
at once ahead of the consumer, and a pull due every 64 frames from 0, a push due before a pull
made before it. One pull leaves its clock: late by some frames, the pulls after it made when due,
or skipping whole periods, a stall.

```{code-cell} ipython3
def on_a_clock(push, pull, phase=0, ahead=0, at=None, late=0, skipped=0, pulls=None):
    """The battery's one-clock schedule as events, the index of the event of the pull that leaves
    it, and each pull's number on the clock."""
    events, next_push, clock = [push] * ahead, phase, []
    pulls = (at or 0) + skipped + 60 if pulls is None else pulls
    leaving = None
    for n in range(pulls):
        if at is not None and at < n <= at + skipped:
            continue
        due = n * pull + (late if n == at else 0)
        while next_push < due:
            events.append(push)
            next_push += push
        if n == at:
            leaving = len(events)
        events.append(-pull)
        clock.append(n)
    return events, leaving, np.array(clock)

def found(rows):
    """The fill each pull found, from the row before it."""
    before = np.concatenate([[0], rows["fill"][:-1]])
    return before[rows["event"] < 0]

```

### 3.1 The ring

The ring is Lamport's single-producer, single-consumer queue [1, section 3.4.2, Fig. 6, p. 205]:
each side stores only its own index and reads the other's, so no lock is needed. Lamport's two
indices are unbounded integers, the queue full when they differ by its length `m` and an element
at its index modulo `m`; he adds that in a more realistic implementation they would be integers
modulo `2m`. The ring is that form: its indices count frames modulo 2^32, and a capacity that is a
power of two, at most 2^31, divides 2^32 with 2 `Capacity` dividing it too, so `f % Capacity` is
the same before and after the wrap and a difference of at most `Capacity` is never ambiguous. A
ring that held its indices reduced modulo `m` would need a frame left empty, or a flag, to tell
full from empty; counting avoids both. Lamport's names are the other way round: his `HEAD` is the
consumer's index and his `TAIL` the producer's. His proof is of the algorithm under interleaved
atomic actions, not of the C++ memory orders, which section 3.2 argues.

The mechanism was kept from SampleRateTap's `spsc_ring.h` (`NOTICE.md`), with one change recorded
and its reason not: the carried ring kept a cached copy of the other side's index, and this one
does not. The fill policy, `serves`, `restart` and the report were written new.

A side's own index is current, so the difference a side computes is at most `Capacity`. The
report owns neither index, and the bound it needs is section 3.2's.

The test of the wrap is the C++ itself, its indices set where a long run would have left them
(the state is the caller's plain storage) and its storage filled with a value no frame is: at
each ring that serves its clock, the first frame a pull pays out is the first the start kept,
and every frame after it follows the one before, none repeated or skipped, across the wrap. The
bridge checks every frame of every pull, not only its ends.

```{code-cell} ipython3
:tags: [assert]
# @design(CAT-HANDOFF-U01)
for config, s in rings.items():
    if not lib.handoff_serves(config, 64, math.gcd(s["push"], 64)):
        print(f"ring {config}: does not serve pulls of 64 at its target, and underruns on a clock "
              f"(section 3.3); not run")
        continue
    events, _, _ = on_a_clock(s["push"], 64, pulls=400)
    for start in (0, 2**32 - s["capacity"] // 2 - 7):
        rows = lib.handoff_run(config, events, start)
        assert rows["underruns"][-1] == rows["resyncs"][-1] == rows["overruns"][-1] == 0
        assert np.all(rows["contiguous"] == 1)  # each pull: consecutive frames, then silence
        pulled = rows[(rows["returned"] > 0) & (rows["event"] < 0)]
        offered = sum(e for e in events[:np.flatnonzero((rows["returned"] > 0) & (rows["event"] < 0))[0]] if e > 0)
        assert pulled["first"][0] == offered - s["target"]  # the start keeps the newest Target frames
        assert np.all(pulled["last"] - pulled["first"] + 1 == pulled["returned"])
        assert np.all(pulled["first"][1:] == pulled["last"][:-1] + 1), (config, start)
    print(f"ring {config}: frames {pulled['first'][0]} to {pulled['last'][-1]} paid out in order, none "
          f"repeated or skipped, from index 0 and from {start}")
```

### 3.2 Two threads: what orders the memory

The argument is the standard's [3]. Two conflicting accesses in different threads, at least one
of them not atomic, that happens-before does not order are a data race, and a data race is
undefined behaviour ([intro.races]/20). Each access below is ordered, so the ring and the mailbox
have none, and each frame or value read is the one written there. That is all the argument
claims. The orders are acquire and release, not sequentially consistent, and the guarantee that a
race-free program behaves as if its threads' actions were interleaved is the standard's only for
programs that synchronize by mutexes and `memory_order_seq_cst` operations alone
([intro.races]/20's note; Boehm and Adve prove it for that case [2]).

- **A frame written and read.** The producer writes frames `[head, head + taken)`, then stores
  `head` with release. The consumer loads `head` with acquire, and reads frames `[tail, tail +
  given)` with `given <= head - tail`. An acquire load that reads a value a release store wrote
  synchronizes with that store ([atomics.order]/2); every frame it reads was written before the
  store, so the write happens before the read.
- **A slot read and written again.** The consumer reads its frames, then stores `tail` with
  release. The producer loads `tail` with acquire and writes only where `Capacity - (head - tail)`
  says there is room: slots the consumer finished reading before the store it read. A stale `tail`
  only makes the room look smaller.
- **A discard.** A start, a resync and `restart` move `tail` forward over frames the consumer does
  not read; the release store publishes the room as it would after a read.
- **A side's own index.** A side loads its own index relaxed and reads its own last store
  (write-read coherence, [intro.races]/17), since no other thread stores it. The consumer's
  successive acquire loads of `head` never go back (read-read coherence, [intro.races]/15), so the
  `head - tail` the consumer computes is at most `Capacity` and never wraps.
- **The counts.** `overruns` is the producer's, `running`, `underruns` and `resyncs` the
  consumer's, and relaxed order suffices for a count read on its own.
- **One writer, of the stores.** On MSVC every load is `_InterlockedOr(word, 0)`, a
  read-modify-write that writes back the value it read (`catenae/compiler.h`): so the consumer
  writes `head`, the producer `tail` and the report every word. Each such write continues the
  release sequence of the store it read ([intro.races]/5), so an acquire that reads it still
  synchronizes with that store. `reset` writes all six words, on whatever thread calls it, and
  ordering it before either side resumes is the caller's: nothing loads `overruns` with acquire,
  so its release orders nothing.
- **The report.** It loads `tail` with acquire, then `head`. The consumer stores `tail` after its
  own acquire load of `head`, which read a value at least the new `tail`; a report that reads
  that `tail` synchronizes with the store, so the consumer's load of `head` happens before the
  report's, which reads that value or a later one ([intro.races]/15). So the true difference is
  never negative, and the fill never under-estimates, while the modular difference is the true
  one: while fewer than 2^32 - `Capacity` frames are pushed between the report's two loads. The
  standard gives no bound on how late a load may read ([atomics.order]/12's "should"), and a
  report held between its loads, by pre-emption, while the two sides move 2^32 - 64 frames reads
  a fill of 0 where the ring holds 64: the audit's demonstration, a hook between the two loads
  (finding A2, `docs/sketches/threads/checks.sh report_wrap`). At 48 kHz that is a report held for
  about 24.8 hours. The acquire on `head` is not needed for the bound; the one on `tail` is.
- **A report during a reset.** It reads some words old and some new; its fill is clamped to the
  capacity and means nothing until the reset ends.
- **The mailbox.** All its exchanges act on one word, and a read-modify-write reads the last value
  in that word's modification order ([atomics.order]/11), so the three indices stay a permutation
  of the three slots. A post's exchange releases the value it constructed; the take that receives
  that slot acquires it. A take's exchange releases the slot the previous take read; the post that
  receives it acquires it, so that read happens before the next write there. A take's first load,
  with acquire, only asks whether the bit is set: a post made after it is seen by the exchange or
  by the next take.

**What one thread cannot show.** An acquire load may read a value late, never early. A push and a
pull made close together may each act on the other's previous index, so an overrun and an
underrun can be counted at once, which no interleaving of the two sides' calls gives. The audit
ran it on the C++ ring natively on x86-64: a push and a pull that each found the other's earlier
index in about half of two million rounds, and none with the orders made sequentially consistent
(finding A1, `docs/sketches/threads/checks.sh store_buffering`). No frame is torn or out of order
in it: the counts record what each side saw. So the models of sections 3.3 and 3.4, which run
whole calls one after another, are the design of each side's arithmetic and of the order of
calls, not of what two threads see together.

**What the argument rests on.** `handoff`'s words are plain `std::uint32_t`, reached through
`detail::atomic_*` (`catenae/compiler.h`). Under GCC and Clang these are the `__atomic`
built-ins, which by GCC's manual "approximately match the requirements for the C++11 memory
model" and assume a program free of data races [4]. Under MSVC they are the interlocked
intrinsics, which on x86-64 are `xchg` and `lock cmpxchg`, each a full barrier; the Win32
function an intrinsic stands for "generates a full memory barrier (or fence)" [5]. The standard
defines atomic operations on atomic objects; on a plain object these are a compiler extension
(DEV-004, recorded because a `std::atomic` member would give the state a constructor from C++20
on). So the argument holds under the compilers' documented semantics, not the standard's text.
The mailbox uses `std::atomic<std::uint32_t>` and is under the standard's text. No CI leg builds
MSVC for ARM64.

**What tests it.** The bridge runs one thread, so nothing here tests the orders. The battery's
`handoff.TwoThreadsMoveEveryFrameUntornAndInOrder` (a producer, a consumer and a third thread
reading the report) and `mailbox.TwoThreadsNoneTornNoneOutOfOrder` run on every hosted leg:
natively on Linux x86-64 (GCC and Clang), Linux arm64 (the runner's GCC), macOS arm64 (AppleClang)
and Windows x86-64 (MSVC, which has no sanitizer there), and under the thread sanitizer on x86-64
(Clang 18) and arm64 (the runner's GCC). The sanitizer reports a pair of accesses that no
happens-before orders, whatever the hardware does, but it does not produce the outcomes of weak
hardware: the audit's store-buffering program gave none under it. The native arm64 runs are where
a missing barrier would show as a torn or reordered frame, and MSVC's orders are tested on
x86-64 alone, whose total store order would hide one. `examples/racy_level.cpp`, the race a
mailbox replaces, is run only under the sanitizer, by a check that passes only on its report. The
handoff test's check of the report, a fill of at most the capacity, holds by the clamp, so the
report's order is argued here and not tested. A sanitizer sees the executions it runs, not every
execution; the argument above is what covers the rest. The bare-metal legs run a timer interrupt
as the mailbox's poster and the ring's producer (`interrupt.ATimerIsThePosterAndTheProducer`).

### 3.3 The fill policy

A pull pays out from `Target` frames: the start discards the oldest frames above it, whichever
side began first. Two things were decided after the code first landed, each recorded:

- **A resync** (the audit of 2026-12-01, finding 4; the maintainer's choice of 2026-12-03). After
  one stall of its consumer the ring ran late for good, by up to its capacity. A pull that finds
  more than a high water now drops to `Target`.
- **The high water at two pushes** (the maintainer's choice of 2026-12-04). It was first one push
  above `Target`. The review of that change found that a pull late by far less than a push was
  then resynced where the sizes differ, since on-time pulls there already find up to a push less
  the common divisor above `Target`.

**The band, derived.** Let both sides keep one clock of frames: a push of `P` frames due every
`P` frames from a phase, a pull of `Q` due every `Q`, and `g = gcd(P, Q)`. The frames pushed by a
pull's due time `t`, less `t`, is a multiple of `P` less a multiple of `Q`, so a multiple of `g`;
and since every push due before `t` is made before the pull, it lies in a half-open interval of
length `P`. It takes at most `P / g` values, then, at most `P - g` apart. The start sets the fill
to `Target` at one pull, so every on-time pull after it finds `Target` within `P - g` either side.
A pull late by `L <= P` frames finds at most one push more, at most `Target + 2P - g`: below the
high water `Target + 2P`, so no resync. And a pull runs dry only if `Target - (P - g) < Q`, so
`Target + g >= P + Q` serves the clock: `serves(largest_pull, quantum)` is `Target + quantum >=
largest_pull + Push`, a quantum being a number that divides every push and every pull, 1 when
their sizes vary. The cells below check each step on the C++; the late-pull bound holds after a
start or a trim made on time, as CAT-HANDOFF-014 says, since a trim made late sets `Target` at a
later point of the clock (CAT-HANDOFF-007, section 6).

The model below is **a model, not the code**: `handoff`'s two sides in Python integers, the
high water a parameter. At two pushes it is checked equal to the C++, every word of every row,
over random sequences of whole calls from two starting indices, one near the wrap.

```{code-cell} ipython3
class RingModel:
    """A MODEL of handoff, not the code: its two sides in Python integers, step for step, with
    the high water a parameter (the C++'s is Target + 2 Push)."""

    def __init__(self, capacity, target, push, high_water=None, start=0):
        self.capacity, self.target, self.push_most = capacity, target, push
        self.high_water = target + 2 * push if high_water is None else high_water
        self.head = self.tail = start
        self.running = self.underruns = self.overruns = self.resyncs = 0
        self.offered, self.frames = 0, {}

    def push(self, n):
        taken = min(n, self.capacity - (self.head - self.tail) % 2**32)
        for f in range(taken):
            self.frames[(self.head + f) % self.capacity] = self.offered + f
        first, last = (self.offered, self.offered + taken - 1) if taken else (-1, -1)
        self.head, self.offered = (self.head + taken) % 2**32, self.offered + n
        self.overruns += taken < n
        return taken, first, last, 1

    def pull(self, n):
        fill = (self.head - self.tail) % 2**32
        if not self.running:
            if fill < self.target:
                return 0, -1, -1, 1
            self.tail, fill, self.running = (self.head - self.target) % 2**32, self.target, 1
        elif fill > self.high_water:
            self.tail, fill = (self.head - self.target) % 2**32, self.target
            self.resyncs += 1
        given = min(n, fill)
        paid = [self.frames[(self.tail + f) % self.capacity] for f in range(given)]
        contiguous = int(all(b == a + 1 for a, b in zip(paid, paid[1:])))
        self.tail = (self.tail + given) % 2**32
        if given < n:
            self.underruns, self.running = self.underruns + 1, 0
        return given, (paid[0] if paid else -1), (paid[-1] if paid else -1), contiguous

    def run(self, events):
        rows = []
        for e in events:
            if e > 0:
                r = self.push(e)
            elif e < 0:
                r = self.pull(-e)
            else:
                self.tail, self.running, r = self.head, 0, (0, -1, -1, 1)
            fill = (self.head - self.tail) % 2**32
            rows.append((e, r[0], self.running, min(fill, self.capacity), self.underruns, self.overruns,
                         self.resyncs, r[1], r[2], r[3]))
        return np.array(rows, dtype=np.int64)

def model_of(config, **kw):
    s = rings[config]
    return RingModel(s["capacity"], s["target"], s["push"], **kw)
```

```{code-cell} ipython3
:tags: [assert]
# @design(CAT-HANDOFF-U01, CAT-HANDOFF-U02, CAT-HANDOFF-U03)
rng = np.random.default_rng(20261210)
compared, counted = 0, np.zeros(3, dtype=np.int64)
for config, s in rings.items():
    for trial in range(60):
        events = []
        for _ in range(200):
            k = rng.integers(0, 10)
            if k < 4:
                events.append(int(rng.integers(1, s["push"] + 1)))
            elif k < 9:
                events.append(-int(rng.integers(1, s["target"] + 1)))
            else:
                events.append(0)
        for start in (0, 2**32 - 3 * s["capacity"] // 2):
            cpp = lib.handoff_run(config, events, start)
            model = model_of(config, start=start).run(events)
            assert np.array_equal(np.stack([cpp[n] for n in design.HANDOFF_ROW.names], axis=1), model)
            compared += len(events)
            counted += (cpp["resyncs"][-1], cpp["overruns"][-1], int(np.sum(cpp["event"] == 0)))
print(f"the model equals the C++, every word, at {compared} events over {len(rings)} rings; among them "
      f"{counted[0]} resyncs, {counted[1]} overruns and {counted[2]} restarts")
```

The alternative set aside at one push, on the model, since the C++ has the two-push high water
as a constant:

```{code-cell} ipython3
:tags: [assert]
# @design(CAT-HANDOFF-U02)
def first_resyncing_lateness(config, high_water, pull=64):
    """On the model: the fewest frames late, over every phase, start and pull of the pattern, at
    which a late pull is a resync; None up to a push."""
    push = rings[config]["push"]
    for late in range(1, push + 1):
        for ahead in (0, 3):
            for phase in range(push):
                for at in range(20, 20 + push // math.gcd(push, pull)):
                    events, _, _ = on_a_clock(push, pull, phase, ahead, at, late)
                    if model_of(config, high_water=high_water).run(events)[-1, 6]:
                        return late
    return None

clocks = rings[4]
at_one = first_resyncing_lateness(4, clocks["target"] + clocks["push"])
print(f"the Two clocks ring, 48-frame pushes beside 64-frame pulls: at a high water of one push above "
      f"the target, a pull {at_one} frames late is resynced (the model)")
assert at_one == 17  # the figure the review of 2026-12-04 measured, which PLAN.md quotes
```

The band, on the C++: over every phase and both starts, the on-time pulls after the start find
`Target` within `P - g` either side, and each end is reached.

```{code-cell} ipython3
:tags: [assert]
# @design(CAT-HANDOFF-U02)
for config in (4, 0, 1, 3, 6):
    s = rings[config]
    p, g = s["push"], math.gcd(s["push"], 64)
    low, high = 10**9, -10**9
    for ahead in (0, 3):
        for phase in range(p):
            events, _, _ = on_a_clock(p, 64, phase, ahead, pulls=40)
            rows = lib.handoff_run(config, events)
            f = found(rows)[rows["running"][rows["event"] < 0] == 1][1:]  # the pulls after the start
            low, high = min(low, f.min() - s["target"]), max(high, f.max() - s["target"])
    print(f"ring {config}, pushes of {p} beside pulls of 64: on time, from {low} to {high} frames from the "
          f"target (P - g = {p - g})")
    assert (low, high) == (-(p - g), p - g)
```

A pull late by up to a push, on the C++: none is a resync or an underrun, from any phase, either
start and any pull of the pattern, after a start made on time, and the most one finds is
`Target + 2P - g`. A later pull finds at least what an earlier one would, since only pushes come
between, and one that is no resync pays out `Q` frames as an on-time pull would; so the lateness
of a whole push bounds every smaller one, and ring 1, whose 480-frame pushes would take long to
sweep frame by frame, runs five latenesses that include it.

```{code-cell} ipython3
:tags: [assert]
# @design(CAT-HANDOFF-U02)
def lateness(config, pull, lates):
    s = rings[config]
    push = s["push"]
    g = math.gcd(push, pull)
    most, bad, runs = -10**9, 0, 0
    for ahead in (0, 3):
        for phase in range(push):
            for at in range(20, 20 + push // g):
                for late in lates:
                    events, k, _ = on_a_clock(push, pull, phase, ahead, at, late)
                    rows = lib.handoff_run(config, events)
                    bad += int(rows["resyncs"][-1] + rows["underruns"][-1])
                    most = max(most, int(rows["fill"][k - 1]) - s["target"])
                    runs += 1
    return most, bad, runs, 2 * push - g

for config, lates in ((4, range(1, 49)), (0, range(1, 65)), (1, (1, 32, 240, 479, 480))):
    most, bad, runs, expected = lateness(config, 64, lates)
    shown = f"1 to {lates[-1]}" if isinstance(lates, range) else ", ".join(map(str, lates))
    print(f"ring {config}, lates {shown}: {runs} runs, {bad} resyncs or underruns; the most a late pull "
          f"found, from the target: {most} (2P - g: {expected})")
    assert bad == 0 and most == expected
```

**What a ring serves.** Pushes of 480 beside pulls of 64, both multiples of 32, need a target of
at least the derivation's `64 + 480 - 32`; ring 5's 480 is short, and on the C++ it underruns.

```{code-cell} ipython3
:tags: [assert]
# @design(CAT-HANDOFF-U02)
print(f"the least target that serves pulls of 64 beside pushes of 480 at a quantum of 32: {64 + 480 - 32}")
for config in (1, 5):
    s = rings[config]
    serves = lib.handoff_serves(config, 64, 32)
    under = max(int(lib.handoff_run(config, on_a_clock(480, 64, phase, 0, pulls=200)[0])["underruns"][-1])
                for phase in range(0, 480, 4))
    print(f"target {s['target']}: serves(64, 32) is {serves}; underruns on a clock, the most over phases: {under}")
    assert serves == (under == 0)
```

**The ring without a resync**, the design the audit of 2026-12-01 measured (finding 4) on ring 6,
64-frame pushes and pulls at a target of 64 in 1024 frames: the consumer stalls while the
producer pushes 30 times, and then keeps time. On the model with no high water, **a model, not the code**, the ring stays as
late as its capacity allows for good; on the C++, the first pull after the stall trims it.

```{code-cell} ipython3
:tags: [assert]
# @design(CAT-HANDOFF-U02)
stall = [64] + [-64, 64] * 10 + [64] * 30 + [-64, 64] * 20
without = model_of(6, high_water=2**40).run(stall)
with_cpp = lib.handoff_run(6, stall)
after = slice(10, None)  # the pulls after the stall
late_without = [int(v) for v in found(dict(event=without[:, 0], fill=without[:, 3]))[after] - rings[6]["target"]]
late_cpp = [int(v) for v in found(with_cpp)[after] - rings[6]["target"]]
print(f"without a resync (the model): {without[-1, 5]} overruns, and every pull after the stall finds "
      f"{sorted(set(late_without))} frames above the target")
print(f"the C++: {with_cpp['overruns'][-1]} overruns, {with_cpp['resyncs'][-1]} resync; the first pull after "
      f"the stall finds {late_cpp[0]} above the target, the pulls after it {sorted(set(late_cpp[1:]))}")
assert set(late_without) == {960} and without[-1, 5] == 15
assert with_cpp["resyncs"][-1] == 1 and set(late_cpp[1:]) == {0}
```

### 3.4 The mailbox

A triple buffer: three slots, one for each side and one in the middle, so a value is never read
while it is written and neither side blocks on the other. Its method is one word that holds the
middle slot's index and a bit saying a post has not been taken, which each side exchanges with its
own slot's index. Two published mechanisms were set beside it, and neither is that method. Chen
and Burns' (reference 7), as Huang, Pillai and Shin set it out (reference 6, section 3.1), keeps
P + 2 buffers for P readers, three for one, and two kinds of control word: an index of the latest
message, which the writer stores, and an entry for each reader, which the reader clears and then
claims with a compare-and-swap; the writer scans the entries for a buffer no reader holds and,
after storing the index, sets each cleared entry with a compare-and-swap, and a reader reads the
latest message each time, new or not. Their three-slot report (reference 8) is not described
there and was not read. H. R. Simpson's (reference 9) has four slots, by its title; its text could
not be obtained for this design. No published source for the exchange on one word was found, so
the card cites none and says so (section 8). What the code records of its choices: each index stored so that all zero is the arrangement at rest, so that a static mailbox
is in `.bss` with no start-up code; the slots counted round a ring of three with a compare rather
than a division; and a value's lifetime begun with placement new in its slot and read through
`std::launder`, where assignment was set aside because it could not begin the lifetime of a value
with no trivial default constructor, which a design is (CAT-MAILBOX-003, DEV-013).

The model below is **a model, not the code**: the three slots as Python, each slot named by its
number, with the encoding left out. It is compared with the C++ slot for slot over sequences of
whole calls that include resets: the bridge reports the slot each take read, from its address.

```{code-cell} ipython3
class MailboxModel:
    """A MODEL of the triple buffer, not the code: slots by number, the encoding left out."""

    def __init__(self):
        self.slots = [None] * 3
        self.reset()

    def reset(self):
        self.poster, self.middle, self.taker, self.fresh = 0, 1, 2, False

    def post(self, value):
        self.slots[self.poster] = value
        self.poster, self.middle, self.fresh = self.middle, self.poster, True

    def take(self):
        if not self.fresh:
            return -1, -1
        self.taker, self.middle, self.fresh = self.middle, self.taker, False
        return self.slots[self.taker], self.taker

    def call(self, v):
        if v > 0:
            self.post(v)
            return -1, -1
        if v < 0:
            self.reset()
            return -1, -1
        return self.take()
```

```{code-cell} ipython3
:tags: [assert]
# @design(CAT-MAILBOX-U01)
rng = random.Random(20261210)
resets = 0
for trial in range(200):
    events = [rng.choice((0, 0, rng.randrange(1, 1000), 0, rng.randrange(1, 1000), -1)) for _ in range(300)]
    resets += events.count(-1)
    cpp = lib.mailbox_run(events)
    model = MailboxModel()
    assert [tuple(r) for r in cpp] == [model.call(v) for v in events], trial
print(f"the model equals the C++, value and slot, over 200 sequences of 300 calls, {resets} of them resets")
made = lib.mailbox_constructor()
print(f"a mailbox default-initialised over storage of zeros and of ones: its constructor writes "
      f"{made['written']} of its {made['size']} bytes, {made['nonzero']} of them not zero")
assert made["written"] == made["size"] and made["nonzero"] == 0
```

### 3.5 A chain on either side

`feeding` runs a chain on the producer's side a chunk at a time and pushes each chunk's output,
so each push is one chunk's and at most the junction's largest push. `fed_by` runs a chain on the
consumer's side and delivers exactly the frames asked for with at most one pull a request, since
a junction may clock a servo or a fill policy from its pulls. Each was written new, and CF's
findings (`docs/fit.md`) led to three contract changes in them: the exact largest pull, its
alternative measured (F10, below); `outputs_from_rest`, which it rests on; and `fed_by`'s flush
(F9), where the skeleton had ended a stream by reaching into its state.

The chains the bridge runs: up by 2, down by 2 and by 3/2, each one stage; a segmented stage of 128 frames,
whose input group is 128; and two decimators by 2 in series that write each pair's output on its
first frame, whose lead a first-frame writer never realises. The last two are the battery's
(`fed_by.TheLargestPullStarvedAndTheBoundary`) and F10's kind.

```{code-cell} ipython3
for chain, name in design.CHAINS.items():
    n = lib.chain_numbers(chain)
    print(f"chain {chain}, {name}: ratio {n['up']}/{n['down']}, input group {n['input_group']}, shortfall "
          f"{n['max_shortfall']}, lead {n['max_lead']}, chunk {n['chunk']}, holdover {n['holdover_frames']} frames")
```

**The largest pull.** Let `T(d)` be the fewest input frames whose output from rest reaches `d`
frames. Each pull takes the fewest frames that reach its request, so after requests totalling
`D` frames the chain has taken `T(D)`, and a request of `k` pulls `T(D + k) - T(D)`, none when
the holdover covers it. The largest pull is the largest of these over every `D`. With `G` the
input group and `P` its output, a count that repeats, `O(t + G) = O(t) + P`, gives
`T(D + P) = T(D) + G` for `D >= 1`, so `D` from 0 to `P` is every case: that is
`reachable_pull`. A count that does not repeat is bounded from any state instead, by the chain's
ratio, shortfall and lead, `detail::most_frames_in`.

That bound was the design first written, and F10 measured what it cost: 389 frames sized where 384
are reached, behind a decimator by 6 at 64-frame requests, and 191 where 128 are, behind a
segmented stage of 128 frames. The check below takes `T` from the C++'s own `outputs_from_rest` in a model of
the search, **a model, not the code**, and the maximum over every `D` to several periods, and
compares it with the C++'s `reachable_pull` at every request to 300; it prints the bound beside
it, the alternative set aside.

```{code-cell} ipython3
:tags: [assert]
# @design(CAT-FED-BY-U01)
_outputs = {}

def model_inputs_reaching(chain, d):
    """A MODEL of T(d), not the code: the fewest input frames whose output from rest reaches d,
    searched over the C++'s outputs_from_rest."""
    o = _outputs.setdefault(chain, [])
    while not o or o[-1] < d:
        o.append(lib.chain_outputs_from_rest(chain, len(o)))
    return int(np.searchsorted(np.array(o), d, side="left"))

for chain, name in design.CHAINS.items():
    n = lib.chain_numbers(chain)
    period = max(n["input_group"] * n["up"] // n["down"], 1)
    T = [model_inputs_reaching(chain, d) for d in range(0, 300 + 6 * period + 2)]
    worst = [max(T[D + k] - T[D] for D in range(0, 6 * period + 1)) for k in range(1, 301)]
    cpp = [lib.chain_reachable_pull(chain, k) for k in range(1, 301)]
    bound = [lib.chain_bound_pull(chain, k) for k in range(1, 301)]
    assert worst == cpp, name
    assert all(b >= c for b, c in zip(bound, cpp)), name
    print(f"{name}: reachable_pull equals the search at every request to 300; at 64 frames {cpp[63]} "
          f"(the bound: {bound[63]}), at 256 {cpp[255]} (the bound: {bound[255]})")
```

And `fed_by`'s pulls are the design's: a request of `k` frames after `D` delivered pulls
`T(D + k) - T(D)` frames, exactly, and delivers `k`; the frames it delivers are the chain's own
output over the same input, alone; and what it holds over is never more than its holdover. The
requests are random, with two placed where the design has its edges: a request the holdover
covers, which pulls nothing, and a request of 256 frames where it pulls the largest pull. The
ring behind `fed_by` is a `handoff` of 4096 frames at a target of 2048, which serves every
chain's largest pull at requests of up to 256: it is filled to its target, and after each request
given back what the design says that request pulled. `feeding` runs the same chains over calls of
several sizes.

```{code-cell} ipython3
:tags: [assert]
# @design(CAT-FED-BY-U02, CAT-FEEDING-U01)
def pulled_by(chain, D, k):
    return model_inputs_reaching(chain, D + k) - model_inputs_reaching(chain, D)

def give_back(pulled):
    return [("push", 64)] * (pulled // 64) + ([("push", pulled % 64)] if pulled % 64 else [])

rng = random.Random(7)
x = np.sin(np.arange(40000) * 0.013).astype(np.float32)
calls = [100, 300, 1, 599, 3096]
for chain, name in design.CHAINS.items():
    n = lib.chain_numbers(chain)
    period = max(n["input_group"] * n["up"] // n["down"], 1)
    requests = [37, 1]  # after 37, the holdover of a chain that writes in pairs covers 1
    D = sum(requests)
    reaching = next(d for d in range(D, D + 2 * period + 2) if pulled_by(chain, d, 256) == n["largest_pull"])
    requests += ([reaching - D] if reaching > D else []) + [256] + [rng.randrange(1, 257) for _ in range(40)]
    events, D = [("push", 64)] * 32, 0
    for k in requests:
        events += [("request", k)] + give_back(pulled_by(chain, D, k))
        D += k
    rows, delivered = lib.fed_by_run(chain, x, events)
    D, pulls = 0, []
    for row in rows[rows["kind"] == "request"]:
        designed = pulled_by(chain, D, row["n"])
        assert row["returned"] == row["n"] and row["pull"] == designed and row["pulls"] == (designed > 0)
        assert row["starved"] == 0 and row["held"] <= n["holdover_frames"]
        pulls.append(designed)
        D += row["n"]
    alone = lib.chain_alone(chain, x[:model_inputs_reaching(chain, D)])
    assert np.array_equal(delivered, alone[:D]), name
    assert max(pulls) == n["largest_pull"]
    # feeding: one push a chunk, each call keeping what the chain writes over it from rest
    fed = lib.feeding_run(chain, x[:4096], calls)
    chunks = sum(math.ceil(c / n["chunk"]) for c in calls)
    made = np.diff([lib.chain_outputs_from_rest(chain, int(c)) for c in np.cumsum([0] + calls)])
    assert np.array_equal(fed["pushed"], lib.chain_alone(chain, x[:4096]))
    assert len(fed["pushes"]) == chunks and np.array_equal(fed["kept"], made)
    assert fed["pushes"].max() <= n["chunk_burst"]
    print(f"{name}: {len(requests)} requests, each its frames with its designed pull, {pulls.count(0)} "
          f"pulling nothing and the largest {max(pulls)}; the output the chain's alone. feeding: "
          f"{len(fed['pushes'])} pushes for {chunks} chunks, at most {fed['pushes'].max()} frames")
```

**The end of the stream.** A stream that ends has frames in the holdover and in the chain's
state, and `fed_by` pulls once a request, so it cannot end by pulling. `flush` pays out the
holdover and then the chain's tail of zeros, and pulls nothing, a call at a time into an output of
at least `max_outputs_for(1)` frames, until `flushed` says nothing is held and the tail is fed
(F9). What it delivers, after the requests, is the chain's output over the input followed by
zeros.

```{code-cell} ipython3
:tags: [assert]
# @design(CAT-FED-BY-U03)
ends = {}
for chain, name in design.CHAINS.items():
    n = lib.chain_numbers(chain)
    events, D, requests = [("push", 64)] * 32, 0, [37, 1, 256, 100, 255]
    for k in requests:
        events += [("request", k)] + give_back(pulled_by(chain, D, k))
        D += k
    events += [("flush", n["burst"])] * 300
    rows, delivered = lib.fed_by_run(chain, x, events)
    flushes = rows[rows["kind"] == "flush"]
    done = int(np.argmax(flushes["flushed"])) if flushes["flushed"].any() else None
    assert done is not None and np.all(flushes["flushed"][done:]) and np.all(flushes["returned"][done + 1:] == 0)
    assert np.all(flushes["pulls"] == 0) and np.all(rows["held"] <= n["holdover_frames"])
    taken = model_inputs_reaching(chain, D)
    alone = lib.chain_alone(chain, np.concatenate([x[:taken], np.zeros(4096, np.float32)]))
    assert np.array_equal(delivered, alone[:len(delivered)]), name
    ends[chain] = (rows, delivered, D)
    print(f"{name}: held {rows['held'][rows['kind'] == 'request'][-1]} frames at the last request; the flush "
          f"paid {len(delivered) - D} frames in {int(np.sum(flushes['returned'] > 0))} calls, pulling nothing, "
          f"and was flushed after call {done + 1}")
```

## 4. The code against the design

Each comparison is the C++ against the design, through the bridge, and each is exact: no
tolerance, since every value compared is a count of frames, a frame's number or a slot.

| Comparison | Where | Tolerance |
|---|---|---|
| Every frame paid out in order across the wrap | 3.1 | exact |
| The ring's every word against `RingModel` at two pushes | 3.3 | exact |
| The on-time band and the late pull's bound against the derivation | 3.3 | exact |
| `serves` against the clock | 3.3 | exact |
| The mailbox's value and slot against `MailboxModel`; its constructor's bytes | 3.4 | exact |
| `reachable_pull` against the search over `T` | 3.5 | exact |
| Each request's pull against `T`, its output against the chain alone; `feeding`'s pushes | 3.5 | exact |
| The flush's output against the chain over the input and then zeros | 3.5 | exact |

The models are not the code, and the C++ is what each cell runs. What the one thread cannot
compare, two threads' orders, section 3.2 argues.

## 5. How it behaves in time

The fill each pull finds on the Two clocks ring, 48-frame pushes beside 64-frame pulls, both on
the C++ and drawn against the pull's number on the clock: from a start with the producer three
pushes ahead, steady; a pull late by 30 frames, left alone; and a stall of six pulls, trimmed to
the target by the pull after it. `latency()` reports the target and a range of two pushes.

```{code-cell} ipython3
:alt: Frames found from the target at each pull, for a pull 30 frames late and for a stall of six pulls, back on target after each
clocks = rings[4]
fig, ax = plt.subplots(figsize=(7.5, 3.2))
for label, departure in (("a pull 30 frames late", dict(at=20, late=30)), ("a stall of six pulls", dict(at=20, skipped=6))):
    events, _, clock = on_a_clock(48, 64, phase=0, ahead=3, pulls=50, **departure)
    rows = lib.handoff_run(4, events)
    f = found(rows) - clocks["target"]
    ax.step(clock, f, where="post", label=label)
    print(f"{label}: {rows['resyncs'][-1]} resyncs, {rows['underruns'][-1]} underruns; on time after it, "
          f"from {f[clock > 30].min()} to {f[clock > 30].max()} frames from the target")
figures.mark_y(ax, 0, "target")
figures.mark_y(ax, clocks["push"], "a push above")
figures.mark_y(ax, 2 * clocks["push"], "high water")
ax.set_xlabel("pull, on the clock")
ax.set_ylabel("frames found, from the target")
ax.legend(loc="upper left")
plt.show()
print(f"latency(): nominal {clocks['nominal']} frames, a range of {clocks['range']}")
```

`fed_by` behind the segmented stage of 128 frames, across its requests and its flush (section 3.5's run, to
the call after which it is flushed): the frames each request pulled, and what the holdover held
after it. A request the holdover covers pulls nothing; the flush pays out the holdover and the
chain's tail, pulling nothing.

```{code-cell} ipython3
:alt: The frames each call pulls and the frames held over between calls, before and after the flush
rows, delivered, D = ends[3]
calls = rows[rows["kind"] != "push"]
calls = calls[:int(np.argmax(calls["flushed"])) + 1]
fig, ax = plt.subplots(figsize=(7.5, 3.0))
idx = np.arange(len(calls))
ax.bar(idx, calls["pull"], label="frames pulled")
ax.step(idx, calls["held"], where="mid", color="C1", label="held over, frames")
flush_at = int(np.argmax(calls["kind"] == "flush"))
ax.axvline(flush_at - 0.5, color="0.5", linewidth=0.8)
ax.text(flush_at - 0.4, max(calls["pull"]) * 0.6, "the flush")
ax.set_xticks(idx, [f"{k} {n}" for k, n in zip(calls["kind"], calls["n"])], fontsize=8)
ax.set_xlabel("call, with the frames it asked for")
ax.set_ylabel("frames")
ax.legend(loc="upper left")
plt.show()
print(f"requests pulled {calls['pull'][calls['kind'] == 'request'].tolist()}; held "
      f"{calls['held'][calls['kind'] == 'request'].tolist()}; the flush delivered {len(delivered) - D} frames "
      f"and pulled {int(calls['pull'][calls['kind'] == 'flush'].sum())}")
```

## 6. Its limits

Each of `handoff`'s four limits on the C++, with the battery's scenario for it, and the
mailbox's; `fed_by`'s planar port is refused at compile time.

```{code-cell} ipython3
:tags: [assert]
:alt: Four panels of handoff's limits, a late start, a stall not trimmed, a small ring and the frames kept and dropped after an overrun
# @design(CAT-HANDOFF-U02)
fig, axes = plt.subplots(2, 2, figsize=(8, 5.4), sharex=False)

# CAT-HANDOFF-007, a late start: the least target for 64 and 64, a first pull made after the push
# due with it; and a consumer more than a push late that then makes up the time, ring 0.
on_time = [64, -64] + [64, -64] * 20
late = [64, 64, -64] + [-64, 64] * 20
made_up = [64, -64] * 10 + [64] * 4 + [-64] * 4 + [64, -64] * 10
for events, config, label in ((on_time, 3, "on time"), (late, 3, "a late first pull"),
                              (made_up, 0, "late by four pushes, made up")):
    rows = lib.handoff_run(config, events)
    axes[0, 0].step(np.arange(len(found(rows))), found(rows) - rings[config]["target"], where="post", label=label)
late_rows, made_rows = lib.handoff_run(3, late), lib.handoff_run(0, made_up)
axes[0, 0].set_title("a late start (CAT-HANDOFF-007)")
axes[0, 0].legend(fontsize=7)
print(f"007: a late first pull leaves the pulls after it short: {late_rows['underruns'][-1]} underrun; "
      f"a stall made up: {made_rows['resyncs'][-1]} resync at the late pull, then {made_rows['underruns'][-1]} underrun")
assert late_rows["underruns"][-1] == 1 and lib.handoff_run(3, on_time)["underruns"][-1] == 0
assert made_rows["resyncs"][-1] == 1 and made_rows["underruns"][-1] == 1

# CAT-HANDOFF-008, a stall not trimmed: two periods skipped leave the high water, then a late pull.
events = [64, -64] * 10 + [64, 64] + [64, -64] * 5 + [64, 64, -64] + [64, -64] * 3
rows = lib.handoff_run(0, events)
axes[0, 1].step(np.arange(len(found(rows))), found(rows) - 128, where="post")
figures.mark_y(axes[0, 1], 128, "high water")
axes[0, 1].set_title("a stall not trimmed (CAT-HANDOFF-008)")
untrimmed = sorted({int(v) for v in found(rows)[10:15] - 128})
print(f"008: after the stall each pull finds {untrimmed} above the target, untrimmed; a pull late after it "
      f"finds {int(found(rows)[15]) - 128}: {rows['resyncs'][-1]} resync")
assert untrimmed == [128] and rows["resyncs"][-1] == 1

# CAT-HANDOFF-009, a small ring: its capacity its high water; a stall overruns and is never trimmed.
events = [64, -64] * 10 + [64] * 8 + [-64, 64] * 10
rows = lib.handoff_run(2, events)
axes[1, 0].step(np.arange(len(found(rows))), found(rows) - 128, where="post")
figures.mark_y(axes[1, 0], 128, "capacity")
axes[1, 0].set_title("a small ring (CAT-HANDOFF-009)")
stays = sorted({int(v) for v in found(rows)[10:] - 128})
print(f"009: {rows['overruns'][-1]} overruns, {rows['resyncs'][-1]} resyncs; every pull after the stall "
      f"finds {stays} above the target")
assert rows["overruns"][-1] == 5 and rows["resyncs"][-1] == 0 and stays == [128]

# CAT-HANDOFF-010, after an overrun: what the trim pays out is older by what was dropped.
events = [64, -64] * 10 + [64] * 21 + [-64]
rows = lib.handoff_run(0, events)
offered = 64 * 31
kept_last = rows["first"][-1] + 127
dropped = offered - 1 - kept_last
axes[1, 1].broken_barh([(0, kept_last + 1), (kept_last + 1, dropped)], (0, 1), facecolors=("C0", "C3"))
axes[1, 1].text(kept_last / 2, 0.5, "kept", ha="center", va="center", color="white")
axes[1, 1].text(kept_last + 1 + dropped / 2, 0.5, "dropped", ha="center", va="center", color="white")
axes[1, 1].set_yticks([])
axes[1, 1].set_xlabel("frame number, as pushed")
axes[1, 1].set_title("after an overrun (CAT-HANDOFF-010)")
print(f"010: {rows['overruns'][-1]} overruns; the newest frame held is {dropped} frames older than the "
      f"newest pushed, the {rows['overruns'][-1]} pushes dropped")
assert dropped == rows["overruns"][-1] * 64
for ax in axes.flat[:3]:
    ax.set_xlabel("pull")
    ax.set_ylabel("frames found, from the target")
plt.show()
```

A value a mailbox carries that refers to storage it does not own arrives as the reference, not
what it refers to (CAT-MAILBOX-005): a pointer posted while its storage holds one value, the
storage written after the post, and the take reads the later value.

```{code-cell} ipython3
:tags: [assert]
# @design(CAT-MAILBOX-U01)
read = lib.mailbox_reference(0.25, 0.5)
print(f"005: posted while the storage held 0.25, written 0.5 after the post; the take read {read}")
assert read == 0.5
```

`fed_by` writes an interleaved port alone, and a chain whose output port is planar is refused when
its state is formed (CAT-FED-BY-005). It is a refusal at compile time, so its evidence is the
compile-fail case and the message it must print, not a figure:

```{code-cell} ipython3
import re
case = design.ROOT / "tests/compile_fail/fed_by_planar_output.cpp"
print(case.relative_to(design.ROOT), "expects:", re.search(r"// Expect: (.*)", case.read_text()).group(1))
```

## 7. Its constraints

None of the four documents holds a requirement of kind Constraint, and none is labelled one here.
A Constraint fixes bits through a method, or how the library is built (D63, the glossary's row).
Three Promises name a method: CAT-HANDOFF-005 and CAT-MAILBOX-002 the memory orders, and
CAT-MAILBOX-003 placement new and `std::launder`. None of them fixes an output's bits, which are
the frames and values written, whatever the orders; and none says how the library is built. Each
is a promise about what two threads may rely on, tested where section 3.2 says, so each stays a
Promise.

## 8. What is open

The maintainer answered the audit's four questions on 2026-12-10
(`docs/audits/2026-12-10-threads-design-response.md`): CAT-HANDOFF-012 and `handoff.h`'s comment
state the report's bound of section 3.2; the junction contract calls a push and a pull
lock-free and never blocking, where it read wait-free (`docs/contracts/junction.md`: on MSVC for
x86-64 and on Cortex-M an operation may retry while the other side writes its word);
where-it-sits outputs are compared, and fail the notebook's check where the tree has moved; and
the two mechanisms the audit named were read against the mailbox (section 3.4). What stays open:

- **The mailbox's source** (D12; the audit of 2026-12-01, finding 30). No published source for
  the mailbox's method was found (section 3.4), and the card says so. Whether D12 asks for one
  here, or for Simpson's text to be read before that is said, is the maintainer's.
- **A limit with no figure.** CAT-FED-BY-005 is a refusal at compile time; section 6 prints its
  case's message in place of a figure.
- **The drawn view.** It needs the SysML tools and Java, which the notebooks' job does not
  install; the notebook reads the model's text and points to the site's view.
- **DEV-004.** C++20's `std::atomic_ref` is the standard's form of `handoff`'s atomic operations
  on plain words, and C++17 is the library's standard.
- **The seeded change** of the milestone's third pull request, a change of method that keeps its
  outputs, was made in `fed_by`'s largest pull on a scratch branch; its result is recorded in
  `docs/sketches/models-and-design/findings.md`.

## References

1. L. Lamport, "Specifying Concurrent Program Modules", *ACM Transactions on Programming Languages
   and Systems* 5(2), 1983, pp. 190–222.
2. H.-J. Boehm and S. V. Adve, "Foundations of the C++ Concurrency Memory Model", *PLDI* 2008.
3. ISO/IEC 14882:2017, *Programming languages — C++* (the working draft N4659): [intro.races]
   paragraphs 5, 15, 17 and 20, and [atomics.order] paragraphs 2, 11 and 12.
4. GCC, *Using the GNU Compiler Collection*, "Built-in Functions for Memory Model Aware Atomic
   Operations".
5. Microsoft, Win32 API, `InterlockedExchange` (winnt.h).
6. H. Huang, P. Pillai and K. G. Shin, "Improving Wait-Free Algorithms for Interprocess
   Communication in Embedded Real-Time Systems", *USENIX Annual Technical Conference* 2002,
   section 3.1.
7. J. Chen and A. Burns, "A fully asynchronous reader/writer mechanism for multiprocessor
   real-time systems", Technical Report YCS-288, Department of Computer Science, University of
   York, 1997 (read in reference 6's account).
8. J. Chen and A. Burns, "A three-slot asynchronous reader/writer mechanism for multiprocessor
   real-time systems", Technical Report YCS-186, Department of Computer Science, University of
   York (dated 1997 in reference 6; not read).
9. H. R. Simpson, "Four-slot fully asynchronous communication mechanism", *IEE Proceedings E,
   Computers and Digital Techniques* 137(1), 1990 (not read).
