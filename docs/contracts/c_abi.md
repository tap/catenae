# The C ABI {#c_abi_contract}

<!-- Copyright 2026 Timothy Place -->

The C ABI is how something that is not C++ runs a chain: the notebooks, through Python's
`ctypes`, and the battery, through a C11 program. It is written once, as a list of rows in
`capi/catenae_manifest.h`, a section of rows for each notebook (PLAN.md section 7.5, D45). The
C header `capi/catenae_c.h` expands the list into declarations and storage sizes, and each
section's file in `capi/` expands it into definitions over the C++ entries it names. Nothing
reads a built object to make it, and the same files build in CMake, waf and the amalgamation.

An entry fixes what a type fixes: the stage or junction, the format, the channel count, the
design types and the capacities. A number is a call: a parameter is a setter, a design that is
a number is a maker, and a design into a table is a design function with the caller's table
(@reqref{CAT-CAPI-007}).

## The rows

| Row | Fixes | Exports |
|---|---|---|
| `X(name, in, in values a frame, out, out values a frame, capacities, share)` | a chain | `_layout`, `_configuration_copy`, `_init`, `_outputs_for`, `_process` |
| `K(name, in, in values a frame, out, out values a frame, capacities, share, (controls), (names))` | a chain whose stage takes a control | `_layout`, `_configuration_copy`, `_init`, `_outputs_for`, `_process` |
| `Y(name, in, in values a frame, out, out values a frame, capacities, share, key, key values a frame, (key and controls), (names))` | a chain whose stage takes a key | `_layout`, `_configuration_copy`, `_init`, `_outputs_for`, `_process` |
| `B(name, in, in values a frame, out, out values a frame, capacities, share, (backings), (names))` | a chain that holds a backing | `_layout`, `_configuration_copy`, `_init`, `_outputs_for`, `_process`, `_backing_sizes` |
| `BK(name, in, in values a frame, out, out values a frame, capacities, share, (backings), (names), (controls), (names))` | a chain that holds a backing and whose stage takes a control | `_layout`, `_configuration_copy`, `_init`, `_outputs_for`, `_process`, `_backing_sizes` |
| `Q(name, in, in values a frame, out, out values a frame, capacities, share, queue capacity, (controls), (names))` | a chain played from a MIDI queue | `_layout`, `_configuration_copy`, `_init`, `_outputs_for`, `_process`, `_feed`, `_push`, `_dropped`, `_late` |
| `J(name, value, values a frame, capacities)` | a junction | `_layout`, `_configuration_copy`, `_init`, `_push`, `_pull`, `_report` |
| `M(name, maker, (parameters), (arguments))` | a configuration made from numbers | `_<maker>` |
| `D(name, maker, table and scratch capacities, (parameters), (arguments))` | a configuration made into the caller's table | `_<maker>_layout`, `_<maker>` |
| `P(name, parameter, type)` | a parameter set between calls | `_set_<parameter>` |
| `R(name, reader, type, count)` | values read from the entry's state | `_<reader>` |
| `E(name, event)` | an event sent to the entry's state between calls | `_<event>` |

Every name begins `catenae_c_<name>`. A chain's capacities are its configuration's, state's and
workspace's, each a size and an alignment; a junction's are its configuration's, state's and
report's. Each capacity is this target's size rounded up to whole 64-byte lines, its alignment
16, and a `static_assert` in the definitions holds every target that builds them to it
(@reqref{CAT-CAPI-002}): a state's size differs between targets, so the capacity is what a C
caller declares (`CATENAE_C_STATE_STORAGE(name, var)` and its siblings) and the layout is what
each call is checked against. `share` names the entry whose workspace this one may use on the
same thread.

`catenae_c_manifest()` returns the rows as lines a binding reads (`notebooks/catenae_py.py`
builds its whole interface from them), `catenae_c_build()` the version, the configuration
(the check level and each format's FFT back end, `CATENAE_CONFIGURATION`) and the flush-to-zero
setting (@reqref{CAT-CAPI-004}), and `catenae_c_entries()` and `catenae_c_functions()` the
counts. `catenae_c_set_flush_to_zero(on)` sets the calling thread's, for a host whose runtime
does not.

## The calls

- **A configuration is the caller's storage.** `_configuration_copy` constructs the shipped
  one there, a maker or a design constructs another. Every later call is given it with the
  exact size this target's layout gives: C names carry no inline namespace (PLAN.md section
  3.4), so a header built for another target, level or back end is caught here, at run time.
- **`_init` is reset** (D49), after it checks every size and alignment. A state is at least
  its size and aligned; so is a workspace and a report.
- **`_process`** takes interleaved values, a whole number of frames, and an output at least
  `_outputs_for` frames long, and writes how many values it wrote, the C++ chain's output bit
  for bit (@reqref{CAT-CAPI-006}). A `K` row's `_process` takes each control after `written`,
  a pointer and its count, one value a frame: a count that is not the call's frames is
  `CATENAE_C_CONTROL_LENGTH`, checked before the output's room. Which stage takes it, and in
  which unit, is the definitions file's, not the row's, so `catenae_c_manifest()` describes the
  row as `controlled <name> <in> <values> <out> <values> (<controls>)`. A `Y` row's `_process`
  takes the key after `written`, a pointer to its values interleaved and their count, then each
  control as a `K` row's does: a count that is not the call's frames times the key's values a
  frame is `CATENAE_C_KEY_LENGTH`, checked before the controls and the output's room. The stage
  the key enters is the definitions file's, and `catenae_c_manifest()` describes the row as
  `keyed <name> <in> <values> <out> <values> <key> <values> (<key and controls>)`; the header
  gives its key's values a frame as `catenae_c_<name>_key_values_per_frame`. A `B` row's `_init` takes each
  backing after the state, a pointer and its count of values, in the order of the chain's
  backings: one shorter than its configuration's size is `CATENAE_C_BACKING_LENGTH`, a null
  pointer with values `CATENAE_C_NULL`, and the line is the caller's until the next `_init`.
  `_backing_sizes` writes each size for a configuration, so a caller allocates after it makes
  one; `catenae_c_manifest()` describes the row as `backed <name> <in> <values> <out> <values>
  (<backings>)`. A `BK` row's `_init` and `_backing_sizes` are a `B` row's and its `_process` a
  `K` row's, each control checked as a `K` row checks it (@reqref{CAT-CAPI-010}), and
  `catenae_c_manifest()` describes it as `backed_controlled <name> <in> <values> <out> <values>
  (<backings>) (<controls>)`. **`_push`** and **`_pull`** take at most the junction's largest,
  one thread each (D19, @reqref{CAT-CAPI-008}).
- **A `Q` row** is a chain played from a MIDI queue (@reqref{CAT-CAPI-011}), which
  `catenae_c_manifest()` describes as
  `played <name> <in> <values> <out> <values> <queue capacity> (<controls>)`. Its state holds
  the frame clock, the queue, the parser's and the translation's states and a count of packets
  applied late beside the chain's.
  - `_init` takes the clock's spec after the state (ticks' numerator and denominator, latency
    in frames). A spec `from_spec()` refuses is that status, returned before anything is reset:
    the row is as it was. Otherwise the row is reset whole: the chain's state, the queue
    emptied, the parser and the translation at rest, both counts 0, and the clock made from the
    spec, no buffer yet published. A row is given its `_init`, and `CATENAE_C_OK` by it, before
    any other of its calls: nothing is promised of a row that was not, and no status names the
    mistake.
  - `_feed` takes MIDI 1.0's bytes, parsed as the first group's, and `_push` a packet of four
    words; each packet is translated where it is MIDI 1.0's channel voice (type 2), stamped at
    the counter's reading given and pushed. The row holds one translation, whose state is one
    group's (AOU-025), so the MIDI 1.0 packets given to `_push` are of one group, the group
    `_feed` parses as: a controller of another group would complete an RPN the first selected.
    `_push` returns `CATENAE_C_OK` whether or not it queued a packet: the translation holds a
    bank select and the parts of an RPN or NRPN until the message they belong to is whole, and
    a packet of type 2 that is no channel voice message returns 0 and is queued nowhere. Null
    bytes with a count and null words are `CATENAE_C_NULL`.
  - `_process` is `play`: after `written` the counter's reading, a `catenae_c_handler` and its
    user pointer, then each control as a `K` row's. The handler is called with each due
    packet's words at its frame within the call, and may set a parameter through the section's
    setters and write a control's values from its frame on: the call reads each control as the
    chain reaches it, not as it enters. The words are the packet's place in the queue, which is
    the producer's again once the handler returns: they stand until then, and a handler that
    keeps a packet copies its four words. The checks are a `K` row's in a `K` row's order, a
    null handler `CATENAE_C_NULL` with the null buffers, and last a call longer than the
    clock's latency, `CATENAE_C_CALL_ABOVE_LATENCY`; a call that is refused publishes no buffer
    and takes no packet.
  - `_dropped` reads the packets the queue had no room for since `_init`, and `_late` those
    applied after their frame had passed; a null count is `CATENAE_C_NULL`. `_late` moves when
    `_process` returns, so read inside the handler it does not yet count the packets the call
    in progress applies late.
  - The threads are the header's. `_init` runs while no other call of the row does.
    `_process`, `_outputs_for` and `_late` are the audio thread's, and so are the section's
    setters, between two calls of `_process` or inside the handler; `_late` is a plain count
    that `_process` writes. One thread is the producer of `_feed` and `_push`. `_dropped` is
    safe from either thread.
- **An `E` row's `_<event>`** takes the configuration and the state, checked as `_init`'s are,
  and calls the entry's event on the state, as its stage's event is called between calls: it
  acts from the next frame the stage runs, and the entry's output after it is the C++ chain's
  after the same event, bit for bit (@reqref{CAT-CAPI-012}). Which stage it reaches is the
  definitions file's; `catenae_c_manifest()` describes the row as `event <name> <event>`.
- **A wrong size or pointer is a status, and at the boundary level never the handler**, since
  a notebook kernel must survive it (@reqref{CAT-CAPI-005}). A library built at the audit level
  makes its own audit checks behind the statuses, for every kind of row, and a call that fails
  one reaches the check handler. Among them: a control or a key that lies over the call's
  output; a backing that lies over the call's buffers or, at `_init`, over the row's state; a
  state that was never initialised; a configuration whose backing's size changed since `_init`;
  and a call of a row that holds a recursive stage on a thread whose flush-to-zero is not the
  build's (`catenae_c_set_flush_to_zero`). No status names these: a C caller keeps its buffers
  and its backings apart, its state initialised and each thread's flush-to-zero as the build
  states it. The statuses are these (@reqref{CAT-CAPI-001}).

| Status | Value | Meaning |
|---|--:|---|
| `CATENAE_C_OK` | 0 | done |
| `CATENAE_C_INVALID_ARGUMENT` | 1 | `catenae::status::invalid_argument`: no design can be made from the argument |
| `CATENAE_C_OUT_OF_RANGE` | 2 | `catenae::status::out_of_range`: outside the range the design supports |
| `CATENAE_C_UNSUPPORTED` | 3 | `catenae::status::unsupported`: not in this build or format |
| `CATENAE_C_WRONG_SIZE` | 4 | `catenae::status::size_mismatch`: a size that is not the entry's here |
| `CATENAE_C_MISALIGNED` | 5 | storage not aligned as the entry needs |
| `CATENAE_C_NOT_WHOLE_FRAMES` | 6 | values that are not a whole number of frames |
| `CATENAE_C_OUTPUT_TOO_SMALL` | 7 | an output that cannot hold what the call writes |
| `CATENAE_C_NULL` | 8 | a null pointer where values or storage are needed |
| `CATENAE_C_TOO_LONG` | 9 | a push or pull past the junction's largest |
| `CATENAE_C_CONTROL_LENGTH` | 10 | a control whose count is not the call's frames |
| `CATENAE_C_KEY_LENGTH` | 11 | a key whose count is not the call's frames times its values a frame |
| `CATENAE_C_BACKING_LENGTH` | 12 | a backing shorter than its configuration's backing size |
| `CATENAE_C_CALL_ABOVE_LATENCY` | 13 | a played call longer than its frame clock's latency |

## The shared target

`catenae_c` is a shared library in CMake only, on a host, for the battery and the notebooks;
waf and the amalgamation build the same sources as objects. It links the static core and the
default handler and exports the manifest's functions and nothing else: a version script on
Linux, an exported-symbol pattern on macOS, `__declspec(dllexport)` on Windows.
`capi/exports.txt` lists them, and changes in the same change as a row (@reqref{CAT-CAPI-003}).

The header and the definitions paste each name under a prefix, `catenae_c_` for catenae's:
`capi/catenae_c_abi.h` holds what every such header needs and `capi/catenae_c_entries.h` expands a
manifest under the prefix it is given. That is how the consumer's project, `tests/consumer/`, makes a
shared target of its own from a manifest of its own, run from C and through the notebooks' bridge. It
is catenae's workshop and promised to no one: the promises above are catenae's rows', and an `E`
row's, of which catenae's own manifest has none, pinned on the consumer's `delayed`.

The C ABI's requirements, @reqref{CAT-CAPI-001} to @reqref{CAT-CAPI-012}, are in
`requirements/c_abi.sdoc`; `tests/capi/` pins them, and the consumer's `tests/test_capi.cpp` the
event's.

## The notebooks

Each guide page whose numbers are measured has a notebook beside it, `notebooks/<page>.ipynb`,
committed executed. It loads the shared target through `notebooks/catenae_py.py`, which reads
`catenae_c_manifest()` and gives each entry a `process`, `make`, `design`, `set` and `read`, with
numpy buffers aligned as the layouts ask. A `Q` row is bound by `lib.play` alone, and `lib.chain`
refuses one and names `lib.play`; each call names its counter's reading, a spec or a reading that is
not a 32-bit unsigned word is refused before the C call, and what a Python handler raises is kept,
the first of a call, and raised when the C call has returned. A cell that reproduces a page's number
asserts it. `scripts/notebooks.py check` runs every notebook again against the built library and
fails on an assertion or on any text that differs from what is committed. A figure is compared by a
digest of the arrays it draws, kept in its output's metadata, and a figure the guide places by its
SVG, `guide/src/figures/<notebook>/<name>.svg`, byte for byte. The figures are drawn in Inter, whose
text's extents set their layout, and the check refuses to run without it. CI runs it on Linux with
the Python packages `notebooks/requirements.txt` pins and Ubuntu's `fonts-inter`.
