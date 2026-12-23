<!-- Copyright 2026 Timothy Place -->

# Fixed Schroeder section and finite windows

The [section](../../../include/catenae/schroeder_allpass.h) uses one line.
At M = 112 mono float that saves 448 bytes per section over the direct form.
The zero-filled state plus cursor takes 456 bytes on this 64-bit host. No
additional workspace or input ring is needed. Reset every state on design
replacement. A stale-state cookie would invalidate zero initialization or
require extra state and a per-call check. Keep replacement a precondition.
Independent banks pay for every line and cursor. Leave live modulation,
moving delays and caller-backed storage out of this interface.

The [implementation audit and response](../../audits/2026-12-23-schroeder-implementation-response.md)
record the corrected limits. At g = 0.5, 288 M frames must fit in 32 bits.
M is therefore at most 14,913,080. Check the whole chain's requested
tail before flushing. Its input count must fit the same 32-bit counter.

## Numeric contract

Use round-to-nearest and no fast math. For unit-bounded input put a = |g|
and h = 1−a. At |w| ≤ 4 the ideal next cell is bounded by
1−a²+4a ≤ 4−2h. With epsilon the spacing above one, the first product
errs by at most epsilon, the first sum by 6 epsilon, the next product by
6 epsilon plus propagated error and the last difference by 7 epsilon
plus propagated error. Even 32 epsilon leaves slack at h ≥ 64 epsilon.
Flushing tiny operands contributes far less than this slack. Induction
from reset therefore bounds every stored cell. This argument does not
authorize exceeding the stated input range when relying on tail metadata.

On zero input the surviving cell contracts by at most a(1+epsilon)
≤ 1−h/2. Values below 2^-96 are cleared on that update, well above the
subnormal range of either format. One block of ceil(2/h) visits per cell
reduces the bound by at least a factor of e in exact evaluation. The
slack in the contraction also covers roundoff in computing the quotient.
Use 16 blocks for practical silence (4 exp(−16) < 10^-6) and 72 for
exact drain (4 exp(−72) < 2^-96). These conservative counts replace
the minimal ideal count in the proposal. Check the integer quotient before
multiplication. At zero gain the output is the M-frame delay and drains
in M. Bound group delay about the stored DC value using both endpoints
and outward rounding. This is unrelated to added input buffering.

## Reproduce

Use the configured include paths from [the design](../../design/schroeder.md).
From the project root run the following with GCC.

```sh
for probe in check verify buffered cost; do
  g++ -std=c++17 -O2 -Wall -Wextra -Werror -ffp-contract=off -fstack-usage \
    -Ibuild/generated/include -Iinclude docs/sketches/schroeder/$probe.cpp -o /tmp/ap-$probe &&
    /tmp/ap-$probe || exit 1
done
python3 docs/sketches/schroeder/fixed.py
```

GCC 14.2 x86-64, generated configuration from the template. The standalone
verify harness passed C++17/20/23 × audit/boundary × flush on/off and
C++17 ASan/UBSan. It checks both signs, stereo, arbitrary splits, in-place,
reset, rejection, recurrence, phase-delay bounds and both tails. The
independent check covers ideal impulse energy and finite replay. The
[review](../../audits/2026-12-23-schroeder-implementation.md) adds the
actual impulse spectrum, slope, near-unit DC limit and counter example.
Four compile-fail cases reject invalid format, delay or storage and accept
their controls. The stage's GoogleTests passed locally. Full project CI,
including traceability and target builds, remains a release gate.

The isolated cost kernels omit clearing. In 10,000 calls of 80 frames
at g = 0.85 the largest absolute difference was 2.98e−7. Single/direct
symbols occupied 135/95 bytes (nm) with 8/8 bytes reported stack and
observed maxima 126/97 microseconds including host scheduling. These
outliers cannot establish relative speed or a deadline. The single line
wins on persistent storage. A Thumb Cortex-M0 freestanding Clang assembly
probe (-Os -DTARGET_ONLY) emitted four floating helper calls per sample
for single and three for direct. Direct Q15 used one muls and no multiply
helper. This says nothing about actual interrupt load or cycle headroom.

## Fixed-point decision

The integer oracle compares both realizations, both signs of 0.85,
clamped versus widened feedback, and nearest (ties away) versus
truncation toward zero at each product. Q15, Q31 and Q4.27 use 15, 31
and 30 gain fraction bits respectively. For clamped direct feedback the
difference bound is 2^B−1 for B storage bits. The maximum product with
a gain word below 2^(B−1) fits signed 2B bits. Widen **before** subtracting,
rescale before adding, then saturate. Guarded histories invalidate that
bound. Python retains all bits. The Q15 cost probe only covers clamped
direct feedback with truncation.

Across 96 trials the worst quiet errors were 5.693, 4.318 and 4.656
words respectively. Full storage range stress produced up to 371 clipped
outputs per 3,072 inputs, including values beyond nominal unity for
Q4.27. Every nearest case retained a residue after 1,024 silent visits.
Truncation reached zero in every case. After the last delayed input each
nonzero integer magnitude decreases by at least one per silent visit under
truncation and |g| < 1. This bound can be very long. No public fixed
format pending tighter drain bounds, guarded range proofs, bias and
target testing.

## Buffered decision

At W = 320, Q15, one channel, 2,000 calls per case, the following are
observations from a shared host. Each product reads two factors. Finite
reductions write one 64-bit result per lag and retain no inputs. Caller
storage includes the 640-byte window. No alignment beyond element
alignment, no overlap with writable output and no views retained.

| Operation | Products/call | State or result bytes | Mean / observed max µs |
| --- | ---: | ---: | ---: |
| Reset and replay | 36160 | 5888 | 13.0 / 376 |
| Finite 0–112 | 29832 | 904 | 22.6 / 491 |
| Eleven selected | 3028 | 88 | 1.93 / 72 |
| Continuous 80-frame hop | 9040 | 5888 | 3.14 / 134 |

The continuous row includes earlier history. Replay also clears state and
writes the mirrored past. The combined benchmark main used 9,952 stack
bytes including all fixtures. Separate dot and analyzer frames were 8
and 56 bytes. Timings include timer overhead. The Q15 sums agree exactly
with replay, including rails, zero and split input. Signed cross-correlation
swaps the inputs at negative lag. Unequal lengths use their intersection.
Windowing writes a Q30 vector with equal lengths. Both can use checked
views, but their output shape, alias rules and reductions differ. Free
functions suffice here. Keep the streaming API unchanged and defer a
public concept until a generic scheduler or caller actually needs it.
Include lag 113 for peak decisions at 112 and extend through 319 for
fallback. The benchmark measures raw sums only.

For host reuse log decode availability, last read, first write and DAC
deadline on the same clock with and without the consumer. Count copies,
scratch and deadline misses. No host trace was available. No latency
credit or embedded feasibility claim follows from these measurements.
