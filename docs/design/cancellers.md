<!-- Copyright 2026 Timothy Place -->

# The cancellers: their design

This is the design of milestone CC: adaptive cancellation of the path from a reference to a
microphone. It covers echo, where the reference is the far end, and feedback, where it is the
loudspeaker feed the system itself plays. It is carried from MuTap and redesigned so the pieces
compose as catenae's stages do. It proposes D60 (numbered when it lands) and CC's row in `PLAN.md`
section 10; until the maintainer accepts them, nothing here is decided except what section 2 lists
as his choices. Where this document and `PLAN.md` disagree, `PLAN.md` is right.

It is a working document, at the level of the shapes, the contracts, the files, the evidence and
the order of work. The arithmetic of every carried algorithm is MuTap's at `c6ce7a7` (MuTap's
`main`, 2026-10-14), cited by file and not restated; where this design changes that arithmetic,
the change is stated here and its moved numbers are re-measured. When a pull request lands, what
it settled moves to the cards, the requirements and the contract pages, and this document says so;
when CC is done the document is evidence, as `docs/fit.md` is.

Contents: 1 scope and sources; 2 what the maintainer chose; 3 what MuTap has and where it goes;
4 the shape; 5 `canceller`; 6 `residual_suppressor`; 7 `feedback_loop`; 8 the forward path's
stages; 9 formats, bits and the oracle; 10 the explorations; 11 the evidence; 12 the pull
requests; 13 MuTap's retirement; 14 what is open; 15 what would stop the work.


## 1. Scope and sources

**In.** A stage that cancels the paths from R reference channels to M microphone channels by a
partitioned-block frequency-domain adaptive filter, with two update rules (a diagonalized Kalman
filter and NLMS with its adaptation control), prewhitening by a near-end model for a closed loop,
a shadow canceller and a rescue after a path change, and a howl guard. The residual-echo
suppressor with comfort noise that follows it on the echo side. A combinator that closes a
loudspeaker-to-microphone loop around a canceller and any forward chain. A frequency shifter, a
howl detector and a spectral reverb as stages of their own. Several references, measured first
for feedback (several loudspeaker feeds). `float` and `double`. Each piece's requirements,
battery, harness rows, C ABI section, notebook and guide chapter.

**Out.** The learned residual suppressor (MuTap's `nn_suppressor`): its place is kept, as a stage
with the suppressor's ports, and it is designed after D33 and a dense/GRU kernel are settled
(section 2, C4). Fixed point, which section 9.1 sketches and does not design. A run-time delay as a
stage (D43 stays deferred: the loop's reference delay is a value inside its own design). Anything
MuTap has that serves its Max externals alone (`afc_stage_ref`'s type erasure, the presets'
`sample_rate` field kept "for the host").

**Sources.** The papers MuTap implements, each cited in the header that carries it:

- PEM prewhitening for a closed loop: G. Rombouts, T. van Waterschoot, M. Moonen, "Robust and
  efficient implementation of the PEM-AFROW algorithm for acoustic feedback cancellation",
  J. Audio Eng. Soc. 55(11), 2007; A. Spriet, I. Proudler, M. Moonen, J. Wouters, "Adaptive
  feedback cancellation in hearing aids with linear prediction of the desired signal", IEEE
  Trans. Signal Process. 53(10), 2005.
- The FDAF-PEM framework and the IPC measure: J. M. Gil-Cacho, T. van Waterschoot, M. Moonen,
  S. H. Jensen, "A frequency-domain adaptive filter (FDAF) prediction error method (PEM)
  framework for double-talk-robust acoustic echo cancellation", IEEE/ACM TASLP 22(12), 2014.
- The partitioned-block frequency-domain Kalman filter: G. Enzner, P. Vary, "Frequency-domain
  adaptive Kalman filter for acoustic echo control in hands-free telephones", Signal Processing
  86(6), 2006; F. Kuech, E. Mabande, G. Enzner, "State-space architecture of the
  partitioned-block-based acoustic echo controller", ICASSP 2014; G. Bernardi, T. van
  Waterschoot, J. Wouters, M. Moonen, its PEM-wrapped form for feedback, IEEE/ACM TASLP 25(9),
  2017.
- The shadow comparator: K. Ochiai, T. Araseki, T. Ogihara, IEEE Trans. Commun. 25(6), 1977.
- The suppressor's noise floor: R. Martin, "Noise power spectral density estimation based on
  optimal smoothing and minimum statistics", IEEE Trans. Speech Audio Process. 9(5), 2001.
- Frequency shifting against howl: M. R. Schroeder, "Improvement of acoustic-feedback stability
  by frequency shifting", JASA 36(9), 1964; E. Berdahl, D. Harris, "Frequency shifting for
  acoustic howling suppression", DAFx 2010.

New to this design, each to be read before the part that rests on it is written (section 14
lists them as open where a choice depends on them):

- Several references and their non-uniqueness: M. M. Sondhi, D. R. Morgan, J. L. Hall,
  "Stereophonic acoustic echo cancellation — an overview of the fundamental problem", IEEE
  Signal Process. Lett. 2(8), 1995; J. Benesty, D. R. Morgan, M. M. Sondhi, "A better
  understanding and an improved solution to the specific problems of stereophonic acoustic echo
  cancellation", IEEE Trans. Speech Audio Process. 6(2), 1998; H. Buchner, J. Benesty,
  W. Kellermann, "Generalized multichannel frequency-domain adaptive filtering", Signal
  Processing 85(3), 2005; and the multichannel Kalman form MuTap's prior-art note lists (S. Malik,
  G. Enzner, IEEE TASLP 20(7), 2012).
- The subband measurement (section 10.2): Y. Avargel, I. Cohen, "System identification in the
  short-time Fourier transform domain with crossband filtering", IEEE TASLP 15(4), 2007.
- An allpass Hilbert pair from a published design, in place of MuTap's coefficients (section
  8.1): P. A. Regalia, S. K. Mitra, P. P. Vaidyanathan, "The digital all-pass filter: a versatile
  signal processing building block", Proc. IEEE 76(1), 1988.

**From MuTap at `c6ce7a7`.** A port, not a copy, as DspTap's and SampleRateTap's files were:
each carried file is rewritten to catenae's contracts and recorded in `NOTICE.md` with MuTap's
commit, and its fixes are made here alone once MuTap is retired (section 13). MuTap is MIT; the
banner here is catenae's, with no licence identifier (D33).


## 2. What the maintainer chose, 2026-12-08

Before this document was written, in the interview of 2026-12-08. Each is carried where the last
column says.

| | Question | Chosen | Here |
|---|---|---|---|
| C1 | What happens to MuTap and MuTap-Max | MuTap is retired, as DspTap and SampleRateTap were (D15): catenae is the one home, MuTap-Max moves onto it, MuTap's library is frozen at a commit `NOTICE.md` names, once catenae's versions pass the carried battery | 13 |
| C2 | Where the howl guard lives | A policy of the canceller (a template argument), writing guarded residuals; it may move out once control inputs (`PLAN.md` section 13) are decided | 5.8 |
| C3 | The feedback reference delay | A value in the combinator's design, its storage sized by a compile-time maximum in its type, changed by `set_design()` between calls; D43 stays deferred | 7.2 |
| C4 | The learned suppressor | Later, outside this document; its ports are kept open | 1, 6.5 |
| C5 | Formats | `float` and `double`; what a q31 canceller would need is sketched so the types leave room | 9.1 |
| C6 | The rescue's trigger, which in MuTap is a later stage's statistic | The canceller measures its own convergence and owns the rescue and the shadow; the moved numbers are re-measured | 5.7 |
| C7 | The port's first check | MuTap's output bits first, where the arithmetic is unchanged, MuTap's x86-64 fingerprints the oracle; each redesign step lands after, its moved numbers recorded | 9.3, 12 |
| C8 | Which side after the canceller | Feedback first, then echo | 12 |
| C9 | How much of MuTap's evidence carries, and where it runs | Every measured claim becomes a requirement with a test; the full claims battery runs in images of its own on one Linux leg at `boundary`; every leg and level runs the contract tests and quick single-seed checks | 11 |
| C10 | A non-finite input | catenae's usual rule: it poisons the adapted state until `reset()`; the stage never resets itself | 5.12 |
| C11 | More than one reference | Designed for several in this milestone | 5.5 |
| C12 | Which use of several references first | Feedback: several loudspeaker feeds, decorrelated by a frequency shift per feed | 5.5, 7.7 |
| C13 | Anything for a non-finite state | A reading in the state that a block or the filter went non-finite, so a host can see it and reset; no reset by the stage | 5.12 |
| C14 | The adaptive cores | Both, Kalman first, NLMS with its control stack after it in the same milestone | 5.3, 12 |
| C15 | The explorations | All four: the pitch search by transform, a measured subband canceller, catenae's windows and noise in the suppressor, one reference ring for every microphone | 10 |
| C16 | The forward path's stages | The frequency shifter, the howl detector (also as an analyzer), the spectral reverb, and the reverb mixes written as `parallel` and `mix` | 8 |
| C17 | Names | `canceller`, `feedback_loop` | throughout |
| C18 | Review | This document is audited adversarially before it is brought to him, as `svf`'s was | `docs/audits/` |


## 3. What MuTap has, and where it goes

MuTap's library is 17 headers, 7,988 lines (`wc -l include/mutap/*.h` at `c6ce7a7`); its tests
18,931 lines and their support 5,870 (`wc -l tests/*.cpp`, `wc -l tests/support/*`); its claims
register, `docs/claims.md`, 127 rows (`grep -c '^| [0-9]' docs/claims.md`).

| MuTap | Lines | In catenae |
|---|---:|---|
| `fdaf.h`: `partitioned_fdaf`, NLMS with the IPC stack | 503 | the `nlms` core of `canceller` (5.3) |
| `fd_kalman.h`: `partitioned_fdkf` | 652 | the `kalman` core of `canceller` (5.3) |
| `lpc.h`: Levinson, `lpc_predictor`, `speech_predictor`, `warped_lpc_predictor` | 467 | `canceller`'s prewhitening policies (5.4); Levinson and the pitch search in the compiled core |
| `pem_afc.h`: `pem_afc`, the shadow statistic | 449 | `canceller` with prewhitening (5.4, 5.7) |
| `postfilter.h`: `residual_suppressor`, `aec_chain`, `aec_chain_preset` | 1,300 | `residual_suppressor` (6); `aec_chain` becomes `canceller | residual_suppressor`; its shadow and rescue move into `canceller` (5.7), its receive guard into the suppressor (6.3); the preset into `make()` |
| `afc_chain.h`: `afc_chain`, `afc_stage_ref` | 536 | `feedback_loop` (7); the type-erased slots become the `Forward` chain |
| `afc_preset.h` | 157 | `canceller::make()` and `feedback_loop`'s design from a spec in seconds and hertz (5.9) |
| `howl_guard.h` | 1,240 | the `howl_guard` policy of `canceller` (5.8); its bus stage becomes the loop's bus gain (7.5) |
| `howl_detector.h` | 749 | `howl_detector`, an analyzer (8.2), held by the guard per microphone |
| `frequency_shifter.h` | 288 | `frequency_shifter`, a stage (8.1) |
| `spectral_reverb.h` | 384 | `spectral_reverb`, a block stage (8.3) |
| `reverb_stage.h`: `reverb_mix`, `shifted_dry_mix` | 296 | no code: `parallel` and `mix` (8.4) |
| `watchdog.h` | 166 | not carried: C10 and C13 replace it (5.12) |
| `nn_suppressor.h`, `nn_chain.h` | 588 | not in CC (C4) |
| `fft.h` | 184 | not carried: catenae's FFT (9.3) |
| `mutap.h` | 29 | not carried: `catenae/catenae.h` names the new headers |

And outside the library: `tests/support/` (the closed-loop and open-loop simulators, the rooms,
the loudspeaker band, the ITU signals and levels, the guard's and the two-microphone rigs) and
`tests/fixtures/` (three modelled rooms) carry with the battery (11.2); `tools/fixtures/` (the
room generator) carries as a host tool beside `tools/reference/`; `tools/capi/` and the notebooks
become catenae's C ABI sections and notebooks (12.7); `tools/ml/` stays with C4; MuTap's
prior-art record (`THIRD_PARTY_NOTICES.md`, the literature search of 2026-10) is section 14's O5.


## 4. The shape

### 4.1 Three pieces and what crosses between them

```
echo:      [refs | mics] --canceller--> [refs | residuals | estimates] --residual_suppressor--> [sends]

feedback:  [mics | aux] --feedback_loop<canceller, Forward>--> [feeds]
                               |                                  |
                               +-- refs = feeds, delayed <--------+
```

One `canceller` serves both: in the echo chain its references are channels of the caller's input;
in the feedback loop the combinator fills them from its own output, delayed. Everything that
passes between pieces passes forward, as channels of a port. MuTap had four links that went
another way, and each is placed so that none does:

| MuTap's link | Here |
|---|---|
| `aec_chain`'s rescue: the suppressor's `echo_explained()` lifts the canceller's uncertainty | the canceller computes its own explained ratio and owns the rescue (5.7) |
| `howl_guard::analyze()` reads each canceller's two statistics | the guard is a policy inside the canceller (5.8) |
| the guard's bus stage, after the reverb, reads the guard's ducks | the loop applies the guard's bus gain to its output (7.5) |
| `spectral_reverb::reshape()` reads the canceller's path estimate | the host reads the estimate from the canceller's state and sets the reverb's design between calls (8.3) |

### 4.2 Why the canceller is one stage

Overlap-save adaptive filtering goes between the domains twice inside every block: the reference
segment's spectrum times each partition's filter, summed, back to time, its second half the
estimate; the subtraction from the microphone in time; the error block zero-padded and
transformed; the update in frequency; and, with the gradient constraint, each partition back to
time and forward again (`fdaf.h` `process_block`, `fd_kalman.h` likewise). So it cannot sit
between `stft` and `istft`, whose frames are windowed and overlap-added. An STFT-domain canceller
could (`stft | canceller | suppressor | istft`), at the cost section 10.2 measures before anything
rests on it. The suppressor stays a stage of its own too: it applies its gains as an
overlap-save filter that adds no latency to the canceller's block, where an `stft` region would
add its segment.

### 4.3 The two chains, written

A sketch; the template arguments are section 5's and 7's, the designs elided.

```cpp
// Echo: one far end and one microphone, channels 0 and 1.
using echo_canceller = catenae::canceller<float, 1, 1, 64, 16, catenae::kalman>;
using suppressor     = catenae::residual_suppressor<float, 1, 1, 64, 8>;
constexpr auto aec   = catenae::chain(catenae::steady{echo_canceller{echo_design} | suppressor{post_design}});

// Feedback: two microphones and a backing track in, one loudspeaker feed out.
using afc_canceller = catenae::canceller<float, 1, 2, 64, 16, catenae::kalman,
                                         catenae::speech_prewhitening<float, 16, 400, 1024>,
                                         catenae::howl_guard<float, 2>>;
constexpr auto forward = catenae::mix<float, 6, 2>{to_bus_and_aux}       // residuals summed; aux kept
                         | catenae::parallel<decltype(voice), decltype(aux_delay),
                                             catenae::align::by_caller>{voice, aux_delay}
                         | catenae::mix<float, 2, 1>{bus_plus_aux};
using loop = catenae::feedback_loop<afc_canceller, decltype(forward), 4800, 1>;
constexpr auto afc = catenae::chain(catenae::steady{loop{afc_canceller{afc_design}, forward, loop_design}});
```

`voice` is any frame-synchronous mono chain: a `frequency_shifter`, an EQ, a `compressor`, a
`limiter`, a `delay`.


## 5. `canceller`

### 5.1 Its type and ports

```cpp
template <typename S, std::size_t Refs, std::size_t Mics, std::size_t Block, std::size_t Partitions,
          typename Core = kalman, typename Prewhitening = no_prewhitening, typename Guard = no_guard,
          std::size_t ShadowPartitions = 2>
class canceller;
```

| | |
|---|---|
| Input | `port<S, Refs + Mics>`: the references, then the microphones |
| Output | `port<S, Refs + 2 Mics>`: the references as they came, then each microphone's residual, then each microphone's echo estimate |
| Formats | `float`, `double`; `is_stage` false for any other (D29) |
| `Block` | a power of two, 16 to 2048 (so `2 Block` is a length every back end transforms, CMSIS-DSP's 32 to 4096 included) |
| `Partitions` | at least 1; the filter is `Partitions * Block` frames long per reference and microphone |
| `ShadowPartitions` | 0 (none) to `Partitions`; a guard needs at least 1 (asserted) |

The output port is the same whatever the policies, so a stage after it is written once: a guard
scales the residuals in place (5.8), and the estimates and references are what the suppressor
reads (6.1). In the feedback loop the first stage of `Forward` keeps what it needs, usually a
`mix` that sums the residuals.

Interleaved, as catenae's stages are by default; the stage de-interleaves its block into per-channel
segments as `fft_fir` does.

### 5.2 Framing, arrival, latency, tail

A block stage, as `fft_fir` is: it gathers `Block` frames in its state and does all of a block's
work on the call that completes it.

| | |
|---|---|
| `input_group` | `Block` |
| `max_shortfall`, `max_lead` | `Block - 1`, 0 |
| `output_quantum` | `Block` |
| `is_in_place` | false |
| Latency | exactly 0 frames, the waiting for a block apart: a residual frame is its microphone frame less the estimate for it |
| Tail | `(Partitions + 1) * Block - 1` frames: after that many zero frames of every channel the estimates, and so every output, are exactly 0 |
| Residue | none |

**A flush adapts the filter.** Zero frames through a canceller whose reference history is not yet
zero give a residual of minus the estimate, and the update takes it as a path change toward
silence. The filter after a flush is not the one before; a caller who means to keep it does not
flush, and the card states it (a limit). The tail above holds: once the history is zero, so is
every estimate, whatever the filter.

### 5.3 The cores

`Core` is a tag that selects the update and the state it needs; its parameters are in the
canceller's design (5.9). The arithmetic is MuTap's.

- **`kalman`**: `fd_kalman.h`'s diagonalized partitioned-block Kalman filter. Per bin, partition
  and reference: the state variance P, predicted by `A^2 P + (1 - A^2)|W|^2`; the innovation's
  power `sum |U|^2 P + Psi_s + eps`; the gain; P decremented by `c |U|^2 P / denom` with `c` 1/2
  under the gradient constraint. The near-end PSD `Psi_s` smoothed from the residual; the
  transient floor (off by default) and the novelty discount (off by default) as MuTap has them;
  `uncertainty_ratio` (sum P over sum P at reset) and the uncertainty lift (5.7). No step size.
- **`nlms`**: `fdaf.h`'s normalized update with the gradient constraint, the per-bin power
  smoothing, the variable (relative) regularization, the IPC from smoothed coherence corrected
  for chance, IPC-scaled steps, the freeze threshold and the transient gate. The IPC is a reading.

Both run the gradient constraint by default (two transforms per partition per block), as MuTap's
do; the design can turn it off, as MuTap's config can.

### 5.4 Prewhitening

`Prewhitening` is a policy type that carries its storage as template arguments and its values in
the canceller's design:

| Policy | Storage arguments | MuTap |
|---|---|---|
| `no_prewhitening` | none | the raw cores, what `aec_chain` runs |
| `lpc_prewhitening<S, Order, Window>` | the order; the analysis window in frames | `lpc_predictor` |
| `speech_prewhitening<S, Order, MaxLag, Window>` | and the longest pitch lag | `speech_predictor`, the default for feedback |
| `warped_prewhitening<S, Order, Window>` | | `warped_lpc_predictor` |

With a predictor, the canceller is MuTap's `pem_afc`: it cancels on the raw signals with the
filter the core learns, and the core adapts on the pair prefiltered by the near-end model `A(q)`,
re-fitted each block by linear prediction of a window of the residual. So with prewhitening it
keeps two reference rings, the raw one for cancellation and the prewhitened one, per microphone,
for adaptation (each microphone's residual fits its own model).

The pitch lags are frames at the design's rate: `make()` takes them from a spec in hertz (MuTap's
preset: 120 to 1,500 Hz, rounded) and refuses a rate whose longest lag exceeds `MaxLag` or whose
window is less than twice it. At 48 kHz the lags are 32 to 400 frames and the window 1,024
(MuTap's defaults); at 96 kHz they need `MaxLag` 800 and a window of 2,048.

### 5.5 Several references

The filter of microphone m is `Refs * Partitions` partitions: partition p of reference r is
`W[m][r][p]`. The estimate is the sum over r and p of `U[r][p] W[m][r][p]`, and each core's update
takes the references' partitions as more partitions of one filter:

- `kalman`: the innovation's power sums `|U[r][p]|^2 P[m][r][p]` over r and p; each partition's
  gain is its own `P / denom`. This is the diagonal approximation extended across references. It
  is exact for references uncorrelated in each bin and approximate otherwise; with correlated
  references the filters are not unique (Sondhi, Morgan and Hall) and the diagonal form's
  behaviour then is what the measurement of 7.7 says, not something this design claims.
- `nlms`: the normalizer sums the regressor power over r and p, as `fdaf.h`'s sums it over p.

At `Refs = 1` both are MuTap's arithmetic exactly, which is what the oracle checks (9.3). A joint
update across references (Buchner, Benesty and Kellermann; Malik and Enzner) is not designed here:
it is what 7.7's measurement could ask for.

### 5.6 Several microphones, one reference ring

MuTap's `afc_chain` runs one canceller per microphone, and each transforms the same reference
into a ring of its own. Here the raw reference ring is one, `Refs * Partitions` spectra, read by
every microphone's estimate. It moves no bits: the spectra are the same values, computed once.
The prewhitened rings stay one per microphone (5.4), so the saving is a forward transform per
reference per block and one ring per microphone after the first, wholly in the echo chain, and
the cancellation ring only in the feedback loop.

### 5.7 The shadow, the convergence latch and the rescue

The canceller owns everything that acts on its own state. With `ShadowPartitions` above 0 it runs
a small Kalman canceller of that many partitions per microphone on the same adaptation pair, with
its own transition (MuTap's 0.999), and keeps both residuals' smoothed powers; their ratio is
MuTap's `shadow_residual_ratio()`.

Where MuTap's rescue read the suppressor's `echo_explained()` (the smoothed power of the estimate
over that of the microphone, on the suppressor's Hann-windowed analysis spectra), the canceller
computes the same ratio of its own: the one-pole smoothed block power of each microphone's
estimate over that of the microphone, over its own block, rectangular, at a time constant its spec
gives in seconds. From that ratio, per microphone:

- **the latch**: converged once the ratio has stayed above `converge_ratio` (MuTap's 0.9) for
  `converge_hold` (MuTap's 20 blocks at block 256 and 48 kHz, 107 ms); it never unlatches;
- **the drop rescue**: once latched, receive active, and not cooling down, the ratio above
  `1 / drop_ratio` (MuTap's 2) for `rescue_hold` lifts the core's uncertainty once
  (`reinflate_uncertainty()`), then cools down for `rescue_cooldown`;
- **the shadow rescue**: the shadow out-cancels the main by `shadow_ratio` (MuTap's 3 dB) for
  `shadow_hold`, the same lift and cooldown.

Receive activity is MuTap's tracker on the references' block power against a floor that falls
fast and rises slowly. Both rescues need the Kalman core (the lift is of its variance); with
`nlms` the design's rescue fields are refused by `make()`.

**What moves.** The ratio is taken on other frames than MuTap's (the canceller's block,
rectangular, against the suppressor's eight-block Hann window), so the latch and the drop rescue
fire on other blocks. The G.168-adapted path-change rows (claims 96 to 102) are re-measured
against MuTap's figures; the suppressor's own latch (6.3) is separate and the battery reports
where the two disagree.

### 5.8 The guard

`Guard` is `no_guard` or `howl_guard<S, Mics, Detector = howl_detector<S, ...>>`, MuTap's
`howl_guard.h` as a policy. Per microphone it holds a `Detector`'s state (8.2) and the guard's
state machine (arming, open, open capped, ducked, releasing, latched), its strikes, timers and
ramps. Each block, after the cancellation:

1. each microphone's detector runs over its residual;
2. each microphone's verdict is read from its two statistics, `uncertainty_ratio` and the shadow
   ratio, against its thresholds;
3. the guard's update runs across the microphones (the per-microphone attribution of a shared
   howl, the fallback);
4. each residual is scaled by its microphone's gain, ramped in dB as MuTap ramps it.

So the guard needs the Kalman core and a shadow (asserted). Its policy (MuTap's `guard_policy`),
its cap and each microphone's two thresholds are part of the canceller's design.

MuTap's host calls `clear()` (strikes and level back to 0) and starts and ends a soundcheck
(`calibrate_begin()`, sampling each microphone's statistics into histograms whose medians plus a
margin become its thresholds). catenae has one setter, `set_design()`. How a command reaches a
stage is section 14's O1; the proposal is a generation count in the design for each command,
which the stage acts on when it differs from the count its state last saw, so a command is a
design posted like any other. The soundcheck's histograms are state; its result is a reading the
host writes back into the design's thresholds.

The guard's bus stage, which in MuTap ducks the bus after the reverb, is the loop's (7.5): the
guard publishes the deepest duck among its microphones as a gain in its state.

### 5.9 The design, the spec, `make()`

`canceller_design<S, Refs, Mics, Core, Prewhitening, Guard>` holds every value MuTap's configs
hold that is not a size: the core's (the Kalman filter's transition, smoothing, initial
uncertainty, regularization, transient floor and novelty discount; or NLMS's step, smoothing,
regularizations and IPC fields), the prewhitening's (order in use, ridge, lags, warping), the
shadow's transition and smoothing, the latch and rescue fields, whether to adapt, the guard's
policy, cap and thresholds, and the command counts. An aggregate with a `with_<member>()` for
each (CAT-STAGE-015).

`canceller_spec` is the same in physical units: times in seconds and frequencies in hertz, at a
sample rate. `canceller<...>::make(spec)` returns the stage or a status; it is MuTap's two
presets (`pem_afc_preset`, `aec_chain_preset`, `afc_guard_preset`) and every `validated()` of
MuTap's configs, each refusal a status. The designer is compiled (`src/canceller_design.cpp`),
in the stage's type, and a `float` one links no software double (the link gate, as `svf`'s
designer).

At 48 kHz `make()` must give, field for field, what MuTap's presets give at their two geometries
(block 64 with 16 partitions, the claims'; block 256 with 8, `mutap.afc~`'s), which MuTap's
`tests/test_afc_preset.cpp` pins; the test carries.

The design must stay within catenae's 512 bytes for a configuration that is not a chain. The
guard's policy is the larger part of it; 15 says what happens if a `double` design at the largest
microphone count does not fit.

### 5.10 State, workspace, and their size

The state holds, per channel and in total: the block being gathered (`(Refs + Mics) * Block`); the
references' overlap-save segments and their spectrum ring (`Refs * Partitions` frames of
`Block + 1` bins); per microphone the filter, the core's own (P and `Psi_s`; or the smoothed
powers and the IPC's spectra), the prewhitening's (its window, its coefficients, its filter
states for each reference and the microphone, its own ring), the shadow's, the latch's and
rescue's counters, the guard's, and the readings. It is a plain aggregate (D34, D50), sized by the
template arguments. It is not all zero at rest: the Kalman variance starts at the design's initial
uncertainty, so the stage writes `reset`.

Counted from that layout, not measured: `float`, one reference, one microphone, block 64, 16
partitions, speech prewhitening of order 16 with lags to 400 and a window of 1,024, a shadow of 2
partitions, no guard: about 41 KB; `double` about twice. The workspace holds a frame of
`Block + 1` bins for each transform in flight, the pitch search's residual window, and the back
end's scratch. Each image's `.bss` and stack are measured by the probes (12.7).

### 5.11 Readings

`canceller<...>::reading(const state&)` returns a trivially copyable value, per microphone: the
explained ratio, `uncertainty_ratio` (Kalman), the IPC (NLMS), the shadow ratio, whether it is
latched, the rescues so far, whether it has gone non-finite (5.12), and the guard's state, gain,
strikes, trips, ducks, re-arms and hints. A mailbox carries it off the audio thread, as a meter's
reading leaves (`PLAN.md` 6.2).

The path estimate is larger: `canceller<...>::path(const state&, workspace&, mic, ref,
span<S> out)` writes the `Partitions * Block` taps of one path by an inverse transform per
partition. It runs on the audio thread between calls, as MuTap's `copy_impulse_response()` does;
the host takes what it needs from it (the direct path's tap, 7.2; a reverb's shaping, 8.3).

### 5.12 A non-finite input

catenae's usual rule (C10): a non-finite reference or microphone frame reaches the filter through
the update, and the filter stays non-finite until `reset()`. The stage never resets itself and
writes what its arithmetic gives.

It says so (C13): each microphone's reading has a flag that a block went non-finite, set from a
value the block computes anyway (the error spectrum's DC bin, which is the error block's sum, on
the adapting path; the residual block's sum of squares when adaptation is frozen), one test of a
value of type `S` a block, no conversion to `double`. The flag stays set until `reset()`. MuTap
measured that a faulty bin reaches at least half of the inverse transform's second half
(`watchdog.h`), so the DC test sees every fault that reaches the residual.

In the feedback loop a non-finite frame out of `Forward` is a reference frame of a later block;
the loop's card tells a caller to end `Forward` with `sanitize`.

### 5.13 What runs where

| | Where | Why |
|---|---|---|
| the type, the traits, gathering and de-interleaving, the readings | `include/catenae/canceller.h` | compile-time sizes |
| the per-bin loops of both cores, the shadow, the IPC, the estimate's sum over partitions | `src/canceller.cpp`, explicitly instantiated for `float` and `double`, over runtime lengths | the bits on every target at contraction off (9.2) |
| autocorrelation, Levinson, the warped autocorrelation, the pitch search | `src/prewhitening.cpp` | the same |
| the transforms | catenae's FFT (`fft.h`), per format and back end | D28 |
| the designer | `src/canceller_design.cpp` | D4; `float`'s gated against software double |
| the guard's state machine | `include/catenae/howl_guard.h` | small, per block, no floating-point sums whose order matters beyond the detector's, which is compiled |

The compiled loops take spans and counts, as `detail/fft_fir_kernel.h` does: one instantiation per
format, whatever the geometry.


## 6. `residual_suppressor`

### 6.1 Its type and ports

```cpp
template <typename S, std::size_t Refs, std::size_t Mics, std::size_t Block, std::size_t AnalysisBlocks>
class residual_suppressor;
```

Input `port<S, Refs + 2 Mics>`, the canceller's output; output `port<S, Mics>`, one send per
microphone. A block stage of the canceller's block: `input_group` `Block`, `Block - 1` behind,
quantum `Block`. In `canceller | residual_suppressor` it is fed whole blocks, so it adds no waiting
(the law of `PLAN.md` 3.2), and `steady{canceller | residual_suppressor}` is `Block - 1` frames
late. `AnalysisBlocks` (a power of two; MuTap's default 8) sets the estimation's resolution: its
analysis segment is `AnalysisBlocks * Block` frames, a length the format's transform accepts
(`fft_accepts<S>`; on CMSIS-DSP's legs at most 4,096 in `float`, so block 256 there takes at most 16
analysis blocks), as MuTap's `checked_fft_size` requires.

### 6.2 What it does

MuTap's `residual_suppressor`, per microphone: the coherence between the microphone (residual
plus estimate) and the estimate, on Hann-windowed spectra; the leakage learned only where the
coherence certifies a bin; the Wiener gain on the residual with its floor, attack, release and
release snap; the low-band cap with its sustained certification; the two-window minimum
statistics for the noise floor; and the comfort fill `sqrt(max(0, N - G^2 |E|^2))` times unit
noise. The gains are applied as an overlap-save filter on the rectangular segment, the last block
kept: no latency beyond the block.

The references are read for one thing, receive activity (6.3).

### 6.3 The receive guard

MuTap's `aec_chain` attenuates the send by a switched loss while the canceller is fresh and the far
end active, until its own convergence statistic latches (`guard_attenuation_db`, its activity
ratio, the 0.9 latch over 20 blocks). That is a loss on the send, so it is the suppressor's here,
latched on the suppressor's own `echo_explained`, which it computes as MuTap's does. The
canceller's latch (5.7) is separate: two statistics on two framings, and the battery prints both.

### 6.4 Windows and noise

Bits first: the carried suppressor keeps MuTap's symmetric Hann window (computed with `cos` in
MuTap's `reset()`, here a table the designer writes) and its own xorshift for the fill, so that the
oracle can match (9.3). Then catenae's (10.3): the periodic Hann of `window.h`, constant in the core
to 8,192, and `detail/xorshift.h` as `noise` uses it. Each moves the suppressor's bits and the ITU
rows are re-measured.

### 6.5 The learned suppressor's place

A stage with this one's ports, `canceller | learned_suppressor`, is what MuTap's `aec_chain_nn` is.
Nothing here designs it (C4).


## 7. `feedback_loop`

### 7.1 Its type and ports

```cpp
template <typename Canceller, typename Forward, std::size_t MaxDelay, std::size_t Aux = 0>
class feedback_loop;
```

With `R` the references `Canceller` takes and `K` the channels of its output:

| | |
|---|---|
| Input | `port<S, Mics + Aux>`: the microphones, then the channels that reach `Forward` without passing the canceller (a backing track) |
| `Canceller` | input `port<S, R + Mics>`, output `port<S, K>`; a block stage whose input group is its block, B |
| `Forward` | input `port<S, K + Aux>`, output `port<S, R>`: one channel per loudspeaker feed |
| Output | `port<S, R>`: the feeds |
| `MaxDelay` | the most frames the reference may lag beyond one block |

It is a combinator, as `oversample` is, and registers as a chain for the configuration's size
limit (`is_chain`), since it holds a chain.

### 7.2 One block

For each block of B frames, in order:

1. the reference block: the feeds of `B + d` frames ago, read from a ring of `(MaxDelay + B) * R`
   frames in the state, where `d` is the design's delay, at most `MaxDelay`;
2. the canceller runs on the references and the block's microphones: B frames in, B out;
3. `Forward` runs on the canceller's output and the block's aux channels: B frames in, B out;
4. the guard's bus gain, if the canceller has one, scales the feeds (7.5);
5. the feeds are the block's output and are written into the ring.

The block the loop writes depends on that block's cancellation, so it can be the reference of the
next block at the earliest: the reference always lags the feeds by at least B. On a rig the delay
`d` is MuTap's `reference_delay_samples`: the measured round trip from a feed written to the same
frame at the microphone, less B, less a margin for its jitter, so that the filter's taps model the
room and not the buffers. It is measured per session and set by `set_design()` between calls
(C3); a change empties nothing and the canceller re-converges on the new alignment. The direct
path's tap is the host's check of it (5.11's `path()`, MuTap's `reference_aligned()`).

### 7.3 What `Forward` must be

Asserted when the type is formed: `Forward`'s ratio is 1:1; its input group divides B, so fed a
block it writes a block (`PLAN.md` 3.2's law); its ports are as 7.1 says; and the canceller's
block is a whole multiple of `Forward`'s input group. A frame-synchronous chain, an `fft_fir` of a
block that divides B, a `spectral_reverb` of block B, all pass; a decimator does not.

### 7.4 Arrival, latency, tail, flush

The loop is a block stage of group B, up to `B - 1` behind, quantum B; in `steady<>` it is
frame-synchronous at `B - 1` frames. Its latency from a microphone to the feeds is `Forward`'s;
`exact_latency` is `Forward`'s where `Forward` has one.

A closed loop's tail is not a property of its parts. With its microphones at zero, the canceller
still estimates the feeds' return and subtracts it: the loop then runs on its own model of the
room, `u = -G F^ u`, whose gain is about the room's, and a loop run above its open-loop limit
(which is the reason it exists) need not decay. So the loop cannot report a tail that holds for
every state. Section 14's O3 asks what a loop's flush is; the proposal is a design member `closed`
(true by default): set false between calls, the loop passes the canceller's residuals without
running it, which makes it `Forward` with a delay line, whose tail it reports. A caller who flushes
opens the loop first; the card says so.

### 7.5 The guard's bus gain

MuTap's guard ducks each microphone before the forward stages and, through its bus stage, ducks
the bus again after the reverb, so that a ducked howl does not keep ringing in a charged reverb
(MuTap measured the voice 19.40 dB lower 0.5 s after a trip with its Dattorro plate, with the bus
stage than without). Here the loop applies the guard's bus gain to the feeds after all of
`Forward`. That is later than MuTap's place, which was before the output delay line; the row is
re-measured, and 14's O4 asks whether it stands.

### 7.6 State, and reaching inside

The state holds the canceller's state, `Forward`'s state, the ring, and the block being gathered.
`loop.canceller()`, `loop.forward()`, `canceller_state(state)` and `forward_state(state)` reach the
parts, as `stage<I>()` and `stage_state<I>()` reach a chain's, so a host reads the canceller's
reading and path, and sets a stage of `Forward` by `apply_design<T>(loop.forward(), design)`.

### 7.7 Several feeds

With `R` feeds, `Forward` ends in R channels: a bus fanned out by a `mix`, then per feed a
`frequency_shifter` of its own shift and whatever else that feed has. Each microphone's filter is
R paths (5.5). The feeds are of one bus and so correlated: without a shift per feed the paths are
not unique, and the canceller can cancel their sum while it holds, and misidentify the paths. The
measurement, in the pull request that builds the loop (12.4):

- the misalignment of each path and of their sum, with the shifts equal and with them apart (one
  feed +2 Hz, another -2 Hz, and others the battery chooses), on MuTap's rooms;
- the added stable gain against one feed's, by material;
- what a change in the monitor mix does (the non-uniqueness's failure): the residual's rise and
  the time to recover;
- each, Kalman and NLMS.

What it finds decides whether the diagonal form of 5.5 is enough or a joint update is designed
(14's O7).


## 8. The forward path's stages

### 8.1 `frequency_shifter<S, Ch>`

MuTap's single-sideband shifter: the analytic pair from two chains of four second-order allpass
sections in `z^-2`, the quadrature output delayed a frame; a recursive quadrature oscillator
renormalized by a Newton step every few frames; `out = re cos - im sin`. A 1:1 stage, its design
the shift in hertz at a rate, `set_design()` between calls continuous in phase; a shift of 0 a
bypass that keeps the chains running, the switch a discontinuity its card states. Its latency is
not exact (the allpass pair's group delay depends on frequency); its tail the allpass chains'.

**The coefficients.** MuTap's eight are Olli Niemitalo's, from his web page, which states no
licence (MuTap's `THIRD_PARTY_NOTICES.md` records how they came in). catenae implements from
published literature (D12). A two-path allpass half-band, shifted by a quarter of the rate, is an
allpass Hilbert pair, and catenae already designs and carries such half-bands (`iir_tables.h`,
Gazsi's nonlinear designs). Section 14's O2 asks which to use; the proposal is a pair designed from
a published method (Regalia, Mitra and Vaidyanathan) by the table generator, with its image
rejection measured against MuTap's (44.25 dB at 30 Hz at 48 kHz, and the rest of
`tests/test_frequency_shifter.cpp`'s table).

### 8.2 `howl_detector<S, Ch, ...>`

MuTap's detector, per channel: a resonator bank, per-band growth per loop pass with an integrated
rise, the level catch against a ceiling and against the programme's level. An analyzer
(`analyzer_traits`): its hop the block, its result the verdict and which path fired it, per
channel, so `tap{howl_detector{...}}` watches any signal for howl. The guard holds one per
microphone and runs it on the residual (5.8). Its sizes (bands) are template arguments; its
thresholds and times its design.

### 8.3 `spectral_reverb<S, Ch, Block>`

MuTap's per-bin reverb: a complex one-pole per bin on weighted overlap-add spectra (Hann of
`2 Block`, hop `Block`), wet and dry mixed per bin, flat or with its per-bin decay shaped from a
path magnitude. A block stage of group `Block`. Its shaping from the feedback path is a design the
host makes: it reads the canceller's path (5.11), computes the magnitude per bin and the allowance
MuTap computes, and sets the reverb's design between calls, where MuTap's `reshape()` read the
canceller directly. The design is per bin, `Block + 1` decays and wet gains; at block 256 in
`double` that is 4,112 bytes, so it is a table design held by view (`PLAN.md` 3.3), replaced with
the acknowledgement `PLAN.md` 6.3 gives a table.

### 8.4 The reverb mixes

`reverb_mix` (`y = (1 - w) x + w r`) is `parallel<identity, reverb, align::by_caller>` then
`mix<S, 2, 1>`; `shifted_dry_mix` (the dry path shifted, the reverb's tail never recirculating
through the shifter) is `parallel<frequency_shifter, reverb, align::by_caller>` then `mix`. Both are
written in the example and the guide, with no code of their own; catenae has no reverb engine, and
the battery's reverb is a test fixture, as MuTap's Dattorro plates are.


## 9. Formats, bits and the oracle

### 9.1 `float`, `double`, and what q31 would need

`float` and `double`, the two MuTap pins. The format is the first template argument, so a later
fixed-point canceller is the same type; until one is designed `is_stage` is false for it.

What a q31 canceller would need, so the types leave room and nothing here forecloses it:

- **Spectra.** catenae's q31 forward grows a segment by `log2 N + 1` bits and its inverse is block
  floating with an exponent (`PLAN.md` 5.2). The filter's partitions, the products summed over
  partitions and references, and the estimate's inverse each need a stated headroom; the sum over
  `Refs * Partitions` products grows by up to `log2(Refs * Partitions)` bits.
- **The Kalman variance.** P spans many decades between reset and convergence (`uncertainty_ratio`
  falls past -23 dB in MuTap's guard calibration). A fixed-point P needs a mantissa and a shift per
  partition, or the log domain `detail/log_domain.h` gives the dynamics family.
- **The divisions.** The gain `P / denom` and NLMS's normalizer are a division per bin per block;
  `svf`'s seeded reciprocal (`docs/design/svf.md` 10.4) is the model.
- **Levinson.** In fixed point it is a solved problem in published speech codecs; its stability
  test (each reflection coefficient below 1) is exact in integers.
- **The suppressor.** Coherence and Wiener gains are ratios of smoothed powers, the same division.

Each would be new numeric design with its own floors, as C6 was. None is designed here.

### 9.2 One row of bits on every target

MuTap pins its output bits per CI leg, and the rows differ (`tests/fingerprints/*.txt`): the `float`
rows of x86-64 (GCC, Clang), the M33, Hexagon and the M55 are each their own; the suppressor's
differs on MSVC too. catenae pins one row for every target on its own engines. So:

- the per-bin loops, the predictors and the pitch search are in the compiled core at contraction
  off (5.13), where GCC's fused multiply-adds on the Arm FPUs cannot reach them;
- no maths library on the audio path: MuTap's `std::pow`, `std::exp` and `std::cos` (the guard
  gain's dB, the smoothing constants, the suppressor's window) move into the designer or a table;
  `std::sqrt`, which IEEE 754 rounds exactly, may stay (the IPC, the pitch search's normalization);
- no `double` in a `float` image: MuTap's `std::isfinite(static_cast<double>(x))` and
  `std::abs(static_cast<double>(k))` (51 casts to `double` in its headers,
  `grep -c 'static_cast<double>' include/mutap/*.h`) become tests in `S`, and the link gate holds
  each `float` image to no software double on the Arm keys;
- on the CMSIS-DSP and vDSP legs the transforms are the back end's, and the canceller's output is
  compared within the tolerance the parity battery gives a transform, not by its bits (as
  `fft_fir`'s is).

### 9.3 The oracle

catenae's own float and double FFT is DspTap's engine with the sign `exp(-i)` and D25's frame,
bit-equal to DspTap's output conjugated but for the sign of a zero (`NOTICE.md`, `src/fft_srdif.h`'s
row). DspTap's out-of-place inverse multiplies by `2 / N`, an exact power of two
(`include/tap/dsp/fft.h`, `inverse`), where catenae's returns an exponent; the port multiplies by
the same power, so the scaling moves nothing. Every spectrum in the canceller conjugates together,
so its per-bin arithmetic carries with new indices (the Nyquist bin at `N/2`, not in slot 1) and its
imaginary parts' signs exchanged.

So the port can match MuTap's x86-64 rows (`tests/fingerprints/linux-gcc.txt`, which Clang's
equals) where the arithmetic is unchanged. MuTap's harness (`tests/fingerprint_harness.cpp`)
generates its corpus from integer state with IEEE arithmetic alone, hashes every output sample's
bytes (the residual and the estimate both, for the cores), and prints one line per component and
format. It carries as a test, its corpus and configurations unchanged, with one difference: each
sample's zero is made positive before it is hashed (`x + S(0)`), the one difference the engine's
row in `NOTICE.md` records. The expected lines are MuTap's, recomputed once with that change by
MuTap's own harness at `c6ce7a7` and committed as catenae's pins with the command that made them.

| Component | Matched in | Then moved by |
|---|---|---|
| `fd_kalman` (`canceller`, `kalman`, no prewhitening, one and one) | 12.1 | nothing planned |
| `fdaf` (`nlms`) | 12.2 | nothing planned |
| `pem_afc` (speech prewhitening, NLMS core as MuTap's harness has it) | 12.3 | the pitch search by transform (10.1) |
| `postfilter` | 12.5 | catenae's window and noise (10.3) |
| `aec_chain` | 12.5, if its corpus never fires the rescue; otherwise re-pinned there with the reason | the canceller's own rescue (5.7) |

Once matched, each row is catenae's pin, on every leg; a step that moves it re-pins it in the same
change, with the reason, as `PLAN.md`'s rule for pins has it.


## 10. The explorations

Each lands after the oracle has matched what it moves, and records what moved.

### 10.1 The pitch search by transform

MuTap's speech predictor re-filters the window through the new short-term predictor and then, for
every lag from 32 to 400, sums three products over the window (`lpc.h`,
`speech_predictor::analyze`): about 894,000 multiply-adds a block at a window of 1,024 (`3 * sum
over lags of (1024 - lag)`). It dominates: MuTap measured `pem_afc` on the speech cascade at 432 µs
a 64-frame block against 46 for the Kalman core alone (`HANDOFF.md`, the audit of 9 October, Linux
x86-64), and its ratchet 12.8, 5.7 and 3.6 times the core at block 256 on the M55, the M33 and
Hexagon (MuTap's `bench/baselines.json`, `afc_speech_256` against `fdkf_48k`).

The cross term over all lags is one correlation: a forward transform of the residual window
zero-padded to `2 Window`, its squared magnitude, an inverse. The two energies per lag are running
sums of squares. The search then reads each lag in a pass. The exploration measures the cost on
every key, the decisions it changes (the lag and the gain chosen per block, against the direct
search, on the battery's materials), and the closed-loop rows that depend on it (claims 12 to 17,
34 to 37, 47 to 51); in `float` the transform's error is relative to the largest lag's, not to
each lag's own sum, and the voicing threshold's decisions near a tie are where it shows.

### 10.2 A subband canceller, measured

A throwaway sketch (`docs/sketches/cancellers/subband/`, C++ over catenae's `stft` and `istft`,
not library code, removed when CC is done): per bin of a windowed STFT, a canceller of a few
taps in that bin alone, and the suppressor's rule on the same frames. Measured against `canceller`
on MuTap's rooms and the ITU signals: the misalignment and residual echo it reaches on white and
coloured references (Avargel and Cohen bound the depth of filters within a band), double talk,
the suppressor's transparency at the STFT's resolution (MuTap needed eight blocks' resolution for
P.501's double-talk combs), latency, and cost per block. It decides nothing by itself: it is
evidence for or against a later STFT-domain stage the maintainer may want.

### 10.3 catenae's window and noise in the suppressor

6.4: the periodic Hann of `window.h` and `detail/xorshift.h`, each moving the suppressor's bits;
the ITU and G.168 rows re-measured.

### 10.4 One reference ring

5.6. It moves no bits, so it is built in the first pull request, not after.


## 11. The evidence

### 11.1 MuTap's claims, and how each carries

MuTap's `docs/claims.md` has a row for each number its README quotes, 127, with the test that gates
it or "none". Each becomes a requirement of kind Limit or a promise, cited by a test, in the pull
request that carries its piece. A row MuTap gates moves with its test. A row whose gate column
reads "none" (1, 2, 6, 7, 25 to 27, 30, 32, 33, 35, 36, 38, 39, 41 to 43, 46, 49, 53, 55, 57, 69,
72, 74, 76, 79, 98 to 101, 103 to 105 and 118; MuTap's register calls each a finding) gets a test
or is dropped with the reason, in the pull request that carries its piece; this document does
not decide which, row by row. Most rows run the canceller with prewhitening (MuTap's tests drive
`pem_afc` around either core, `tests/test_aec.cpp` and `tests/test_fd_kalman.cpp` included), so
most carry in 12.3.

| `docs/claims.md` section | Rows | Pull request | Requirements |
|---|---|---|---|
| FFT, FDAF, closed-loop simulator | 1 to 11 | 12.2 (FDAF, 3 to 5), 12.3 (the loop, 6 to 11); 1 and 2 are MuTap's FFT, not carried | CAT-CANCELLER |
| PEM prewhitening | 12 to 17 | 12.3 | CAT-CANCELLER |
| Adaptation control | 18 to 30 | 12.2 (open loop: 18 to 20, 28, 29), 12.3 (the rest) | CAT-CANCELLER |
| The warped predictor | 31 to 39 | 12.3 | CAT-CANCELLER |
| Cortex-M55 and Hexagon | 40 to 43 | not carried: catenae's legs are its own | |
| The Kalman core | 44 to 55 | 12.2 (44 to 46, against NLMS), 12.3 (47 to 55) | CAT-CANCELLER |
| The modelled rooms | 56 to 59 | 12.3 | CAT-CANCELLER |
| Open-loop echo cancellation | 60 to 68 | 12.3 (every row runs `pem_afc`) | CAT-CANCELLER |
| The suppressor | 69 to 81 | 12.5 | CAT-RESIDUAL-SUPPRESSOR |
| The ITU suite and the G.168-adapted battery | 82 to 102 | 12.5 | CAT-RESIDUAL-SUPPRESSOR, CAT-CANCELLER |
| The proof notebook, the learned suppressor | 103 to 105 | 12.7 (the notebook); C4 (the rest) | |
| The compliance table and `float` | 106 to 119 | 12.5 | CAT-RESIDUAL-SUPPRESSOR |
| The watchdog, the fingerprints, the ratchet | 120 to 122 | 120 replaced by 5.12's reading; 121 by the oracle (9.3); 122 by catenae's ratchet (12.7) | CAT-CANCELLER |
| The preset | 123, 124 | 12.3 (both presets name a predictor) | CAT-CANCELLER-DESIGN |
| The ratchet's ratios | 125 to 127 | 12.7, measured again on catenae's keys | |

And the guard's and the two-microphone rows, which MuTap's register does not number
(`docs/howl-guard.md`, `docs/two-mic-afc.md`, the guard's header): 12.4, CAT-HOWL-GUARD and
CAT-FEEDBACK-LOOP.

### 11.2 The harness

What carries into `tests/support/cancellers/`, rewritten to catenae's tests' conventions:
`closed_loop.h` (the loop with gain, delay and the loudspeaker's limit, howling detection, the
bisected stable gain, the phase-exact limit), `echo_scenario.h`, `rooms.h` and
`loudspeaker_band.h` (the 80 Hz high-pass and 16 kHz low-pass every closed-loop path runs
through), `portable_random.h` (the same rooms from any standard library), `itu_signals.h` and
`itu_levels.h` (P.501's synthetic signals from the recommendations' descriptions, dBm0(A)),
`itu_chain.h`, `guard_loop.h` and `guard_runs.h`, `howl_materials.h` and `howl_runs.h`,
`two_mic_loop.h`, `decorrelated_loop.h`, `reverb_rig.h` and `spectral_rig.h`; and
`tests/fixtures/`'s three rooms with their generator. The instruments where catenae has its own
(`tests/support/catenae_test/analysis.h`) are catenae's.

### 11.3 Where it runs

| Image | Label | Holds | Runs on |
|---|---|---|---|
| `catenae_tests_canceller` | (none) | the stage contracts (the generic harness, counts, chunking, the arrival numbers), `make()`'s refusals, the oracle's pins, the readings, non-finite, one single-seed check per claim group at a small geometry | every leg, both levels, and under QEMU |
| `catenae_tests_feedback` | (none) | `feedback_loop`, the guard, the detector, the shifter, the spectral reverb: contracts and single-seed checks | the same |
| `catenae_tests_suppressor` | (none) | the suppressor's contracts and single-seed ITU checks | the same |
| `catenae_tests_feedback_claims` | `claims` | every closed-loop and guard claim, medians over the seed sets | one leg: Linux GCC 13, Release, `boundary` |
| `catenae_tests_echo_claims` | `claims` | every open-loop, suppressor, ITU and G.168-adapted claim, at 48 and 16 kHz | the same |

MuTap's default battery took about 6,800 CPU-seconds (`HANDOFF.md`, 9 October); the two claims
images are most of that, on one leg. The CI table in `CLAUDE.md` and `PLAN.md` section 8 gain the
row. `-L claims` runs them locally; `CATENAE_TEST_EMULATED` thins the single-seed checks under QEMU
as it thins other grids.

### 11.4 The requirements

| Document | Prefix | Header |
|---|---|---|
| `requirements/canceller_design.sdoc` | CAT-CANCELLER-DESIGN | `canceller_design.h` |
| `requirements/canceller.sdoc` | CAT-CANCELLER | `canceller.h` |
| `requirements/howl_guard.sdoc` | CAT-HOWL-GUARD | `howl_guard.h` |
| `requirements/howl_detector.sdoc` | CAT-HOWL-DETECTOR | `howl_detector.h` |
| `requirements/residual_suppressor.sdoc` | CAT-RESIDUAL-SUPPRESSOR | `residual_suppressor.h` |
| `requirements/feedback_loop.sdoc` | CAT-FEEDBACK-LOOP | `feedback_loop.h` |
| `requirements/frequency_shifter.sdoc` | CAT-FREQUENCY-SHIFTER | `frequency_shifter.h` |
| `requirements/spectral_reverb.sdoc` | CAT-SPECTRAL-REVERB | `spectral_reverb.h` |

A requirement that a claims image tests shows its result on the site when `CATENAE_TESTS` names
that image (`scripts/build_site.sh`); `docs.yml` builds and names them.


## 12. The pull requests

Each ends with its battery green on every leg at both levels, its claims image green on its leg,
and its numbers on its cards from the run that measured them; the scripts of `CLAUDE.md`'s list
before each push.

### 12.1 `canceller` with the Kalman core, open loop

`canceller.h`, `canceller_design.h`, `src/canceller.cpp`, `src/canceller_design.cpp`; `Refs` and
`Mics` general, the reference ring shared (5.6), no prewhitening, the shadow, the latch and the
rescue (5.7), the readings, the non-finite flag. MuTap's `fd_kalman` fingerprint matched (9.3).
MuTap's own tests of the bare core (`tests/test_fd_kalman.cpp`'s white-noise identification and
abrupt path change, its configuration refusals), claim 120's replacement, and the stage contracts.
The harness's open-loop scenario (`echo_scenario.h`, `rooms.h`, the fixtures). The link gate for
the `float` designer and stage.

### 12.2 The NLMS core

Its update, IPC and control stack; MuTap's `fdaf` fingerprint matched; claims 3 to 5, the open-loop
adaptation rows (18 to 20, 28, 29) and the Kalman core against NLMS (44 to 46).

### 12.3 Prewhitening, and the closed loop

The three prewhitening policies, `src/prewhitening.cpp`; MuTap's `pem_afc` fingerprint matched; the
closed-loop harness and its rooms; claims 6 to 17, 21 to 27, 30 to 39, 47 to 68, and the preset's
123 and 124 (`make()` against MuTap's presets). The loop here is the harness's, around a bare
`canceller`, as MuTap's tests drive `pem_afc`.

### 12.4 `feedback_loop`, the guard, the detector, the shifter

`feedback_loop.h`, `howl_guard.h`, `howl_detector.h`, `frequency_shifter.h` (its coefficients by
O2); the guard's commands by O1; the loop's flush by O3; the bus gain (7.5). The guard's,
two-microphone and decorrelation rows (`docs/howl-guard.md`, `docs/two-mic-afc.md`,
`test_afc_decorrelation*.cpp`, `test_frequency_shifter.cpp`). Several feeds measured (7.7). The
reverb mixes as `parallel` and `mix`, in the example.

### 12.5 `residual_suppressor`, and the echo claims

`residual_suppressor.h`; the receive guard (6.3); MuTap's `postfilter` and `aec_chain` fingerprints
(9.3); the ITU and G.168-adapted suites at 48 and 16 kHz; claims 69 to 102 and 106 to 119; the
rescue's moved rows (5.7) against MuTap's.

### 12.6 The explorations, and the spectral reverb

The pitch search by transform (10.1); catenae's window and noise in the suppressor (10.3); the
subband measurement (10.2), as a sketch; `spectral_reverb.h` (8.3). Each a commit of its own with
its moved rows. The echo side's stereo far end, if O6 puts it in CC, is measured here, with the
decorrelator O6 chooses.

### 12.7 The harness and the pages

The ratchet's scenarios (the core, the speech and warped cascades, the guard, the loop, the
suppressor, on catenae's keys), the probes and their ceilings, the link gates for each `float`
image, the C ABI sections (`capi/feedback.cpp`, `capi/echo.cpp`), the notebooks (MuTap's
`afc_demo.ipynb` and `itu_compliance.ipynb` re-written over catenae's C ABI, re-measured), the
guide's chapters on echo and on feedback (each by a Fable-model agent, D53), `NOTICE.md`'s rows for
every carried file, and MuTap's retirement (13).


## 13. MuTap's retirement

As D15 retired DspTap and SampleRateTap: when 12.5 has passed (every claim carried, re-measured
or dropped with its reason), the maintainer's decision retires MuTap, and from then:

- MuTap's library is frozen at the commit `NOTICE.md` names; nothing depends on it;
- catenae's pins are its own (`docs/contracts/conventions.md`, "Pins"), and the program that matched
  them against MuTap (the oracle of 9.3) leaves catenae's tree, its result kept in the pins;
- no header, test name, guide page or requirement compares catenae with MuTap; where code or a
  number was carried, its comment and `NOTICE.md` say so, with the commit;
- MuTap-Max moves onto catenae: its externals' engines hold catenae's chains in place of MuTap's
  classes. That is MuTap-Max's work, in its repository, and is not part of CC; CC gives it what it
  needs (the readings, the commands, the path, the C ABI).


## 14. What is open

The maintainer's, each with a proposal.

| | Question | Proposed |
|---|---|---|
| O1 | How a one-shot command (the guard's `clear()`, a soundcheck's start and end) reaches a stage, when `set_design()` is the only setter | A count per command in the design; the stage acts once when it differs from the count its state last saw (5.8) |
| O2 | The frequency shifter's coefficients: Niemitalo's (a web page, no licence stated) or a pair designed from a published method | Designed, by the table generator, from a published method read first; image rejection measured against MuTap's (8.1) |
| O3 | What a closed loop's flush is | A design member `closed`; open, the loop is `Forward` behind a delay line, whose tail it reports; the card tells a caller to open it before a flush (7.4) |
| O4 | The guard's bus gain after all of `Forward`, where MuTap's was before the output delay | Kept after all of `Forward`, the row re-measured (7.5) |
| O5 | MuTap's prior-art record (its literature and patent search) | Carried as `docs/audits/2026-10-mutap-prior-art.md`, unchanged, as the record of a search done, not an opinion |
| O6 | The echo side's stereo far end: in CC, after several feeds, or a later milestone | In CC's 12.6, with a published decorrelator (Benesty, Morgan and Sondhi's half-wave nonlinearity) and its audibility measured, if the feeds' measurement (7.7) shows the diagonal form holds; otherwise after a joint update is designed |
| O7 | A joint update across references | Designed only if 7.7's measurement asks for it |
| O8 | CC and 1.0: whether C9's freeze waits for `feedback_loop`, a combinator | CC beside C9, nothing of it gating the freeze; `feedback_loop` frozen with its own milestone |
| O9 | The decision's text and number | D60 as section 1 proposes, numbered when it lands; the charter's "In" list gains adaptive cancellation and the loop |

**Proposed D60.** Adaptive cancellation is in the charter. `canceller<S, Refs, Mics, Block,
Partitions, Core, Prewhitening, Guard, ShadowPartitions>` cancels the paths from its reference
channels to its microphone channels by a partitioned-block frequency-domain adaptive filter, its
update rule (`kalman`, `nlms`), its near-end prewhitening and its howl guard policies;
`residual_suppressor` follows it on the echo side; `feedback_loop<Canceller, Forward, MaxDelay,
Aux>` closes a loudspeaker-to-microphone loop around a canceller and any forward chain, its
reference delay a value of its design within `MaxDelay`. References and microphones are channels
of one port, and nothing passes between them but forward. `float` and `double`; fixed point
deferred. Carried from MuTap at `c6ce7a7`, its bits matched first where the arithmetic is
unchanged, and MuTap retired when CC's echo side has passed.


## 15. What would stop the work

Each is a place to stop and report, not to redesign in passing.

- **The oracle does not match** for a component whose arithmetic this design leaves unchanged,
  and the difference is not the sign of a zero. Then either MuTap's arithmetic was not what 9.3
  says (a contraction or a library call in a header MuTap compiles under its own flags) or the
  port is wrong, and which it is is found before anything is built on it.
- **A `double` design does not fit 512 bytes** at the largest microphone count the guard admits.
  Then the guard's policy is a design of its own beside the canceller's, held as `agc` holds its
  weighting, and 5.9 is rewritten; or the microphone count is bounded, the maintainer's choice.
- **The canceller's own explained ratio cannot carry the rescue**: the G.168 path-change rows fall
  outside their clauses, not merely off MuTap's figures. Then the rescue's statistic is designed
  again within the canceller (an analysis of its own on the suppressor's framing), and C6's premise
  is reported as weaker than stated.
- **Several feeds do not hold** with a shift per feed in the diagonal form (7.7): the loop's stable
  gain falls below one feed's, or a change of the monitor mix howls. Then O7 is answered before the
  loop's several-feed rows are fixed, and the types stay as they are.
- **A claims image does not fit its leg's time**: the two together past the job's limit. Then the
  maintainer chooses between a second leg and fewer seed sets, and 11.3 says which.
- **The M55's images do not fit** its code and ITCM with the canceller's battery, as the main image
  once did not with others. Then the images are split further, as the converters' were.
