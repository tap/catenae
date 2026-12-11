<!-- Copyright 2026 Timothy Place -->

# The key sketch

Throwaway evidence for `docs/design/key.md`, as `docs/sketches/config-state/` is for the plan:
nothing here is library code, nothing builds on it, and nothing is copied from it unread. Each
number the design document quotes is printed by one of the commands below.

| File | What it is |
|---|---|
| `key.patch` | A prototype of the key's port over the library's `include/`, against `da12f07`: `key_port<S, Ch>` in `port.h`, `check::key_length` (code 11), the key as the first entry of a stage's `controls` with the traits' three refusals of a key, `key<Stage>(values)`, the chain's length check, its fixed block and its slicing a key by its channels, `steady`'s slicing, and the refusals of `parallel`, `planar_section`, `agc`'s weighting, `feeding` and `fed_by`. It does not give the chain's refusals a key's words: `refusals.sh` shows what they print. |
| `key_sketch.h` | The keyed stages over the library's kernel and the patch: `sketch::compressor<S, Ch, Detect, Block>` and `sketch::expander<S, Ch, Detect, Block>`, `Detect` one of `detect::input<>`, `detect::input<F>`, `detect::key<K>` and `detect::key<K, F>`, a filter run over a copy of `Block` frames (Q4.27 in fixed point); and `sketch::agc<S, Ch, Detect>` keyed without a filter, its design `agc_design<S, K>`. A keyed stage's `run_held` reads its key as silence. |
| `host_check.cpp` | The sketch's stages against the library's in all five formats, bit for bit: unkeyed, keyed by their own input, a mono key of each frame's larger magnitude, and a filter that changes nothing. |
| `chain_check.cpp` | The patch through the library's chain: a key behind a gain by the stage's type, a mono key by a name in a chain of its own block, a key carried by `steady`, a flush, and a stage with a key and a control. |
| `refusals.cpp`, `refusals.sh` | Thirteen programs no compiler should accept, and what the patch prints for each. |
| `measure.cpp` | What the keyed stages do: `duck`, `deess`, `silent`, `late` and `copy`. |
| `key_main.cpp` | The workloads that are counted, one image a scenario, as the ratchet's are. Its opening comment lists the 20. |
| `count.py` | The oscillator sketch's, its run directory renamed: counts the workloads under QEMU with the ratchet's plugin between the call markers, and reads each image's `.text`. |
| `counts_<key>.json` | What `count.py` wrote on each key. |
| `table.py` | Prints those records as the document's tables. |
| `CMakeLists.txt` | Builds the three host programs and the workloads against a checkout with `key.patch` applied. |
| `audit/` | The lead's checks for the audit of 2026-12-11 (`docs/audits/2026-12-11-key-design.md`): `lead_stage.cpp`, `refusal_counts.sh`, and `expander_main.cpp` with its `CMakeLists.txt`, each keyed stage against its unkeyed self over the same signal. The record gives each command. |


## The commands

```sh
git worktree add --detach /tmp/keyproto da12f07
git -C /tmp/keyproto apply $PWD/docs/sketches/key/key.patch

cmake -S docs/sketches/key -B build-key -DCMAKE_BUILD_TYPE=Release -DKEY_CATENAE_ROOT=/tmp/keyproto
cmake --build build-key -j 4
build-key/host_check
build-key/chain_check
build-key/measure                      # every section; or name some: duck deess silent late copy
docs/sketches/key/refusals.sh /tmp/keyproto build-key

# The library's own battery over the patch: every test passes, the patch moving no bit.
cmake -S /tmp/keyproto -B /tmp/keyproto/build -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/keyproto/build -j 4 && ctest --test-dir /tmp/keyproto/build -j 4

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
