<!-- Copyright 2026 Timothy Place -->

# The taps sketch

Throwaway evidence for `docs/design/taps.md`, as `docs/sketches/echo/` is for
`docs/design/feedback_delay.md`: nothing in the library builds on it, and nothing is copied from it
unread. It goes when the design's last pull request lands.

It is the sketch as revised by the audit of 2026-12-18 and the maintainer's nine choices on it
(the design's H9 to H17), over `9f0203a`, pull request 146's head. The sketch the audit read is
kept in `as_audited/`, and the audit's own programs in `audit/` build against that. The audit names
`130985f`: that branch was since rebased over pull request 146's last commit, and `8c4f7e3` holds
the same sketch and design (`git diff 130985f 8c4f7e3 -- docs/sketches/taps docs/design/taps.md`
prints nothing).

| File | What it is |
|---|---|
| `line.patch` | The public line, over `9f0203a`: in `delay_line.h`, the three numbers of a read, `delay_read_longest`, `line_frames_for`, `line_least_frames`, `line_most_frames`, `delay_weights` and `catenae::line<S, Ch>` with its audit checks; and `delay_line` and `feedback_delay` written over them. In the pull request the line has a header of its own. |
| `line_counts/` | `<key>_before.json` and `<key>_after.json`: the ratchet's 29 rows of the two stages (25 on the host), counted by `scripts/icount.py --report-only --record` in a tree at `9f0203a` and in one with the patch, on the host and the five QEMU keys. `<key>_before_probes.json` and `<key>_after_probes.json`: every figure of the probe sets `delay_line`, `feedback_delay` and `feedback_delay_fixed`, measured by `scripts/ceilings.py`'s own functions, each beside its recorded value and its ceiling. |
| `line_table.py` | The design's tables of section 3.5 from those records: the rows, their checksums, their moves and their place against `bench/baselines.json`; the probes' figures that pass or reach a ceiling. `--all` prints every row and every figure that moves. |
| `multitap_sketch.h` | The multitap, `sketch::multitap<S, Ch, Taps, Read, Summed, Chunk, ByTap>`, over the patch's line, in `float` and `double`: its designer with its refusals, each tap's own glide words, the hold to the line its state holds, the saturating step, the taps as channels or summed inside, read frame by frame or, a chunk at a time, tap by tap. It is called directly and declares no ports. |
| `measure.cpp` | What the design quotes from the host, in nine sections, `measure N` running one and `measure` all. Built twice: `measure`, and `measure_san` under the address and undefined-behaviour sanitizers, which prints the same lines and no report. |
| `taps_main.cpp` | The 32 counted workloads, one a binary: 18 shapes, 14 of them in both orders of the loop. Each runs 157 calls that are not counted, which fill the line, then 200 counted calls of 64 frames. |
| `CMakeLists.txt` | Builds the two host programs with fp contraction off, as the library's battery is built, and the workloads at the compiler's default, as `bench/CMakeLists.txt` builds a header stage's workload. |
| `count.py`, `table.py` | The counts under QEMU's instruction plugin, as `scripts/icount.py` counts a `callmax_` scenario, and the design's tables of section 4.8 from them. |
| `counts_<key>.json` | The counts on the M4 without and with its FPU, the M33, the M55 and Hexagon (packets). |
| `as_audited/` | The sketch as it was audited: its patch, multitap, programs, records and README. |
| `audit/` | The audit's lead programs; `docs/audits/2026-12-18-taps-design.md` quotes them. `checks.sh` builds and runs `lead.cpp` against a checkout with `as_audited/line.patch` applied. |

## Reproducing

Two checkouts of `9f0203a`, `PLAIN` as it is and `PATCHED` with the patch:

```sh
git worktree add --detach PLAIN 9f0203a
git worktree add --detach PATCHED 9f0203a
git -C PATCHED apply $PWD/docs/sketches/taps/line.patch
```

The two stages' batteries over the patch, at both levels:

```sh
cmake -S PATCHED -B build -DCMAKE_BUILD_TYPE=Release             # and again with -DCATENAE_CHECKS=audit
cmake --build build -j4 --target catenae_tests_delay_line catenae_tests_feedback_delay
build/tests/catenae_tests_delay_line && build/tests/catenae_tests_feedback_delay
```

The host's checks:

```sh
cmake -S docs/sketches/taps -B build-taps -DCMAKE_BUILD_TYPE=Release -DTAPS_CATENAE_ROOT=$PWD/PATCHED
cmake --build build-taps -j4 --target measure measure_san
build-taps/measure && build-taps/measure_san
```

The two stages' rows and probes, in each tree (`TREE` is `PLAIN` or `PATCHED`, and `WHEN` `before`
or `after`) on each key (`KEY` is `host`, `m4-softfp`, `m4f`, `m33`, `m55` or `hexagon`;
`bench/README.md` says how each tree is configured: `m4-softfp` and `m4f` are
`cmake/arm-cortex-m4-mps2.cmake` with `-DCATENAE_M4_FPU=OFF` and `ON`, `m33` and `m55` their
toolchain files, `hexagon` `cmake/hexagon-linux-musl.cmake` with `HEXAGON_TOOLCHAIN_ROOT` set and a
`qemu-hexagon` built with plugins on `PATH`). Only the two stages' 29 workloads are built, so the
ratchet's own prefix counts those alone, each under the name `bench/baselines.json` has, a
`callmax_` row as its worst call:

```sh
cmake -S TREE -B rows-KEY -DCMAKE_BUILD_TYPE=Release -DCATENAE_BUILD_TESTS=OFF \
      -DCATENAE_BUILD_EXAMPLES=OFF -DCATENAE_BUILD_BENCH=ON    # and the key's toolchain file
cmake --build rows-KEY -j4 --target $(cmake --build rows-KEY --target help \
      | grep -oE "catenae_icount_(callmax_design_)?(delay_line|feedback_delay)[a-z0-9_]*" | sort -u)
python3 TREE/scripts/icount.py --key KEY --build-dir rows-KEY --plugin libinsncount.so --report-only \
        --record docs/sketches/taps/line_counts/KEY_WHEN.json

cmake -S TREE -B size-KEY -DCMAKE_BUILD_TYPE=MinSizeRel -DCATENAE_BUILD_TESTS=OFF \
      -DCATENAE_BUILD_EXAMPLES=OFF -DCATENAE_BUILD_BENCH=ON    # not on the host
cmake --build size-KEY -j4 --target $(cmake --build size-KEY --target help \
      | grep -oE "catenae_(probe|stack)_(delay_line|feedback_delay|feedback_delay_fixed)\b" | sort -u)
(cd size-KEY && ctest -R 'link_gate\.(DelayLine|FeedbackDelay|FeedbackDelayFixed)Image')
python3 docs/sketches/taps/line_table.py
```

The probes' records are written by a dozen lines over `scripts/ceilings.py` (`find_binary`,
`measure_sizes` and, off Hexagon, `measure_stack`, for each of the three sets), each figure beside
`bench/ceilings.json`'s record and ceiling for it. The link gate's three tests pass in both trees
on the four Cortex-M keys; Hexagon has none.

The multitap's counts, for each QEMU key:

```sh
cmake -S docs/sketches/taps -B build-taps-m4f -DCMAKE_BUILD_TYPE=Release \
      -DTAPS_CATENAE_ROOT=$PWD/PATCHED \
      -DCMAKE_TOOLCHAIN_FILE=$PWD/PATCHED/cmake/arm-cortex-m4-mps2.cmake -DCATENAE_M4_FPU=ON
cmake --build build-taps-m4f -j4
python3 docs/sketches/taps/count.py m4f build-taps-m4f libinsncount.so docs/sketches/taps/counts_m4f.json
python3 docs/sketches/taps/table.py
```

`libinsncount.so` is `tools/qemu_insn_plugin`'s plugin, built as `scripts/icount.py` builds it.

## The kernel's copy

The audit's finding 15 asked that a kernel work on a copy of the line and store `write` back. Where
the copy is made moves the count by more than the choice between the two orders does on some keys,
with the same bits. Eight Hermite taps at rest, tap by tap, instructions a frame (packets on
Hexagon), the sketch's `run_chunk` written three ways and counted by `count.py`:

| The tap-by-tap kernel reads the line through | m4-softfp | m4f | m33 | m55 | hexagon |
|---|---:|---:|---:|---:|---:|
| one copy, made in the kernel or made by `run` and passed in | 2769.8 | 239.4 | 239.4 | 247.3 | 111.0 |
| a copy of `run`'s copy, made for each chunk (the sketch's form) | 2752.9 | 207.1 | 207.2 | 215.2 | 111.2 |

Read through the state itself the M4F counts 239.4 too. GCC 13.2 for the Cortex-M keeps the second
copy's pointer and length in registers through a tap's reads and not the first's; Hexagon's clang
22 counts the two forms within 3.5 % of each other on every workload, the second 2 % dearer where
every Hermite tap glides. The sketch holds the second form, and the design's tables are counted with it.
The first row is not reproduced by a file here: it is the sketch with `own` removed from `run` and
`run_chunk` given `line`.

## The reset's frame

Over the patch the reset of each of the two stages takes 8 bytes more stack on the four Cortex-M
keys (`line_table.py`): the state is emptied before the line is bound, so the backing's size is
kept across the first `memset`, and one more register is saved. Two other orders were measured on
the M4F in a third tree, at MinSizeRel, and neither is the patch's:

| `stack.reset`, static and measured, M4F | `delay_line` | `feedback_delay` | `feedback_delay_fixed` | `delay_line`'s `code.reset` |
|---|---:|---:|---:|---:|
| before the patch | 116 | 76 | 76 | 372 |
| the patch | 124 | 84 | 84 | 386 |
| `bind`'s three stores ahead of its loop | 124 | 84 | 84 | 382 |
| a local line bound first, then the state emptied and the line stored | 132 | 92 | 92 | 398 |
| the ceiling | 120 | 80 | 80 | 384 |
