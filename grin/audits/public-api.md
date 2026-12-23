<!-- Copyright 2026 Timothy Place -->

# GRIN public API audit

**All six findings have regression coverage.** Five required code changes.
API-6 defines the cost of retaining an ended watch for duplicate detection.
The [ergonomics review](ergonomics.md) measures the three new C++ interfaces
against the earlier calls and records the costs of the fixes.

An independent AI reviewer exercised the C++17 public headers as a first-time
client at `79bbee75`. The [original report and failures](https://github.com/tap/catenae/blob/605acf87c2135b78a45f26625c3f29e98861df13/grin/audits/public-api.md)
remain available. A second AI reviewer checked the repairs with separate
client code. Both are internal engineering reviews.

## Migrating a client

| Previous use | Current use |
|---|---|
| Reserve a bridge ID and separately submit a packet | Call `reply_map::forward` once with the upstream remote. Keep the successful packet for retries. |
| Pass a float or signed integer to `prepared::write` | Use `method` for a native value. Supply an unsigned 32-bit word to preserve raw bits. Rebuild clients taking the address of the writer. |
| Publish a table by stripping off `.entries` | Pass the whole space to `registry::publish`. The pointer/count overload remains for independent nodes. |
| Supply a pointer as a method's path | Supply a terminated constant byte array. The array extent determines the packet size. |
| Pass three Booleans to `leaf` | Combine `grin::access::read`, `write` and `observe` with `\|`. The Boolean overload remains available. |
| Pass a placeholder value for a read or subscription | Use `grin::get()` or `grin::watch()` with `submit` and `forward`. Only `grin::set(0.5F)` needs a value. The generic overloads remain available. |
| Repeat an address from a local static space | Use `grin::writer_for<voice, 0>` for a writable control at slot 0. Keep a remote's expected contract independent. |

The provisional C++ API has source changes. Wire formats, the C ABI, the
two check levels and approved S4 budgets are unchanged.

## Surface reviewed

The portable distribution has fifteen C++ headers and one optional C
header. The review follows a client from building a packet to handing
an edit to the render thread. The third column distinguishes a runnable
example or an existing test from a new finding.

| Client task | Headers | Evidence |
|---|---|---|
| Own the bytes and validate a packet | [foundation](../include/grin/foundation.h), [literal](../include/grin/literal.h), [osc](../include/grin/osc.h) | [Wire fixture](../tutorial/message.cpp) and [codec tests](../tests/osc.cpp) |
| Encode a fixed method | [prepared](../include/grin/prepared.h), [schema](../include/grin/schema.h) | [Three encoders](../tutorial/packet_cost.cpp), API-3 |
| Declare and match addresses | [space](../include/grin/space.h), [interface](../include/grin/interface.h), [lookup](../include/grin/lookup.h) | [Pattern and literal resolution](../tutorial/routing.cpp), API-4 |
| Interpret control values | [control](../include/grin/control.h), [adapt](../include/grin/adapt.h) | [Units](../tutorial/units.cpp), API-5 |
| Request, respond and subscribe | [remote](../include/grin/remote.h), [session](../include/grin/session.h) | [Retry](../tutorial/replay.cpp), [watch](../tutorial/looking_glass.cpp), API-1 and API-6 |
| Admit and schedule a complete change | [transaction](../include/grin/transaction.h), [events](../include/grin/events.h) | [Two controls](../tutorial/transaction.cpp), [offline render](../tutorial/schedule.cpp), API-2 |
| Resume a partial stream transfer | [framing](../include/grin/framing.h) | [Split escape](../tutorial/framing.cpp) and the positive control below |
| Call from C | [C ABI v1](../capi/grin.h) | [C consumer](../tests/capi.c) and standalone header compilation |

The review checks use through public entry points. It does not exhaust
the state space, establish cross-compiler ABI stability or cover every
adapter, language binding and device driver. The examples use one owner
and a trusted in-memory transport.

## Reproduce

From the GRIN directory, run `sh audits/probes/run.sh` using a C11 compiler,
a C++17 compiler and a POSIX shell. Each C++ header is included twice on its
own at each check level. The C header is checked under C11 and C++17.
The [client](probes/observations.cpp) exits on any failed expectation,
including in a release build. Its output at both check levels was

```text
bridge local=1 sent=2 downstream=87
watch third_id=3 host_busy=1 (retained until tick 20)
prepared accepts_float=0 typed_and_raw=3f000000
leaf valid=0 published=0 raw_published=0
wrap accepted=1 result=0
insertion expected=22 actual=22
slip interior_splits=19 required_bytes=20
```

The script also runs the [periodic conversion oracle](probes/periodic.cpp).
The [release driver](../tests/release.sh) includes this check. For compile
failures, the [battery](../tests/battery.sh) uses the parent warning lists.

## High priority

### API-1 · Route the request that actually went upstream

[Remote and map](../include/grin/remote.h) · [bridge tests](../tests/remote.cpp)

Previously, a local get used ID 1 while the bridge still expected to assign
1 to downstream request 87. The forwarded packet carried ID 2. Its valid
reply could not find its caller.

One serialized remote now owns all upstream IDs for a binding. After
downstream validation and authorization, `forward` checks the binding,
deadline, conflicts and route capacity before calling `submit`. A successful
submission supplies the actual ticket. Recording it cannot fail. The map
remembers the highest forwarded serial to reject a reset owner. This guard
cannot replace the application rule of one owner per binding. Use a new
generation, remote and map on reconnect.

Check the response with `receive` before reversing the validated ticket.
One-shot lookups consume the route. For a watch, pass `false` to `reverse`
for the snapshot and each update. Retire the route on unwatch. The tests
exercise two peers with the same downstream ID, out-of-order replies, a
local query, a short buffer, a full map, a retried write, a watch through
its first update, expiry and disconnect.

### API-2 · Preserve the payload across insertion

[Window](../include/grin/events.h) · [insertion tests](../tests/events.cpp)

Reinserting the second pending value, 22, ahead of 11 used to commit 11.
The argument was a live reference into the range that shifted. After all
admission checks succeed, `commit` now captures the complete entry before
moving any earlier entries. The source slot can change during insertion.

The suite tries each existing source against four insertion positions,
including equal time and source. Rejections preserve the pending plan.
A separate review varied the source slot, offset and priority across 840
insertions. Both the copied payload and the order of the other entries held.

## Medium priority

### API-3 · Require raw words at the prepared boundary

[Prepared writer](../include/grin/prepared.h) · [schema tests](../tests/schema.cpp)

A native `0.5F` previously converted to integer zero before encoding.
The writer now accepts an unsigned 32-bit word for either tag. Its parameter
also enforces this rule through a function pointer. Direct misuse fails
compilation. Numeric casts cannot preserve binary32 bit patterns.
`method<gain_path, float>::write` given `0.5F` and the prepared writer given
`0x3f000000U` produce the same payload. Raw round trips include signed zero,
a NaN payload and the all-ones word.

### API-4 · Preserve declaration validity at publication

[Spaces and registry](../include/grin/space.h) · [publication tests](../tests/space.cpp)

The unterminated array containing f and i once produced a plausible one-tag
node despite the incomplete space. A malformed leaf now returns an empty,
invalid node and an incomplete space. Both publication paths reject it.

The space overload checks completion before passing nodes through the
existing validator. A failed empty group can leave no malformed node to
inspect, so use this overload for declarative input. A complete, empty
space is a valid way to clear a registry. Invalid input preserves the
generation and the read leases already held.

### API-5 · Preserve values inside a periodic domain

[Conversion](../include/grin/adapt.h) · [edge tests](../tests/adapt.cpp)

Wrapping zero in [−1, 10⁻²⁰) previously returned −1 because the computed
width rounded to one. Valid inputs inside the interval now pass through
unchanged, including signed zero. Wrap maps the high endpoint to the low
one. Fold preserves both. Excursions use the crossed edge. Reducing large
values before subtracting the edge preserves phase in cases such as
2⁸⁰ on [1, 4).

An integer remainder oracle at powers of two checked 7,616,700 exact
results including subnormals. A separate million finite binary32 triples
checked range containment and bitwise identity for in-range values in both
modes. Large out-of-range cases still depend on how accurately double
precision represents the interval width. Test the intended domain.

### API-6 · Size the session for replay

[Host](../include/grin/session.h) · [deadline tests](../tests/session.cpp)

**Retain the record.** Unwatch stops notifications immediately. Until the
original deadline, duplicate unwatch succeeds with empty output and a
delayed copy of the watch conflicts. Immediate reuse of the record would
lose this distinction. Neither operation extends the deadline.

Budget for every retained ID, including reads, writes and ended watches.
A session with a watch expiring at 11 and a write expiring at 12 rejects a
replacement at 10 when both slots are occupied. The same request succeeds
at 11. The write still replays once at 11 without advancing the revision.
At 12 the old write has expired. The remote and host have independent
budgets. Retry the original bytes within the remote deadline.

## Scope of the evidence

The [framing control](../include/grin/framing.h) still checks every internal
split of an escaped SLIP frame. [Package isolation](../tests/breakout.sh)
builds C and C++ consumers and all twelve book programs. The full release
driver still requires Catenae, optional SDKs and pinned external references.
See the [acceptance report](../ACCEPTANCE.md) for deployment limits.
