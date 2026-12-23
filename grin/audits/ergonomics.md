<!-- Copyright 2026 Timothy Place -->

# Using GRIN from a controller

**Prefer named permissions and value-free reads. Keep the controller's
contract independent of the device.** A local, statically declared
instrument can derive a typed writer from its own table. The same shortcut
on a remote could make a compatibility check compare the device to itself.

The [six repairs](public-api.md) are part of GRIN. The three designs below
are [compiled client experiments](probes/ergonomics.cpp). They introduce no
new public vocabulary. They leave the packet codec independently usable.

## What changed for a client

| Task | Recommendation | Reason |
|---|---|---|
| Forward a request | Use a single `forward` call on the map. | Capacity and ticket ownership must agree at the same instant. |
| Write one native float | Use `method`. Use `prepared` for raw words. | A numeric cast destroys the original bits. The compiler now catches a mix-up. |
| Publish a declarative interface | Pass the space itself. | The space knows whether all its groups were built successfully. |
| Describe access | Prefer named access flags in the next interface revision. | With three adjacent Boolean arguments, swapping write and observe can silently change a capability. |
| Read or watch a control | Prefer operations that require a value only for a set. Retain generic submission for translators. | A reader should never need to guess whether a dummy zero will mute the synth. |
| Build a local writer from a declaration | Keep the derivation optional and local for now. | It removes a repeated path, but introduces a template index and additional diagnostics. |
| Forward a watch | Keep the route for every snapshot and update. Retire it when the watch ends. | The current `reverse` call defaults to consuming the route. A named lifetime argument would make this easier to review. |

## Three trials

**Access.** Compare the last three arguments of
`leaf("gain", "f", operation::parameter, true, true, true)` with
`control("gain", access::read | access::write | access::observe)`.
The trial checks that a read-and-observe meter has no write capability.
A public version should check combinations for every role and preserve the
dynamic declaration path. A declared capability still needs separate peer
authorization at runtime.

**Intent.** The [conversation](../guide/src/start/conversation.md) submits a
get with `0.F` in the value position. The trial expresses the three calls
as `submit(get())`, `submit(set(0.5F))` and `submit(watch())`. This is a
small adapter for one bound control. The public design should keep deadlines,
destination storage and the returned ticket visible. Both submission and
forwarding need the same intent rules. Avoid adding a second request engine.

**One declaration.** The baseline spells the gain address a second time.
The trial's `fader<voice, 0>` derives a terminated byte array for a method
from a validated, writable float leaf. It shares the path and writable bit
with the local parameter. The unit, range and policy remain explicit.
A positional index still couples the writer to declaration order. Consider
a named leaf handle if a second instrument needs this pattern. A remote
should continue to specify its own expected contract and call `compare`.

This trial exposed a real portability problem. GCC 14.2 with address
instrumentation could reject the redundant null check on a generated
static array during constant evaluation. A pointer supplied as a path
could also cause `sizeof` to measure the pointer. The typed method now
requires an array reference and checks its contents and final NUL directly.
The runtime check on borrowed paths is unchanged. See the
[positive case](../tests/schema.cpp) and [compile-fail tests](../tests/battery.sh).

## Same workload, five builds

Run `sh audits/probes/ergonomics.sh` from the GRIN directory on Linux.
Each program emits a plain half-gain message, a get, a set and a watch
for `/synth/gain`. The [script](probes/ergonomics.sh) compares the complete
wire output with `cmp` and reports GNU `size`. With x86-64 GCC 14.2.0,
C++17, boundary checks, `-Os`, section garbage collection and no LTO,
all five builds produced these results.

| Variant | Wire bytes | Text | Data | BSS |
|---|---:|---:|---:|---:|
| Existing calls | 124 | 4,612 | 656 | 16 |
| Named access | 124 | 4,612 | 656 | 16 |
| Derived writer | 124 | 4,612 | 656 | 16 |
| Intent helpers | 124 | 4,612 | 656 | 16 |
| All three together | 124 | 4,612 | 656 | 16 |

The counts include hosted startup and output. Equal sizes for this sender
do not establish equal compilation time, diagnostic quality, device cost
or readability. The baseline and combined trials also agreed byte for byte
under GCC C++17, 20 and 23 at both check levels, including C++17 ASan/UBSan.

## What the corrections cost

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
