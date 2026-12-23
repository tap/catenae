<!-- Copyright 2026 Timothy Place -->

# Audio callback instrumentation

Run from a Linux x86-64 checkout with GCC, GNU binutils and the configured
include directory containing catenae/config.h.

```sh
sh grin/integration/rt/run.sh /absolute/path/to/generated/include /absolute/grin-osc
```

The optional probe brackets the actual dsp.process call in the
[mixed Catenae trace](../README.md). It counts external references resolved
by GNU ld's wrap facility in the linked objects. The 18 monitored symbols
cover C allocation and release, ordinary C++ scalar and array allocation
and release including sized delete, mutex acquisition, read and write
locks and condition waits. The monitor uses a thread-local counter. Control
setup, receipt processing, verification and printing occur outside the
measured interval. The ordinary test and the library do not link the probe.

With GCC 14.2, -O2, no LTO and floating-point contraction disabled, each of
the boundary and audit runs processed 16,896 frames in 1,758 calls. This
covers every callback size from 1 through 64 plus two one-frame renders
that omit one filter swap each. Both runs passed the audio checks and
reported zero allocations, releases and locks. The script also requires
the following three independent control runs to fail at each level.

| Injected once | Allocation calls | Release calls | Lock calls |
|---|---:|---:|---:|
| C malloc and free | 1 | 1 | 0 |
| C++ operator new and delete | 1 | 1 | 0 |
| Uncontended pthread mutex | 0 | 0 | 1 |

A missed control, missing wrapper, changed coverage count or unexpected
successful control fails the script. The probe does not see calls bound
inside shared libraries, custom allocators, aligned C++ new, inline atomics,
spin loops, thread scheduling, I/O or page faults. The experiment covers
one synthetic input trace on one host. Device timing and stack bounds
require separate measurements.
