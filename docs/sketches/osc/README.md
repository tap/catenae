<!-- Copyright 2026 Timothy Place -->

# OSC experiments

Throwaway evidence for the [design](../../design/osc.md). No Catenae build
changes. From the repository root on Linux with GCC, binutils and Python 3 run

```sh
sh docs/sketches/osc/run.sh
python3 docs/sketches/osc/faults.py
```

For the recorded run include the optional, external OscTap headers.

```sh
git clone https://github.com/tap/OscTap.git /tmp/osc-reference
git -C /tmp/osc-reference checkout --detach 7645f752f707060adcf535af9da6034395dfda24
ASAN_OPTIONS=detect_leaks=0 sh docs/sketches/osc/run.sh /tmp/osc-reference
```

The run used the corresponding headers fetched at this revision. LeakSanitizer
could not run under tracing here. AddressSanitizer and fatal UndefinedBehaviorSanitizer
remained enabled on checks, flow and the mutation driver. Assertions must stay
enabled. The reference executable uses hosted defaults. The probe is compiled
separately at -O2, freestanding, without exceptions, RTTI or LTO. The test
driver deliberately allocates exact host buffers for sanitizer checks.

## Reading the evidence

- [checks.cpp](checks.cpp) tests the published 440 Hz vector, unaligned input,
  capacity and signature failure, padding, nested and wide bundles, time and
  calendar boundaries. [reference.cpp](reference.cpp) compares 1024 signed
  integer and float pairs byte for byte and reads them in both directions.
- [flow.cpp](flow.cpp) takes two changes dated 1/1024 second after the anchor
  at frame 1000 and 48 kHz. The first block ends just before frame 1047.
  Both changes fire at offset zero of the next block after erasing the packet.
  A wrong second address prevents publication of the first change.
- [audit.cpp](audit.cpp) checks every one-byte replacement at each nonempty
  prefix of a 36-byte seed and compares two routes over 50000 deterministic
  inputs. [faults.py](faults.py) tests whether deliberate regressions trip their
  intended assertions. See the [audit](../../audits/2026-12-21-osc-design.md).
- [bench.cpp](bench.cpp) drives [probe.cpp](probe.cpp) on an AMD EPYC 9V74
  x86-64 host with GCC 14.2. [Raw output](results.txt) omits the random
  temporary directory. Each row summarizes eleven batches of 200000 calls,
  elapsed wall time divided by calls, on warm repeated data. No CPU pinning,
  baseline subtraction or guarantee of exclusive CPU access.

| Operation | Minimum | Median | Maximum batch mean, ns/call |
|---|---:|---:|---:|
| Constant prefix write | 7.37 | 7.59 | 8.54 |
| Runtime path write | 10.77 | 11.59 | 12.66 |
| Exact signature read | 3.86 | 4.18 | 4.96 |
| Structural read and route | 12.37 | 13.10 | 15.65 |
| Validate 32 messages | 343.43 | 351.29 | 357.69 |
| Reject last tag | 350.24 | 366.08 | 397.20 |
| Initialize calendar and insert eight reverse dates | 67.84 | 69.39 | 74.07 |

The fixed prefix saved about 4 ns per write for one known /gain path.
The general reader also scans strings and interprets tags. The specialized
reader compares a canonical prefix and exact length. Both return payload bits
on this workload. A zero result is ambiguous in the benchmark wrappers.
The runtime writer takes a known path length and static float tag. These
comparisons do not measure arbitrary routing, a whole receiver, OscTap speed
or worst-case time. Late failure costs about a full scan.

The probe's three text sections sum to 1992 bytes, with 26 bytes of read-only
data and zero static writable bytes. It references memcmp, memcpy and memset.
Compiler stack estimates are per function, including 96 bytes for validate and
56 for decode, excluding their callees. The caller also provides 96 bytes of
traversal workspace. A 48-byte group gives a 392-byte eight-slot calendar
including its count. The object excludes the transport, real queue, clock,
surface adapter and final link. All sizes are ABI and compiler dependent.
