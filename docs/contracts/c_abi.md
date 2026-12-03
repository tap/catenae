# The C ABI {#c_abi_contract}

<!-- Copyright 2026 Timothy Place and the catenae contributors -->

The C ABI is how something that is not C++ runs a chain: the notebooks, through Python's
`ctypes`, and the battery, through a C11 program. It is written once, as a list of rows in
`capi/catenae_manifest.h`, a section of rows for each notebook (PLAN.md section 7.5, D45). The
C header `capi/catenae_c.h` expands the list into declarations and storage sizes, and each
section's file in `capi/` expands it into definitions over the C++ entries it names. Nothing
reads a built object to make it, and the same files build in CMake, waf and the amalgamation.

An entry fixes what a type fixes: the stage or junction, the format, the channel count, the
design types and the capacities. A number is a call: a parameter is a setter, a design that is
a number is a maker, and a design into a table is a design function with the caller's table.

## The rows

| Row | Fixes | Exports |
|---|---|---|
| `X(name, in, in values a frame, out, out values a frame, capacities, share)` | a chain | `_layout`, `_configuration_copy`, `_init`, `_outputs_for`, `_process` |
| `J(name, value, values a frame, capacities)` | a junction | `_layout`, `_configuration_copy`, `_init`, `_push`, `_pull`, `_report` |
| `M(name, maker, (parameters), (arguments))` | a configuration made from numbers | `_<maker>` |
| `D(name, maker, table and scratch capacities, (parameters), (arguments))` | a configuration made into the caller's table | `_<maker>_layout`, `_<maker>` |
| `P(name, parameter, type)` | a parameter set between calls | `_set_<parameter>` |
| `R(name, reader, type, count)` | values read from the entry's state | `_<reader>` |

Every name begins `catenae_c_<name>`. A chain's capacities are its configuration's, state's and
workspace's, each a size and an alignment; a junction's are its configuration's, state's and
report's. Each capacity is this target's size rounded up to whole 64-byte lines, its alignment
16, and a `static_assert` in the definitions holds every target that builds them to it: a state's
size differs between targets, so the capacity is what a C caller declares
(`CATENAE_C_STATE_STORAGE(name, var)` and its siblings) and the layout is what each call is
checked against. `share` names the entry whose workspace this one may use on the same thread.

`catenae_c_manifest()` returns the rows as lines a binding reads (`notebooks/catenae_py.py`
builds its whole interface from them), `catenae_c_build()` the version, the configuration
(the check level and each format's FFT back end, `CATENAE_CONFIGURATION`) and the flush-to-zero setting, and
`catenae_c_entries()` and `catenae_c_functions()` the counts. `catenae_c_set_flush_to_zero(on)`
sets the calling thread's, for a host whose runtime does not.

## The calls

- **A configuration is the caller's storage.** `_configuration_copy` constructs the shipped
  one there, a maker or a design constructs another. Every later call is given it with the
  exact size this target's layout gives: C names carry no inline namespace (PLAN.md section
  3.4), so a header built for another target, level or back end is caught here, at run time.
- **`_init` is reset** (D49), after it checks every size and alignment. A state is at least
  its size and aligned; so is a workspace and a report.
- **`_process`** takes interleaved values, a whole number of frames, and an output at least
  `_outputs_for` frames long, and writes how many values it wrote. **`_push`** and **`_pull`**
  take at most the junction's largest, one thread each (D19).
- **A wrong call is a status, never the handler**, since a notebook kernel must survive it.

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

## The shared target

`catenae_c` is a shared library in CMake only, on a host, for the battery and the notebooks;
waf and the amalgamation build the same sources as objects. It links the static core and the
default handler and exports the manifest's functions and nothing else: a version script on
Linux, an exported-symbol pattern on macOS, `__declspec(dllexport)` on Windows.
`capi/exports.txt` lists them, and changes in the same change as a row.

@req{CAT-CAPI-001} `CATENAE_C_OK` is 0, statuses 1 to 4 are `catenae::status`'s values, and 5
to 9 are the C ABI's own, as the table above gives them.

@req{CAT-CAPI-002} Every entry's sizes and alignments on the target are within its row's
capacities, each capacity whole 64-byte lines.

@req{CAT-CAPI-003} The shared target exports exactly the manifest's functions: five for each
chain, six for each junction, one for each maker, setter and reader, two for each design, and
the five of `catenae_c.cpp`. `catenae_c_functions()` and `catenae_c_entries()` count them, and
`capi/exports.txt` lists them (on Linux the battery reads the library's dynamic symbols,
`capi.TheSharedTargetExportsTheManifest`).

@req{CAT-CAPI-004} `catenae_c_build()` names the version, the configuration and the
flush-to-zero setting the library was built with.

@req{CAT-CAPI-005} Storage that is not the entry's and buffers that cannot be run are statuses:
a configuration not exactly its size, storage smaller than its size, either misaligned or
null, values that are not whole frames, and an output too small.

@req{CAT-CAPI-006} An entry runs its chain: from the same configuration and calls, its output
is the C++ chain's, bit for bit.

@req{CAT-CAPI-007} A maker and a design return the design's status and leave the configuration
as it was; a design is made into the caller's table, which the configuration then views.

@req{CAT-CAPI-008} A junction refuses a push or a pull past its largest with
`CATENAE_C_TOO_LONG`.

## The notebooks

Each guide page whose numbers are measured has a notebook beside it, `notebooks/<page>.ipynb`,
committed executed. It loads the shared target through `notebooks/catenae_py.py`, which reads
`catenae_c_manifest()` and gives each entry a `process`, `make`, `design`, `set` and `read`,
with numpy buffers aligned as the layouts ask. A cell that reproduces a page's number asserts
it. `scripts/notebooks.py check` runs every notebook again against the built library and fails
on an assertion or on any text that differs from what is committed; a figure is compared by a
digest of the arrays it draws, printed beside it. CI runs it on Linux with the Python packages
`notebooks/requirements.txt` pins.
