<!-- Copyright 2026 Timothy Place -->

# GRIN cost experiments

[Host measurements](profiles.csv) · [Input sweep](sweep.md) · [Hosted operations](hosted.md) ·
[Approved host limits](../README.md#approved-initial-ceilings--o112) ·
[Target results](../embedded/README.md)

Run in a clean Linux checkout with GCC, GNU binutils, Python 3.11 or
newer and the [optional hosted dependencies](../hosted/README.md) for P8.

```sh
python3 -B grin/bench/profiles.py > /tmp/profiles.csv
python3 -B -m grin.bench.hosted > /tmp/hosted.csv
```

The first script checks identical output checksums across 62 builds and
rejects unexpected allocation, exception, thread and Catenae dependencies.
GCC 14.2.0 on x86-64 used C++17, -Os, section collection, boundary checks,
no exceptions or RTTI, with and without LTO. Direct is a narrow manual
implementation for the fixture only. Hybrid links separate translation
units. Single includes the amalgamated implementation in the caller's
translation unit. Sorted adds the optional index to hybrid. The harness
uses a volatile input and a rolling output checksum. Timings include that
work. Compiler memory is the child process maximum RSS reported by wait4
on Linux. Build time includes linking. Runtime setup includes formatting
the regular paths. BSS includes all fixture storage.

| Profile | Operation | Hybrid text bytes | Hybrid ns/op | Indexed ns/op |
|---|---|---:|---:|---:|
| Empty | Include and read input | 345 | 1.3 | |
| P0 | Prepared constant gain | 409 | 9.6 | |
| P1 | Prepared changing gain | 409 | 10.7 | |
| P2 | Exact path and signature, alternating bad padding | 1,905 | 106.7 | |
| P3 | Generic decoder, same packet and failure mix | 1,841 | 83.3 | |
| P4 | One literal among 16 | 2,336 | 187.8 | 103.9 |
| P5 | One literal among 128 plus 128 reverse-ordered commits | 2,624 | 8,910.6 | 7,168.3 |
| P6 | One literal among 512 | 2,352 | 4,086.3 | 181.9 |
| P7 | One literal among 4,096 | 2,352 | 26,145.5 | 219.0 |

These are individual non-LTO runs on a shared host. P7 uses a single
local catalogue for the distributed profile's address set. At 4,096
methods the index added 726 text bytes and 8,224 BSS bytes with the test
wrapper. Setup rose from 0.18 to 1.08 ms. Use it for repeated literal
queries if the memory and setup time fit. Patterns still visit declarations
in order. Sorting an index does little for the reverse-order insertion
work in P5. The direct P5 fixture knows the final position of each entry.
The general scheduler must preserve ties and admission constraints.

Both P1 implementations retained 409 text bytes including the harness.
The manual P2 and P3 fixtures only recognize their known bytes. The
general path checks a range of packets. The separate mutation and
[fuzz campaigns](../fuzz/README.md) cover more varied cases than this probe.
The hosted executable includes runtime and timer overhead. Its sizes do
not replace freestanding linked probes.

The [55-case input sweep](sweep.md) adds varying sizes, malformed tails,
nesting, signatures, catalogue structure, compatibility checks, match
density and event order. In one run the 128-event batch took 0.67 µs
in ascending order and 10.10 µs in descending order. Preparation time
depends on arrival order even when the rendered schedule is identical.

The [P8 comparison](hosted.md) covers 909 timed HTTP requests and six
loopback discovery trials. The warm median was 172 µs with a cached
response, 171 µs for the direct implementation and 233 µs for GRIN.
DNS-SD trials took 4.120–4.263 s including a fixed 2.5 s collection window.
LAN behavior, full stack bounds and device deadlines remain open.
