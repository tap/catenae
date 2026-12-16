<!-- Copyright 2026 Timothy Place -->

# The caller-storage sketch

Throwaway evidence for `docs/design/caller_storage.md`, as `docs/sketches/config-state/` is for the
plan: nothing here is library code, nothing builds on it, and nothing is copied from it unread.
Each number the design document quotes is printed by one of the commands below.

| File | What it is |
|---|---|
| `delay_line_sketch.h` | The delay the design designs, over the library's public headers: `sketch::delay_line<S, Ch, Read>`, its spec in frames and in `S`, its designer, each read a fixed filter of 1, 2 or 4 weights computed once (D1), the line written before it is read (D4), the crossfade of two reads (M7, M11), a third faded in at once against the running blend (M10), a fourth waiting for the third (M15), a time past what is bound clamped (section 3.5). Its reset takes the backing; a chain holds it only over `backing.patch`. |
| `backing.patch` | A prototype of the contract over the library's `include/` and its harness, against `893ec57`: `backing_list` and `backing_at`; the traits reading `backing_value`, publishing `backings`, `has_backing` and `owns_backing`, and refusing a stage with a backing that also has `reset(state&)` or `rests_at_zero`, lacks `backing_size()` or resets from a span of another type; `check::backing_length` (12) and `check::backing_outgrown` (73, named, not yet checked); `backing<Stage>(values)`; the chain's `reset(state&, backing<Stage>(values)...)` and its eight refusals, each printing alone, its trusted `reset_backings` and each member's length checked at the boundary; `steady` and `parallel` carrying their members' backings and `named` carrying its stage's by inheritance; `planar_section` and `oversample` refusing one; the harness's driver giving a stage with a backing one of its own, filled as its state is, and refusing to be copied. |
| `host_check.cpp` | The stage against a model in long double with no ring (each read at its time and fraction, each fade's gains from its count), and a truncated read against `delay<float, 2, 100>` and Hermite at a fraction of 0 against the truncated read, bit for bit. |
| `measure.cpp` | What the stage does: `response` (linear's and Hermite's at a fraction of 0.5, from the weights and measured), `fade` (a crossfade's middle on noise, and on a tone its two times cancel), `nan` (the frames one value that is not a number spoils) and `weights` (the fixed weights against the Horner form). |
| `chain_check.cpp` | The patch through the library's chain, each case bit for bit against the stage called directly: `gain | delay`; a name in a chain of its own chunk; two by name in either order; a longer backing; `steady`; `parallel` by the caller; a named chain inside a chain; a flush. |
| `length_check.cpp` | Its own handler: a backing one value short, an empty one, and the second of two short, each refused at the reset with code 12; every length right with one longer, none. |
| `harness_check.cpp` | The patched harness's generic checks over each read, mono and stereo, a line that every call wraps, and the longest time (GoogleTest from the patched checkout's build). |
| `refusals.cpp`, `refusals.sh` | 16 programs no compiler should accept, and every message the patch prints for each. |
| `delay_main.cpp` | The workloads that are counted, one image a scenario, as the ratchet's are. Its opening comment lists the 15. |
| `count.py` | The key sketch's, its run directory renamed: counts the workloads under QEMU with the ratchet's plugin between the call markers, and reads each image's `.text`. |
| `counts_<key>.json` | What `count.py` wrote on each key. |
| `table.py` | Prints those records as the document's tables, and the workloads that wrote the same bits. |
| `CMakeLists.txt` | Builds the host programs and the workloads against a checkout (`CS_CATENAE_ROOT`), and with `CS_PATCHED` against one with `backing.patch` applied, the programs that need it. |


## The commands

```sh
# The stage over the library as it is: the model, the measurements and the counts.
cmake -S docs/sketches/caller_storage -B build-cs -DCMAKE_BUILD_TYPE=Release -DCS_CATENAE_ROOT=$PWD
cmake --build build-cs -j 4 --target host_check measure
build-cs/host_check
build-cs/measure                       # every section; or name some: response fade nan weights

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
The stage was made a chain's stage after the counts (its base, its latency and tail, `is_stage`);
the M4F was counted again after that change and its record was the same, `.text` included.

The library's battery over `backing.patch`, built from a clean tree with the patch as committed:
2166 tests, 2166 passed, the compile-fail cases and link tests among them. `harness_check`
passes its three tests, and fails all three over a copy of the stage whose reset leaves the
backing as it found it, each check reporting that a state reset over garbage and one reset over
zero write different output: the harness's driver fills the backing as it fills the state.


## What the sketch found

Each is in the design document where it bears, with the number.

1. **A truncated read is the fixed `delay`, bit for bit, at a little more.** The same checksum as
   `delay<float, 2, 4800>` on every key (`table.py`, 5) and 0 values differing over 100 frames
   (`host_check`); 29.5 instructions a stereo frame on the M4F against the fixed delay's 18.2
   (`table.py`, 1): the fixed delay's line is a constant of its type, the backing's a length in the
   state.
2. **The fixed weights cost less than the Horner form on every key** (D1): Hermite at rest is 71.3
   instructions a stereo frame on the M4F in the weights' form and 104.3 in the Horner form, 582.2
   and 1460.6 on the M4 with no FPU, 25.6 and 27.2 packets on Hexagon (`table.py`, 1). The two
   differ by at most 9.537e-07 in `float` (`measure weights`).
3. **The trial's delay costs 4.5 times the sketch's at rest on the M4F, and 17.7 times on
   Hexagon**: 323.2 instructions a stereo frame against 71.3, 452.2 packets against 25.6
   (`table.py`, 1). Each frame of each channel it takes a `floor` of the read's position, wraps
   four indices by two integer remainders each, which Hexagon has no instruction for, evaluates
   the Horner form and runs the loop's DC blocker, though the feedback is 0
   (`trial/taptools/delay_line.h`, `read_hermite` and `tick`).
4. **A third read costs about 1.4 times two.** Hermite on the M4F: 71.3 at rest, 154.5 with two
   reads and 217.4 with three, the worst call 218.6 a frame (`table.py`, 2 and 3). This is the
   cost section 11 of the design says goes to the maintainer.
5. **The reset of a 2-second stereo backing is 240,135 instructions on the M4F and 600,162
   packets on Hexagon**, 1.25 and 3.13 a value (`table.py`, 4): the sketch zeroes a value at a
   time, which Hexagon's compiler does not widen.
6. **A span given by value is a view, and the prototype first refused it.** `backing<Stage>(values)`
   refused every temporary, so that a container made in the call could not leave the state
   viewing freed memory; `backing<H>(span<float>(p, n))` was refused with it. The patch accepts a
   `span` of writable values by value and refuses any other temporary (`length_check`, `refusals.sh`
   case 4).
7. **`oversample` is a chain, so it inherited a chain's carrying of backings.** Its refusal is a
   `static_assert` of its own; without it, a stage with a backing would have passed through it.
8. **`chain(inner)` flattens a chain**, so a backing reaches a stage inside a chain inside a chain
   only where the inner chain is a stage of its own, by a name or a chunk of its own; through
   `named` it does (`chain_check`, nested).
9. **A flush writes the practical tail**: 547 frames for a time of 480 frames, Hermite's 3 and a
   fade of 64, its impulse in the four frames the weights spread it over (`chain_check`, flush).
10. **Each refusal prints one message** (`refusals.sh`: 16 cases, 16 messages).
