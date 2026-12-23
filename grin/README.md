<!-- Copyright 2026 Timothy Place -->

# GRIN Reflects Interfaces Natively

GRIN is a C++17 library for Open Sound Control (OSC). Send a packet, describe
an instrument, or connect a controller to it. The packet codec, dispatch and
framing work independently. The application owns the storage and chooses the
transport. You can build this directory on its own.

**[Getting Started](guide/src/start/message.md)** follows one gain fader from
its first packet through a query, a watch and a sample-timed edit you can hear.
**[The Guide](guide/src/SUMMARY.md#guide)** measures the cost of seven design
choices. [Build the examples and the book](guide/README.md) or read the
[public API audit](audits/public-api.md) and [ergonomics review](audits/ergonomics.md)
for migration guidance and measured alternatives.

This implementation on OSC follows [O107–O112](../docs/design/osc/decisions.md#post-audit-acceptance).
See the [extraction review](audits/extraction.md) for the proposed split,
the standalone checks and the remaining packaging and licensing work.

[Implementation and acceptance](ACCEPTANCE.md) · [Performance](bench/README.md) ·
[Hosted adapters](hosted/README.md) · [Embedded links](embedded/README.md) ·
[Bindings](bindings/README.md) · [DSP](integration/README.md) · [Devices](devices/README.md)

## Reading and writing one raw word

```cpp
#include "grin/foundation.h"

int main() {
    grin::byte buffer[16]{};
    grin::writer output{{buffer, sizeof buffer}, 0};
    if (!output.write(0x43dc0000U)) {
        return 1;
    }
    grin::bytes initialized{};
    if (!output.written(initialized)) {
        return 2;
    }
    grin::reader input{initialized, 0};
    grin::word payload{};
    return input.read(payload) && payload == 0x43dc0000U ? 0 : 3;
}
```

The example writes the four big-endian bytes of a binary32 payload. It makes
no native floating-point conversion. Pass only the returned initialized extent
to the next operation. A borrowed view does not transfer ownership.

## Contract and evidence

| ID | Guarantee or precondition | Check |
|---|---|---|
| GRIN-S4-001 | C++17. Eight-bit bytes, exact 32-bit word, at least 32-bit size. Trivial standard-layout cursor state. No workspace, dynamic initialization, heap, exceptions or RTTI. | Header assertions and bench/measure.sh |
| GRIN-S4-002 | A successful read or write consumes exactly four bytes in network order, with no alignment requirement on the byte buffer. Raw bits are preserved. | tests/foundation.cpp checks golden bytes, every octet in every lane and unaligned starts |
| GRIN-S4-003 | Failure leaves position, output argument and storage unchanged. Report invalid_storage for a nonempty null span or position beyond size, truncated for insufficient input and no_space for insufficient output. Validate before subtraction and pointer formation. | Capacity sweep 0–9, sentinel and invalid-state tests |
| GRIN-S4-004 | Offset is the attempted start. written returns the initialized prefix ending at the current position, and reports that end as its offset. | Prefix and oversized-buffer tests, M3 |
| GRIN-S4-005 | field_extent rounds a payload to four bytes. Reject extents above the largest aligned positive signed 32-bit packet length at compilation. Header and enclosing packet costs are separate. | tests/extent.cpp positive and negative controls |
| GRIN-S4-006 | Boundary checks are always active. Audit additionally verifies the stored word. Distinct inline namespaces prevent linking operations built at opposite levels. | tests/run.sh tests both link directions under each standard |
| GRIN-S4-007 | Compare equivalent one-word writes including failure against a minimal implementation. Keep linked helper costs visible. | bench/check.cpp and bench/measure.sh, M1 and O111 |

The caller supplies live, stable storage of the stated size, exclusive to the
writer and immutable during reads. Keep descriptors and result objects disjoint
from the byte buffer and cursor fields. Start at position zero unless the
preceding prefix is already initialized. Do not edit the position during use.
Reinitialize by aggregate assignment after outstanding borrows end. An empty
descriptor may hold a null pointer. No ownership, synchronization, callbacks
or retained pointers beyond the caller's cursors and views. The only configuration
here is the compile-time check level. Each operation has constant work. A whole
processing deadline still requires target measurements.

## Build and verify

From the repository root, a direct Linux GCC run uses Catenae's warning lists.

```sh
sh grin/tests/run.sh
cmake -S grin -B build-grin -DGRIN_AUDIT=ON
cmake --build build-grin
ctest --test-dir build-grin --output-on-failure
```

The shell runner includes compile-fail, link-fail, ASan/UBSan and linked size
checks. In a traced sandbox use ASAN_OPTIONS=detect_leaks=0 when LeakSanitizer
cannot run. The CMake test executable checks runtime contracts with NDEBUG too.
For a standalone consumer add_subdirectory(grin) and link grin::grin. Or compile
the required src/*.cpp files with include/ on the search path. Use -fno-exceptions and
-fno-rtti and the same GRIN_AUDIT value (0 or 1) throughout the image.

Catenae's hosted top-level CMake battery builds the independent target when
tests are on. Its waf battery builds the same library and test with GoogleTest
configured, using the existing --checks selection. Neither links the audio
library. Follow [the parent build instructions](../CLAUDE.md#build-and-test).
A consumer adding only Catenae as a subdirectory gains no GRIN requirement.

## Linked cost and host budgets

```sh
sh grin/bench/measure.sh
TARGET_FLAGS=-flto sh grin/bench/measure.sh
CROSS_COMPILE=arm-none-eabi- TARGET_FLAGS="-mcpu=cortex-m0 -mthumb" sh grin/bench/measure.sh
```

[Host record](bench/x86_64.txt), GNU ELF x86-64 GCC 14.2, boundary, -Os.
The probe links with no runtime, starts at the probe symbol and removes unused
sections. Never run that image. The host test links the same sources to a normal
main. The manual version returns a success bit and directly writes four bytes.
The cursor builds state, crosses a compiled boundary and reduces its diagnostic
to the same observable bit. The probes check dynamic size and null input.

| Linked section, bytes | Manual | Cursor | Difference |
|---|---:|---:|---:|
| .text | 21 | 111 | +90 |
| .text with LTO | 21 | 32 | +11 |
| .eh_frame | 44 | 68 | +24 |
| .eh_frame with LTO | 44 | 44 | 0 |

No writable sections or unresolved helpers in these probes. Stack reports are
per function and exclude callees. LTO narrows the gap, consistent with removing
call and state overhead. The batch comparison below isolates the effect of validating once. These are linked code sizes for one operation,
not flash budgets, execution times or results for complete packets.

**S4 stays open.** The [embedded probes](embedded/README.md) now include
transfers and complete packets at both levels. Confirm full stack paths,
target behavior and additional ceilings with the maintainer. See the [delivery gates](../docs/design/osc/delivery.md).

### S4 transfer probes

The two transfer images each process four words from an unaligned-capable
byte span. The host equivalence tests sweep capacities 0 through 17 with
canaries and require atomic rejection of short input. The measurement script
runs all three workloads. Static disassembly rows may include padding and
literal data. They do not give dynamic instruction counts.

| Transfer | Manual text | Cursor text | Manual LTO text | Cursor LTO text |
|---|---:|---:|---:|---:|
| Write four | 71 | 163 | 71 | 53 |
| Read four | 47 | 168 | 47 | 53 |

Values are bytes under the same host conditions as the one-word test.
In the non-LTO host build the transfer probe reports 64 stack bytes and
the called cursor function reports eight. Use 72 as a conservative sum for
this call path, excluding the caller. Confirm call graphs on each target.
The Linux GNU Arm boundary CTest configuration also registers link-only
grin_size tests for Cortex-M0, M4, M33 and M55 using a software float ABI.
These probe images are separate from the audio firmware. GNU Arm results and
hardware timings remain outstanding. Only the x86-64 host ceilings are approved.

## Packet-only API · S5 and S6

Include grin/osc.h. Build src/osc.cpp. No endpoint, session, clock, network or
Catenae object is required. This is a strict tagged wire profile. It does not
infer legacy typeless arguments, resolve patterns or synchronize NTP eras.

| Requirement | API and test |
|---|---|
| GRIN-S5-001 | encode preflights address, tags, arguments and capacity. Tests cover the 440 Hz OSC example and every shorter capacity. Failure leaves both destination and output descriptor unchanged. |
| GRIN-S5-002 | decode borrows path, tags without comma and payload. arguments::next consumes one tag, including brackets. Test exact raw words, empty strings and blobs, nested arrays, signed zero, NaN, bounds and unsupported tags. |
| GRIN-S6-001 | validate traverses all children iteratively. Scratch needs one level per active bundle. Count elements across the complete tree. Reject earlier children in one ordered era. |
| GRIN-S6-002 | bundle takes prebuilt immutable children and validates all before the first store. The test corrupts a final field, checks depth limits, nested dates, mixed sibling lengths and an empty bundle. |

For numeric values supply the raw bits in the low 32 or 64 bits of argument.
Supply strings and blobs without length, padding or terminator. Byte spans,
argument descriptors, levels and result variables must be live and disjoint
from writable output and from each other where modified. Input must stay
immutable across validation, both encoding passes and use of returned views.
Scratch is clobbered even on failure. Do not call next after the last tag.
The address check here is structural (ASCII, initial slash, length). Address
grammar, authorization and unit policies are separate operations.

A no_space offset gives required capacity. For malformed fields the offset
identifies the field or tag. Limit failures identify the point or requested
extent that exceeded the profile. Workspace depth is independent of array
depth. Resource limits bound accepted messages. Caller-provided text and
blob spans must remain valid for their declared extent during preflight.
Absolute dates in nested packets require a common era. This layer rejects
an immediate child under an absolute parent because it cannot resolve that
child without a clock. Resolve immediate before submission for that case.

Run sh grin/tests/codec.sh /absolute/OscTap with the reference pinned in
[the study](../docs/sketches/osc/studies/README.md). Omit the path only for
a local run without interoperability. See [fuzzing](fuzz/README.md) and the independent python-osc check below.
Extended-type interoperability and target acceptance remain open.

### Approved initial ceilings · O112

The maintainer approved x86_64-linux-gnu GCC 14.2.0, boundary, -Os, no LTO,
without extra TARGET_FLAGS. For the cursor images enforce .text at most 128
bytes for word, 192 for write4 and 192 for read4. Require zero initialized
and uninitialized writable static bytes and no unresolved helpers. The
measurement script enforces these checks for this configuration. Other
configurations report evidence only. Embedded verification remains open
while implementation proceeds.

## Declaration and dispatch increment

Include grin/interface.h. See tests/interface.cpp for the executable declaration.
A catalogue of static descriptors validates the complete path values and
signature strings at compile time. A dynamic caller must validate the array
with valid_space before use and keep it immutable while resolving. The current
bounded profile supports paths through 64 bytes, signatures through 32 tags
and four array levels. Two methods may not share a path. Method indices
are local to the declaration. See space.h for indexed group generation and
control.h for scalar semantic compatibility.

resolve takes a decoded message and an exclusive index span disjoint from
the catalogue and packet. It validates first, then writes once per concrete
method in declaration order. No partial output on capacity or signature
failure. A literal uses exact matching. The iterative pattern path tracks
active positions within one concrete address. Two rows of 65 bytes suffice.
Stars and question marks never consume a slash. Sets, ranges, negated sets
and lists of nonempty literal alternatives are supported. A wildcard cannot
reach /grin or its descendants. Resolution does not imply authorization.
Bound work by count times path length times pattern length, across two passes.
Run sh grin/tests/components.sh to check both levels and duplicate rejection.

## Committed event windows · S10–S11 investigation

grin/events.h separates an arrival from a deadline. Absolute dates use a
caller-synchronized mapping of one unambiguous NTP era, at most eight seconds
from the anchor and an integer rate through 192 kHz. The caller verifies the
clock quality. Late conversion reports the current frame. Apply the configured
late policy before submission. Immediate uses D69 latency once and does not
require a synchronized anchor.

Value-initialize window, set pending.start and pending.frames before admission,
and let exactly one owner commit complete, self-contained trivial payloads.
`commit` captures the payload before moving entries. Reusing a pending
payload is safe, but an index can refer to a different event after insertion.
Do not edit committed entries. Reserve downstream capacity and deadline budget
before commitment. An urgent reservation is local to one window. The owner
can seal once into separate storage and publish the immutable plan by value.
Visit once for each adjacent, non-overlapping call on the consumer. A callback
receives the within-call offset and one group. A stale epoch fails before any
callback. The caller owns invalidation and quiescence across resets.

tests/events.cpp checks 128 partitions, stable ties and reserved capacity.
tests/catenae.cpp uses a real D69 frame clock and queue with synthetic ticks.
It distinguishes an arrival at frame 3 plus 64 from an absolute deadline at
frame 94 in the same buffer. This is a single-thread functional test of an
already prepared plan, not a live deadline guarantee. No changes to MIDI play.
See the [mixed-chain experiment](integration/README.md) for pending
cancellation, group admission, synthetic drift and callback instrumentation.
Live clock capture and device timing remain open.

## Endpoints and links · S9, S12 and S14 increments

grin/control.h exposes separate host and watch storage. Use one serialized
owner. Initialize a validated host target with session, revision zero and
the declared default. Bind only explicitly authorized peers. Call write
with a structurally decoded message. The scalar float profile rejects nonfinite
wire bits before native conversion and explicitly rejects or clamps outliers.
A write changes the accepted target. It does not confirm audio execution.
Automatic binding requires compatible declarations. A missing unit is
indeterminate. On a gap renew the watch with a fresh session-scoped ID and
snapshot. Ignore old sessions or duplicate revisions. No retry is implicit.

grin/framing.h consumes one datagram or a portion of a stream at a time.
Value-initialize framer and set mode and scratch before use. Keep them fixed
until reset. The datagram profile uses buffer.size as its limit and borrows
the input. Reject a truncated datagram at the transport boundary. The stream
profiles require separate writable storage. On packet or discard advance
by consumed, process the borrowed result before the next call and submit
any suffix. On more wait for input. Reset a closed length decoder only on a
new connection. SLIP discards malformed frames through END. Frame boundaries
alone do not validate a packet. Use validate or decode before dispatch.

Frame output must be disjoint from input. The sole transmission owner retains
the buffer on zero progress and consumes exactly the number of bytes sent.
Release backing storage only once pending is empty or after abort. Neither
core component creates threads, sockets or timers.

Run sh grin/tests/battery.sh for the combined fourteen-program GCC matrix.
The negative, interoperability, D69 and linked-probe checks are separate.

## Typed methods and the versioned C boundary

grin/schema.h provides a fixed-width method declaration, with exact C++17
types for float, int32 and bool. Declare the path as a constexpr byte array
including its terminator. The descriptor for bool advertises T and accepts
both Boolean tags. Each encoding writes the actual T or F. name builds owned
components and canonical decimal indices. Check literal on the final view.
The method size includes terminators, padding and payload. Variable-length
fields use the dynamic interface. See tests/schema.cpp for a complete example.

Pass native floating-point values to a typed method. For a fixed raw
payload, `prepared::write` accepts unsigned 32-bit words only. Pass
`0x3f000000U` to send binary32 one half. A native `0.5F` fails to compile.
See [The cost of one gain change](guide/src/guide/packet_cost.md).

GRIN_BUILD_C_API adds the optional grin_c static archive and a C11 test.
capi/grin.h exposes version 1. It accepts eight encoding arguments, the
default decoder limits and four active bundle levels. Views borrow input.
Keep the argument iterator from a successful decode only. On failure discard
the attempted result and retain the previous state. ABI layout follows the
target C compiler. Link a single check level in a process.

## Supplemental Thumb measurements

Run python3 grin/bench/thumb.py with the three pinned Python packages named in
the script. [Recorded probes](bench/thumb.csv) use Zig 0.13.0's Clang driver
and bundled libc++ headers, Thumb freestanding EABI, -Os, linked through
Zig ReleaseSmall with the probe entry retained. No hardware or GNU Arm
ratchet is implied. Each image takes a deliberately unaligned byte address.
The success path and a buffer one byte short are checked against independent
little-endian words and big-endian wire bytes. Unicorn hooks report executed
instruction callbacks and maximum observed stack displacement for each
path, excluding exceptions, interrupts and the outer caller. These are not
cycle estimates or worst-case stack proofs. M55 is link-only because that
emulator has no M55 CPU model.

| CPU | Cursor .text for word, write4, read4 | Largest observed SP displacement |
|---|---|---:|
| M0 | 92, 152, 162 | 56 |
| M4 | 102, 160, 162 | 48 |
| M33 | 102, 160, 162 | 48 |
| M55 | 102, 158, 160 | unavailable |

The optional read_words<N> and write_words<N> check an entire nonempty
transfer once. Supply a disjoint array of N words. Both cursors leave the
destination and position intact on failure. A failing batch reports the
starting position. The short path can cost more than a manual size check.

| Four words | Cursor hooks | Batch hooks | Manual hooks |
|---|---:|---:|---:|
| M0 read | 195 | 103 | 77 |
| M0 write | 176 | 102 | 161 |
| M4 read | 151 | 61 | 38 |
| M4 write | 143 | 102 | 136 |

On the approved host configuration, batch writes and reads linked to 79
and 55 text bytes respectively. With LTO the existing cursor took 53 for
each, so keep the batch choice explicit. The cursor ceilings remain unchanged.

## Transport-bound requests

Include grin/session.h for the optional scalar host convention from the
[interface design](../docs/design/osc/interfaces.md). A session owns a fixed
number of retained requests for a single authenticated peer and generation.
The caller supplies a validated immutable parameter array and its corresponding
live host states throughout the binding. Replace the session on reconnect,
authorization change or registry replacement. Keep all calls serialized.
Only pass messages returned by decode. Authenticate and authorize outside the
codec before each operation. Neither a network address nor a request ID
establishes identity. Use a nonzero binding and fresh generation.

Use positive increasing signed 32-bit IDs, except for retries and unwatch.
A new ID accepted out of sequence retires unused lower IDs. Supply monotonic
ticks and an exclusive expiry. Retain gets and accepted writes through expiry,
including their original result. Exact retries replay the result. Changed
payloads conflict. An expired ID cannot repeat a side effect. All slots in use
means busy. A response that cannot be encoded leaves state unchanged. Watch
registers and sends /grin/snapshot. Poll emits /grin/update after a change. A
repeated active watch returns the latest retained snapshot. A gap at the
remote requires resynchronization. Unwatch succeeds with empty output.
An ended watch retains one record until its original exclusive deadline.
A duplicate unwatch succeeds without extending that deadline. A late copy
of the watch cannot restart it. Budget one slot per retained ID, including
ended watches. For example, if both slots are retained until tick 20,
a replacement request returns busy at tick 19 and can enter at tick 20.
Retry its original bytes while its own deadline is still in the future.
Call poll for each active subscription after each change with reserved output
capacity. No automatic delivery, persistence across restarts or applied
confirmation is provided. The connectionless request profile remains open.

## Reproduce the hosted experiments

From the parent directory on Linux with GCC and Python 3.11 or newer, run

```sh
python3 grin/examples/loopback.py --export /tmp/mixer.json
cmp /tmp/mixer.json grin/examples/mixer.json
python3 grin/tests/python_osc.py
```

Only the last check needs python-osc 1.9.3. It checks 1,024 mixed int,
float, string and blob cases in both directions through the C ABI. The
stress executable independently enumerates 84,568 short pattern/name pairs
and runs 20,000 seeded mutations and random inputs through packet and stream
parsers. This finite corpus complements longer fuzzing campaigns.

The demo builds a temporary shared library from the C++ implementation and
uses ephemeral IPv4 and IPv6 loopback sockets. One trusted controller reads
an HTTP tree and individual values, sends a plain UDP write and makes
transport-bound TCP requests. The bridge round-trips packets through an
in-memory SLIP link. It simulates an encoder, atomic rejection, split input,
reconnect and a dropped reply. The demo treats one connection as trusted,
uses a logical request clock, and echoes ordinary writes for testing. It
must stay on loopback. Its HTTP subset does not advertise discovery or
WebSocket support. The JSON fixture describes the two initial controls.
Export version 1 is experimental and covers this float profile only.

An isolated copy of this directory builds with CMake and with waf 2.1.4
using configure build --checks=audit --alltests. With the book, CMake passed 28
checks with the C boundary enabled and waf passed 26 checks.
The optional Catenae clock test needs the parent tree. The direct warning
scripts also read the parent warning lists. This verifies a source build
without a dependency on the DSP library. Release packaging, cross-platform certification
and a repository decision remain open.

## Composite methods and simultaneous playback

A method accepts std::tuple for an ordered record, repeat<T,N> for N
unbracketed values and std::array<T,N> for an OSC array. These nest within
the 32-tag, four-level profile. The declaration computes exact packet size
and expected signature, including both brackets per array. Runtime Boolean
values select T or F. A zero-argument method has only a comma in its type
string. The schema test sends two flat IDs followed by an array of two
float/Boolean records. The battery also verifies compilation fails for a
wrong native argument, a fifth array level and 33 tags.

The hosted grin_playback test runs one control owner and one simulated
audio consumer on separate threads. Each accepted plan reserves a logical
credit covering a forward queue slot and a return slot. One report releases
one credit. Every update carries cutoff, resonance and mute together. Verify
the complete tuple at every sample, the exact applied frame, the synthetic
peak and zero drops for 100,000 windows across every pair of callback sizes
and offsets from 1–64 and 0–63 respectively. Yielding occurs in the harness
outside render. This is a queue and timing semantics test. It does not
measure wall-clock deadlines, actual filter responses or hardware jitter.

In a Linux test build with thread instrumentation enabled run

```sh
ctest --test-dir build -R '^grin_playback$' --output-on-failure
```

Local direct runs passed GCC 14.2 in C++17, 20 and 23, with separate
C++17 ASan/UBSan and TSan builds using -O1 -g -no-pie and -pthread.

## Declarative spaces and admission

```cpp
#include "grin/space.h"
using namespace grin;
constexpr auto editable = grin::access::read | grin::access::write | grin::access::observe;
constexpr auto gain = leaf("gain", "f", operation::parameter, editable);
constexpr auto reset = leaf("reset", "", operation::invoke, grin::access::write);
constexpr auto mixer = indexed<16>("channel", 1, compose(gain, reset));
constexpr declared<mixer> surface{};
static_assert(surface.count == 32);
using first_gain = writer_for<mixer, 0>;
static_assert(first_gain::size == 24);
```

Each leaf needs at least one capability. An invocation takes only write
access. An observation can offer read, observe or both. These flags describe
the interface. The host authorizes each peer separately. The Boolean overload
still accepts readable, writable and observable in that order.

The [local writer](guide/src/start/instrument.md) selects a zero-based slot
in a validated static declaration. Here slot 0 sends `/channel/1/gain`.
Call `first_gain::write(dest, packet, 0.5F)` and check the result. The
compiler checks the signature and write capability. The application still
checks units, range and admission. A controller for a different device
should [compare its own contract](guide/src/guide/units.md) with the offer.

`compose` preserves order, group adds one validated component and indexed expands
from the explicit origin. A declaration owns names and signatures.
Descriptors borrow that storage. Keep the declaration and any lookup alive
and immutable through the last use. Use lookup<N> only with exactly N
validated, unique nodes. Only literal searches use its index. Include
adapt.h separately for exact int32 and binary32 conversion, periodic wrap
or fold, a nonthrowing custom conversion and Hz to fraction of Nyquist.
`periodic` preserves values inside the interval, including signed zero.
Wrap maps the upper endpoint to the lower one. Fold includes both endpoints.
Outside the interval, reduction on the control owner uses double precision
and may call `fmod`. Check precision over the application's numeric domain.

For dynamic registration, call `registry.publish(table)` with the complete
space. Construction failure, invalid entries, duplicates or excess capacity
leave the active generation unchanged. Use `publish(nodes, count)` for
independently built nodes. An array cannot tell you about a failed empty
subgroup. Acquire and release leases on one owner, synchronize reader
handoffs and return every lease before destroying the registry.
A retained generation can block reuse of its bank. Failure leaves the
live catalogue unchanged. Replace sessions and pending bindings when
the generation becomes incompatible. The owner checks compatibility
and routes. Discovery grants no authority.

inspect validates the entire immutable packet, counts messages and only
then fills the caller's traversal array. Both workspace and destination
must be disjoint from input and from each other. A no-space offset counts
required dated_message slots. Keep one successful inspect result intact
for transaction<N>::prepare. Only an individual root message or a single
direct group is admitted. An empty nested bundle contributes no messages.
Any nested message requires its own scheduling plan. Supply one authorized
authority per destination, current state, a maximum expanded write count
and a disjoint proposal. Failure never publishes or forwards. On success
the caller checks the date and remaining downstream credits before a
single publication. Retain the old generation until its last reader exits.

## Controller and bridge

`remote<N>` in `remote.h` owns N pending slots on one authenticated binding.
Use `client.submit(grin::get(), spec, now, until, dest, packet, sent)`
to read a control. Substitute `grin::watch()` to subscribe or
`grin::set(0.5F)` to write a float. See the [conversation](guide/src/start/conversation.md).
A successful submission encodes the request and returns a fresh ticket, leaving
transport to the caller. Retain the original bytes for an exact retry.
Receive accepts a decoded response only from that binding, checks the
operation, path, revision and finite value, and produces an observation
with a receipt tick. An early update or revision gap makes a watch stale.
Unwatch and replace it with a fresh ID. A successful set means accepted
target. Use a separate applied report to confirm execution.

Use one serialized `remote` for a given upstream peer and session. It can
send local queries and forwarded requests. Validate, authorize and deduplicate
the downstream request first. Replace the old `reserve` plus `submit` sequence
with a single call to `routes.forward(client, down, op, spec, now, until,
dest, packet, sent)`. Use the same request helpers for `op`. Translators
can still pass `kind, spec, input` to either operation in place of `op, spec`.
The map checks capacity before submission and
records the ticket assigned by the remote. Only transmit on `outcome::ok`.
A retry uses the saved packet. Submitting again creates a new request.

Pass an incoming packet through `client.receive` before looking up its
validated ticket. Use `routes.reverse(result.request, now, down)` for a
single reply. That call consumes the route. Pass `false` as the fourth
argument for each watch snapshot and update. Retire the route on unwatch.
Disconnect downstream mappings when the peer leaves. On upstream reconnect
use a fresh generation, remote and map. See the [bridge tests](tests/remote.cpp).
Never infer a return address from an OSC string.

## Standalone packaging

The standalone CMake project installs headers, libraries and the grin
package configuration into a chosen prefix. Use find_package(grin CONFIG)
and link grin::grin or the optional grin::grin_c. A parent build does not
install these targets. Run sh grin/tests/breakout.sh to build isolated C
and C++ consumers, test the twelve [book programs](tutorial) against the
installed package, generate two byte-identical source pairs and compile
the combined source in all six language and check configurations.
Run python3 grin/tools/amalgamate.py with a fresh output directory and
compile its grin.cpp once. Keep the generated grin.h separate from the
C API include directory. Both expose the same base filename.
