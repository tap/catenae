<!-- Copyright 2026 Timothy Place -->

# A Schroeder allpass and correlation over a finite window

**Implementation review, 2026-12-23.** The [audit](../audits/2026-12-23-schroeder-implementation.md)
and [response](../audits/2026-12-23-schroeder-implementation-response.md) cover the
float and double section. The [measurements](../sketches/schroeder/RESULTS.md)
record the selected realization and conservative drain policy. The
[receive study](https://github.com/tap/catedyn/pull/11) closed without an
adaptive stage. The fixed section has independent uses in reverberation
and diffusion.

**Design direction accepted 2026-12-22.** [SA1–SA4](../../PLAN.md) record the
maintainer's decisions. The [design audit response](../audits/2026-12-22-schroeder-design-response.md)
maps each original finding to its disposition.

## 1. Scope

| Question | Decision |
| --- | --- |
| What belongs here? | General filtering and analysis. The consumer owns candidate ranking, activation, transitions and peak policy. |
| What ships first? | One fixed-delay, reset-only section per branch. Fixed banks require no analyzer. |
| What follows? | A separately designed modulated section at fixed delay. A caller-backed line selected at reset needs an independent justification. Neither permits moving taps on live state. |
| What can be studied now? | A stateless finite-window calculation with explicit lags, cross-correlation reuse and a common buffered contract. Preserve reset and replay as the oracle. |

[The breakout](breakout.md) records its gain test in E22. E2 names the namespace.
The proposed revision of catedyn Y1 also admits phase chosen to control peaks.
A fixed section remains useful independently of dynamics. A downstream processor
takes the decision about which phase response best serves a signal. No reverse
dependency, audio corpus or dynamics policy belongs in the core.

## 2. The section

Use `catenae/schroeder_allpass.h` to construct a fixed section off the audio path.

```cpp
using section = catenae::schroeder_allpass<float, 2, 32>;
auto made = section::from_spec(catenae::schroeder_allpass_spec<float>{}.with_gain(0.62f));
```

- Template parameters are sample format S, channels Ch and delay M in frames.
  Require positive Ch and M. Check products and representability before sizing
  arrays, counts or latency. M is independent of caller block size. Support
  float and double first. Use +0.5 as the default, exactly representable
  and useful with either sign available. Apply CAT-STAGE-027 to every format.
- Off the audio path return `expected<section, status>` from the designer.
  Require a finite stored gain with |g| < 1 and representable tail and latency
  metadata. Refuse invalid or unreportable designs before running. Recheck the
  quantized value. Near unity, pole stability alone does not establish that
  the metadata or roundoff budget fits. Require a gap of at least 64 epsilons of S
  from unity in magnitude and an exact drain that fits 32 unsigned bits.
  Limit M to floor((2^32−1)/288) to admit the default coefficient.
  For poles close to unity in magnitude, prefer double to reduce drift.
- D34, D49, D50 and D54 apply. The trivially copyable configuration holds the
  immutable validated design. Plain state holds independent channel histories
  and one frame cursor. Declare `rests_at_zero = true` and use the trait reset.
  Use `no_workspace`. A gain change requires a fresh reset of each affected
  state, including state embedded in a chain. No live `set_design()` on the
  fixed section. Document this precondition at construction and use. Test
  replacement with reset against a new instance. Use `gain()` to read
  the fixed value. The reset precondition keeps the state zero-initializable
  without a cookie for the last design.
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
the reals with rest initial conditions. Their rounded states differ. The
implementation uses the single line to reduce persistent storage. It copies the
delayed sample directly for either signed zero coefficient.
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

### Future modulation and backing

Keep the normalized realization in a distinct stage. Study an angle
parameterization g = sin θ, s = cos θ alongside direct normalization.
Prove the balance of input, output and stored energy for changing gain,
measure finite-precision drift, and bound permitted trajectories for decay.
Orthogonality alone allows energy to remain trapped as |g| approaches one.
Test control splits, sidebands and transition artifacts. Do not count the
fixed form's gain-change witness as a supported modulation mode.

If a consumer needs arbitrary integer delays, compare template dispatch with
a D67 caller-backed variant. Validate capacity and delay before binding the
line. Bind on reset, document backing lifetime and recompute latency and tail
metadata for that design. A different delay starts a new history. This path
and coefficient modulation are independent decisions.

### Arrival, group delay and tail

Output production has no buffering delay. The phase still changes timing.
For frequency ω in radians per frame, differentiating the phase gives

```text
τ(ω) = M (1 − g²) / (1 + 2g cos(Mω) + g²)
τdc  = M (1 − g) / (1 + g)
τmin = M (1 − a) / (1 + a)       a = |g|
τmax = M (1 + a) / (1 − a)
```

Use the stored DC value as nominal latency and a deviation covering both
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
The ideal
minimum q omits roundoff. The implementation takes blocks of ceil(2/(1−a))
visits per cell, 16 blocks for the practical tail and 72 for exact silence.
The [bound](../sketches/schroeder/RESULTS.md) includes numerical clearing.
The selected composed tail must also fit the chain's flush counter (CAT-CHAIN-032). Use 10^−6 for
the practical target. For the full tail, budget the implemented recursion's
rounding and subnormal residue separately at both flush settings. A per-echo
absolute error ε contributes at most ε/(1−a). Establish ε for the actual
arithmetic and leave margin for the geometric term. Refuse unsupported designs.
Do not infer exact silence from the real-valued bound.

Before converting a computed echo count, bound q by the integer quotient
of the supported frame limit and M. Use a comparison that cannot round that
limit up. Reject nonfinite estimates and verify the rounded bound before
forming the product. Exercise adjacent representable gains at each cutoff,
including the next value below unity on 32- and 64-bit targets. Publish
format-specific acceptance limits in StrictDoc. A consumer's 0.85 search
cap has no standing in the general filter.

### Concurrent fixed-point trial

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

Do not attenuate the input automatically. Floating output keeps excursions
above unity. For q15, q31 and Q4.27, compare both recurrences with widened
intermediates, guarded state and explicit saturation. Specify each rounding
point and whether the clamped or guarded result feeds back. Count overloads
separately from in-range error. Verify exact eventual silence under both
signs and reject wrapping. Make the rail and limit-cycle witnesses in the
[audit program](../sketches/schroeder/audit/lead.cpp) regression cases.
Use the bank's true storage count, including separate input rings, until a
shared implementation has been demonstrated.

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

### Buffered operation trial (SA4)

Dense replay through K costs W(K+1) products per channel per decision, plus
reset and reduction. At W = 320 and K = 112 that is 36,160. A finite
operation visiting only lags 0, 8, 12, 16, 24, 32, 48, 64, 80, 96 and 112
takes sum(W−k) = 3,028 products. These are arithmetic counts, not cycle
measurements. The dense search cannot discover omitted extrema from this list.

Prototype a separate operation over an existing buffer alongside replay.
Compare a lag pack such as `lags<0, 8, 16, 32>` with `consecutive_lags<112>`
(inclusive of zero and 112). These are sketch spellings. Separate the window
length and optional reduction grouping from the caller's scheduling clock. Keep the existing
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
  Pin the reduction grouping in every comparison. A right neighbor at lag
  113 is needed to test an isolated maximum at 112. Define plateau handling
  downstream and include lag 319 for the full fallback at W = 320.

### Is a buffered operation a first-class concept?

Investigate this separately from the decision to provide a correlation kernel.
Try a checked input view, caller-owned result, explicit extent, scratch size,
alignment, overlap and lifetime rules. The operation consumes a complete
buffer without retaining its history or prescribing an arrival clock.
For cross-correlation, test two buffers, lag sign and direction, zero lag,
unequal extents and negative lags before sharing a vocabulary. Preserve
the existing analyzer's lag semantics. Test a second family such as windowing
to see which contracts are common. Compare simple functions with a concept
and report what new generic code the concept permits.

For a host already holding decoded frames, timestamp availability, last
input read and first output deadline. Measure incremental latency against
the unchanged host and include scratch, copies and scheduling. No streaming
stage may depend on a caller's block size to obtain future audio. Bring a
separate proposal only if the experiments support a public abstraction.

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

### Experimental roadmap

| Work | Evidence and exit |
| --- | --- |
| A. Section prototypes | Compare direct and single-line forms on identical input. Record history, configuration, stack, code size, busiest call and numerical error. Start C and D alongside A. |
| B. Float and double | Settle stored bounds, reset and latency. Add public surface, StrictDoc promises and limits, invalid type and designer probes, partition and in-place tests, stereo reset, both gain signs, phase slope, spectrum and flush under both settings. Require the normal CI matrix before release. |
| C. Fixed formats | Concurrent sketches for all three fixed formats. Measure M0 cost where hardware permits. Advance only after the range, overload and silence proofs and target regressions pass. |
| D. Buffered trials | Compare continuous sums, replay and dense and selected finite windows. Cover silence, full rails, startup, hop edges, ties and split calls. Separate mathematical differences from cost. Report whether cross-correlation and another operation justify a common concept. |
| E. Later designs | Review normalized modulation for reverberation and diffusion. Reopen caller backing only with a demonstrated use. No downstream fitted search is a prerequisite for A–D. |

A downstream pin change belongs to a separate reviewed change after upstream
release. Retain the audit record even if a proposed extension is declined.

## References

1. Schlecht, Fierro, Välimäki and Backman, [Audio Peak Reduction Using a Synced Allpass Filter](https://doi.org/10.1109/ICASSP43922.2022.9747877), ICASSP 2022, equations 1–3 and sections 3 and 5.
2. Werner, [Energy-Preserving Time-Varying Schroeder Allpass Filters](https://dafx2020.mdw.ac.at/proceedings/papers/DAFx2020_paper_59.pdf), DAFx 2020, normalized realization.
