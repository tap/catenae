<!-- Copyright 2026 Timothy Place -->

# The echo's sketch

Throwaway evidence for `docs/design/feedback_delay.md`, as `docs/sketches/caller_storage/` is for
`docs/design/caller_storage.md`: nothing in the library builds on it, and nothing is copied from it
unread. It goes when the echo's last pull request lands.

| File | What it is |
|---|---|
| `echo_sketch.h` | The stage, `sketch::echo<S, Ch, Read, Loop, Chunk, Controlled>`, its design, the default loop stage (TapTools' DC blocker) and a stage of no loop. It reads with the caller-storage sketch's weights (`../caller_storage/delay_line_sketch.h`) and takes its line as a backing, called directly: it declares no control port, `unit::frames` being the design's to add. It is revised by the audit's corrections and the maintainer's E17 to E23. |
| `fit_mix.py` | The equal-power mix's fit (E7): the rows `echo_sketch.h` carries, and their errors (section 6). numpy only. |
| `measure.cpp` | Every number the design quotes from the stage, in nine sections, `measure N` running one: against the trial's TapTools delay in `double`, the glide, a moving read and a fold, the mix, a NaN, the tails with the residue and subnormals, the chunk, the sizes and the edges the audit found. |
| `echo_main.cpp` | The fourteen counted workloads, one a binary. |
| `count.py`, `table.py` | The counts under QEMU's instruction plugin, as `scripts/icount.py` counts a `callmax_` scenario, and the design's tables from them. |
| `counts_<key>.json` | The counts on the M4 without and with its FPU, the M33, the M55 and Hexagon (packets). |
| `audit/` | The audit's lead program, `lead.cpp` (the target `lead`), over the sketch as it was audited at `084bdb5`, kept as `echo_sketch_as_audited.h`; `docs/audits/2026-12-16-echo-design.md` quotes it. |

## Reproducing

From the repository's root, with the notebooks' environment for `fit_mix.py`:

```sh
python3 docs/sketches/echo/fit_mix.py
cmake -S docs/sketches/echo -B build-echo -DCMAKE_BUILD_TYPE=Release -DECHO_CATENAE_ROOT=$PWD
cmake --build build-echo -j4 && build-echo/measure
```

The counts, for each key (`m4-softfp` and `m4f` are `cmake/arm-cortex-m4-mps2.cmake` with
`-DCATENAE_M4_FPU=OFF` and `ON`; `m33` and `m55` their toolchain files; `hexagon`
`cmake/hexagon-linux-musl.cmake` with `HEXAGON_TOOLCHAIN_ROOT` set and a `qemu-hexagon` built with
plugins on `PATH`):

```sh
cmake -S docs/sketches/echo -B build-echo-m4f -DCMAKE_BUILD_TYPE=Release -DECHO_CATENAE_ROOT=$PWD \
      -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/arm-cortex-m4-mps2.cmake -DCATENAE_M4_FPU=ON
cmake --build build-echo-m4f -j4
python3 docs/sketches/echo/count.py m4f build-echo-m4f libinsncount.so docs/sketches/echo/counts_m4f.json
python3 docs/sketches/echo/table.py
```

`libinsncount.so` is `tools/qemu_insn_plugin`'s plugin, built as `scripts/icount.py` builds it.
