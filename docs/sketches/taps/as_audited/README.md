<!-- Copyright 2026 Timothy Place -->

# The taps sketch

Throwaway evidence for `docs/design/taps.md`, as `docs/sketches/echo/` is for
`docs/design/feedback_delay.md`: nothing in the library builds on it, and nothing is copied from it
unread. It goes when the design's last pull request lands.

| File | What it is |
|---|---|
| `line.patch` | The public line, over `5983f48`: `catenae::line<S, Ch>`, the three numbers of a read and `delay_weights` beside the weights in `delay_line.h`, and `delay_line` and `feedback_delay` written over them. |
| `line_counts/` | The ratchet's 25 rows of the two stages, counted by `scripts/icount.py --report-only --record` before the patch and after it, on the host and the five QEMU keys. `hexagon_first_form_delay_line.json` is `delay_line`'s rows on Hexagon over the patch's first form, whose read loaded the line's length again inside its loop. |
| `compare.py` | Prints two such records side by side: each row's count before and after, the change, and whether the checksum is the same. |
| `line_table.py` | The design's table of section 3.5 from those records: for each key the rows, the checksums that are the same, and the largest move, fall and rise. |
| `multitap_sketch.h` | The multitap, `sketch::multitap<S, Ch, Taps, Read, Summed, Chunk>`, over the patch's line: its taps as channels or summed inside, read frame by frame or, a chunk at a time, tap by tap. Float and double. It is called directly and declares no ports. |
| `measure.cpp` | What the design quotes from the host, in four sections, `measure N` running one: the sizes; a tap at rest against `delay_line`; a gliding tap against `feedback_delay`; the two orders of the loop against each other. |
| `taps_main.cpp` | The sixteen counted workloads, one a binary. |
| `count.py`, `table.py` | The counts under QEMU's instruction plugin, as `scripts/icount.py` counts a `callmax_` scenario, and the design's tables from them. |
| `counts_<key>.json` | The counts on the M4 without and with its FPU, the M33, the M55 and Hexagon (packets). |
| `audit/` | The audit's lead programs, over the sketch as it was audited at `130985f`; `docs/audits/2026-12-18-taps-design.md` quotes them. `lead.cpp`, built and run by `checks.sh`, is the host's checks; `counts.sh` measures the `delay_line` probe set on the M4F before the patch and after it (`probe.py`), and builds and counts on the M4F and Hexagon the sketch's workloads at the compiler's default fp contraction and in the other reads tap by tap (`CMakeLists.txt`). |

## Reproducing

From the repository's root, at `5983f48`:

```sh
git apply docs/sketches/taps/line.patch
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4 --target catenae_tests_delay_line catenae_tests_feedback_delay
build/tests/catenae_tests_delay_line && build/tests/catenae_tests_feedback_delay

cmake -S docs/sketches/taps -B build-taps -DCMAKE_BUILD_TYPE=Release -DTAPS_CATENAE_ROOT=$PWD
cmake --build build-taps -j4 --target measure && build-taps/measure
```

The two stages' rows, before the patch and after it, on the host (callgrind) and on each QEMU key
(`bench/README.md` says how each tree is configured; `KEY` is `host`, `m4-softfp`, `m4f`, `m33`,
`m55` or `hexagon`, and `PREFIX` `delay_line` or `feedback_delay`):

```sh
cmake -S . -B build-KEY -DCMAKE_BUILD_TYPE=Release -DCATENAE_BUILD_TESTS=OFF \
      -DCATENAE_BUILD_EXAMPLES=OFF -DCATENAE_BUILD_BENCH=ON    # and the key's toolchain file
cmake --build build-KEY -j4
python3 scripts/icount.py --key KEY --build-dir build-KEY --plugin libinsncount.so --report-only \
        --prefix catenae_icount_PREFIX --record docs/sketches/taps/line_counts/KEY_after_PREFIX.json
python3 docs/sketches/taps/compare.py docs/sketches/taps/line_counts/KEY_before_PREFIX.json \
        docs/sketches/taps/line_counts/KEY_after_PREFIX.json
```

The multitap's counts, with the patch applied, for each QEMU key (`m4-softfp` and `m4f` are
`cmake/arm-cortex-m4-mps2.cmake` with `-DCATENAE_M4_FPU=OFF` and `ON`; `m33` and `m55` their
toolchain files; `hexagon` `cmake/hexagon-linux-musl.cmake` with `HEXAGON_TOOLCHAIN_ROOT` set and a
`qemu-hexagon` built with plugins on `PATH`):

```sh
cmake -S docs/sketches/taps -B build-taps-m4f -DCMAKE_BUILD_TYPE=Release -DTAPS_CATENAE_ROOT=$PWD \
      -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/arm-cortex-m4-mps2.cmake -DCATENAE_M4_FPU=ON
cmake --build build-taps-m4f -j4
python3 docs/sketches/taps/count.py m4f build-taps-m4f libinsncount.so docs/sketches/taps/counts_m4f.json
python3 docs/sketches/taps/table.py
```

`libinsncount.so` is `tools/qemu_insn_plugin`'s plugin, built as `scripts/icount.py` builds it.
