<!-- Copyright 2026 Timothy Place -->
# Threads and clocks: the junctions and the mailbox

This is the detailed design of the four components that join two threads of one clock:
`handoff`, the ring that carries frames from a producer thread to a consumer thread and fills
to a target before it pays out; `mailbox`, which carries one value from one thread to another,
the newest winning; and `feeding` and `fed_by`, which put a chain on either side of a junction.
They meet the depth rule (`design/README.md`) by its fourth and fifth tests: two threads share
their state, and `handoff`'s ring was carried from SampleRateTap's `spsc_ring` with no
literature cited (the audit of 2026-12-01, finding 30).

It is a backfill. The code came first, from C1's third pull request, the audit's findings and
the maintainer's choices since; this notebook was written from the code and from what the plan,
the audits and the commits record of why. Where an alternative was measured, it is shown on a
model labelled as one; where none was recorded, the notebook says so and invents none.

Every number below is printed by a cell, from the C++ through the design bridge
(`design/bridge/threads.cpp`), which drives each component call by call on one thread. One
thread shows each side's arithmetic and the order of calls, never the memory model: that is
argued in section 3.2, with what tests it.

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

## 2. The units

Eight units. A frame is one sample of each channel; every length and time below is counted in
frames. An index is a `std::uint32_t` that counts frames modulo 2^32.

<a id="CAT-HANDOFF-U01"></a>
### The ring (CAT-HANDOFF-U01)

Where: `include/catenae/handoff.h` `handoff::push` `handoff::state` `copy_in` `copy_out`

- **Interface.** `push(state&, span<const S>)` on the producer's thread, up to `Push` frames,
  returns the frames kept; `pull`'s copy out (CAT-HANDOFF-U02) on the consumer's.
- **Ranges.** `Capacity` a power of two, at most 2^31 frames; `Target` and `Push` not zero, and
  `Target + Push <= Capacity` (each a `static_assert`).
- **What it keeps.** `Capacity * Ch` samples, and two indices: `head`, the frames pushed, written
  by the producer alone; `tail`, the frames pulled or discarded, written by the consumer alone.
  Frame `f` stands at `f % Capacity`. The fill is `head - tail`, modulo 2^32.
- **Its arithmetic.** A push keeps `min(asked, Capacity - (head - tail))` frames, the oldest of
  those offered, copies them in at most two runs, and then publishes `head`; the rest, the
  newest, are dropped and counted as one overrun.

<a id="CAT-HANDOFF-U02"></a>
### The fill policy (CAT-HANDOFF-U02)

Where: `include/catenae/handoff.h` `handoff::pull` `handoff::restart` `handoff::serves` `high_water_frames`

- **Interface.** `pull(state&, span<S>)` on the consumer's thread, up to `Target` frames: always
  fills its output, silence for what it could not supply, and returns the real frames.
  `restart(state&)` on the consumer's thread discards what is held. `serves(largest_pull,
  quantum)` is a constant expression.
- **Ranges.** A pull of at most `Target` frames, whole frames (checked at the boundary).
- **What it keeps.** `running`, 1 while it pays out, and the counts `underruns` and `resyncs`,
  each written by the consumer alone.
- **Its arithmetic.** Not running, a pull that finds fewer than `Target` frames returns silence;
  one that finds `Target` or more discards the oldest above `Target` and starts. Running, a pull
  that finds more than the high water, `Target + 2 Push`, discards the oldest above `Target` and
  counts a resync. A pull that cannot fill its output pays out what there is, pads with silence,
  counts an underrun and stops running, so the ring fills to its target again.

<a id="CAT-HANDOFF-U03"></a>
### The report (CAT-HANDOFF-U03)

Where: `include/catenae/handoff.h` `handoff::report` `handoff::latency` `handoff_report`

- **Interface.** `report(const state&)` on any thread: `running`, `fill_frames`, `underruns`,
  `overruns`, `resyncs`, each one word read on its own. `latency(const state&)`: `Target` frames
  nominal, and a range of `2 Push` above it.
- **What it keeps.** Nothing of its own.
- **Its arithmetic.** It reads `tail` before `head`, so the fill can only over-estimate; it is
  clamped to the capacity.

<a id="CAT-MAILBOX-U01"></a>
### The triple buffer (CAT-MAILBOX-U01)

Where: `include/catenae/mailbox.h` `mailbox::post` `mailbox::take` `mailbox::reset` `middle_of`

- **Interface.** `post(const T&)` on the poster's thread; `take(apply)` on the taker's, which
  calls `apply(value)` and returns true when a value has arrived since the last take, and
  returns false otherwise. Neither waits.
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
### The block loop (CAT-FEEDING-U01)

Where: `include/catenae/feeding.h` `feeding` `feeding_scratch`

- **Interface.** `feeding(junction, junction_state, chain, st, ws, in)` on the junction's
  producer thread: runs the chain over `in` a block at a time and pushes each block's output.
  Returns the frames the junction kept.
- **Ranges.** The most frames one block writes, `max_outputs_for(block)`, at most the junction's
  largest push (a `static_assert`).
- **What it keeps.** The chain's state; one block's output in transit, in its workspace.

<a id="CAT-FED-BY-U01"></a>
### The largest pull (CAT-FED-BY-U01)

Where: `include/catenae/fed_by.h` `detail::reachable_pull` `detail::inputs_reaching` `fed_by_scratch`

- **Interface.** `reachable_pull<Chain>(k)`, a constant expression: the most input frames a
  request of `k` frames can need, from the states `fed_by` reaches. `fed_by_scratch`'s
  `largest_pull` is it at `MaxRequest`, and sizes the pull's staging.
- **Its arithmetic.** Section 3.4.

<a id="CAT-FED-BY-U02"></a>
### A request (CAT-FED-BY-U02)

Where: `include/catenae/fed_by.h` `fed_by` `detail::from_holdover` `fed_by_memory`

- **Interface.** `fed_by(junction, junction_state, chain, st, ws, out)` on the junction's
  consumer thread: fills `out` with exactly the frames asked for, and returns that count.
- **Ranges.** A request of whole frames, at most `MaxRequest` (checked at the boundary); the
  junction serves `largest_pull` at a quantum of 1 (a `static_assert`).
- **What it keeps.** The chain's state; the holdover, what a request's last block wrote beyond
  it, at most `max_outputs_for(1) - 1` frames; `starved`, the input frames the junction
  supplied as silence.
- **Its arithmetic.** The holdover first; then, if the request is not yet met, one pull of the
  fewest input frames that reach the rest, `frames_needed`, run through the chain, all but the
  last block straight to `out` and the last into the workspace, from which the overshoot waits
  in the holdover.

<a id="CAT-FED-BY-U03"></a>
### The end of the stream (CAT-FED-BY-U03)

Where: `include/catenae/fed_by.h` `flush` `flushed`

- **Interface.** `flush(chain, st, ws, out, which)` on the consumer's thread, resumable: the
  holdover, then the chain's tail of zeros, pulling nothing. `flushed(chain, st, which)`: nothing
  held and the chain's tail fed.
- **Ranges.** `out` holds at least `max_outputs_for(1)` frames (checked at the boundary).

## 3. The design and why

The schedules below are the battery's (`on_a_clock` in `tests/test_handoff.cpp`): both
sides on one clock of frames, a push due every `Push` frames from a phase, after some pushes made
at once ahead of the consumer, and a pull due every 64 frames from 0, a push due before a pull
made before it. One pull leaves its clock: late by some frames, the pulls after it made when due,
or skipping whole periods, a stall.

```{code-cell} ipython3
def on_a_clock(push, pull, phase=0, ahead=0, at=None, late=0, skipped=0, pulls=None):
    """The battery's one-clock schedule as events, and the index of the pull that leaves it."""
    events, next_push = [push] * ahead, phase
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
    return events, leaving

def found(rows):
    """The fill each pull found, from the row before it."""
    before = np.concatenate([[0], rows["fill"][:-1]])
    return before[rows["event"] < 0]

```

### 3.1 The ring

The ring is Lamport's single-producer, single-consumer queue [1]: each side writes only its own
index and reads the other's, so no lock is needed. The two indices count frames and are never
reduced: a frame's place is its count modulo the capacity, and the fill is the difference of the
two counts. Unsigned arithmetic wraps modulo 2^32 by definition, and a capacity that is a power
of two divides 2^32, so `f % Capacity` is the same before and after the wrap; at most 2^31 frames
held, the difference is never ambiguous. A ring that held its indices reduced would need a frame
left empty, or a flag, to tell full from empty; counting avoids both. The code does not record
whether this was chosen over another form: the ring's mechanism was kept from SampleRateTap's
`spsc_ring.h` (`NOTICE.md`), and its fill policy, `serves`, `restart` and the report were written
new.

The test of the wrap is the C++ itself, with its indices set where a long run would have left them
(the state is the caller's plain storage): every frame pushed arrives once and in order, across
the wrap, at each ring.

```{code-cell} ipython3
:tags: [assert]
# @design(CAT-HANDOFF-U01)
for config, s in rings.items():
    if not lib.handoff_serves(config, 64, math.gcd(s["push"], 64)):
        continue  # a ring that underruns on a clock discards as it refills: section 3.3
    events, _ = on_a_clock(s["push"], 64, pulls=400)
    for start in (0, 2**32 - s["capacity"] // 2 - 7):
        rows = lib.handoff_run(config, events, start)
        assert rows["underruns"][-1] == rows["resyncs"][-1] == rows["overruns"][-1] == 0
        pulled = rows[rows["returned"] > 0]
        pulled = pulled[pulled["event"] < 0]
        assert np.all(pulled["last"] - pulled["first"] + 1 == pulled["returned"])
        assert np.all(pulled["first"][1:] == pulled["last"][:-1] + 1), (config, start)  # once and in order
    print(f"ring {config}: {pulled['last'][-1] - pulled['first'][0] + 1} frames, once and in order, "
          f"from index 0 and from {start}")
```

### 3.2 Two threads: what orders the memory

The argument is the standard's happens-before relation [3, intro.races], in the form Boehm and
Adve give it [2]: a program whose every pair of conflicting accesses is ordered by happens-before
has no data race, and behaves as if its threads' actions were interleaved.

- **A frame written and read.** The producer writes frames `[head, head + taken)`, then stores
  `head` with release. The consumer loads `head` with acquire, and reads frames `[tail, tail +
  given)` with `given <= head - tail`. An acquire load that reads a value a release store wrote
  synchronizes with that store; every frame it reads was written before the store, so the write
  happens before the read. Only the producer writes `head`, so a value the consumer reads was
  written by a release store that followed every earlier frame's write.
- **A slot read and written again.** The consumer reads its frames, then stores `tail` with
  release. The producer loads `tail` with acquire and writes only where `Capacity - (head - tail)`
  says there is room: slots the consumer finished reading before the store it read. A stale `tail`
  only makes the room look smaller.
- **A discard.** A start, a resync and `restart` move `tail` forward over frames the consumer does
  not read; the release store publishes the room as it would after a read.
- **The counts.** `overruns` is the producer's, `running`, `underruns` and `resyncs` the
  consumer's: each word has one writer, and relaxed order suffices for a count read on its own.
- **The report.** It loads `tail` with acquire, then `head` with acquire. The consumer's store of
  `tail` follows its own acquire load of `head` (a value at least the new `tail`); a report that
  reads that `tail` synchronizes with the store, so its later load of `head` reads that value of
  `head` or a later one (the standard's coherence of a load with the writes that happen before it
  [3, intro.races]). So `head - tail` is never negative, and the fill never under-estimates.
- **The mailbox.** All its exchanges act on one word, and a read-modify-write reads the last value
  in that word's modification order [3, atomics.order], so the three indices stay a permutation of
  the three slots. A post's exchange releases the value it constructed; the take that receives
  that slot acquires it. A take's exchange releases the slot it read; the post that receives it
  acquires it, so the read happens before the next write there. A take's first load, with acquire,
  only asks whether the bit is set: a post made after it is seen by the exchange or by the next
  take.

**Its limit.** `handoff`'s words are plain `std::uint32_t`, reached through `detail::atomic_*`
(`catenae/compiler.h`): GCC's and Clang's `__atomic` built-ins, whose orders are the C++ memory
model's by those compilers' manuals, and MSVC's interlocked intrinsics, each a full barrier, at
least the order asked for. The standard defines atomic operations on atomic objects; on a plain
object these are a compiler extension (DEV-004, recorded because a `std::atomic` member would give
the state a constructor from C++20 on). So the argument holds under the compilers' documented
semantics, not the standard's text. The mailbox uses `std::atomic<std::uint32_t>` and is under the
standard's text.

**What tests it.** The bridge runs one thread, so nothing here tests the orders. The battery's
`handoff.TwoThreadsMoveEveryFrameUntornAndInOrder` and `mailbox.TwoThreadsNoneTornNoneOutOfOrder`
run two threads, and CI runs them under the thread sanitizer, on x86-64 (Clang 18) and on arm64
(the runner's GCC), whose sanitizer reports a pair of accesses that no happens-before orders
whatever the hardware does; `examples/racy_level.cpp`, the race a mailbox replaces, is run only
there, by a check that passes only on the sanitizer's report. A sanitizer sees the executions it
runs, not every execution; the argument above is what covers the rest. The bare-metal legs run
a timer interrupt as the mailbox's poster and the ring's producer
(`interrupt.ATimerIsThePosterAndTheProducer`).

### 3.3 The fill policy

A pull pays out from `Target` frames: the start discards the oldest frames above it, whichever
side began first. While both sides keep time, the fill a pull sees stays within a push of
`Target`, pushes and pulls of different sizes moving it by up to a push less their common
divisor, either way. Two things were decided after the code first landed, each recorded:

- **A resync** (the audit of 2026-12-01, finding 4; the maintainer's choice of 2026-12-03). After
  one stall of its consumer the ring ran late for good, by up to its capacity. A pull that finds
  more than a high water now drops to `Target`.
- **The high water at two pushes** (the maintainer's choice of 2026-12-04). It was first one push
  above `Target`. The review of that change found that a pull late by far less than a push was
  then resynced where the sizes differ, since on-time pulls there already find up to a push less
  the common divisor above `Target`. The alternative set aside is shown here on a model, since
  the C++ has the two-push high water as a constant.

The model below is **a model, not the code**: `handoff`'s two sides in Python integers, the
high water a parameter. At two pushes it is checked equal to the C++, every word of every row,
over random schedules from two starting indices, one near the wrap.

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
        return taken, first, last

    def pull(self, n):
        fill = (self.head - self.tail) % 2**32
        if not self.running:
            if fill < self.target:
                return 0, -1, -1
            self.tail, fill, self.running = (self.head - self.target) % 2**32, self.target, 1
        elif fill > self.high_water:
            self.tail, fill = (self.head - self.target) % 2**32, self.target
            self.resyncs += 1
        given = min(n, fill)
        first = self.frames[self.tail % self.capacity] if given else -1
        last = self.frames[(self.tail + given - 1) % self.capacity] if given else -1
        self.tail = (self.tail + given) % 2**32
        if given < n:
            self.underruns, self.running = self.underruns + 1, 0
        return given, first, last

    def run(self, events):
        rows = []
        for e in events:
            if e > 0:
                r = self.push(e)
            elif e < 0:
                r = self.pull(-e)
            else:
                self.tail, self.running, r = self.head, 0, (0, -1, -1)
            fill = (self.head - self.tail) % 2**32
            rows.append((e, r[0], self.running, min(fill, self.capacity), self.underruns, self.overruns,
                         self.resyncs, r[1], r[2]))
        return np.array(rows, dtype=np.int64)

def model_of(config, **kw):
    s = rings[config]
    return RingModel(s["capacity"], s["target"], s["push"], **kw)
```

```{code-cell} ipython3
:tags: [assert]
# @design(CAT-HANDOFF-U01, CAT-HANDOFF-U02, CAT-HANDOFF-U03)
rng = np.random.default_rng(20261210)
compared = 0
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
print(f"the model equals the C++ at {compared} events over {len(rings)} rings")
```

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
                    events, _ = on_a_clock(push, pull, phase, ahead, at, late)
                    if model_of(config, high_water=high_water).run(events)[-1, 6]:
                        return late
    return None

clocks = rings[4]
at_one = first_resyncing_lateness(4, clocks["target"] + clocks["push"])
print(f"the Two clocks ring, 48-frame pushes beside 64-frame pulls: at a high water of one push above "
      f"the target, a pull {at_one} frames late is resynced (the model)")
assert at_one == 17  # the figure the review of 2026-12-04 measured, which PLAN.md quotes
```

At two pushes, on the C++: no pull late by a push or less is a resync, from any phase, either
start and any pull of the pattern, and the most a late pull finds is the target, a push less the
common divisor, and one push more.

```{code-cell} ipython3
:tags: [assert]
# @design(CAT-HANDOFF-U02)
def lateness(config, pull, stride=1, lates=None):
    s = rings[config]
    push = s["push"]
    g = math.gcd(push, pull)
    lates = range(1, push + 1) if lates is None else lates
    most, resyncs, runs = -10**9, 0, 0
    for ahead in (0, 3):
        for phase in range(0, push, stride):
            for at in range(20, 20 + push // g, stride):
                for late in lates:
                    events, k = on_a_clock(push, pull, phase, ahead, at, late)
                    rows = lib.handoff_run(config, events)
                    resyncs += int(rows["resyncs"][-1] + rows["underruns"][-1])
                    most = max(most, int(rows["fill"][k - 1]) - s["target"])
                    runs += 1
    return most, resyncs, runs, 2 * push - g

for config, stride, lates in ((4, 1, None), (0, 1, None), (1, 1, (1, 32, 240, 479, 480))):
    most, bad, runs, expected = lateness(config, 64, stride, lates)
    print(f"ring {config}: {runs} runs, {bad} resyncs or underruns; the most a late pull found, "
          f"from the target: {most} (2 Push - gcd: {expected})")
    assert bad == 0 and most == expected
```

**What a ring serves.** For the fill never to run out, `Target` is at least the largest pull,
plus `Push`, less a number that divides every push and every pull (1 when their sizes vary):
`serves(largest_pull, quantum)` is that arithmetic. Pushes of 480 beside pulls of 64, both
multiples of 32, need 512; at 480, on the C++, the ring underruns.

```{code-cell} ipython3
:tags: [assert]
# @design(CAT-HANDOFF-U02)
for config in (1, 5):
    s = rings[config]
    serves = lib.handoff_serves(config, 64, 32)
    under = max(int(lib.handoff_run(config, on_a_clock(480, 64, phase, 0, pulls=200)[0])["underruns"][-1])
                for phase in range(0, 480, 4))
    print(f"target {s['target']}: serves(64, 32) is {serves}; underruns on a clock, the most over phases: {under}")
    assert serves == (under == 0)
```

### 3.4 The mailbox

A triple buffer: three slots, one for each side and one in the middle, so a value is never read
while it is written and neither side waits. No paper that introduced the triple buffer is known
to this notebook, and none is cited; it is a common construction. The code records no
alternative set aside. What it records is the encoding: each index stored so that all zero is
the arrangement at rest, so that a static mailbox is in `.bss` with no start-up code.

The model below is **a model, not the code**: the three slots as Python, each slot named by its
number, with the encoding left out. It is compared with the C++ slot for slot: the bridge reports
the slot each take read, from its address.

```{code-cell} ipython3
class MailboxModel:
    """A MODEL of the triple buffer, not the code: slots by number, the encoding left out."""

    def __init__(self):
        self.poster, self.middle, self.taker, self.fresh, self.slots = 0, 1, 2, False, [None] * 3

    def post(self, value):
        self.slots[self.poster] = value
        self.poster, self.middle, self.fresh = self.middle, self.poster, True

    def take(self):
        if not self.fresh:
            return -1, -1
        self.taker, self.middle, self.fresh = self.middle, self.taker, False
        return self.slots[self.taker], self.taker
```

```{code-cell} ipython3
:tags: [assert]
# @design(CAT-MAILBOX-U01)
rng = random.Random(20261210)
for trial in range(200):
    events = [rng.choice((0, 0, rng.randrange(1, 1000))) for _ in range(300)]
    cpp = lib.mailbox_run(events)
    model = MailboxModel()
    expected = [model.post(v) or (-1, -1) if v > 0 else model.take() for v in events]
    assert [tuple(r) for r in cpp] == expected, trial
print("the model equals the C++, value and slot, over 200 schedules of 300 calls")
print("a mailbox made in storage of all ones leaves every byte zero:", lib.mailbox_rests_at_zero())
assert lib.mailbox_rests_at_zero()
```

### 3.5 A chain on either side

`feeding` runs a chain on the producer's side a block at a time and pushes each block's output,
so each push is one block's and at most the junction's largest push. `fed_by` runs a chain on the
consumer's side and delivers exactly the frames asked for with at most one pull a request, since
a junction may clock a servo or a fill policy from its pulls. Each was written new, with CF's
findings (`docs/fit.md`): the exact largest pull, `outputs_from_rest`, and `fed_by`'s flush were
contract changes they led to. No other alternative is recorded.

**The largest pull.** Let `T(d)` be the fewest input frames whose output from rest reaches `d`
frames. Each pull takes the fewest frames that reach its request, so after requests totalling
`D` frames the chain has taken `T(D)`, and a request of `k` pulls `T(D + k) - T(D)`, none when
the holdover covers it. The largest pull is the largest of these over every `D`. With `G` the
input group and `P` its output, a count that repeats, `O(t + G) = O(t) + P`, gives
`T(D + P) = T(D) + G` for `D >= 1`, so `D` from 0 to `P` is every case: that is
`reachable_pull`. A count that does not repeat is bounded from any state instead.

The check below takes `T` from the C++'s own `outputs_from_rest` and the maximum over every `D`
to several periods, and compares it with the C++'s `reachable_pull`, at every request to 300.

```{code-cell} ipython3
:tags: [assert]
# @design(CAT-FED-BY-U01)
_outputs = {}

def inputs_reaching(chain, d):
    """T(d): the fewest input frames whose output from rest reaches d, searched over the C++'s
    outputs_from_rest."""
    o = _outputs.setdefault(chain, [])
    while not o or o[-1] < d:
        o.append(lib.chain_outputs_from_rest(chain, len(o)))
    return int(np.searchsorted(np.array(o), d, side="left"))

for chain, name in design.CHAINS.items():
    n = lib.chain_numbers(chain)
    period = n["input_group"] * n["up"] // n["down"]
    T = [inputs_reaching(chain, d) for d in range(0, 300 + 6 * max(period, 1) + 2)]
    worst = [max(T[D + k] - T[D] for D in range(0, 6 * max(period, 1) + 1)) for k in range(1, 301)]
    cpp = [lib.chain_reachable_pull(chain, k) for k in range(1, 301)]
    assert worst == cpp, name
    print(f"{name}: input group {n['input_group']}, {period} out; reachable_pull equals the search at "
          f"every request to 300; at 256, {cpp[255]} frames")
```

And `fed_by`'s pulls are the design's: a request of `k` frames after `D` delivered pulls
`T(D + k) - T(D)` frames, exactly, and delivers `k`; and the frames it delivers are the chain's
own output over the same input, alone.

```{code-cell} ipython3
:tags: [assert]
# @design(CAT-FED-BY-U02, CAT-FEEDING-U01)
rng = random.Random(7)
x = np.sin(np.arange(20000) * 0.013).astype(np.float32)
for chain, name in design.CHAINS.items():
    requests = [rng.randrange(1, 257) for _ in range(40)]
    # The ring behind fed_by holds 1024 frames at its target and takes pushes of 64: it is filled to
    # its target, and after each request given back what the design says that request pulled.
    events, D = [("push", 64)] * 16, 0
    for k in requests:
        pulled = inputs_reaching(chain, D + k) - inputs_reaching(chain, D)
        events += [("request", k)] + [("push", 64)] * (pulled // 64) + ([("push", pulled % 64)] if pulled % 64 else [])
        D += k
    rows, delivered = lib.fed_by_run(chain, x, events)
    D = 0
    for row in rows[rows["kind"] == "request"]:
        designed = inputs_reaching(chain, D + row["n"]) - inputs_reaching(chain, D)
        assert row["returned"] == row["n"] and row["pull"] == designed and row["pulls"] == (designed > 0)
        assert row["starved"] == 0
        D += row["n"]
    alone = lib.chain_alone(chain, x[:inputs_reaching(chain, D)])
    assert np.array_equal(delivered, alone[:D]), name
    pushes = lib.feeding_run(chain, x[:4096], [100, 300, 1, 599, 3096])
    assert np.array_equal(pushes["pushed"], lib.chain_alone(chain, x[:4096]))
    assert pushes["pushes"].max() <= lib.chain_numbers(chain)["block_burst"]
    print(f"{name}: {len(requests)} requests, each exactly its frames with its designed pull, the output "
          f"the chain's alone; feeding pushes the chain's output, at most {pushes['pushes'].max()} frames a push")
```

## 4. The code against the design

Each comparison above is the C++ against the design: the ring and the mailbox against their
models, every word; the largest pull against the search over `T`; each request's pull and output
against `T` and the chain alone; `serves` against the clock. The models are not the code, and
the C++ is what each cell runs.

## 5. How it behaves in time

The fill each pull finds on the Two clocks ring, 48-frame pushes beside 64-frame pulls, both on
the C++: from a start with the producer three pushes ahead, steady; a pull late by 30 frames,
left alone; and a stall of six pulls, trimmed to the target by the pull after it. `latency()`
reports the target and the range above it.

```{code-cell} ipython3
clocks = rings[4]
fig, ax = plt.subplots(figsize=(7.5, 3.2))
for label, departure in (("a pull 30 frames late", dict(at=20, late=30)), ("a stall of six pulls", dict(at=20, skipped=6))):
    events, _ = on_a_clock(48, 64, phase=0, ahead=3, pulls=50, **departure)
    rows = lib.handoff_run(4, events)
    ax.step(np.arange(len(found(rows))), found(rows) - clocks["target"], where="post", label=label)
    print(f"{label}: {rows['resyncs'][-1]} resyncs, {rows['underruns'][-1]} underruns; on time after it, "
          f"from {found(rows)[30:].min() - clocks['target']} to {found(rows)[30:].max() - clocks['target']} "
          f"frames from the target")
figures.mark_y(ax, 0, "target")
figures.mark_y(ax, clocks["push"], "a push above")
figures.mark_y(ax, 2 * clocks["push"], "high water")
ax.set_xlabel("pull")
ax.set_ylabel("frames found, from the target")
ax.legend(loc="upper left")
plt.show()
print(f"latency(): nominal {clocks['nominal']} frames, a range of {clocks['range']} above")
```

## 6. Its limits

Each of `handoff`'s four limits on the C++, with the battery's scenario for it.

```{code-cell} ipython3
:tags: [assert]
# @design(CAT-HANDOFF-U02)
fig, axes = plt.subplots(2, 2, figsize=(8, 5.4), sharex=False)

# CAT-HANDOFF-007, a late start: the least target for 64 and 64, the first pull after the push due with it.
on_time = [64, -64] + [64, -64] * 20
late = [64, 64, -64] + [-64, 64] * 20
for events, label in ((on_time, "on time"), (late, "late")):
    rows = lib.handoff_run(3, events)
    axes[0, 0].step(np.arange(len(found(rows))), found(rows) - 64, where="post", label=label)
late_rows = lib.handoff_run(3, late)
axes[0, 0].set_title("a late start (CAT-HANDOFF-007)")
axes[0, 0].legend()
print(f"007: a first pull made late leaves the pulls after it short: {late_rows['underruns'][-1]} underrun")
assert late_rows["underruns"][-1] == 1 and lib.handoff_run(3, on_time)["underruns"][-1] == 0

# CAT-HANDOFF-008, a stall not trimmed: two periods skipped leave the high water, then a late pull.
events = [64, -64] * 10 + [64, 64] + [64, -64] * 5 + [64, 64, -64] + [64, -64] * 3
rows = lib.handoff_run(0, events)
axes[0, 1].step(np.arange(len(found(rows))), found(rows) - 128, where="post")
figures.mark_y(axes[0, 1], 128, "high water")
axes[0, 1].set_title("a stall not trimmed (CAT-HANDOFF-008)")
print(f"008: after the stall each pull finds {found(rows)[11] - 128} above the target, untrimmed; "
      f"a pull late after it: {rows['resyncs'][-1]} resync")
assert found(rows)[11] - 128 == 128 and rows["resyncs"][-1] == 1

# CAT-HANDOFF-009, a small ring: its capacity its high water; a stall overruns and is never trimmed.
events = [64, -64] * 10 + [64] * 8 + [-64, 64] * 10
rows = lib.handoff_run(2, events)
axes[1, 0].step(np.arange(len(found(rows))), found(rows) - 128, where="post")
figures.mark_y(axes[1, 0], 128, "capacity")
axes[1, 0].set_title("a small ring (CAT-HANDOFF-009)")
print(f"009: {rows['overruns'][-1]} overruns, {rows['resyncs'][-1]} resyncs; it stays {found(rows).max() - 128} above")
assert rows["overruns"][-1] == 5 and rows["resyncs"][-1] == 0

# CAT-HANDOFF-010, after an overrun: what the trim pays out is older by what was dropped.
events = [64, -64] * 10 + [64] * 21 + [-64]
rows = lib.handoff_run(0, events)
newest = 64 * 31 - 1
paid = rows["first"][-1]
age = newest - (paid + 127)
axes[1, 1].bar(["newest pushed", "newest held"], [newest, paid + 127])
axes[1, 1].set_title("after an overrun (CAT-HANDOFF-010)")
print(f"010: {rows['overruns'][-1]} overruns; the newest frame held is {age} frames older than the newest pushed")
assert age == rows["overruns"][-1] * 64
for ax in axes.flat[:3]:
    ax.set_xlabel("pull")
    ax.set_ylabel("from the target")
plt.show()
```

The other two limits are not a behaviour in time, and no figure shows them: a value a mailbox
carries that refers to storage it does not own arrives as the reference, not what it refers to
(CAT-MAILBOX-005, `mailbox.AReferenceArrivesNotWhatItRefersTo`); and `fed_by` writes an
interleaved port alone, a planar one refused at compile time (CAT-FED-BY-005). Both are printed
with their requirements in section 1.

## 7. Its constraints

None of the four documents holds a requirement of kind Constraint. Three of their Promises fix a
method rather than a behaviour: CAT-HANDOFF-005 and CAT-MAILBOX-002 name the memory orders, and
CAT-MAILBOX-003 names placement new and `std::launder`. Whether they are Constraints is the
maintainer's call (section 8).

## 8. What is open

- Whether CAT-HANDOFF-005, CAT-MAILBOX-002 and CAT-MAILBOX-003 are Constraints.
- A limit that is not a behaviour in time has no figure (section 6); whether the notebooks' rule
  asks for one there.
- The drawn view of the family needs the SysML tools and Java, which the notebooks' job does not
  install; the notebook reads the model's text and points to the site's view.
- `handoff` is under DEV-004; C++20's `std::atomic_ref` is the standard's form of it, and C++17 is
  the library's standard.

## References

1. L. Lamport, "Specifying Concurrent Program Modules", *ACM Transactions on Programming Languages
   and Systems* 5(2), 1983.
2. H.-J. Boehm and S. V. Adve, "Foundations of the C++ Concurrency Memory Model", *PLDI* 2008.
3. ISO/IEC 14882:2017, *Programming languages — C++*: [intro.races] and [atomics.order].
