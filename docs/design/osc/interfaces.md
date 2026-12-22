<!-- Copyright 2026 Timothy Place -->

# GRIN interfaces, endpoints and transport

Accepted design semantics for the [register](decisions.md). Names in examples
denote roles, not settled header spellings. The [wire study](../osc.md) defines
the on-wire grammar. The registry name GRIN expands to **GRIN Reflects Interfaces
Natively**. No compatibility aliases for OscTap. Keep packet use independent
of Catenae, endpoint machinery, network I/O and generated tools.

## Composition and evidence

```ebnf
argument    = scalar | array(argument*) | record(field*) | repeat(N,argument) ;
packet      = message(pattern,argument*) | bundle(date,packet*) ;
node        = method(name,signature) | parameter(name,type,policy*)
            | group(name,node*) | indexed(name,origin,capacity,node) ;
space       = root(node*) ;
role        = host(space,bindings) | remote(space,cache) ;
endpoint    = compose(role*,profile) ;
connection  = datagram(peer) | framed(stream,framer,peer) ;
event       = at(position,owned_payload) ;
transaction = ordered(event+) ;
```

A record is a field-wise codec over existing tags. Repetition expands arguments
without brackets unless explicitly wrapped as an array. A bounded variable array
emits the actual tag sequence and brackets. Empty root and empty group are valid.
Flattening anonymous composition preserves order. A named group always adds
a path component. Reassociation across a named group changes meaning. Nested
bundles carry dates and group boundaries, so flattening is generally invalid.

Each node has one validated concrete ASCII component with no slash, whitespace,
NUL or OSC pattern metacharacters. Validate the full OSC forbidden set including
# and comma. Paths are case-sensitive. Compare complete values including
indices, signature and operation. A C++ type or a local registration index alone
cannot identify a method. Default index spelling is canonical decimal, origin
explicit and no leading zeroes. A fixed-width deployment profile must declare
its padding. Reject ambiguous aliases, duplicate expanded paths, invalid initial
values, overflow in origin plus count and unsupported access combinations.
Validate statically known declarations at constant evaluation, otherwise at
configuration before publishing a registry generation. Bounded dynamic spaces
publish immutable generations. Retire earlier generations after their readers
release them. Invalidate bindings and pending operations on incompatible change.

A producer maps native int32 and binary32 explicitly. Preserve float payload
bits, including signed zero and NaNs, through the raw-word interface. Require
a verified object representation for native conversion. A Boolean selects T
or F at write time. Prepack only invariant bytes. Count tag bytes separately
from leaf values, address characters, expanded destinations and array depth.
Opaque custom tags require an agreed codec, otherwise reject. Default signature
is exact. A lossless numeric adapter checks range and exact round trip before
conversion. Reject nonfinite numerical controls before conversion or range
policy, unless a binding explicitly defines them. Convert units separately.
Reject outside the closed interval by default. Clamp saturates, wrap uses a
declared half-open interval, fold reflects with twice its width. Reject zero
width for wrap or fold. Evaluate custom policy within an explicit budget.
A reply reports the accepted value.

For maximum size use checked integer operations throughout. Let P(x) round up
to four. A message costs P(path bytes + 1) + P(tag bytes + 2) + sum(payload).
Each bracket counts one tag. Strings cost P(max characters + 1), blobs
4 + P(max bytes), Boolean and nil cost zero payload. A bundle costs
16 + sum(4 + child size). Bound siblings and depth separately. Indexed count
multiplies endpoint count, while the longest formatted index determines path
extent. A wildcard's output bound sums possible destinations. Dynamic unknowns
require explicit limits or yield unknown, never zero. Check against packet,
storage, alignment, dispatch and commitment budgets before binding. Profile
compatibility is directional. A receiver may support more than a sender needs.

### One declaration, two roles

```cpp
// Design notation only
constexpr auto mixer = indexed<16>("channel", origin<1>,
    group(parameter<float>("gain", decibels, range{-96.f,12.f}, initial{0.f}),
          parameter<bool>("mute"), method<>("reset")));
```

The longest gain address here is /channel/16/gain, 16 characters. A single
gain message takes 28 bytes. Mute of the same path length takes 24. Each
channel supplies three endpoints. A reset invokes an operation, never an
implicit read. Metadata includes units, default, range, scale, precision,
access, descriptions and deprecation. Strip unused descriptions from embedded
images. Keep reset policy and authoritative target storage in bindings.
Test a cached read with no transport and an unbound catalogue with no DSP.
An independent monitor can traverse packet views with no registry.

For a pattern, compile segments into bounded active states as in the wire
study. Compute destinations, permissions and argument checks before publication.
Exhaustion fails the transaction. Compile-time dispatch and runtime traversal
must yield identical ordered route/value sequences including failures. On error
leave public output unchanged. Return only initialized encoded bytes and their
exact extent. A borrowed view expires on release or mutation of its storage.
A successful decode alone does not validate a control operation.

## Read, write and subscribe

Both roles may coexist on one endpoint. An origin never re-emits a received
notification as a write. Define distinct operation tags or separate reserved
paths for each direction. Reject a profile at configuration if any reachable
peer/session can confuse a query with an invocation or a reply with a write.
An optional pure OSC convention for a known two-party link follows. It is an
application convention. No new wire tags are necessary.

| Action | Example OSC address, type string and payload |
|---|---|
| Remote requests gain | /grin/get ,is 42 "/channel/3/gain" |
| Host answers request 42 | /grin/value ,isif 42 "/channel/3/gain" 7 -12.0 |
| Remote requests change | /grin/set ,isf 43 "/channel/3/gain" -6.0 |
| Host commits target revision 8 | /grin/accepted ,isif 43 "/channel/3/gain" 8 -6.0 |
| Host reports execution when requested | /grin/applied ,isi 43 "/channel/3/gain" 8 |
| Remote subscribes | /grin/watch ,is 44 "/channel/3/gain" |
| Host sends snapshot or change | /grin/update ,isif 44 "/channel/3/gain" 8 -6.0 |
| Remote ends subscription | /grin/unwatch ,i 44 |

Reserve the convention namespace. Bind request IDs to authenticated peer,
session generation and operation. The table assumes transport-bound sessions.
For connectionless peers include an explicit session token in the envelope,
validate the return path and retire old tokens. Never infer identity from IP.
Require operation, expected path and payload to match the pending record.
Reject conflicting reuse. Expire requests with a caller deadline. Keep a
bounded deduplication window for retransmitted idempotent requests. Do not
retry non-idempotent operations without a retained outcome. Exhaustion returns
busy. Never assert exactly-once execution across restart.

The control owner registers a watch and captures its snapshot in one serialized
step. Each update carries an increasing per-parameter revision. Ignore duplicates,
mark stale on gaps, disconnect or timeout, then resnapshot. Renew the session
before signed counter exhaustion. Coalesced telemetry may skip revisions under
an advertised latest-only policy. Read returns cached value, quality and age.
Get initiates I/O without blocking. Report receipt, pending, acceptance and
execution separately. A future scheduled target stays pending until its effective
boundary. A ramp's target can differ from its applied snapshot. For a read of
the latter, publish (value, frame, epoch) from audio through a mailbox. Never
read live DSP memory from the network thread.

OSCQuery is an optional adapter to the [proposal](https://github.com/Vidvox/OSCQueryProposal).
Expose HOST_INFO, path, TYPE and supported optional attributes including ACCESS,
RANGE and VALUE. A GET for /channel/3/gain?VALUE can return {"VALUE":[-12.0]}.
LISTEN streams method traffic on supported WebSocket connections. State watches
including panel changes are a separate application contract. Advertise only
implemented extensions. Browse or advertise _oscjson._tcp via platform facilities.
On discovery compare type, units, index origin, access, ranges, revision
semantics, framing and resource limits before enabling writes. A known static
peer requires no discovery. Discovery never grants permission.

## Transport contract

The sender takes a peer, immutable span and ownership token. Return consumed
bytes, would-block, disconnected or error. Datagrams are atomic. A short stream
write retains the unconsumed suffix and cursor until completion or explicit
abort. Release exactly once. On disconnect discard partial receive state,
terminate outstanding sends with a status and establish a fresh generation.
A receiver supplies exact bytes, peer, truncation indicator and arrival stamp.
Reject truncated datagrams. An oversized length or a broken stream prefix closes
the connection. Do not scan arbitrary bytes for plausible length prefixes.
For SLIP discard through END after an invalid escape or overflow and ignore
empty delimiters. Budget 2N+2 output for N bytes including two delimiters.
Never conflate framing with fragmentation. A custom link must define reassembly
limits, timeouts and duplicate behavior before fragmentation can be enabled.

An explicit advance call consumes bounded input and output and reports progress,
completed frames, remaining storage and next deadline. Zero progress returns to
the caller. Limit work per peer and concurrent connections. Configuration,
connection state, framing scratch and retained buffers are separate. No hidden
threads. UART DMA descriptors transfer only on release. SPI needs a negotiated
transaction size or length header. USB CDC is a stream. Shared memory requires
explicit publication and cache coherence. Keep platform setup in examples.
Hosted UDP supports IPv4/6, multicast, local selection and applicable broadcast.
TCP client and server share a bounded length decoder. Keep a control-only
session available when discovery or hosted facilities are absent.

Each bridge validates peer permissions, mapping generation, destination profile
and capacity before forwarding. Use a static acyclic route graph, or a bounded
hop count and duplicate cache in an agreed envelope. Strip only whole prefixes.
Keep return mappings by peer, session and request with expiry. Preserve absolute
time unless a declared translation applies. Reject atomic groups spanning execution authorities even on one link
before any send. Do not turn an untrusted peer's address argument into an
arbitrary reply destination. Use platform authentication and protected links
where required. Reject unauthorized operations before state change or disclosure.
Expose bounded local counters and never automatically reply to malformed input.

## Execution and failure contract

| Work | Context | Failure observable by caller |
|---|---|---|
| Static declaration, literal prefix | Constant evaluation | Diagnostic identifying incompatible declaration |
| Dynamic catalogue and profile binding | Configuration | Checked result, previous generation intact |
| Reset and storage installation | Exclusive initialization | Insufficient size or alignment |
| Encode and validate | Bounded by profile bytes, tags and depth | Status, byte offset, argument and depth |
| Pattern and transaction preparation | Control owner | Unknown, unsupported, mismatch, denied, invalid or full |
| Publish immutable event | SPSC producer | Rejected credit or counted drop |
| Apply prepared event | Audio, admitted bounded work | Late and discontinuity counters |
| Discovery, stream and JSON | Hosted runner | Explicit progress, timeout or disconnect |

Check violations of caller preconditions separately from malformed external
data. No required strings, allocation, callbacks or logging in error paths.
Do not infer wait freedom from absence of allocation. C wrappers expose sized
buffers, opaque handles, fixed-width status codes and a versioned ABI. Never
export template layout. A hosted exporter walks the same declarations to emit
a deterministic catalogue for C, Kotlin, Rust, TypeScript and MyST tools. Test
two clean exports for byte identity and rebuild fixtures against the catalogue.

## Second review amendments

- Count a concrete destination only once even when pattern alternatives
  overlap. Exclude the reserved control namespace from wildcard dispatch.
  Require literal target arguments on get, set and watch. Authorize every
  destination before publishing any transaction.
- Send the first watch value on /grin/snapshot with the same signature as
  update. Mark pre-snapshot updates stale and request a new snapshot if
  ordering is ambiguous. Correlate the new snapshot to a fresh watch ID.
- Never reuse expired IDs in a live session. A bridge allocates its own
  upstream IDs and stores the reverse mapping including downstream session,
  peer and ID. Reject when full. Rotate sessions before exhaustion.
- A rejected send transfers no token. On acceptance the adapter owns the
  token even at zero progress and retains every pending suffix. Forbid caller
  resubmission until the single terminal release on completion or abort.
- Compare defaults and range policy too. Automatic writable binding requires compatible semantics. Incompatible semantics block that binding. Unknown semantic metadata yields
  indeterminate compatibility and requires explicit migration or approval.
