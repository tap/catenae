<!-- Copyright 2026 Timothy Place -->

# GRIN Reflects Interfaces Natively

S4 implementation in progress under [O107–O112](../docs/design/osc/decisions.md#post-audit-acceptance).
This first increment covers the byte boundary beneath a packet. Message parsing,
framing, parameters, clocks and the S5 wire codec remain outside this target.
The directory is a source-build boundary for the O103 experiment. No repository
or licensing choice is implied.

## Use

```cpp
#include "grin/foundation.h"

int main() {
    grin::byte buffer[16]{};
    grin::writer output{{buffer, sizeof buffer}, 0};
    if (!output.write(0x43dc0000U)) {
        return 1;
    }
    grin::bytes initialized{};
    if (!output.written(initialized)) {
        return 2;
    }
    grin::reader input{initialized, 0};
    grin::word payload{};
    return input.read(payload) && payload == 0x43dc0000U ? 0 : 3;
}
```

The example writes the four big-endian bytes of a binary32 payload. It makes
no native floating-point conversion. Pass only the returned initialized extent
to the next operation. A borrowed view does not transfer ownership.

## Contract and evidence

| ID | Guarantee or precondition | Check |
|---|---|---|
| GRIN-S4-001 | C++17. Eight-bit bytes, exact 32-bit word, at least 32-bit size. Trivial standard-layout cursor state. No workspace, dynamic initialization, heap, exceptions or RTTI. | Header assertions and bench/measure.sh |
| GRIN-S4-002 | A successful read or write consumes exactly four bytes in network order, with no alignment requirement on the byte buffer. Raw bits are preserved. | tests/foundation.cpp checks golden bytes, every octet in every lane and unaligned starts |
| GRIN-S4-003 | Failure leaves position, output argument and storage unchanged. Report invalid_storage for a nonempty null span or position beyond size, truncated for insufficient input and no_space for insufficient output. Validate before subtraction and pointer formation. | Capacity sweep 0–9, sentinel and invalid-state tests |
| GRIN-S4-004 | Offset is the attempted start. written returns the initialized prefix ending at the current position, and reports that end as its offset. | Prefix and oversized-buffer tests, M3 |
| GRIN-S4-005 | field_extent rounds a payload to four bytes. Reject extents above the largest aligned positive signed 32-bit packet length at compilation. Header and enclosing packet costs are separate. | tests/extent.cpp positive and negative controls |
| GRIN-S4-006 | Boundary checks are always active. Audit additionally verifies the stored word. Distinct inline namespaces prevent linking operations built at opposite levels. | tests/run.sh tests both link directions under each standard |
| GRIN-S4-007 | Compare equivalent one-word writes including failure against a minimal implementation. Keep linked helper costs visible. | bench/check.cpp and bench/measure.sh, M1 and O111 |

The caller supplies live, stable storage of the stated size, exclusive to the
writer and immutable during reads. Keep descriptors and result objects disjoint
from the byte buffer and cursor fields. Start at position zero unless the
preceding prefix is already initialized. Do not edit the position during use.
Reinitialize by aggregate assignment after outstanding borrows end. An empty
descriptor may hold a null pointer. No ownership, synchronization, callbacks
or retained pointers beyond the caller's cursors and views. The only configuration
here is the compile-time check level. Each operation has constant work. A whole
processing deadline still requires target measurements.

## Build and verify

From the repository root, a direct Linux GCC run uses Catenae's warning lists.

```sh
sh grin/tests/run.sh
cmake -S grin -B build-grin -DGRIN_AUDIT=ON
cmake --build build-grin
ctest --test-dir build-grin --output-on-failure
```

The shell runner includes compile-fail, link-fail, ASan/UBSan and linked size
checks. In a traced sandbox use ASAN_OPTIONS=detect_leaks=0 when LeakSanitizer
cannot run. The CMake test executable checks runtime contracts with NDEBUG too.
For a standalone consumer add_subdirectory(grin) and link grin::grin. Or compile
src/foundation.cpp with include/ on the search path. Use -fno-exceptions and
-fno-rtti and the same GRIN_AUDIT value (0 or 1) throughout the image.

Catenae's hosted top-level CMake battery builds the independent target when
tests are on. Its waf battery builds the same library and test with GoogleTest
configured, using the existing --checks selection. Neither links the audio
library. Follow [the parent build instructions](../CLAUDE.md#build-and-test).
A consumer adding only Catenae as a subdirectory gains no GRIN requirement.

## Cost before budget approval

```sh
sh grin/bench/measure.sh
TARGET_FLAGS=-flto sh grin/bench/measure.sh
CROSS_COMPILE=arm-none-eabi- TARGET_FLAGS="-mcpu=cortex-m0 -mthumb" sh grin/bench/measure.sh
```

[Host record](bench/x86_64.txt), GNU ELF x86-64 GCC 14.2, boundary, -Os.
The probe links with no runtime, starts at the probe symbol and removes unused
sections. Never run that image. The host test links the same sources to a normal
main. The manual version returns a success bit and directly writes four bytes.
The cursor builds state, crosses a compiled boundary and reduces its diagnostic
to the same observable bit. The probes check dynamic size and null input.

| Linked section, bytes | Manual | Cursor | Difference |
|---|---:|---:|---:|
| .text | 21 | 111 | +90 |
| .text with LTO | 21 | 32 | +11 |
| .eh_frame | 44 | 68 | +24 |
| .eh_frame with LTO | 44 | 44 | 0 |

No writable sections or unresolved helpers in these probes. Stack reports are
per function and exclude callees. LTO narrows the gap, consistent with removing
call and state overhead. Compare an inline specialization against the compiled
body before setting ceilings. These are linked code sizes for one operation,
not flash budgets, execution times or results for complete packets.

**S4 stays open.** Collect linked results and instruction counts on the
applicable targets, check full stack paths and both levels, extend the probes
to complete packet workloads, and review the proposed ceilings with the
maintainer before accepting S4. See the [delivery gates](../docs/design/osc/delivery.md).

### S4 transfer probes

The two transfer images each process four words from an unaligned-capable
byte span. The host equivalence tests sweep capacities 0 through 17 with
canaries and require atomic rejection of short input. The measurement script
runs all three workloads. Static disassembly rows may include padding and
literal data. They do not give dynamic instruction counts.

| Transfer | Manual text | Cursor text | Manual LTO text | Cursor LTO text |
|---|---:|---:|---:|---:|
| Write four | 71 | 163 | 71 | 53 |
| Read four | 47 | 168 | 47 | 53 |

Values are bytes under the same host conditions as the one-word test.
In the non-LTO host build the transfer probe reports 64 stack bytes and
the called cursor function reports eight. Use 72 as a conservative sum for
this call path, excluding the caller. Confirm call graphs on each target.
The Linux GNU Arm boundary CTest configuration also registers link-only
grin_size tests for Cortex-M0, M4, M33 and M55 using a software float ABI.
These probe images are separate from the audio firmware. Target output and
dynamic instruction counts remain outstanding. No ceiling is set by this run.
