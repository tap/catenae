<!-- Copyright 2026 Timothy Place -->

# Open Sound Control at the edge of a chain

Proposal for review, 21 December 2026. No decision number. [PLAN.md](../../PLAN.md)
governs, particularly D61 and D69. This study changes no contract. Start with the
[experiment and measurements](../sketches/osc/README.md), then the
[audit](../audits/2026-12-21-osc-design.md) and [response](../audits/2026-12-21-osc-design-response.md).

## 1. What should a caller be able to write?

A console sends a gain and pan change together. The receiver knows those methods
when it builds. A monitor listening to the same stream knows neither. Can the
receiver pay only for its two methods while the monitor reads arbitrary supported
messages? Can both use the same bytes and release them before audio runs?

This is executable C++17 in the sketch namespace.

```cpp
constexpr auto gain = define<float>("/gain");
constexpr auto pan = define<float>("/pan");
constexpr auto controls = surface(gain, pan);
byte packet[gain.bytes]{};
gain.write(packet, sizeof packet, 0.75f);
change event{};
bool found = controls({packet, sizeof packet}, event);
```

The method's type carries the signature and path extent. Its constant value
carries the actual path. Two paths of equal length can have the same C++ type.
A surface combines values and gives each its declaration index. That index is
local to a build. It must never become a wire identifier. A monitor instead
calls `decode` into three borrowed views. The two approaches agree on the
tested intersection. A descriptor could also emit a method catalogue. Units,
range, defaults and smoothing need explicit metadata before it could document a
control or bind it safely to D61.

**Recommendation.** Continue with both approaches. Measure code growth at 1,
8, 32 and 128 methods before choosing between specialized comparisons and a
table interpreter. Keep the codec usable without an audio dependency. Revisit
placement after the audio adapter and a second, non-audio user build from the
same public interface. The options remain a Catenae module, a sibling library,
or a sibling codec with Catenae integration. The last is the working hypothesis.

## 2. Scope and authority

The [OSC 1.0 specification](https://opensoundcontrol.stanford.edu/spec-1_0.html)
defines the wire and dispatch semantics. Use its
[examples](https://opensoundcontrol.stanford.edu/spec-1_0-examples.html) as
independent vectors. [OscTap](https://github.com/tap/OscTap/tree/7645f752f707060adcf535af9da6034395dfda24)
continues oscpack, has compatibility names, streaming construction, parsing,
hosted networking and an embedded profile. Keep those APIs out of this
implementation. Its only include site here is a separately built test.
Record discrepancies against the spec, including cases where a strict profile
deliberately rejects input another reader tolerates.

Proposed requirements are portable C++17, no heap, exceptions or RTTI in the
core, caller storage, no sockets or OS clock in the codec, explicit finite
budgets and failures, and no byte parsing or address lookup on the audio thread.
The sketch uses bool to isolate costs. Production should use the project's
status and expected vocabulary off audio, with the first failing byte offset and
distinct malformed, unsupported, limit, no space, unknown method, clock and
delivery outcomes. Never invoke a contract failure handler for bad wire data.

## 3. Wire grammar and profiles

```ebnf
packet  = message | bundle ;
message = address, tags, payload ;
bundle  = "#bundle", NUL, time64, { element } ;
element = positive_i32, packet ;
address = padded_string ;
tags    = padded("," , { tag }) ;
tag     = scalar | "[", { tag }, "]" ;
scalar  = "i" | "f" | "s" | "b" | "h" | "t" | "d" | "S"
        | "c" | "r" | "m" | "T" | "F" | "N" | "I" ;
```

Each element length counts just its packet. The enclosing transport supplies
the root size. All integers and IEEE words are big endian. Padded strings use
ASCII, one terminator and the minimum zero fill to a multiple of four bytes.
The address begins with slash. Consume each scalar's payload in tag order.
Core i and f consume four bytes, s a padded string, b a nonnegative signed
32-bit byte count and that many bytes with zero fill to four. In the extension
profile h, t and d consume eight, S a string, c, r and m four, the others and
array delimiters zero. Require balanced arrays and exact payload exhaustion.
Require a comma even for zero arguments in the strict profile. Legacy untagged
input needs its own opt-in policy. Unknown tags have no inferable width.

The [probe](../sketches/osc/wire.h) checks structure across both profiles
together. It assumes immutable, readable storage of the supplied size for the
whole call and view lifetime. No alignment assumption. Bound the size before
rounding or advancing. Limit the root to 1024 bytes, address to 64 characters,
tags after the comma to 16 including brackets, array and bundle depths each to
four and elements to 32 across the tree. Explicit stack entries retain only
the parent remainder and timestamp. Siblings consume disjoint spans. Work is
linear in packet bytes plus elements. These are experiment budgets only.
The encoder takes trusted literal paths and exact i/f types, checks capacity
before the first store, and requires distinct writable output. Validate literals
at construction before public use.

## 4. Dispatch is a separate operation

Structural acceptance never authorizes a method. The probe accepts exact
literal routes and single-float signatures for delivery. A full OSC server
must match the incoming pattern against registered concrete methods. Compile
each segment to a bounded set of active positions for ?, *, character sets,
ranges, negation and alternatives. A star cannot cross a slash. Test against
a simple enumerator over a small alphabet. Compare linear scan with a sorted
literal table and a shared prefix tree. Bound program states, total transitions
and expanded changes separately. Reject the whole delivery group before
publication on overflow. Make matching order deterministic by registration.
Reject duplicate declarations during configuration. Validate finite values,
units, ranges and channel ownership before producing typed controls. A raw
float word alone grants no permission to change DSP state.

## 5. From a bundle to an audio frame

1. The producer owns a complete immutable packet. Validate the entire tree,
   then resolve routes into private storage. A late error publishes nothing.
   Single-pass staging is the alternative to measure against this second walk.
2. Keep direct messages of a bundle in wire order as one group. Children
   are separate groups with their own dates, never earlier than their parent.
   For ties propose parent direct messages together first, then child groups in
   wire order. The sketch checks nested structure in a single ordered era.
   Its delivery subset accepts only a flat bundle of one to four changes.
   Until a bounded packet envelope or reservation protocol exists, reject
   multi-group delivery. A sequence of successful pushes cannot be rolled back.
3. Use the [D69 clock](../contracts/queue.md) for arrival. For timetag 1 use
   the supplied arrival frame. For absolute dates the integrator must supply
   a synchronized pair of NTP timestamp and frame, rate, era and freshness.
   The probe takes a common frame for arrival and anchor. Compute
   `ceil((stamp - anchor) * rate / 2^32)` in unsigned integers and add it
   to the anchor frame. This avoids an early change. With a future horizon of
   eight seconds and rates up to 192000, the product plus rounding bias is
   below 2^53. Check the final addition. Reject past dates at conversion,
   ambiguous eras and stale anchors. The probe assumes a valid era and anchor.
   A production policy must account for clock drift, transport latency, rate
   changes, reset and wrap. A frame clock by itself cannot synchronize NTP.
4. Publish a trivially copyable group by value with one D69 queue push
   per source. Count full-queue drops. Never pass views. A mailbox suits
   independent latest-value controls only. An ordered FIFO with a future head
   can strand an earlier date. Transfer available groups to a local sorted
   calendar at block entry, with a fixed intake limit and explicit drops on
   saturation. Prototype one source, eight admissions per call, eight retained
   groups, stable ties. At most 28 shifts to fill an empty calendar, at most
   32 changes due per call. Eight previously admitted distant dates can block
   an urgent event. Decide reservation versus rejection before adoption.
5. Consume the half-open frame interval. Clamp already admitted late groups to
   offset zero and count them. Split processing before each distinct due offset,
   apply every change in the group consecutively and resume there. Ensure
   stage block constraints and ramp semantics hold. The probe emits offsets,
   with no real queue, thread or DSP execution. Compare against rendering
   one frame at a time for every partition of short buffers before proposing
   reuse of MIDI playback. No change to MIDI or queue semantics is assumed.

## 6. Delivery plan and stops

| Work | Evidence required before promotion |
|---|---|
| O0–O1 scope and grammar | Review strict versus tolerant input, profile names and budgets with the maintainer. |
| O2–O3 codec and schemas | Independent vectors for every tag and empty case, differential round trips, negative compilation, unchanged output on failure, bounded diagnostic offsets and sustained fuzzing. |
| O4 bundles | Compare iterative and depth-limited recursive traversal for stack and work. Exercise equal dates, rollover and all-or-none capacity at each level. |
| O5 dispatch | Compare matchers above, prove limits under expansion and measure template growth. |
| O6 delivery | Exercise real queue and clock with drift, overload, concurrent producers on separate queues and reset. Compare sorted calendar, ordered FIFO and fixed heap on identical traces. |
| O7 transports | Optional hosted UDP preserves datagram boundaries. Length-prefixed TCP reads a positive big-endian size before storage. Reject oversize before buffering, test every split, coalescing, disconnect, reconnect and backpressure. Keep serial framing separate. |
| O8–O9 evidence and audit | Run hosted matrix and target harness, compare old and new throughput on equivalent work, check symbols and total call paths, repeat review independently. |
| O10 implementation | Decide home, review public contracts and decision text, then separate codec, dispatch, delivery and hosted PRs with their own gates. |

Stop if an input can spend unbounded work, outlive storage, partially publish
a group, require a hidden allocator or silently alter a settled contract.
Before accepting embedded feasibility set target flash, RAM, stack and deadline
budgets. Measure Cortex-M0 first, then compare M4 and M33 on identical bytes,
including 64-bit helper costs, byte swaps, alignment, full queues and late
failures. Keep network time conversion off audio. No target budget or
cross-target success is inferred from the hosted run.
