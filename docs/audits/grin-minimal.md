<!-- Copyright 2026 Timothy Place -->

# GRIN independent review of minimum cost and integration

22 December 2026. Independent reviewer working from O68–O106 and the sketches
at `747a9c6`. I tried to remove every component the smallest caller could
avoid. Major findings gate the affected capability. Moderate findings limit
claims or require documentation. The cases below distinguish measurements
from interface thought experiments.

## Smallest competing design

Ship a byte reader, a byte writer and a structural walker. Each takes caller
storage. A declaration produces constant data for a shared interpreter, with
a direct encoder for single known paths. Give the application a complete
packet and a source token. Let it pull resolved values from an iterator or
stage them in caller storage before publication. One writer, one reader and
a table can serve as host, remote or both. Build role conveniences on these
operations without requiring an endpoint object for each send.

Keep clock conversion, routing, application state and transport lifetimes
outside that codec. A transport can be a function returning a count and
status. A framer can be a separate cursor. A hosted exporter can walk the
same table without linking its strings into firmware. Generate the richer
API if it improves usage while passing the same vectors. Require a measured
reason before introducing a runtime registry, scheduler or allocator into
any smaller profile. This alternative still needs full dispatch and real
integration tests to establish parity beyond a single outbound method.

## Independent experiment

From the repository root run

```sh
sh docs/sketches/osc/review-minimal/measure.sh
```

[Measurements](../sketches/osc/review-minimal/measured.txt) compare P0 and
P1 for one /gain packet using a direct GCC-specific control, an inline
temporary descriptor, a named constant and that same constant including
surface.h. Each object runs against a separately compiled harness for 65
inputs, unaligned output, every short capacity, exact fit and guard bytes.
The constant case ignores the varying input. GNU size's first column counts
read-only object bytes here. No final image, compiler cost or Arm timing is
implied. The direct control uses compiler builtin copying for representation
transfer, so differences include compiler knowledge of copying.

## Findings and recommendations

| ID | Severity | Challenge and evidence | Required response |
|---|---|---|---|
| M1 | Major | O87, O91. The freestanding changing encoder occupies 63 bytes manually, 109 with a temporary and 100 with a named descriptor. Both schema versions require external memcpy. The OS-independent path still needs a target implementation. | Measure linked deltas against identical startup and runtime with and without an existing memcpy. Compare equivalent copy primitives. Keep target budgets open. |
| M2 | Moderate | O89, O102. In all four profile and compiler-mode combinations, including surface.h adds zero object bytes to the named encoder. The script checks byte equality. That says nothing about parsing header cost or an instantiated role. | Repeat with compile memory and time, both unused and used features, and separate consumers built against public headers alone. |
| M3 | Moderate | O69, O95. The sketch writer returns bool. Passing a 64-byte buffer to encode 16 bytes leaves the sender to infer length. A caller can accidentally transmit the tail. | Return the exact initialized span or count with explicit status. Test oversized buffers and short asynchronous sends. |
| M4 | Major | O70, O74–76. A stream accepts three prefix bytes and stalls. Retrying the whole frame duplicates bytes. Reusing the payload while the adapter retains it changes the remainder. | Specify consumed byte count, retained ownership and release on completion or cancellation. Split writes at every offset, including would-block and peer close. |
| M5 | Major | O77–83. Two peers can independently choose request 7. A reconnect can reuse a transport address while a delayed acknowledgement is outstanding. A route keyed by request number or address alone is ambiguous. | Scope correlation to peer, session generation and request ID. Preserve reverse mapping across bridges. Reject stale replies and expire retained state with a bounded policy. Never infer authority from discovery. |
| M6 | Major | O78, O81. A bundle resolves to two links. Link A accepts, link B disconnects. Successful local staging cannot undo A. | Reject cross-link atomic requests before publication unless the application provides a stronger transaction protocol. Expose partial outcomes for explicit best-effort routing. |
| M7 | Moderate | O84–85, O101. The same path and type with dB replaced by linear gain passes a signature comparison. A registration reorder changes local indices. | Compare semantic units, range policy, access and defaults in exported descriptions. Test old generated clients against changed schemas. Exclude local indices from wire identity. |
| M8 | Major | O96, O97. The original runner silently skips OscTap without an argument. Its 1024 pairs use correlated inputs. A successful local run cannot establish external parity. | Give reference checks their own mandatory release gate with a pinned revision, visibly report skips, and add independent mixed-type and bundle vectors. |

## Second pass on the revised interface design

I traced [interfaces.md](../design/osc/interfaces.md) through a short send,
a reconnect, a bridge and a metadata-only revision. M3 now specifies exact
extent. M4 covers retained suffixes and release. Test the zero-progress path
with one explicit owner and ensure the caller cannot submit that suffix twice.
M5 binds sessions and expires reverse routes. A further acceptance test must
take request 7 from both A and B into one upstream session, assign distinct
upstream identities, complete them in reverse order and discard a reply
arriving after timeout. Do not recycle an identity while a stale reply
can match it. M6 explicitly rejects cross-link atomic forwarding.

M7 now compares units, origin, access and range. Also exercise a changed
default, a clamp changed to reject and missing metadata against the generated
client. Compatibility remains unproven until these fixtures pass. M1, M2 and
M8 are evidence gates for the build and release studies. Interface prose alone
cannot establish any of them. This review accepts the revised direction for
further experiments and grants no production approval.
