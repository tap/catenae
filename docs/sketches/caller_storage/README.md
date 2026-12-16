<!-- Copyright 2026 Timothy Place -->

# The caller-storage sketch

Throwaway evidence for `docs/design/caller_storage.md`, as `docs/sketches/config-state/` is for the
plan: nothing here is library code, nothing builds on it, and nothing is copied from it unread.
Each number the design document quotes is printed by one of the commands below.

| File | What it is |
|---|---|
| `delay_line_sketch.h` | The delay the design designs, over the library's public headers: `sketch::delay_line<S, Ch, Read>`, its spec in frames and in `S`, its designer, each read a fixed filter of 1, 2 or 4 weights computed once (D1), the line written before it is read (D4), the crossfade of two reads in the form `a + g(b - a)`, exactly `b` on its last frame (M7, M11, M24), a third faded in at once against the running blend (M10), a fourth waiting for the third and taken on the frame it ends (M15), a time past what is bound clamped (section 3.5), the latency's deviation from the group delay at nine points to half of Nyquist (M25), the practical tail the exact one (M19), and `backing_size()` saturating at `SIZE_MAX` (D5). Under `CS_HORNER_READ` Hermite's read is the Horner form, for one workload. Its reset takes the backing; a chain holds it only over `backing.patch`. |
| `backing.patch` | A prototype of the contract over the library's `include/` and its harness, against `893ec57`: `backing_list` and `backing_at`; the traits reading `backing_value`, publishing `backings`, `has_backing` and `owns_backing`, and refusing a stage with a backing that also has `reset(state&)` or `rests_at_zero`, lacks `backing_size()` or resets from a span of another type; `check::backing_length` (12) and `check::backing_changed` (73); `backing<Stage>(values)`; the chain's `reset(state&, backing<Stage>(values)...)` and its refusals, each printing alone, its trusted `reset_backings`, which asserts every backing given, and each member's length checked at the boundary; at the audit level, the chain's state recording each backing's size at reset and every call comparing it (M18); `backing_sizes()` on the chain, `steady` and `parallel` (M22), and `named` carrying its stage's by inheritance; `planar_section`, `oversample`, `agc`'s weighting, a detector's filter, `feeding`, `fed_by` and a generator refusing one (M12, M21); the harness's driver allocating a backing for each entry of `backing_sizes()`, filled as its state is, and driving a stage or a holder. |
| `host_check.cpp` | The stage against a model in long double with no ring (each read at its time and fraction, each fade's gains from its count in M24's form, a waiting design taken where the third fade ends), a truncated read against `delay<float, 2, 100>` and Hermite at a fraction of 0 against the truncated read, bit for bit; each read under two splits of the caller's calls, bit for bit (finding 4); and a constant through 600 calls of fades (M24). |
| `measure.cpp` | What the stage does: `response` (linear's and Hermite's at a fraction of 0.5, from the weights and measured), `fade` (a crossfade's middle on noise against its expectation, and on a tone in antiphase against the law `|1 - 2g|`), `nan` (the frames one value that is not a number spoils, at rest and in two and three reads), `weights` (the weights' form against the Horner form, and each against the read in long double), `deviation` (the designer's deviation against a grid of 4096 points to half and to 0.9 of Nyquist) and `overshoot` (the largest sum of a read's weights' magnitudes). |
| `chain_check.cpp` | The patch through the library's chain, each case bit for bit against the stage called directly: `gain | delay`; a name in a chain of its own chunk; two by name in either order; a longer backing; `steady`; `parallel` by the caller; a named chain inside a chain; a flush; and `backing_sizes()` through a name and `steady`. |
| `length_check.cpp` | Its own handler: a backing one value short, an empty one, and the second of two short, each refused at the reset with code 12; every length right with one longer, none. |
| `audit_check.cpp` | Its own handler, in a build at the audit level: a design whose longest is longer or smaller than the one bound, the second of two inside `steady`, and a smaller one before a flush, each refused at the next call with code 73; a new time at the same longest, none. |
| `wrap_check.cpp` | On a 32-bit target, a longest whose backing passes `std::size_t`: `backing_size()` is `SIZE_MAX` and the chain's check refuses a backing (finding 1). Built for the M33 by `audit/wrap_m33.sh`. |
| `harness_check.cpp` | The patched harness's generic checks over each read, mono and stereo, a line that every call wraps, the longest time, and four holders of the delay: `gain` and the delay in a chain, `steady`, and `parallel` of two named delays (GoogleTest from the patched checkout's build). |
| `refusals.cpp`, `refusals.sh` | 24 programs no compiler should accept, and every message the patch prints for each, with the count of every error the compiler prints. |
| `delay_main.cpp` | The workloads that are counted, one image a scenario, as the ratchet's are. Its opening comment lists the 15. |
| `count.py` | The key sketch's, its run directory renamed: counts the workloads under QEMU with the ratchet's plugin between the call markers, and reads each image's `.text`. |
| `counts_<key>.json` | What `count.py` wrote on each key. |
| `table.py` | Prints those records as the document's tables, and the workloads that wrote the same bits. |
| `CMakeLists.txt` | Builds the host programs and the workloads against a checkout (`CS_CATENAE_ROOT`), and with `CS_PATCHED` against one with `backing.patch` applied, the programs that need it, `audit_check` where the checkout is configured at the audit level. |
| `audit/` | The audit's (`docs/audits/2026-12-16-caller-storage-design.md`): the lead's program `lead_stage.cpp`, over `delay_line_sketch_as_audited.h`, the stage as it was audited, and `wrap_m33.sh`, which builds it, or `wrap_check.cpp`, for the M33. |


## The commands

```sh
# The stage over the library as it is: the model, the measurements and the counts.
cmake -S docs/sketches/caller_storage -B build-cs -DCMAKE_BUILD_TYPE=Release -DCS_CATENAE_ROOT=$PWD
cmake --build build-cs -j 4 --target host_check measure
build-cs/host_check
build-cs/measure                       # every section; or name some: response fade nan weights deviation overshoot

# The contract's prototype, and the library's own battery over it.
git worktree add --detach /tmp/csproto 893ec57
git -C /tmp/csproto apply $PWD/docs/sketches/caller_storage/backing.patch
cmake -S /tmp/csproto -B /tmp/csproto/build -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/csproto/build -j 4 && ctest --test-dir /tmp/csproto/build -j 4

G=/tmp/csproto/build
cmake -S docs/sketches/caller_storage -B build-csp -DCMAKE_BUILD_TYPE=Release -DCS_CATENAE_ROOT=/tmp/csproto \
      -DCS_PATCHED=ON -DCS_GTEST_INCLUDE=$G/_deps/googletest-src/googletest/include \
      "-DCS_GTEST_LIBRARIES=$G/lib/libgtest_main.a;$G/lib/libgtest.a"
cmake --build build-csp -j 4
build-csp/chain_check
build-csp/harness_check
build-csp/length_check short           # and empty, second, right
docs/sketches/caller_storage/refusals.sh /tmp/csproto build-csp
CXX=clang++ docs/sketches/caller_storage/refusals.sh /tmp/csproto build-csp

# The audit level's record, over the same checkout configured at the audit level.
cmake -S docs/sketches/caller_storage -B build-csp-audit -DCMAKE_BUILD_TYPE=Release \
      -DCS_CATENAE_ROOT=/tmp/csproto -DCS_PATCHED=ON -DCATENAE_CHECKS=audit
cmake --build build-csp-audit -j 4 --target audit_check
build-csp-audit/audit_check longer     # and same, smaller, inner, flush

# The size that wraps, on the M33 (its build below), semihosted under qemu-arm.
docs/sketches/caller_storage/audit/wrap_m33.sh build-cs-m33 /tmp/wrap_check.elf \
      docs/sketches/caller_storage/wrap_check.cpp

# The plugin, as bench.yml builds it (its QEMU_PLUGIN_HEADER_URL fetched to /tmp and checked):
gcc -shared -fPIC $(pkg-config --cflags glib-2.0) -I/tmp -o /tmp/libinsncount.so tools/qemu_insn_plugin/insn_count.c

# One key (m4f here), then its counts:
cmake -S docs/sketches/caller_storage -B build-cs-m4f -DCMAKE_BUILD_TYPE=Release -DCS_CATENAE_ROOT=$PWD \
      -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/arm-cortex-m4-mps2.cmake -DCATENAE_M4_FPU=ON
cmake --build build-cs-m4f -j 4
python3 docs/sketches/caller_storage/count.py m4f build-cs-m4f /tmp/libinsncount.so \
        docs/sketches/caller_storage/counts_m4f.json

python3 docs/sketches/caller_storage/table.py
```

The other keys take `-DCATENAE_M4_FPU=OFF` (`m4-softfp`), `cmake/arm-cortex-m33-mps2.cmake`
(`m33`), `cmake/arm-cortex-m55-mps3.cmake` (`m55`) and `cmake/hexagon-linux-musl.cmake`
(`hexagon`, with `HEXAGON_TOOLCHAIN_ROOT` set as `scripts/fetch_hexagon_toolchain.sh` leaves it
and a `qemu-hexagon` built with plugins on `PATH`). Every build is `Release`, as the ratchet's
workloads are, and every program is built with contraction off. The workloads build against the
library as it is: they call the stage directly and need no patch. `trial_delay` needs the trial's
headers, which the checkout holds under `trial/`.


## Where it was run

On 2026-12-16, in one container: `arm-none-eabi-gcc` 13.2.1 and `qemu-system-arm` 8.2.2 from
Ubuntu 24.04, CodeLinaro's clang 22.1.8 for Hexagon with Ubuntu's `libc++1` beside it and a
`qemu-hexagon` 8.2.2 built from QEMU's source with plugins, the host's programs by GCC 13.3 on
x86-64, CMake 3.28.3. The counts are instructions (packets on Hexagon) between
`tools/probe/call_marker.h`'s markers, the mean over 200 calls of 64 frames, and the worst call.
The counts were made again after the audit's revision (M15 taken on its frame, M24's form, and
workload 12 the stage's own read in the Horner form), from builds of the revised sketch, with every
checksum the same on every key.

The library's battery over `backing.patch`, built with the patch as committed: 2166 tests, 2166
passed, the compile-fail cases and link tests among them (`ctest --test-dir /tmp/csproto/build
-j 4`). `harness_check` passes its four tests, the holders' among them.


## What the sketch found

Each is in the design document where it bears, with the number.

1. **A truncated read is the fixed `delay`, bit for bit, at a little more.** The same checksum as
   `delay<float, 2, 4800>` on every key (`table.py`, 5), and 0 values differing at a time of 100
   frames, compared over 5,800 frames (`host_check`); 31.8 instructions a stereo frame on the M4F
   against the fixed delay's 18.2, 2.4 times on Hexagon (`table.py`, 1). With the line made a
   constant length the Arm keys do not move (the audit's finding 37): the cost is the two indices,
   each with its own wrap, where the fixed delay has one slot.
2. **The fixed weights cost less than the Horner form on every key, and are the more accurate**
   (D1): the stage's Hermite at rest is 70.8 instructions a stereo frame on the M4F in the
   weights' form and 92.2 with its read in the Horner form, 584.7 and 1452.3 on the M4 with no
   FPU, 25.7 and 35.8 packets on Hexagon (`table.py`, 1). Against the read in long double the
   weights' form errs by at most 4.264e-07 and the Horner form by 8.630e-07 (`measure weights`).
3. **The trial's delay costs 4.6 times the sketch's at rest on the M4F, and 17.6 times on
   Hexagon**: 323.2 instructions a stereo frame against 70.8, 452.2 packets against 25.7
   (`table.py`, 1). Each frame of each channel it takes a `floor` of the read's position, wraps
   four indices by two integer remainders each, evaluates the Horner form, runs the loop's DC
   blocker though the feedback is 0, ticks three ramps and converts its time from milliseconds to
   frames (`trial/taptools/delay_line.h`, `read_hermite` and `tick`). On Hexagon most of it is
   the mix's branch, whose `cosf` and `sinf` Clang hoists and calls every frame, with the
   sysroot's libm compiled without optimization (the audit's finding 10).
4. **A third read costs more than two, by a ratio that differs by read and key.** Hermite on the
   M4F: 70.8 at rest, 146.0 with two reads and 211.0 with three, 1.45 times, the worst call 212.1
   a frame; on Hexagon 1.86 times; linear's 1.55 on the M4F (`table.py`, 2 and 3). This is the
   cost section 11 of the design says goes to the maintainer.
5. **The reset of a 2-second stereo backing is 240,137 instructions on the M4F and 600,171
   packets on Hexagon**, 1.25 and 3.13 a value (`table.py`, 4). Both compilers make the stage's
   loop one `memset`; Hexagon's figure is the sysroot's `memset`, compiled without optimization.
6. **A span given by value is a view, and the prototype first refused it.** `backing<Stage>(values)`
   refused every temporary, so that a container made in the call could not leave the state
   viewing freed memory; `backing<H>(span<float>(p, n))` was refused with it. The patch accepts a
   `catenae::span` of writable values by value and refuses any other temporary (`length_check`,
   `refusals.sh` case 4).
7. **`oversample` is a chain, so it inherited a chain's carrying of backings.** Its refusal is a
   `static_assert` of its own; without it, a stage with a backing would have passed through it.
8. **`chain(inner)` flattens a chain**, so a backing reaches a stage inside a chain inside a chain
   only where the inner chain is a stage of its own, by a name or a chunk of its own; through
   `named` it does (`chain_check`, nested).
9. **A flush writes the exact tail**: 1003 frames for a longest of 1000 and Hermite's 3, its
   impulse in the four frames the weights spread it over (`chain_check`, flush).
10. **Each refusal prints one error on GCC** (`refusals.sh`: 24 cases, 20 messages); Clang prints
    the same messages, and after a stage written wrongly or `oversample`'s refusal one or two
    errors of the library's existing cascade.
11. **The trusted reset could bind nothing, and the traits' reset printed twice.** The patch now
    asserts every backing given in `reset_member` (case 24), and the traits' reset guards its call
    by the same condition as its assertion (case 15).
