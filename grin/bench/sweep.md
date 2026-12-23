<!-- Copyright 2026 Timothy Place -->

# Scaling the wire, catalogue and schedule

[Source](sweep.cpp) · [Raw samples](sweep.csv) · [Linked baselines](README.md)

Run `sh grin/bench/sweep.sh > /tmp/sweep.csv` on Linux. The recorded host
used x86-64 GCC 14.2.0, C++17, -Os, boundary checks and separate compiled
sources with no LTO, exceptions or RTTI. The harness warms each of 55
configurations once, then times five batches and checks the same rolling
checksum on every batch. A separate ASan/UBSan build returned the same
checksums. Setup, including generation of the catalogues and validation
of uniqueness, happens before the timers. The experiment includes result
checks and a steady clock per batch.

For each row take the median of elapsed_ns divided by rounds. The last
column divides the difference between the two endpoint medians by the
change in the varied input. These are descriptive slopes for this run
on a shared host. Intermediate measurements and per-repeat noise are
preserved in the CSV. No extrapolation or release ceiling is implied.

| Input varied | Range | First ns | Last ns | Difference per unit, ns |
|---|---:|---:|---:|---:|
| Valid string bytes | 3–895 | 69.85 | 1,158.84 | 1.22 |
| Same string with missing final NUL | 3–895 | 74.57 | 594.59 | 0.58 |
| Argument count | 1–32 | 65.39 | 478.77 | 13.34 |
| Enclosing bundles | 0–8 | 75.37 | 152.44 | 9.63 |
| Regular paths | 16–4,096 | 338.78 | 60,284.21 | 14.69 |
| Irregular paths | 16–4,096 | 173.14 | 35,561.16 | 8.67 |
| Path comparisons | 16–4,096 | 115.94 | 33,559.18 | 8.20 |
| Parameter comparisons | 16–4,096 | 720.23 | 167,271.59 | 40.82 |
| Distinct signatures among 512 paths | 1–32 | 7,922.50 | 7,891.31 | −1.01 |
| Wildcard destinations among 512 paths | 1–512 | 73,216.78 | 74,457.38 | 2.43 |
| Ascending events | 1–128 | 8.47 | 669.05 | 5.20 |
| Descending events | 1–128 | 6.16 | 10,103.63 | 79.51 |

- All strings end at a four-byte boundary. Corruption replaces only their
  terminating NUL. The argument series adds payload-free true tags to a
  final string. The depth series wraps the same message in one-child bundles.
- Both literal families have 11-byte paths. Sequential hexadecimal suffixes
  share longer prefixes than the odd-multiplier permutation. The resolver
  scans in declaration order. Comparing both path families exposes costs
  hidden by the shorter, variable-length names in P4–P7.
- The signature series varies five-position combinations of integer and
  float tags at fixed length. Literal resolution checks the signature only
  after matching the path. Neither signature count nor wildcard density
  shows a stable trend here. The 512-entry wildcard scan runs twice and
  checks every resulting index. Budget the scan even for sparse matches.
- Path and contract comparisons walk the same two catalogues. The latter
  also validate semantics and reject one moving write-policy mismatch.
  Check compatibility at binding time. The hot audio callback should not
  compare entire catalogues.
- The event series resets a fixed 128-entry window, commits a group per
  event and checks order and payload. Both orders produce the same storage
  order and checksum. In reverse order the final insertion moves 127
  entries, with 8,128 moves over the batch. At 128 events the measured
  ratio is about 15 to 1. Keep preparation away from the render callback,
  bound admitted work and use the reverse case when sizing the lead time.
