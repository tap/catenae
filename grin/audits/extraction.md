<!-- Copyright 2026 Timothy Place -->

# Can GRIN leave Catenae?

**The library can. The repository still needs work.** The portable code
builds and installs on its own. Catenae's audio tests can consume that
installation through `grin::grin`. Four assumptions about the surrounding
checkout failed when we rehearsed the move. Resolve them and put both
builds under continuous testing before switching ownership.

This is the 23 December 2026 review for O15, O103 and O104. The proposed
destination is [tap/grin-osc](https://github.com/tap/grin-osc). The source
of record remains Catenae's OSC branch. No migration or release has taken
place.

## Proposed ownership

| Destination | Responsibility |
|---|---|
| GRIN | Portable packet, interface, request, event and transport code. CMake, waf, C boundary, amalgamation, examples, book, tests, fuzzing, benchmarks and hardware evidence. Keep hosted adapters, device examples and bindings optional. |
| Catenae | DSP and clock integration, playback and queue tests, the mixed chain and callback probes. Keep the Catenae time and events investigation here. No GRIN dependency for ordinary DSP builds. |
| Both projects | Record the exact revisions exercised together. GRIN maintains its public contracts. Catenae maintains its consumer and pins a tested GRIN revision. Link back to the original design decisions and review history. |

A controller can use the packet codec alone. A device can add a local
space, host or remote without an audio dependency. Keep these choices
inside one GRIN source tree. Two actively edited copies would make even
a small change to an operation or its deadlines hard to review.

## What we verified

All results below are local Linux x86-64 runs with GCC 14.2. The
[acceptance record](../ACCEPTANCE.md) distinguishes earlier hardware
experiments from these tests.

1. Copy the whole GRIN directory to a fresh directory named `grin-osc`
   outside Catenae. Release CMake with the C boundary passed 28/28 tests
   at each check level. An independent project using the installed
   package passed all 13 tutorial checks. Standalone waf passed 26/26
   at audit level. Both Pico host tests passed. The book rendered with
   mdBook and all ten hosted loopback tests passed.
2. Move [integration](../integration/README.md), [the clock test](../tests/catenae.cpp)
   and [playback](../tests/playback.cpp) out of a second disposable copy.
   After the temporary changes below, the audit build passed 28/28 and
   the hosted suite passed 10/10. The temporary repairs are still work
   for the migration.
3. Install GRIN separately. Use its installed CMake target in a new
   [consumer](../integration/installed.sh) with the Catenae files required
   by the three tests at [1a435b15](https://github.com/tap/catenae/commit/1a435b15e575a8ee054d77b625b9f5bdbeb3831e).
   Clock, playback and the mixed chain passed in all four combinations
   of GRIN and Catenae check levels. This exercised the relevant Catenae
   sources and generated configuration. Full parent CI is a separate check.

The first consumer harness put Catenae's floating-point initializer in a
static archive. The linker omitted the unused member and the mixed chain
trapped with Catenae audit enabled. Compiling the initializer directly into
the test, as the [parent target](../integration/CMakeLists.txt) does, fixed
the failure. Keep this requirement with the DSP test.

To reproduce the installed check from Catenae's root, set `generated` to
the absolute include directory containing the configured
`catenae/config.h`. Repeat with each Catenae configuration.

```sh
set -eu
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
for level in OFF ON; do
    cmake -S grin -B "$d/$level" -DCMAKE_BUILD_TYPE=Release \
        -DGRIN_AUDIT="$level" -DGRIN_BUILD_TESTS=OFF -DGRIN_BUILD_TUTORIAL=OFF
    cmake --build "$d/$level" --parallel
    cmake --install "$d/$level" --prefix "$d/install-$level"
    sh grin/integration/installed.sh "$d/install-$level" "$generated"
done
```

## Four assumptions to remove

| What failed in the disposable copy | How to finish the move |
|---|---|
| [The direct runner](../tests/run.sh) could not read the parent warning lists. The battery, component and codec scripts use the same paths. | Give GRIN its own warning settings and check all four scripts from a clean clone. Local copies of the lists and corrected paths restored the direct runner. |
| [The Pico host script](../devices/pico/build.sh) assumed a sibling named `grin`. | Resolve the GRIN root relative to the script and compile from there. With this change the Linux TCP and pseudo-terminal device trace passed. |
| [The hosted benchmark](../bench/hosted.py) imported `grin.hosted` via the parent directory. | Give the benchmark a stable module invocation. Imports from `hosted` worked from the new root. Rerun the full P8 measurement there. |
| The introduction and both scheduling chapters pointed into the removed integration directory. | A small integration page linking to Catenae restored the book check. Retain a stable page, repair outward links in the README, acceptance and embedded notes, and set `GRIN_SOURCE_URL` to the correct revision before rendering. |

## Recommended order

1. **Settle publication terms.** Get maintainer approval for the license
   and provenance under O104 before publishing to a separate public
   repository. Name a release owner. Keep the C++ API provisional and
   version the package, C ABI, wire profile and exported schema separately.
   The current CMake export has no package version file.
2. **Prepare a reversible export.** Pin an OSC commit, filter GRIN history
   in a disposable clone and retain attribution and a mapping to the
   original commits. Review the exported history and file list. Carry the
   current GRIN contracts with the implementation. Preserve historical
   design links at the pinned revision. Apply the four repairs and update
   root-relative commands. Compare the exported tree against the source.
3. **Run GRIN's own CI.** Test a clean clone under an arbitrary directory
   name without Catenae. Cover both check levels, C++17/20/23, standalone
   C and C++ consumers, negative cases, sanitizers, the book, hosted
   adapters and costs. Move Rust testing out of the Catenae-only CMake
   branch. Split [release verification](../tests/release.sh) into portable,
   optional SDK and Catenae jobs. Preserve the approved S4 limits.
4. **Switch one consumer.** Have Catenae CI check out an exact GRIN
   revision separately. Support a supplied checkout or installed package
   for offline development. Replace the parent CMake and waf recursion,
   move the integration tests and transfer the cross-compiler size jobs
   to GRIN. Rerun both projects, including callback probes, before removing
   the embedded copy. Record the known-good pair and the rollback revision.

## What can wait for release

Board qualification, Android SDK and native Rust evidence, live audio
deadlines, embedded budgets and a complete supported-platform matrix can
continue after a source move. Those results still matter for the affected
release claims. The [delivery gates](https://github.com/tap/catenae/blob/1a435b15e575a8ee054d77b625b9f5bdbeb3831e/docs/design/osc/delivery.md)
remain in force. A successful host rehearsal grants no new target ceilings.
