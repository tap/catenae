<!-- Copyright 2026 Timothy Place -->

# The threads notebook's audit: the reviewers' programs

**Status: written 2026-12-10 for the audit of `design/threads.md`
(`docs/audits/2026-12-10-threads-design.md`), which quotes what they print. Everything in this
directory is throwaway evidence, as `docs/sketches/third-band/` is: nothing is copied from it
unread, and none of the library, its battery or the notebook builds on it.**

Three reviewers read the notebook: one for the memory model, one for the plan's section 6 and
one for each claim against the code. Three of their findings needed a program to settle, and the
lead ran each again before the record states it. They are kept here as they were run, with the
patches that give them a copy of the library's headers to run against.

| File | What it is | Finding |
|---|---|---|
| `checks.sh` | Builds and runs each program against a patched copy of `include/` in a temporary directory; `checks.sh store_buffering report_wrap lateness` runs all three. | |
| `sb_ring.cpp` | Two threads on a ring of 256 frames, each making two calls a round: the rounds where the second push overran and the second pull underran together, which no interleaving gives. | A1 |
| `seq_cst.patch` | `compiler.h`'s acquire loads and release stores made sequentially consistent, under which that count is 0. | A1 |
| `report_wrap.cpp` | A report preempted between its two loads while both sides move 2^32 - 64 frames, which reads 0 frames held where 64 are. | A2 |
| `report_hook.patch` | A hook between `report()`'s two loads, for `report_wrap.cpp`. | A2 |
| `late.cpp` | Every lateness of one pull up to a push (or two), over every phase and start, on five rings: the runs that resync or underrun and the most a late pull finds above the target. | C8, C9 |
| `high_water_one.patch` | The high water one push above the target instead of two, for `late.cpp -DHW1`. | C9 |

`checks.sh` takes `config.h` from a configured tree, `build/` unless `CATENAE_BUILD` names
another, and needs the host's `g++` with C++17 and threads. The three sections together take
under a minute on four cores, builds included.
