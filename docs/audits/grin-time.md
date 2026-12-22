<!-- Copyright 2026 Timothy Place -->

# GRIN review of clocks, scheduling and concurrency

Independent review, 22 December 2026. I tested the OSC sketches at
`747a9c656b341f07af5a13ac1abc78d3fec9f590` against O50–O67 and the
[queue, frame clock and playback contract](../contracts/queue.md). The
[review program](../sketches/osc/review-time/check.cpp) uses only the
standalone OSC headers. Its D69 comparisons are arithmetic consequences
of that contract. It does not exercise a concurrent queue, an ISR or a DSP.

From the tree containing this review, run the following without NDEBUG.

```sh
cd docs/sketches/osc/review-time
g++ -std=c++17 -O2 -Wall -Wextra -Wconversion -Wsign-conversion -Werror -pedantic -fno-exceptions -fno-rtti check.cpp -o /tmp/grin-time
/tmp/grin-time
```

The run passed 35 time conversions against quotient and remainder arithmetic
and all 128 partitions of eight frames. The latter covered an already late
group, a two-change group, a tied group and an event due at the exclusive
right boundary. Only preloaded groups participate. The assertions also
pin the following limitations of the original experiment so a changed
result warrants a new review. Major blocks the affected production claim.

## T1 · Major · Arrival latency and absolute deadlines need different types

In `arrivals`, immediate returns 1000. A D69 arrival stamped at 1000
with latency 64 is due at 1064. The absolute example maps to 1047.
Passing that as an arrival stamp would instead give 1111. A 64-frame
intake may have already closed for 1047. Preserve the date, record a late
application if necessary and do not add latency a second time. Require
an explicit tag to distinguish arrival from committed due. Ordinary D69
calls publish the clock once, enforce call length at most latency and
require input groups of one. Prove a mixed adapter by comparison with
manual splits and unchanged MIDI-only behavior before touching D69.

## T2 · Major · A past date is not a stale mapping

`arrivals` rejects a stamp just one fractional tick before a healthy anchor.
O56 defaults to applying and counting late groups. A valid old absolute
date should reach late policy. Reject an ambiguous era or unusable mapping
separately. Preserve the requested and applied positions where representable.
Count once per group. Exercise equal dates, optional thresholds, a scheduler
that wakes late, and new rate estimates on either side of commitment.
The rounding bound covers quantization alone. At 48 kHz and 50 ppm, an
eight-second frozen mapping can drift by 19.2 frames (48000 × 8 × 0.00005).
Specify acceptable uncertainty and the resulting horizon per deployment.

## T3 · Major · Admission must cover the destination

`pressure` fills eight places with distant groups. The urgent ninth fails.
A FIFO with a distant head also hides timely entries behind it. Queue push
success alone cannot promise execution. Hold distant dates outside audio,
reserve downstream capacity before confirming a commitment and release
credits after consumption or epoch retirement. An urgent reserve needs
both intake and execution credits. Test reversal, a stalled producer after
reservation, cancellation racing commitment and a saturated reply path.

## T4 · Major · A queue bound is not a deadline bound

Eight one-frame calls delivering one change each become eight changes
when the same interval is one call in `pressure`. For variable blocks
check every sliding window of the largest permitted length, or prove an
equivalent conservative bound. Include late groups collapsing onto frame
zero, all sources, intake, copies, sorting, expansion, handlers, split
cost and the maximum chain cost across partitions. Continuous refilling
can defeat a drain-until-empty loop even with a finite ring. Bound each
consumer's intake and measure worst paths before claiming real-time fitness.

## T5 · Major · Ordering alone exposes intermediate state

The callback in `pressure` sees (7,0) during the update from (0,0) to
(7,8). For O59 bind a prepared immutable candidate, commit once and
publish a coherent snapshot after the complete update. Include the base
revision when a candidate depends on previously scheduled changes.
Exercise cancellation or replacement of that predecessor. For arbitrary
methods guarantee consecutive invocation only. Forbid reentry into the
same calendar or manipulation of playback queues from a handler.

## T6 · Major · Clock continuity needs a lifecycle

D69 bounds tick readings to the half range around the latest published
buffer, and stamps to within half a frame-counter range of consumption.
At 480 MHz, 2^31 / 480000000 is about 4.47 seconds, shorter than the
sketch's eight-second absolute horizon. Those are different domains.
Never pass a remote future time as a local hardware reading. A zero
stamp alone cannot distinguish an unpublished clock from frame zero.
Carry explicit readiness, era, mapping revision and audio epoch. Use one
consistent snapshot per conversion. On reset, retire old commitments
without racing either queue owner. Test producer pause across restart,
frame wrap, epoch reuse and a mapping change exactly at commitment.

## T7 · Major · Ties depend on which producers are visible

Two producers can submit the same due frame on either side of the consumer
examining their respective fronts. Stable insertion alone cannot establish
source precedence across that observation boundary. Declare a bounded
admission cutoff per source and apply tie order to the admitted set.
A subsequent missed deadline takes late policy. Keep one producer and one
consumer per queue. Copy owned data before pop, never retain the front,
and avoid cross-thread reads of audio-owned counters. Frame stamping can
retry under concurrent publication. Keep that operation off the deadline
path unless the deployment proves its bound. Require threaded, sanitizer
and interrupt tests with pauses at each handoff before promotion.

## Minimal alternative

For a single control source with preordered arrivals, use the existing
queue, clock and playback helper with owned payloads. Pay for absolute
mapping, reordering, cancellation or transactional preparation only in
deployments that need them. Compare this baseline with the proposed
generalization on the same traces, target symbols and instruction counts.

## Second pass · proposed window plans

The [revised design](../design/time-and-events.md) separates arrival and
committed due (T1), distinguishes late from stale (T2), reserves downstream
credits (T3), bounds two windows per call (T4), stages dependent designs
(T5), and retires epochs under quiescence (T6). These are design responses.
The original witnesses still describe the historical subset. Two additional
conditions emerged while checking how the pieces fit together.

**T8 · Major · The seal can precede the deadline by almost two calls.**
With B = 64 a date of 127 falls in [64,128). A legal call [1,65)
already needs that plan at 1, a lead of 126 frames. Generally the last
date 2B−1 minus the earliest intersecting start 1 gives 2B−2. Budget
two B plus wake, preparation and publication, allowing for clock error.
Include a test where an immediate event with only B frames of D69 latency
arrives after that seal. Keep native immediate delivery on a separate
path where that latency is promised, or reject an incompatible profile.

**T9 · Major · Define the observable cutoff (T7).** Sequential reads of
independent rings cannot yield a simultaneous snapshot. Assign membership
at single-owner admission before seal, or define per-source watermarks.
Guarantee deterministic order within that set. Distinguish pending,
committed and sealed. A committed but unsealed credit cannot be reclaimed
by ordinary cancellation. Test simultaneous urgent and ordinary submissions
with a paused producer at the cutoff. These gates remain open for a real
handoff and measured execution even after the design incorporates them.
