<!-- Copyright 2026 Timothy Place -->

# Embedded GRIN links and measurements

[links.h](links.h) and [mailbox.h](mailbox.h) contain optional C++17
adapters for the [transport contract](../../docs/design/osc/interfaces.md#transport-contract).
Link the GRIN library and include these headers from this directory. All
driver setup, clocks, peer authentication, endpoint authorization, cache
maintenance and interrupt handling belong to the application. No SDK or
thread is required by the stream and datagram adapters.

## One owner per link

Each nonzero peer and generation identifies one binding. Give every new
sender instance a fresh generation, including after reconnect. The sequence
counter starts over per instance. Retire before the peer or generation can
wrap. No two active senders may share a binding. Serialize operations on
each sender and each stream. A driver interrupt can signal the owner through
a queue. Never invoke the state machine concurrently from the interrupt.

1. Frame the complete message with `grin::frame`. Keep its immutable output
   separate from all descriptors. On successful `sender::accept` the sender
   owns both the span and the nonzero release token. On rejection the caller
   still owns both. Do not resubmit an accepted packet.
2. Call `issue(now, budget, offer)` once per service opportunity. Submit
   the offered bytes to the driver and preserve the ticket. A stream may
   offer a prefix. An atomic packet requires room for every byte at once.
3. Acknowledge the matching ticket exactly once when the device has stopped
   reading. For a copying CDC driver, acknowledge the number copied at
   return. Use `completion::blocked` and zero for backpressure. For UART
   DMA, wait for completion or confirmed stop before calling `ack`.
   A stale ticket has no effect. An impossible consumed count ends the send
   with an error. Inspect `remaining()` after each successful acknowledgement.
4. Supply monotonic ticks. The deadline is exclusive. Call `tick(now)` before
   acknowledging when expiry applies at completion. `cancel`, `disconnect`
   and expiry stop further offers. While `draining()` is true the hardware
   still has a loan. Request hardware abort and acknowledge its confirmed
   stop with the outstanding ticket. Cancellation cannot retract bytes the
   device already transmitted.
5. Only `take(release)` returns the token and terminal reason, once. Keep
   the sender object and backing storage alive through this call. A failed
   or interrupted stream needs a new connection and generation. Never
   restart one mid-frame. A driver that cannot confirm quiescence must keep
   the memory pinned until the application can guarantee a stopped device.

## Receive boundaries

- **UART and USB CDC** use `stream` with explicit scratch storage. Configure
  SLIP for serial links or agree on length framing. USB packet boundaries
  have no OSC meaning. `advance` consumes at most the supplied byte budget
  and returns at most one frame with source, stamp and available scratch
  capacity. Supply the stamp for the input chunk containing the end of the
  frame. Advance by `consumed`, retain any suffix, and stop on zero progress.
  A scratch view expires on the next call or disconnect. Pass `lost=true`
  on DMA overrun or transport loss. Discard both ends of that session.
- **SPI** uses an exact transaction of four big-endian length bytes followed
  by one aligned packet. Negotiate the maximum transfer in advance.
  `spi` rejects short, extra and truncated data. Its view borrows the
  transaction until the driver recycles it.
- **lwIP UDP** calls `udp(binding, stamp, p, scratch, segment_limit)` in
  the raw callback. The template uses pbuf fields directly. Supply stable
  nodes, disjoint scratch and an independently established binding.
  `scratch.size` caps even a single segment. A contiguous packet borrows
  the pbuf payload. A validated chain copies into scratch. Empty segments,
  inconsistent lengths, queued datagrams and excess segments fail closed.
  Finish using a borrowed view before the callback owner calls
  `pbuf_free(p)` on every path. Outbound datagrams use atomic packet mode.
  Preserve the payload while the stack or network interface retains a
  reference, even after a successful driver return.
- **Shared memory** uses one `mailbox<N>` per direction on a coherent system
  with lock-free atomic words. `publish` copies into an empty slot and
  release-publishes its length. The consumer calls `front` and `pop` only
  after the last read. A full slot rejects a new packet. Never reset a
  live mailbox. Noncoherent DMA memory needs board-specific support.

Run `grin::validate` or `grin::decode` on the complete packet before
dispatch. No transport function authenticates messages, accepts arbitrary
fragmentation or sends replies to malformed input.

[check.cpp](check.cpp) exercises both stream modes at every offered length,
bytewise receipt, driver stalls, late tickets, timeout and disconnect at
every partial offset, malformed SPI and synthetic pbuf chains. Two threads
pass 100,000 numbered packets through a shared mailbox. [cobs.py](cobs.py)
explores another serial profile separately. Its conservative maximum
for N bytes is N + floor(N / 254) + 2 including a final zero. At 1,024
bytes that is 1,030 versus 2,050 for SLIP. For 1,024 changing gain messages
COBS used 18,432 bytes and SLIP 18,542. Retain standard SLIP unless both
peers explicitly negotiate another framing and the worst-case bound matters.

## A prepared message

[prepared.h](../include/grin/prepared.h) precomputes a literal address and
the tag for one raw 32-bit payload. For both `'i'` and `'f'`, supply the
bits in an unsigned 32-bit word. The compiler rejects a native float or
signed integer. Use [a typed method](../guide/src/guide/packet_cost.md)
for native values and `encode` for a changing signature or address.
This example needs only headers.

```cpp
#include "grin/prepared.h"
constexpr grin::byte path[] = "/gain";
using gain = grin::prepared<path, 'f'>;
static_assert(gain::size == 16);
int main() {
    grin::byte wire[gain::size]{};
    grin::bytes packet{};
    return gain::write({wire, sizeof wire}, 0x3fc0db01U, packet) ? 0 : 1;
}
```

Supply an actual terminated byte array, a disjoint result descriptor and
live exclusive destination storage. Capacity failure reports the required
length without changing either output. The specialized path checks the
whole extent once. A second generic cursor check retained an out-of-line
call in the AArch64 size build.

## Reproduction

Run from the repository root. The Linux harness uses GCC, pthreads, the
repository warnings, both check levels under C++17/20/23, a separate
ASan/UBSan build and a TSan build. When LeakSanitizer cannot run under
tracing, set `ASAN_OPTIONS=detect_leaks=0` as in the recorded local runs.

```sh
sh grin/embedded/verify.sh
python3 -m venv /tmp/grin-measure
/tmp/grin-measure/bin/python -m pip install ziglang==0.13.0 pyelftools==0.32 unicorn==2.1.4
/tmp/grin-measure/bin/python grin/embedded/measure.py > /tmp/grin-results.csv
diff -u grin/embedded/results.csv /tmp/grin-results.csv
```

[The CSV](results.csv) and [probe](probe.cpp) belong to the same source
revision. The script builds 112 separate freestanding images with Zig
0.13.0, C++17, -Os, no LTO, individual sections and ReleaseSmall linking.
It checks the symbol table, writable sections, unaligned addresses, sentinels,
success and one-byte-short paths. Integer-only probes exercise both M4 ABI
selections. M0+ executes on the M0 model. M55 links only. AArch64 executes
in both byte orders. No application startup or interrupts are included.

| Workload | M0 text | M4 text | AArch64 LE text |
|---|---:|---:|---:|
| Manual gain | 60 | 64 | 68 |
| Prefix followed by a checked cursor | 64 | 66 | 228 |
| Prepared gain | 60 | 64 | 64 |
| General encoder with the same gain | 1,154 | 1,098 | 2,224 |
| Validate one immediate bundle | 1,832 | 1,696 | 2,288 |
| SLIP stream with two escaped bytes | 738 | 766 | 1,048 |
| SPI receive | 142 | 144 | 192 |

Text is linked code in bytes. Allocated bytes sum all nonempty ELF
sections marked for loading, including constants and unwind metadata.
The M0 gain case took 81 instruction callbacks and 16 bytes of observed
stack for both manual and prepared variants. The generic encoder took 400
callbacks and 248 bytes. The M0 bundle case reached 540 bytes across its
call path. The largest observed stack displacement is a lower bound on
worst-case use. Instruction callbacks do not establish hardware cycles.

**Optional proposal under O112.** For this prepared gain probe only, try
64 text bytes, 96 allocated bytes, no writable static bytes, no unresolved
symbols and no linked runtime helpers on M0, M0+, M4 EABI and EABIHF, and
M33 at both check levels. The matching manual builds use at most 64 text
and 92 allocated bytes. The following opt-in check also tests rejection
of a missing leg, duplicate leg, incompatible configuration, oversized code,
oversized allocation, writable storage, unresolved symbols and a helper.
No automatic ceiling or embedded acceptance is implied.

```sh
python3 grin/embedded/check_budget.py --trial /tmp/grin-results.csv --self-test
```

GNU Arm, RP2350 hardware, interrupts, physical buses, USB and network
drivers, cache coherence, actual timing and full stack proofs remain
unverified. Run those checks on the intended board before deployment.

## O93 WebAssembly investigation

Use the same Python dependencies and Node.js on PATH. Run separately from
the ELF probes.

```sh
/tmp/grin-measure/bin/python grin/embedded/measure.py --wasm > /tmp/grin-wasm.csv
diff -u grin/embedded/wasm.csv /tmp/grin-wasm.csv
```

The [Wasm runner](wasm.mjs) instantiates 14 freestanding Wasm32 modules,
rejects imports, verifies a two-page memory and checks the success and
one-byte-short cases with unaligned data and canaries. The linked modules
reserve a 16 KiB stack and a fixed 128 KiB linear memory. On Node.js
24.24.0 the [recorded runs](wasm.csv) passed both check levels. The
manual and prepared encoder modules both occupied 214 bytes. Module
size includes Wasm metadata and differs from ELF text size. The experiment
does not measure browser timing or exercise an audio worklet.

The AppleClang copy-elision warning exposed several return paths in the
bundle walker. An explicit result copy kept the M0 at 1,832 bytes of code
and 540 bytes observed stack. Rebuilding from the two fields instead cost
1,864 and 548. The selected copy also changed AArch64 LE text from 2,320
to 2,288 bytes. All prepared probe counts stayed unchanged. No general
bundle budget is inferred.

## Cursor comparisons across architectures

The expanded [transfer matrix](transfers.csv) reuses the host's
[one word](../bench/word.cpp) and [four word](../bench/transfer.cpp)
probes without modifying their ABI. The harness gives each probe a byte
span at an odd address and a separate naturally aligned word array in
the target's native byte order for the four-word operations. Canaries
surround both spans. In every executed case a one-byte shortage leaves
both spans unchanged. Compare the two builds from the repository root.

```sh
/tmp/grin-measure/bin/python grin/embedded/measure.py --transfers > /tmp/transfers.csv
diff -u grin/embedded/transfers.csv /tmp/transfers.csv
/tmp/grin-measure/bin/python grin/embedded/measure.py --transfers --wasm > /tmp/transfers_wasm.csv
diff -u grin/embedded/transfers_wasm.csv /tmp/transfers_wasm.csv
```

Each cell gives linked text bytes for one write, four writes and four
reads with boundary checks, Zig 0.13.0 and the options above. Batch
processes only four-word transfers.

| Target | Manual | Cursor | Batch write and read |
|---|---|---|---|
| M0 and M0+ | 42 / 66 / 66 | 92 / 152 / 162 | 114 / 122 |
| M4 soft and hard float, M33 | 30 / 90 / 58 | 102 / 160 / 162 | 142 / 122 |
| M55, link only | 24 / 70 / 54 | 102 / 158 / 160 | 142 / 118 |
| AArch64 LE | 36 / 76 / 64 | 128 / 228 / 232 | 196 / 164 |
| AArch64 BE | 32 / 76 / 52 | 128 / 220 / 224 | 196 / 156 |

All 128 transfer images linked without writable static sections, runtime
helpers or unresolved symbols. The emulator executed 112 images with both
input lengths. The 16 M55 images are link evidence only. The audit build
adds a read-back invariant to the single-word writer. On big-endian AArch64
the cursor text for one write grew to 140 bytes and four writes to 232.
The success path took two additional callbacks per word. Other measured
transfer rows were identical across check levels. Use the batch operations
for known contiguous groups when the compact code and reduced successful
work justify a different failure offset. Keep host budgets target-specific.

The [16 additional Wasm32 modules](transfers_wasm.csv) passed the same
input and output checks on Node. Four writes occupied 411 module bytes
through a cursor and 357 in a batch. Four reads occupied 409 and 346.
The module sizes include runtime metadata and linear memory declarations.
