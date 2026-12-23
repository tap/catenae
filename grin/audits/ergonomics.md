<!-- Copyright 2026 Timothy Place -->

# Using GRIN from a controller

**Name the permissions, supply a value only for a set and derive local
writers from the instrument.** All three forms are available in the C++17
headers. The packet codec remains independently usable. The
[migration table](public-api.md) also covers the six earlier findings.

## What to write

| Task | Public call or type | Check |
|---|---|---|
| Publish a meter | `leaf("peak", "f", operation::observation, access::read \| access::observe)` | The meter cannot advertise a write. |
| Read or subscribe | `client.submit(grin::get(), spec, now, until, dest, packet, sent)` or substitute `grin::watch()` | A read has no placeholder value. Both operations still require a deadline, buffer and ticket. |
| Forward a set | `routes.forward(client, down, grin::set(0.5F), spec, now, until, dest, packet, sent)` | A float is required. On success the map records the actual upstream ticket. |
| Send a local preset | `using gain = grin::writer_for<synth::voice, 0>;` | The declaration must be valid and slot 0 must accept writes. |
| Bind to a different device | [Check the panel against the offer](../guide/src/start/looking_glass.md) | A controller that copies the device's contract into its own expectation would accept a change of units. |

### Permissions

Combine `grin::access::read`, `grin::access::write` and
`grin::access::observe` with `|`. A parameter needs a nonempty subset.
An invocation requires write alone. An observation allows read, observe or
both. [Space tests](../tests/space.cpp) check all 256 possible masks for
each role. The Boolean overload delegates to the same implementation.
Publish the whole space for dynamic registration. A peer still needs
authorization from the application.

### Controller and bridge

The [conversation](../guide/src/start/conversation.md) gives the panel
its own parameter. A `grin::request` carries the operation to either
`submit` or `forward`. Ordinary calls to `grin::set` must supply a float.
The tests reject missing, braced, integer, Boolean and double inputs.
Translators can keep passing an intent and a value. Both forms use the
same remote and ticket allocator. [Remote tests](../tests/remote.cpp)
compare direct and forwarded packets, tickets and failure behavior.

Check the outcome before sending, keep the bytes for retries and validate
the reply through the remote. A bridge must keep a watch route for the
snapshot and every update. Pass `false` as the fourth argument of
`reverse` and retire the route when the watch ends.

### Local writer

The [instrument](../guide/src/start/instrument.md) derives a writer for
a zero-based slot of a static space. Reordering two writable floats can
still change which control the slot selects. Keep the alias close to the
declaration and test the intended destination. Units, range and admission
remain separate from the type check.

`writer_for` exposes `path`, `size`, `describe()` and `write`. It shares
the encoder with `method` and checks the native fields against the leaf's
tags. These include int32, float, Boolean, tuples, flat repetitions and
bracketed arrays. An empty signature accepts no fields. Use the general
codec for variable-length values. The [negative tests](../tests/battery.sh)
cover invalid declarations, slot bounds, permission, unsupported tags and
mismatched arguments. Use `method` with an explicit array path when no
local space is needed. Use `prepared` for 32-bit raw words.

## Same workload, five builds

Run `sh audits/probes/ergonomics.sh` from the GRIN directory on Linux.
The [sender](probes/ergonomics.cpp) emits a plain half-gain message, a get,
a set and a watch for `/synth/gain`. The [script](probes/ergonomics.sh)
compares all output with `cmp` and reports GNU `size`. These measurements
use x86-64 GCC 14.2.0, C++17, boundary checks, `-Os`, section garbage
collection and no LTO. Each row uses the current public headers.

| Variant | Wire bytes | Text | Data | BSS |
|---|---:|---:|---:|---:|
| Boolean permissions, explicit method and generic submission | 124 | 4,612 | 656 | 16 |
| Named permissions only | 124 | 4,612 | 656 | 16 |
| Derived writer only | 124 | 4,612 | 656 | 16 |
| Request helpers only | 124 | 4,616 | 656 | 16 |
| All three together | 124 | 4,616 | 656 | 16 |

The request helpers added four linked text bytes in this program, including
hosted startup and output. All five generated identical packets. Baseline
and combined output also agreed under GCC C++17, 20 and 23 at both check
levels, with ASan and UBSan on the C++17 runs.

## Does one writer pull in the whole mixer?

It did in a first implementation. Pointing at a leaf in the original table
kept 15,503 bytes of read-only data in the 128-channel case. The current
writer stores just the selected path and signature as constants.

Run `sh audits/probes/writer_size.sh`. The [link probe](probes/writer_size.cpp)
writes a runtime float to `/channel/1/gain` without otherwise using the
catalogue. At 1, 16 and 128 entries, both the derived writer and an explicit
method linked to 1,191 bytes of `.text` and 143 bytes of `.rodata` each.
These GNU ELF section counts exclude startup, unused sections and external
helper implementations. They measure a different program from the sender
above. A receiver that also uses its catalogue must budget for that storage.
Neither experiment establishes a device ceiling or compile-time cost.

## What the six earlier corrections cost

The following comparison was recorded at `1a435b15`, before the three new
interfaces. Its baseline is `605acf87`.

For a comparison with the previous OSC revision, run these commands at the
Catenae root in a checkout containing the earlier commit. Only the extracted
GRIN tree goes into the temporary directory.

```sh
d=$(mktemp -d)
git archive 605acf87c2135b78a45f26625c3f29e98861df13 grin | tar -x -C "$d"
sh grin/audits/probes/cost.sh "$d/grin"
```

The [driver](probes/cost.sh) builds the [same probe](probes/cost.cpp) with
each set of headers on the host described above. Each row has its own
measurement boundary. Compare across a row.

| Case | Measurement in bytes | Before | After |
|---|---|---:|---:|
| One forwarded get and reverse lookup | GNU size text, hosted executable | 3,542 | 3,526 |
| Commit into a 128-entry window, 4-byte payload | Linked freestanding .text | 201 | 202 |
| Same, 1,024-byte payload | Linked freestanding .text | 288 | 290 |
| Wrap or fold selected at runtime | Sum of .text sections in the object | 281 | 549 |

The bridge still used 80 bytes for two routes and 280 for the three-slot
remote. The insertion probes had no unresolved helpers. GCC's largest
reported static frame was unchanged at 16 and 936 bytes respectively.
These are individual frames on x86-64 with its red zone enabled. They
exclude callees and provide no whole-program stack limit.

The optional periodic adapter grew by 268 code bytes. The additional
logic handles nearby folds and reduces distant excursions before subtracting
the boundary. An identity check alone failed both cases. Both versions
refer to `fmod`, whose implementation is outside the object counts. The
revised path calls it zero times for in-range inputs and up to twice for
large excursions. Keep the conversion on the control side and measure the
application's domain before enabling it on a constrained target.

The [embedded experiment](../embedded/README.md#reproduction) also checks
the raw writer. Its 112 primary ELF and 14 WebAssembly rows reproduced the
stored CSVs exactly. The approved host cursor ceilings remain unchanged.
