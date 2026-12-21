<!-- Copyright 2026 Timothy Place -->

# A Schroeder allpass and correlation over a finite window

**Proposal for review.** The first consumer is the
[receive speech study in catedyn PR 10](https://github.com/tap/catedyn/pull/10).
This document proposes no change to a settled decision, a shipped header or an
existing reading. The [sketch](../sketches/schroeder/check.cpp) exercises the
current analyzer and two mathematical realizations. It is disposable evidence.

## 1. What needs deciding

| Question | Recommendation |
| --- | --- |
| What crosses the library boundary? | Add a fixed, integer-delay Schroeder section to catenae. Keep candidate generation, scoring, fades, peak policy and limiting in catedyn. |
| What does a bank need? | One independent section per branch. The fixed banks need no analyzer. |
| Does the dense search need an analyzer change? | No. Replay a buffered window from rest for a reference. Keep the existing streaming sums and their requirements unchanged. |
| What might need extending? | Measure a selected-lag finite-window operation on buffered input against replay. Add it only if cost justifies a public surface. |
| Can the coefficient or delay move in place? | Hold both constant from reset to reset. Evaluate normalized modulation separately. Delay changes require a different history. |

[The breakout](breakout.md) records its gain test in E22. E2 names the namespace.
The proposed revision of catedyn Y1 also admits phase chosen to control peaks.
A fixed section remains useful independently of dynamics. A downstream processor
takes the decision about which phase response best serves a signal. No reverse
dependency, audio corpus or dynamics policy belongs in the core.

## 2. The section

Proposed public header `catenae/schroeder_allpass.h`. An example of the requested
surface, pending review, is

```cpp
using section = catenae::schroeder_allpass<float, 2, 32>;
auto made = section::from_spec(catenae::schroeder_allpass_spec<float>{}.with_gain(0.62f));
```

- Template parameters are sample format S, channels Ch and delay M in frames.
  Require positive Ch and M. Check products and representability before sizing
  arrays, counts or latency. M is independent of caller block size. Support
  float and double first. Propose +0.5 as the default, exactly representable
  and useful with either sign available. Apply CAT-STAGE-027 to every format.
- Off the audio path return `expected<section, status>` from the designer.
  Require a finite stored gain with |g| < 1 and representable tail and latency
  metadata. Refuse invalid or unreportable designs before running. Recheck the
  quantized value. Near unity, pole stability alone does not establish that
  the metadata or roundoff budget fits. Make the admissible range a tested
  requirement per format before shipping.
- D34, D49, D50 and D54 apply. The trivially copyable configuration holds the
  immutable validated design. Plain state holds independent channel histories
  and one frame cursor. Declare `rests_at_zero = true` and use the trait reset.
  Use `no_workspace`. Do not swap a configuration onto live recursive state.
- Opt in via `is_stage`. One interleaved input and output port of the same
  format and width. Ratio 1:1, input group and output quantum one, maximum
  lead and shortfall zero. Consume and emit every frame, including a zero
  length call that changes nothing. Read before writing for in-place use.
  No key or controls. No allocation, failure, trigonometry or iteration
  depending on sample values in `run`. Respect the audit check for the host
  flush setting. The designer owns derived numbers.

### Equation and implementation choices

Use the sign convention of Schlecht et al. [1]. With D = z to the power −M,

```text
H = (g + D) / (1 + g D)
y[n] = x[n-M] + g (x[n] - y[n-M])
```

A feedback delay with a wet mix is not interchangeable unless its coefficients
and timing realize this exact transfer. The direct expression costs one multiply,
one subtraction and one addition per sample per channel. It retains two M-frame
histories. The alternative below reads w from a single M-frame line, computes
the output and writes u back to the same slot before advancing.

```text
y = g x + w
u = x - g y
```

That costs two multiplies and one line. The two forms are equivalent over
the reals with rest initial conditions. Their rounded states differ. Benchmark
both in the sketch phase and choose one per documented contract before freezing
any bit-level tests. Start with direct form for the one-multiply trial.
For B independent direct sections count 2 Ch sum(M_i) stored samples, plus
cursors and padding. The downstream shared-input estimate assumes a specialized
bank and cannot be charged to independent stage instances. Measure before
introducing shared storage or a bank abstraction. D43 parallel groups channels
and does not fan out one input to several candidates.

For comparison Werner [2] gives a normalized realization. With s = sqrt(1−g²),
use y = g x + s w and u = s x − g w. The matrix is orthogonal, so y² + u² =
x² + w² even as g varies in exact arithmetic with a fixed line. Reversing the
sign convention exchanges the signs on the diagonal. The direct recurrence
with a changing g does not provide this invariant. A future modulated design
would need normalization error bounds, a control contract and tests for each
format. No realization makes changing a delay tap or fading two outputs
energy-preserving in general.

### Arrival, group delay and tail

Output production has no buffering delay. The phase still changes timing.
For frequency ω in radians per frame, differentiating the phase gives

```text
τ(ω) = M (1 − g²) / (1 + 2g cos(Mω) + g²)
τdc  = M (1 − g) / (1 + g)
τmin = M (1 − a) / (1 + a)       a = |g|
τmax = M (1 + a) / (1 − a)
```

Propose the stored DC value as nominal latency and a deviation covering both
extrema, rounded outward about the stored nominal. The type has no exact
latency and cannot promise automatic alignment. At g = 0 the individual
design is an exact M-frame delay with zero deviation if representable. This
does not change the type. Use `delay` for an exact-latency type or
`parallel<A, B, align::by_caller>` where appropriate. Phase differences
remain frequency dependent.

The impulse is g at zero, (1−g²)(−g)^(j−1) at jM for j ≥ 1 and zero elsewhere.
The absolute impulse sum is 1 + 2a. This bounds output for arbitrary unit-bounded
input and explains why unit magnitude response does not ensure headroom.
After qM silent frames every subsequent sample is bounded in exact arithmetic by
(1+a) a^q, the remaining absolute impulse sum. For g = 0 drain M frames.
Otherwise choose the smallest nonnegative q satisfying the desired bound,
verify the inequality after rounding and check qM for overflow. Use 10^−6 for
the practical target. For the full tail, budget the implemented recursion's
rounding and subnormal residue separately at both flush settings. A per-echo
absolute error ε contributes at most ε/(1−a). Establish ε for the actual
arithmetic and leave margin for the geometric term. Refuse unsupported designs.
Do not infer exact silence from the real-valued bound.

### Fixed point is a separate gate

For Q15 input and saturated Q15 output histories the difference spans
−65535 through 65535. At |g_word| ≤ 32767 the product fits signed 32 bits.
Adding a delayed sample scaled by 32768 before rescaling can exceed that
range. Widen the sum or prove a rescale-first variant, including its rounding
and saturation. If histories instead keep guard bits, redo the product proof.
Never wrap. In silence, nearest rounding can sustain a one-word orbit.
Test truncation toward zero on decay, its bias and the exact silence deadline
before accepting a fixed design. Separate overload behavior from tests of
allpass fidelity. Repeat range analysis for q31 and Q4.27. On Cortex-M0
measure both multiply cost and compiler helper calls, history traffic, code
size, stack and the busiest callback on the intended part.

## 3. Two meanings of a window

[CAT-AUTOCORRELATION-001](../../requirements/autocorrelation.sdoc) fixes the
current behavior. For a window starting at b, length W, and lag k ≥ 0,

```text
stream[k] = sum for i = 0 .. W-1 of x[b+i] x[b+i-k]
finite[k] = sum for i = k .. W-1 of x[b+i] x[b+i-k]
```

Before reset the samples are zero. In a running stream only the later factor
in time must lie in the window. The finite sum requires both. For history
[0, −3, 0, 3] and window [1, 0, 1, 0] the stream gives [2, 3, 1, 0], the
finite sum [2, 0, 1, 0]. The strongest absolute nonzero lag changes from 1
to 2. Dividing by lag zero cannot fix it. Preserve the original reading,
including possible ratios above one and the silent-channel convention.

### Use the public analyzer first

For a 320-frame analysis every 80 or 160 frames, retain the input window.
At each decision start an independent
`autocorrelation<S, Ch, MaxLag, Hop, 320>` at rest. Feed only that window
oldest first, then read the latest result. At startup feed the available
whole hops or left-pad with silence. Never reset an analyzer serving another
consumer. For each k the first k products see zero history. The rest are
exactly the finite products. This uses the analyzer's existing sum order,
product scaling and off-path normalization. For Q15 the sketch checks every
lag through 112. Compare floating-point rankings separately near ties.

The 7 ms limit at 16 kHz is 112 frames. This covers the bank-independent
sparse trial. The fitted reference also looks beyond the limit for a fallback
extremum and needs a neighbor to classify an endpoint. For complete parity
replay through W−1 or explicitly request a second longer search. Keep
peak picking, polarity, the fallback divisor and tie breaking in catedyn.

### Conditional extension for selected lags

Dense replay through K costs W(K+1) products per channel per decision, plus
reset and reduction. At W = 320 and K = 112 that is 36,160. A finite
operation visiting only lags 0, 8, 12, 16, 24, 32, 48, 64, 80, 96 and 112
takes sum(W−k) = 3,028 products. These are arithmetic counts, not cycle
measurements. The dense search cannot discover omitted extrema from this list.

If replay misses a measured deadline or memory budget, prototype a separate
buffered operation in the same public analyzer family, provisionally
`finite_autocorrelation<S, Ch, Hop, Window, Lags...>`. Keep the existing
template, result indexing, state layout and CAT-AUTOCORRELATION-001 through
003 intact. Prefer this stateless operation over another stream state when
the caller already holds the audio.

- Require a nonempty increasing unique lag pack beginning at zero, each lag
  below Window. Keep the existing format, window and whole-hop restrictions.
  Reject bad packs at compile time. Return raw sums by channel and pack index
  with a constexpr index-to-lag map. Never overload the meaning of result[k].
- Take a checked span of exactly Window × Ch interleaved values in chronological
  order and caller-owned output. No retained history or allocations. Accumulate
  in the existing hop order with Window-based scaling even for a shorter lag
  overlap. Model missing history as zeros. Match replay for each selected lag
  with contraction disabled. Keep any normalization off the audio path.
- Compare worst-boundary cost with replay and the existing continuous analyzer
  at identical semantics where applicable. Record total products, data moves,
  RAM, stack and time. A lower average can still miss the deadline. A caller
  needing resumable work should first trial partitioning the lag list.
  If the fixed bank wins or replay fits, defer this extension.

## 4. Evidence and order of work

From a configured checkout, run the independent sketch (GCC or Clang).

```sh
cmake -S . -B build -DCATENAE_CHECKS=boundary
c++ -std=c++17 -O2 -Wall -Wextra -Werror -ffp-contract=off -fno-exceptions -fno-rtti \
  -Ibuild/generated/include -Iinclude docs/sketches/schroeder/check.cpp -o /tmp/schroeder-check
/tmp/schroeder-check
```

Repeat with audit and C++20 and 23. The standalone sketch supplies its own
check handler. It tests the header, the distinction above, Q15 replay at
both hops and ideal impulse samples and energy for two section realizations.
It does not exercise a production allpass.

1. Review the proposed surface, default, delay metadata and representation.
   Benchmark both recurrences against the downstream storage estimate.
2. Add float and double with StrictDoc promises and limits, public inclusion,
   designer rejection cases, invalid template probes and stage trait tests.
   Check arbitrary partitions, in-place stereo isolation, reset and wrap,
   impulse signs, DC and Nyquist, spectral flatness, numerical phase slope,
   full-scale adversarial history, both tails and both flush settings.
3. Gate fixed formats on explicit arithmetic and residue proofs, saturation
   cases, target counts and the normal CI matrix. Benchmark the separate
   selected-lag trial only if justified. Require parity with replay at
   startup, hop boundaries, falling levels, silence and full-scale extremes.
4. After review and release, let catedyn advance its pin and repeat its
   paired receive trials through the public API. Keep bank choice and product
   latency acceptance downstream.

## References

1. Schlecht, Fierro, Välimäki and Backman, [Audio Peak Reduction Using a Synced Allpass Filter](https://doi.org/10.1109/ICASSP43922.2022.9747877), ICASSP 2022, equations 1–3 and sections 3 and 5.
2. Werner, [Energy-Preserving Time-Varying Schroeder Allpass Filters](https://dafx2020.mdw.ac.at/proceedings/papers/DAFx2020_paper_59.pdf), DAFx 2020, normalized realization.
