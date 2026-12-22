<!-- Copyright 2026 Timothy Place -->

# Time and events in Catenae · design investigation

O50–O67, 22 December 2026. Proposed interface semantics under D69, subject to
[the existing contract](../contracts/queue.md). No amendment to MIDI, queue,
frame_clock or play. The test is whether a second payload and a second time
origin can share playback without paying twice in latency, instructions or memory.

## Two origins, one comparison

Use distinct types for counter readings, absolute NTP dates with era, rational
durations, arrival frames, committed frame positions and offsets within a call.
A domain identity includes its generation. Only subtract positions in the same
domain. Durations add to positions with checked range. Compare offsets only
after validating epoch and horizon. Never sort raw wrapping counters.

| Input | Conversion to due frame | Example at 48 kHz |
|---|---|---|
| UART MIDI or immediate OSC under D69 | Arrival stamp plus configured latency once | Frame 1000 plus 64 gives 1064 |
| Already committed absolute OSC | Identity | Frame 1047 stays 1047 |
| Immediate control-only method | Earliest permitted control iteration | No audio clock required |

A 64-frame call starting at 1000 applies the absolute group at offset 47 and
the immediate group at offset zero of the next call. Never submit 1047 as an
arrival to play. Do not synthesize a fake earlier arrival by subtracting latency.
Prototype a front adapter for each origin that yields a due position, source rank
and owned payload. Keep existing play for arrival-only chains. Gate any common
implementation on identical MIDI samples, handler traces, instruction counts,
generated code and link footprint on existing targets. Reject sample-split
bindings for input_group above one. Keep the native call size at most latency.

## Clock discipline and the commitment horizon

An integrator supplies an immutable mapping snapshot with domain, epoch,
extended NTP anchor A, frame F, estimated rate p/q, capture time, maximum age,
and uncertainty in frames. The time source supplies the era. A bare 32-bit
seconds word cannot disambiguate rollover. Classify the special immediate
token before ordering, resolve it at receipt and reject a nested deadline earlier
than its parent. Equal dates are legal. Separate stale **mapping** (fail or
hold under an explicit deadline) from a valid date already **late** (apply
at first eligible frame and count, unless configured to drop the entire group).
Compare dates to current time as well as the anchor. A date before a fresh
anchor need not be unsigned-subtracted. Use checked widened intermediates or
quotient/remainder decomposition for the following expression.

    due = F + ceil((date - A) * p / (2^32 * q))

For a current exact mapping, rounding adds [0,1) frames. Report uncertainty,
drift, quantization and execution lateness separately. Do not promise physical
synchrony from a network timestamp alone. Reject zero rates, invalid ratios
and unrepresentable results. The integer-rate eight-second sketch is a subset.

Keep far dates in a bounded stable calendar on the control owner. Recompute
them after ordinary rate updates. Commit to an immutable due position only
when within H frames. Choose H at least the worst-case control wake interval
plus preparation, publication and twice the maximum call, with measured margins.
For unaligned calls a window ending at 2B may first be touched by a call
starting at frame 1. Keep D69 immediate traffic separate when its latency
cannot meet this lead, or reject that profile. See T8.
If that bound is unavailable offer best effort only. Check uncertainty against
a per-binding tolerance. Until commitment a generation-tagged handle may
cancel or atomically replace an entry after a fresh admission check. After
commitment reject cancellation. Never recycle a live generation.

## A bounded alternative to an audio calendar

Experiment with fixed-capacity plans for consecutive aligned windows of B
frames, where B is the maximum call. The control owner collects all sources
of a transactional parameter set and owns its candidate state. Each independent
producer has its own SPSC input. Only that owner publishes its plans to audio.
Maintain separate sources for unrelated payloads. The following is a proposal
for the experiment, not a description of current play.

1. Seal each window before the first audio call that could intersect it. Give
   sources a common cutoff at the single control owner. Only items admitted by
   that owner before seal participate, regardless of external arrival order. Sort by due frame, source rank and
   sequence, retaining direct wire order and then declaration order inside a
   group. For equal parent and child dates keep direct siblings together first.
   A new item after seal is late for that window even if its timestamp is still
   ahead of the physical clock. Count missed cutoffs separately. Apply at the
   first eligible unsealed frame under the late policy. Never reopen a window.
2. Reserve calendar entry, destination window slot, expanded changes,
   prepared storage and publication credit before promising committed delivery.
   Reserve for every group of a multi-date transaction or reject it before any
   publication. A deferred request awaiting commitment is pending. Reject
   unsupported cross-owner transactions. A future credit expires only on
   consumption, cancellation before commitment or explicit reset. Reclaim by reverse
   SPSC acknowledgements. Size both rings for all outstanding credits.
3. With at most G groups per window including U urgent reservations, ordinary
   groups may consume at most G-U. Unused urgent capacity can admit urgent groups until seal. No cancellation after
   commitment and no eviction. Bound expanded changes per
   group by C. A call of length at most B intersects at most two windows,
   so budget 2G groups, 2GC changes and at most 2G distinct cuts **per source**.
   Sum across sources and include bounded front comparisons, handler costs,
   chain restart and reclamation. Deny construction if worst-case work exceeds
   the selected deadline. With variable calls also budget the shortest legal
   call under concentrated events. No unbounded catch-up loop on missed plans.
4. At entry snapshot the eligible sealed plans. Within [first, first+length)
   render to each due frame, apply the complete group and resume. Consume a
   boundary event in the next call. Retain unconsumed plan suffixes. Reject
   stale epochs before comparing frame numbers. Count underruns if a promised
   plan is absent. Treat these as broken guarantees requiring diagnostics.
5. For dependent parameters fold all earlier scheduled changes into a shadow
   state before designing a candidate. Insertion or cancellation invalidates
   dependent unsealed candidates. Rebuild within the preparation budget or
   reject the edit. Publish the complete immutable design by value or an
   exclusively owned pool slot. Swap it once. Handlers must have bounded
   nonthrowing work. General methods guarantee ordered calls only.

Use extended positions internally. Where a native modular counter must be
compared, restrict the live distance to strictly less than half its range and
respect D69's independent tick window. On restart, rate discontinuity, loss of
clock validity or imminent generation reuse, stop admissions, quiesce producers
and consumer, invalidate outstanding handles and snapshots, drain or account
for every abandoned credit, reset under exclusive ownership, then publish a
new epoch and mapping. Re-admit retained absolute requests only by explicit
policy. Never reinterpret old frame positions. Reconnect changes the peer
session independently of the audio epoch.

## Decision gate

Compare ordered FIFO, sorted calendar, fixed heap and sealed plans over identical
traces. Check deadline misses, drop reasons, stable ties, reserved capacity,
storage and work per call including hostile event density. Verify all short
partitions against a one-frame oracle, with reset during preparation, drifting
sources, mixed MIDI and OSC, disconnection, wrap and burst ingress. Run TSan,
native weak-order and interrupt checks before any change to the shared contract.

[The queue stress test](../sketches/time-and-events/queue.cpp) uses real D69
storage. [Independent witnesses](../audits/grin-time.md) cover partitioning and
failure cases. The [simulation](../sketches/time-and-events/sim.py) separates
clock error from transport loss. None implements the entire proposed plan
handoff. Keep the abstraction outside the core if the additional origin cannot
be eliminated in the MIDI-only build.
