<!-- Copyright 2026 Timothy Place -->

# GRIN · feasibility record, 22 December 2026

Run from the repository root with absolute include paths. The full driver
requires Linux, GCC, GNU binutils, Python 3, Matplotlib, loopback and a checkout
of [OscTap at 7645f75](https://github.com/tap/OscTap/tree/7645f752f707060adcf535af9da6034395dfda24).
Supply the parent of catenae/config.h from Catenae's configured build. We used
the base public headers and tools/config/config.h.in with boundary checks,
flush-to-zero on and all four FFT backends own, substituted directly for this
isolated compile. The queue needs no linked audio library.

```sh
ASAN_OPTIONS=detect_leaks=0 sh docs/sketches/osc/studies/verify.sh \
    /absolute/OscTap "$PWD/include" /absolute/generated-include
```

LeakSanitizer is disabled because of runner tracing. ASan and fatal UBSan apply
to the original codec checks and wire review as specified by their scripts.
This is not a TSan run. The driver fails without the comparator. It reruns
the [original battery](../README.md), all three reviewer programs and these
studies. Run the following separately to isolate results.

| Study | Command from this directory | Result on GCC 14.2 x86-64 Linux |
|---|---|---|
| Catalogue | python3 scale.py | [21 configurations](scale.csv), repeated with the same section sizes |
| Finite alternatives | python3 alternatives.py | 10,200 matches and 4,096 scheduling traces |
| Framing and bridge | python3 bridge.py | 81 stream splits, 4 invalid sizes, SLIP recovery, colliding IDs, stale and duplicate responses, UDP round trip and TCP loopback passed |
| Clock | python3 ../../time-and-events/sim.py | [Trace summary](../../time-and-events/timing.csv) |
| Queue | See verify.sh, queue.cpp invocation | 100,000 groups, 100 stale, 32-byte envelope, 272-byte eight-slot state |
| [MyST notebook](study.md) | python3 cells.py | All four Python cells executed including both chart renders. MyST publishing untested. |

### Catalogue and code generation

Each C++17 -O2 probe consumes 16 bytes representing /c/0000 through /c/4095
with a float. The linear and binary readers materialize 12-byte prefixes.
The indexed reader derives the number from four digits. All three check every
four-digit address, a malformed key and a short packet before timing. The
separate driver times the last present route 30,000 times per process. Report
the median of five process means. No LTO, pinning or baseline subtraction.
The table records object text and read-only sections, single compiler wall
time and Linux wait4 high-water RSS, not summed process memory or target flash.

| Routes | Linear ns | Binary ns | Indexed ns | Table read-only bytes | Indexed read-only bytes |
|---:|---:|---:|---:|---:|---:|
| 1 | 1.90 | 4.61 | 3.13 | 12 | 9 |
| 32 | 19.92 | 20.41 | 3.13 | 384 | 9 |
| 128 | 72.35 | 28.03 | 3.13 | 1536 | 9 |
| 4096 | 2454.23 | 78.31 | 3.13 | 49152 | 9 |

Retain a direct key for small literal surfaces, a compact indexed descriptor
for regular families and a table baseline for arbitrary paths. No general
crossover follows from this last-hit workload. The second run measured
47.08 ns for the largest binary search. Timing variation precludes a ratchet.
The [minimum-cost comparison](../review-minimal/measured.txt) also found that
the named freestanding changing encoder required 100 object bytes versus
63 manually plus an unresolved memcpy in the schema build. Check linked
costs before promising unused-feature elimination.

### Routing and scheduling

The bitset matcher keeps active pattern positions and skips consecutive stars.
Compare every nonempty pattern of length one through four over a,b,?,* with
every nonempty name over a,b through length four using Python fullmatch.
Overlapping alternatives count the same method once. Check exact fit and
one destination too many. No inference about complete set/range syntax.

For all six-event traces with dates 0–3 and all items available before frame
zero, stable ordered insertion and a heap keyed by date and sequence match
offline sorting. An arrival FIFO delays 11,684 items across 4,012 traces.
This exposes head-of-line blocking under arbitrary dates. It says nothing
about FIFO performance on an already ordered stream.

The virtual minute models 48 kHz with +50 ppm error and 64 events per second.
Worst absolute mapping error falls from 144 to 3 frames with perfect one-second
anchors. Independently schedule using true deadlines with seeded jitter and
every 97th event removed. Of 3,840 events, 39 are lost, 716 miss the plan
cutoff and all 3,801 survivors have identical applied positions across three
partitions. The offline sort assumes availability of all arrivals. The model
checks the unaligned-window counterexample. It does not measure wake-up time.

The queue program separately saturates a real queue and verifies its counted
drop, then uses two host threads to check owned pairs and epoch filtering.
Retry loops are a stress harness. No audio deadline or live clock is involved.
The bridge is a hosted Python model with a single fixed request shape and
explicit fakes for the serial peers. A real protected session, platform
adapters and simultaneous hardware participants remain unverified.
