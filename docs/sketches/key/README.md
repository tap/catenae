<!-- Copyright 2026 Timothy Place -->

# The key sketch

Throwaway evidence for `docs/design/key.md`, as `docs/sketches/config-state/` is for the plan:
nothing here is library code, nothing builds on it, and nothing is copied from it unread. Each
number the design document quotes is printed by one of the commands below.

| File | What it is |
|---|---|
| `key.patch` | A prototype of the key's port over the library's `include/` and its battery's harness, against `da12f07`: `key_port<S, Ch>` in `port.h`, `check::key_length` (code 11), the key as the first entry of a stage's published list, `has_key` for the key and `has_controls` for a control besides it (K32), the traits' three refusals of a key and their shared refusals in words that name it, `key<Stage>(values)`, the chain's length check, its fixed block and its slicing a key by its channels, every refusal of a call printed in a key's words, `steady`'s slicing, the refusals of `parallel`, `planar_section`, `agc`'s weighting, `feeding`, `fed_by` and a generator, the compile-fail cases' expectations in the new words, and the generic harness's driver and held comparison (a key's values a frame, a key silent when held). |
| `key_sketch.h` | The keyed stages over the library's kernel and the patch: `sketch::compressor<S, Ch, Detect, Block>` and `sketch::expander<S, Ch, Detect, Block>`, `Detect` one of `detect::input<>`, `detect::input<F>`, `detect::key<K>` and `detect::key<K, F>`; and `sketch::agc<S, Ch, Detect>` keyed without a filter, its design `agc_design<S, K>`. A filter reads the detected signal and writes the workspace in `float`, `double` and Q4.27, and runs in place over a Q4.27 copy in q15 and q31 (K28); it is refused unless it is frame-synchronous of ratio 1 over the detected signal's port, takes no key and no control, is in place where it must be, and `Block` is at least 1. A stage over a filter publishes `holds_view` and `is_chain` as the filter does (K35). The expander writes its input where it is open and at rest (K34). A keyed stage's `run_held` reads its key as silence. |
| `host_check.cpp` | The sketch's stages against the library's in all five formats, bit for bit: unkeyed, keyed by their own input, a mono key of each frame's sample of larger magnitude over a programme that reaches the most negative word, an open expander at rest, a filter that changes nothing (in place, and in `float` and Q4.27 one that is not). |
| `chain_check.cpp` | The patch through the library's chain: a key behind a gain by the stage's type, a mono key by a name in a chain of its own block, a key carried by `steady`, a flush, and a stage with a key and a control, given in either order. |
| `length_check.cpp` | Its own handler: a key one value short, and a stereo key given one value a frame, each refused at the chain's entry with code 11, ahead of the output's room. |
| `harness_check.cpp` | The patched harness's generic checks over the keyed stages, mono and stereo keys, a filter in place and not, q15 (GoogleTest from the patched checkout's build). |
| `refusals.cpp`, `refusals.sh` | 24 programs no compiler should accept, and every message the patch prints for each. |
| `measure.cpp` | What the keyed stages do: `duck`, `deess`, `fir`, `silent`, `late`, `flush`, `copy` and `headroom`. |
| `key_main.cpp` | The workloads that are counted, one image a scenario, as the ratchet's are, each key drawn from the input. Its opening comment lists the 28. |
| `count.py` | The oscillator sketch's, its run directory renamed: counts the workloads under QEMU with the ratchet's plugin between the call markers, and reads each image's `.text`. |
| `counts_<key>.json` | What `count.py` wrote on each key. |
| `table.py` | Prints those records as the document's tables, and the workloads that wrote the same bits. |
| `CMakeLists.txt` | Builds the host programs and the workloads against a checkout with `key.patch` applied. |
| `audit/` | The lead's checks for the audit of 2026-12-11 (`docs/audits/2026-12-11-key-design.md`), over the sketch as it was audited: `lead_stage.cpp`, `refusal_counts.sh`, and `expander_main.cpp` with its `CMakeLists.txt`, each keyed stage against its unkeyed self over the same signal. The record gives each command. The sketch is revised since (`docs/audits/2026-12-11-key-design-response.md`); `git show 691553f:docs/sketches/key/` holds it as audited. |


## The commands

```sh
git worktree add --detach /tmp/keyproto da12f07
git -C /tmp/keyproto apply $PWD/docs/sketches/key/key.patch

# The library's own battery over the patch: every test passes, the compile-fail cases in the
# patch's words.
cmake -S /tmp/keyproto -B /tmp/keyproto/build -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/keyproto/build -j 4 && ctest --test-dir /tmp/keyproto/build -j 4

G=/tmp/keyproto/build
cmake -S docs/sketches/key -B build-key -DCMAKE_BUILD_TYPE=Release -DKEY_CATENAE_ROOT=/tmp/keyproto \
      -DKEY_GTEST_INCLUDE=$G/_deps/googletest-src/googletest/include \
      "-DKEY_GTEST_LIBRARIES=$G/lib/libgtest_main.a;$G/lib/libgtest.a"
cmake --build build-key -j 4
build-key/host_check
build-key/chain_check
build-key/harness_check
build-key/length_check short           # and wide, room, right
build-key/measure                      # every section; or name some: duck deess fir silent late flush copy headroom
docs/sketches/key/refusals.sh /tmp/keyproto build-key

# The plugin, as bench.yml builds it (its QEMU_PLUGIN_HEADER_URL fetched to /tmp and checked):
gcc -shared -fPIC $(pkg-config --cflags glib-2.0) -I/tmp -o /tmp/libinsncount.so tools/qemu_insn_plugin/insn_count.c

# One key (m4f here), then its counts:
cmake -S docs/sketches/key -B build-key-m4f -DCMAKE_BUILD_TYPE=Release -DKEY_CATENAE_ROOT=/tmp/keyproto \
      -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/arm-cortex-m4-mps2.cmake -DCATENAE_M4_FPU=ON
cmake --build build-key-m4f -j 4
python3 docs/sketches/key/count.py m4f build-key-m4f /tmp/libinsncount.so docs/sketches/key/counts_m4f.json

python3 docs/sketches/key/table.py
```

The other keys take `-DCATENAE_M4_FPU=OFF` (`m4-softfp`), `cmake/arm-cortex-m33-mps2.cmake`
(`m33`) and `cmake/arm-cortex-m55-mps3.cmake` (`m55`). Hexagon was not counted. Every build is
`Release`, as the ratchet's workloads are. A design is made by `make()` before the count, so each
image's `.text` holds the designers too, the biquad's in software double where the key has no
double: a `.text` is compared only between images that make the same designs.
