<!-- Copyright 2026 Timothy Place -->

# The multiband sketch

Throwaway evidence for the multiband design (band centres, a crossover, a band sum, a holder of N
bands, a band-pass filter bank and a band meter). It is not library code and nothing is copied from
it unread: what the library gets is written again from the design. Every number the design quotes is
printed by a program here, and each part's README gives the command that prints it, run from this
directory.

The sketch is a project of its own that adds a catenae checkout as a subdirectory, as an outside
consumer does (`tests/consumer/`), and is tested with the test support catenae offers
(`cmake/catenae_testing.cmake`). catenae's own build does not see it. It is C++17, with no exception,
no RTTI and no heap, in namespace `sketch`; it may include `catenae/detail/` headers, and each part
says which names it takes from there.

## The parts

| Directory | What it is |
|---|---|
| `include/sketch/`, `src/` | the seam's headers and its one compiled file, which every part builds on |
| `seam/` | the seam's tests, counts and proof: the list of bands and its makers, the section's nodes, the split's section lists ([seam/README.md](seam/README.md)) |
| `model/` | the numerical model the design's responses come from (its own README) |
| `crossover/`, `bank/`, `holder/` | the parts built on the seam, each with a README of its own |
| `patch/` | the size limit's patch over the library and its proof ([holder/README.md](holder/README.md)) |
| `bench/` | the counts, built inside a copy of catenae's own bench and not by `build.sh` ([bench/README.md](bench/README.md)) |
| `audit/` | the checks of the design's audit of 2026-12-25 ([audit/README.md](audit/README.md)). They build against `as_audited/` and are not kept up with the sketch |
| `as_audited/` | what those checks read of the sketch, each file as it was then, never edited; audit/README.md lists them. Commit `18ede9ba` is the last of the library it builds against: its two headers that hold a recursion name `catenae::detail::flush_to_zero_as_stated`, which is `catenae::`'s after it |

A part is a directory with a `CMakeLists.txt`; `patch/`, `model/`, `bench/`, `audit/` and `as_audited/` are none. Nothing else names it: a part is added by adding files
in its own directory, and no file outside it changes.

## Building

`build.sh` configures one tree for a compiler, a check level and a key, builds the parts named and
runs their tests with CTest. The trees are outside the repository, under `SKETCH_BUILD` (by default
`${TMPDIR:-/tmp}/catenae-sketch-multiband`), or the directory `-B` names.

```sh
./build.sh seam                                  # g++, the boundary level, on the host
LEVEL=audit CXX=clang++-18 ./build.sh seam       # another level, another compiler: another tree
./build.sh crossover bank                        # several parts
./build.sh all                                   # the four parts: seam, crossover, bank and holder
KEY=m4f ./build.sh seam                          # a Cortex-M board under qemu-system-arm
./build.sh -h                                    # every setting
```

| Setting | Values | |
|---|---|---|
| `SKETCH_BUILD`, `-B DIR` | a directory | where the trees are |
| `LEVEL` | `boundary` (default), `audit` | catenae's check level; each is a tree of its own |
| `CXX` | `g++` (default), `clang++-18` | the host's compiler |
| `KEY` | `host` (default), `m4-softfp`, `m4f`, `m33`, `m55` | catenae's toolchain file for the board; there is no Hexagon toolchain here |
| `TYPE` | `Release` on the host, `MinSizeRel` on a board | the build type |
| `CATENAE_ROOT` | a checkout | the catenae the sketch builds on: this one, or a copy with a part's patch applied |
| `STRICT=1` | | catenae's own warning sets as errors, in a tree of its own |
| `TESTS=0` | | build and do not run |
| `RECORD=1` | | write to `PART/out/tests-<tree>.txt` the lines the part's tests print that open `[ PART ]`, GoogleTest's summary and, for a board, the bytes of the image |
| `GTEST_SOURCE` | a checkout at `f8d7d77` | GoogleTest, where it cannot be fetched |

The first run of a tree builds catenae (its library, its test support, GoogleTest at catenae's pin),
a minute or so; later runs build what changed. Everything is compiled as catenae's consumers are: C++17 without extensions,
`-fno-exceptions -fno-rtti`, and, for the library `sketch`, the tests and the programs, contraction
off (`catenae::contraction`), so no multiply and add is fused and a number is the same under both
compilers. Every target of the sketch is compiled with `-Wall -Wextra -Wpedantic` as errors;
catenae's stricter sets warn, and are errors under `STRICT=1`.

Only the parts named are configured, with the parts each says it builds on, so a part that is half
written does not stop another's build. A tree remembers the parts it was last configured with, so
two builds at once each take a `SKETCH_BUILD` of their own. `./build.sh -t` prints the tree the
settings name: a part's test image is `<tree>/<part>/sketch_<part>_tests` (the crossover's battery is
two images on a board, which `crossover/boards.sh` records as one), a program
`<tree>/<part>/sketch_<part>_<name>` and a workload `<tree>/icount/<part>/sketch_icount_<name>`.

## Adding a part

Make a directory and give it a `CMakeLists.txt` that calls these and nothing else:

```cmake
sketch_requires(crossover)                      # first, if it builds on another part's sources
sketch_add_sources(design.cpp)                  # compiled into the library `sketch`
sketch_add_tests(holder SOURCES test_holder.cpp)            # sketch_holder_tests; [TIMEOUT s] [EMULATED_TIMEOUT s]
sketch_add_program(holder measure SOURCES measure.cpp RUN)  # sketch_holder_measure; RUN: a host test that passes at 0
sketch_add_workload(holder holder_4_f32 SOURCES workload.cpp DEFINITIONS BANDS=4)   # sketch_icount_holder_4_f32
sketch_add_link_gate(holder probe)              # on an Arm board: sketch_holder_probe links no software double
```

- Headers go in the part's own directory, which is on its targets' include path, or under
  `include/sketch/` with a name of the part's own. Every target links the library `sketch`
  (`include/` and catenae's headers come with it), catenae and catenae's trap handler.
- A test is GoogleTest's, `#include <gtest/gtest.h>`, with `catenae_test/harness.h` and the
  instruments of `catenae::test_support` there to include. A test is named
  `<part>.<suite>.<test>` and labelled `<part>`. A number a README quotes is printed by its test on a
  line that opens `[ <part> ]`, which `RECORD=1` keeps.
- A program prints what it measures and lives in `<tree>/<part>/`.
- What a test or a program prints must print on the boards too, whose C library reads neither `%zu`
  nor `%Lf`: a count is cast to `unsigned long` for `%lu` and a long double to `double`. There long
  double is double, so a reference computed in it is no finer than the value it checks.
- A workload is counted by catenae's ratchet instrument, so it is written as `bench/icount/`'s are:
  it prints `CATENAE_ICOUNT_DONE ok=1 checksum=<16 hex digits>` and defines
  `extern "C" void catenae_host_counted()` around what is counted (`seam/workload.cpp` is one).
- A program the link gate reads prints nothing: the C library's `printf` links software double of its
  own.

Then `./build.sh <part>`.

## Counting

```sh
./count.sh seam                       # the host, under callgrind
PLUGIN=/path/to/insn_count.so ./count.sh seam m4f m33    # boards, under QEMU's counting plugin
```

`count.sh` builds a part's workloads at the boundary level in Release, as the ratchet's are built on
every key, counts them with `scripts/icount.py --report-only`, and writes
`PART/out/icount-KEY.txt` and `.json`. The plugin is `tools/qemu_insn_plugin/insn_count.c`, built as
`.github/workflows/bench.yml` builds it. There is no Hexagon toolchain on this machine, so nothing
here is counted on Hexagon, and no figure for it is estimated.
