<!-- Copyright 2026 Timothy Place -->

# GRIN public API audit

Reviewed the public C++17 surface at `79bbee7515e304e4b6ab5b0f33d1765da67a3f9a`
as a first-time client. An independent AI reviewer exercised the published
headers, read the contracts and existing tests, and wrote a separate
[consumer](probes/observations.cpp). No private GRIN symbols are used.
This is an internal engineering review. It covers a Linux host and selected
examples, with no device timing or general interoperability claim.

**Recommendation.** Teach the portable examples now. Before committing to a
stable public API, resolve the two cases where independently reasonable calls
compose incorrectly. They affect forwarded replies and ordered event insertion.
The other four cases concern raw inputs, validation, numerical precision and
capacity. The dispositions below are recommendations. This report changes no
library behavior.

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

From the directory containing GRIN's own CMakeLists.txt, run

```sh
sh audits/probes/run.sh
```

The script uses a temporary directory and C11 and C++17 compilers. It
includes each C++ header twice as the only include in a fresh translation
unit at both check levels and checks the C header as both C and C++.
All passed. A failed control aborts even in a release build. The six questionable outcomes are
printed observations. Preserving them as required behavior would make a
correction fail the check. This was the output per check level on x86-64
Linux with GCC 14.2.0 at -O2 and NDEBUG.

```text
bridge local=1 reserved=1 sent=2 reversed=0
watch third_id=3 host_busy=1
prepared accepts_float=1 raw_bits=00000000
leaf valid=0 published=1 tag_count=1
wrap accepted=1 result=-1
insertion expected=22 actual=11
slip interior_splits=19 required_bytes=20
```

The observations also reproduced under C++17, 20 and 23 at the boundary
level with Catenae's GCC warnings enabled. The C++17 ASan and UBSan build
reported no diagnostics with leak detection disabled. A separate consumer
using the installed CMake package reproduced the results.

## High priority

### API-1 · Match a forwarded request to the ID actually sent

[remote.h](../include/grin/remote.h) · probe `bridge`

A bridge uses one upstream connection for its own queries and a forwarded
query. After one successful local get, `reply_map::reserve` assigns upstream
ID 1 to downstream ID 87. The upstream `remote::submit` assigns ID 2 to
the actual forwarded get. The session answers it, the remote accepts it,
and `reverse` cannot find the route. The two independent counters each
worked as specified. They had different histories.

**Use now.** Give forwarding its own binding and one owner. Reserve capacity
before forwarding. Compare the actual and reserved tickets before sending.
On a mismatch discard the unsent request and reset the binding with a fresh
generation. Equal starting counters alone cannot account for a failed submit.

**Decision to make.** Specify one owner of upstream IDs. Consider reserving
a slot and then binding the ticket issued by the remote. Require a
cancellation path if encoding fails. Check local and forwarded requests
interleaved, failed submissions, two downstream peers using the same ID,
and replies returned in reverse order. Each successful reply should find
only its original caller.

### API-2 · Insertion can overwrite the input payload

[events.h](../include/grin/events.h) · probe `insertion`

A window contains payload 11 at offset 2 and payload 22 at offset 3.
The caller repeats the second event earlier, passing
`events.pending.entries[1].payload` by reference to `commit`. Shifting the
entries overwrites that location with 11 before the final assignment. The
call succeeds and the sealed plan places 11 at offset 1. This uses a live,
in-bounds reference in a single thread.

**Use now.** Copy a pending payload into a local value before inserting it
again. Give the schedule owned data that is independent of its storage.

**Decision to make.** Preserve the input before any shift or explicitly
require disjoint input. Test head, middle and tail insertion with a source in
the shifted range. Measure the extra copy for large payloads before settling
the contract.

## Medium priority

### API-3 · A floating-point value can silently become a zero word

[prepared.h](../include/grin/prepared.h) · probe `prepared_input`

A prepared writer with tag `'f'` takes a raw unsigned word. C++ can convert
`0.5F` to that word numerically. The writer then succeeds with four zero bytes.
A direct call compiled under GCC with -Wall -Wextra -Werror. Adding
-Wconversion caught the literal. The probe also checks the generic case
through `std::invoke`.

**Use now.** Pass native values to `method<gain_path, float>::write`.
Pass `0x3f000000U` to the prepared writer for this specific binary32 value.
Both controls produced the same correct payload.

**Recommendation.** Consider a distinctly named raw-bit entry point or
a compile-time rejection of floating inputs. Include a negative compile
test for an accidental native argument and preserve exact word round trips.

### API-4 · Taking entries loses declaration validity

[space.h](../include/grin/space.h) · probe `names`

Passing an unterminated two-character tag array containing f and i to `leaf`
correctly produces an incomplete space. Its entries retain one tag, f.
Publishing the raw entries succeeds because the registry sees a valid
single-tag node. It cannot see the original space's completeness flag.
Ordinary string literals include the terminator.

**Use now.** Check `table.valid()` on the whole space before passing its
entries to a registry. For a static table instantiate `declared`.

**Recommendation.** Consider a publication overload accepting the complete
space. Reject incomplete tables without advancing the active generation.
Keep the node-array entry point for independently assembled nodes.

### API-5 · Wrapping can move an in-range value to the lower limit

[adapt.h](../include/grin/adapt.h) · probe `wrap`

Zero is inside the half-open interval from −1 to 1e−20. The call succeeds
and returns −1. In double precision, subtracting −1 from the upper bound
rounds the interval width to 1. Reducing the offset of 1 modulo that width
gives zero. The same input over the symmetric interval from −1 to 1
returns zero as expected.

**Use now.** Pass through values already inside the interval. Exercise the
actual application domain before enabling wrap or fold.

**Recommendation.** Check in-range identity before modular arithmetic.
Test asymmetric bounds, values adjacent to both endpoints and the different
upper endpoint rules for wrap and fold. Document the remaining numerical
domain for out-of-range inputs.

### API-6 · Ending a watch leaves its host slot occupied

[session.h](../include/grin/session.h) · probe `renewal`

With two host slots, start and end two successive watches before the
original deadlines. Both unwatch operations succeed, and polls confirm the
watches have ended. The remote submits ID 3 successfully. The host returns
`busy` because it retains both ended records for replay. This is a capacity
and documentation issue. The probe observed no duplicate execution.

**Use now.** Size the host for retained records through expiry, including
ended watches and ordinary requests. Treat `busy` as an admission failure.
Keep the original bytes when retrying within the deadline.

**Recommendation.** State the retention cost next to unwatch. Test
renewal immediately before and at expiry, including duplicate unwatch.
Any change to retention must preserve request replay behavior.

## What the examples made hard to express

These are design suggestions, separate from the six observed behaviors.

- **One declaration for a control.** In the [voice](../tutorial/voice.h)
  the method, access flags and numerical limits live in related tables.
  A client must pair the rows by index. The [instrument](../tutorial/instrument.cpp)
  also repeats the address when declaring a typed writer and checks it at
  startup. Try deriving the writer and parameter view from one declaration.
  Keep a separate path for a controller that knows only its own contract.
- **Readable permissions.** The three Boolean arguments to `leaf` mean
  read, write and observe, in that order. With two flags set, a transposition
  can change who may edit a control. Try named access flags. Keep the user's
  runtime authorization decision separate from the published capability.
- **Calls that state their intent.** The [query](../tutorial/link.h) passes
  a dummy float for reads and watches. A typed overload could omit that
  argument while keeping `submit` for generic code. Compare the packet bytes,
  compiled size and diagnostics before accepting an additional public name.

Keep the codec usable on its own. None of these experiments should require a
session or an instrument declaration to write [one message](../tutorial/message.cpp).

## Positive controls and packaging

- Both the typed and raw encoders reproduced the binary32 payload for
  one half. The [framing control](../include/grin/framing.h) round-tripped
  a 16-byte packet containing both SLIP escape values at all 19 internal
  cuts of its 20-byte frame. Offering 19 output bytes reported a required
  extent of 20.
- The installed C and C++ targets worked from a separate CMake 3.31.6
  consumer with the optional C boundary enabled. The C test used
  [capi.c](../tests/capi.c). The C++ test used this review's consumer.
  The [isolation script](../tests/breakout.sh) also exercises installed
  consumers and the amalgamated source.
- The [release driver](../tests/release.sh) expects the parent Catenae tree,
  generated configuration and toolchains. At the reviewed revision, native
  Rust test registration in [CMake](../CMakeLists.txt) also required Catenae
  targets. Before extracting the project, separate portable CI from
  integration-only checks and verify the installed consumer in isolation.
