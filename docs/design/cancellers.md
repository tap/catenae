<!-- Copyright 2026 Timothy Place -->

# The cancellers: their design

This is the design of milestone CX: adaptive cancellation of the path from a reference to a
microphone. It covers echo, where the reference is the far end, and feedback, where it is the
loudspeaker feed the system itself plays. It is carried from MuTap and redesigned so the pieces
compose as catenae's stages do. Its decision is D70 of `PLAN.md` section 1 (D62 until the
oscillator's took that number on `main`, D65 until the key's did, D66 until the dynamics'
breakout's did, and D67 until storage the caller supplies did; D68 and D69 are taken or claimed
by others), *CX's decision* below,
numbered when it lands, which the maintainer accepted on 2026-12-10 with CX's row in section 10.
The draft called the milestone CC and its decision D60: D60 went to the FFT's lengths on
2026-12-08, and D61 and the name CC to the control input and events on 2026-12-09, so this work is
CX (the maintainer's choice of 2026-12-10). Its work lands on the branch `AEC`, as that row says.
Where this document and `PLAN.md` disagree, `PLAN.md` is right.

**Revised after its audit.** The draft (`36a11b5`) was audited the day it was written
(`docs/audits/2026-12-08-cancellers-design.md`, 58 findings, 25 of them major), before the
maintainer read it. This revision corrects what had one answer, and writes each of the audit's
fourteen choices as its recommendation, marked "(choice X)", which section 14 lists and the response
(`docs/audits/2026-12-08-cancellers-design-response.md`) explains. On 2026-12-09 the maintainer
agreed to all fourteen as recommended, and asked that C be read first against the control input's
design (`docs/design/control.md`, read on its branch at `2f10df8`). The maintainer decided that
design the same day as D61, after a second audit added S64 to S82, none of which moves what is read
here. This work is based on D61's pull request, 79. *The control design* below is that document, its
rows S1 to S82 and its sections cited as "control 3.6". Read against it, C is narrowed (4.1): what
the two gains do is unchanged, and CX's decision no longer decides the keyed gain that `PLAN.md` 3.5
leaves open. He confirmed the narrowing the same day, and decided the design's own questions, O1 to
O9, each as proposed, O1 as that design revised it (section 14). What else it changes here (7.3,
7.4, 7.6, 8.1 and 12.4) follows from D61 and was not put to him. He accepted the decision on
2026-12-10.

It is a working document, at the level of the shapes, the contracts, the files, the evidence and
the order of work. The arithmetic of every carried algorithm is MuTap's at `c6ce7a7` (MuTap's
`main`, 2026-10-14), cited by file and line and not restated; where this design changes that
arithmetic, the change is stated here and its moved numbers are re-measured. When a pull request
lands, what it settled moves to the cards, the requirements and the contract pages, and this
document says so; when CX is done the document is evidence, as `docs/fit.md` is. Its throwaway
evidence is `docs/sketches/cancellers/`.

Contents: 1 scope and sources; 2 what the maintainer chose; 3 what MuTap has and where it goes; 4
the shape; 5 `canceller`; 6 `residual_suppressor`; 7 `feedback_loop`; 8 the forward path's stages; 9
formats, bits and the oracle; 10 the explorations; 11 the evidence; 12 the pull requests; 13 MuTap's
retirement; 14 the choices and what is open; 15 what would stop the work.


## 1. Scope and sources

**In.** A stage that cancels the paths from R reference channels to M microphone channels by a
partitioned-block frequency-domain adaptive filter, with two update rules (a diagonalized Kalman
filter and NLMS with its adaptation control), prewhitening by a near-end model for a closed loop,
a shadow canceller, a rescue after a path change, and a howl guard. The residual-echo suppressor
with comfort noise that follows it on the echo side. A combinator that closes a
loudspeaker-to-microphone loop around a canceller and any frame-synchronous forward chain. A
frequency shifter and a howl detector as stages of their own, and the reverb mixes written as
`parallel` and `mix`. Several references, measured first for feedback (several loudspeaker feeds).
`float` and `double`. Each piece's requirements, battery, harness rows, C ABI section, notebook and
guide chapter.

**Out.** The learned residual suppressor (MuTap's `nn_suppressor`): its place is kept, as a stage
with the suppressor's ports, and it is designed after D33 and a dense and GRU kernel are settled
(C4). MuTap's spectral reverb, which MuTap keeps as a measured negative result and not as a stage
(choice F, section 8). MuTap's wake-word work (`tools/ml/kws/`, `docs/wake-word-*.md`), which stays
in MuTap's frozen tree (choice N). Fixed point, which section 9.1 sketches and does not design. A
delay set at run time as a stage of its own (D43 stays deferred; the loop's reference delay is a
value of its own design, which CX's decision decides, section 7.2). Anything MuTap has that serves
its Max externals alone (`afc_stage_ref`'s type erasure, the presets' `sample_rate` field kept "for
the host").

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
  Processing 85(3), 2005; and the multichannel frequency-domain Kalman filter, S. Malik, G. Enzner,
  "Recursive Bayesian control of multichannel acoustic echo cancellation", IEEE Signal Process.
  Lett. 18(11), 2011, written out by R. Zhu, F. Yang, Y. Li, S. Shang, Interspeech 2021
  (`joint_update.md`, section 2, where the letter is cited and was not reached). *Corrected on
  2026-12-16: this line cited the letter as Malik and Enzner's IEEE TASLP 20(7), 2012, which MuTap's
  prior-art note lists and which is their nonlinear form of one reference.*
- The subband measurement (section 10.2): Y. Avargel, I. Cohen, "System identification in the
  short-time Fourier transform domain with crossband filtering", IEEE TASLP 15(4), 2007.
- An allpass Hilbert pair from a published design, in place of MuTap's coefficients (section
  8.1): P. A. Regalia, S. K. Mitra, P. P. Vaidyanathan, "The digital all-pass filter: a versatile
  signal processing building block", Proc. IEEE 76(1), 1988.
- The howl detector's resonators (choice D): K. Steiglitz, "A note on constant-gain digital
  resonators", Computer Music Journal 18(4), 1994, and the cookbook band-pass catenae's `biquad`
  already cites. MuTap derived its detector from faust-icc's code and FAUST's `fi.resonbp`
  (MuTap's `THIRD_PARTY_NOTICES.md`); its growth, ceiling and level decisions, and the guard's
  state machine, are MuTap's own and have no published source.
- The battery's reverb (choice E): J. Dattorro, "Effect Design, Part 1: Reverberator and Other
  Filters", J. Audio Eng. Soc. 45(9), 1997, written as a test fixture in place of the FAUST plate
  MuTap vendors.

**From MuTap at `c6ce7a7`.** A port, not a copy, as DspTap's and SampleRateTap's files were:
each carried file is rewritten to catenae's contracts and recorded in `NOTICE.md` with MuTap's
commit, and its fixes are made here alone once MuTap is retired (section 13). Nothing under
MuTap's `third_party/` is carried (choice E). The banner is catenae's, with no licence identifier
(D33).


## 2. What the maintainer chose, 2026-12-08

Before this document was written, in the interview of 2026-12-08. Each is carried where the last
column says. The audit's choices, which he made on 2026-12-09, are section 14's.

| | Question | Chosen | Here |
|---|---|---|---|
| C1 | What happens to MuTap and MuTap-Max | MuTap is retired, as DspTap and SampleRateTap were (D15): catenae is the one home, MuTap-Max moves onto it, MuTap's library is frozen at a commit `NOTICE.md` names, once catenae's versions pass the carried battery | 13 |
| C2 | Where the howl guard lives | A policy of the canceller (a template argument), writing guarded residuals; it may move out once control inputs (`PLAN.md` section 13) are decided. The control design, read on 2026-12-09, opens no way out (4.1) | 5.8 |
| C3 | The feedback reference delay | A value in the combinator's design, its storage sized by a compile-time maximum in its type, changed by `set_design()` between calls; D43 stays deferred | 7.2 |
| C4 | The learned suppressor | Later, outside this document; its ports are kept open | 1, 6.6 |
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
| C16 | The forward path's stages | The frequency shifter, the howl detector (also as an analyzer), the spectral reverb, and the reverb mixes written as `parallel` and `mix`. The audit found the spectral reverb to be MuTap's own negative result, which this choice did not know: choice F recommends against it | 8 |
| C17 | Names | `canceller`, `feedback_loop` | throughout |
| C18 | Review | This document is audited adversarially before it is brought to him, as `svf`'s was | `docs/audits/` |


## 3. What MuTap has, and where it goes

MuTap's library is 17 headers, 7,988 lines (`wc -l include/mutap/*.h` at `c6ce7a7`); its tests
18,931 lines and their support 5,870 (`wc -l tests/*.cpp`, `wc -l tests/support/*`); its claims
register, `docs/claims.md`, 127 rows (`grep -c '^| [0-9]' docs/claims.md`).

| MuTap | Lines | In catenae |
|---|---:|---|
| `fdaf.h`: `partitioned_fdaf`, NLMS with the IPC stack | 503 | the `nlms` core of `canceller` (5.3) |
| `fd_kalman.h`: `partitioned_fdkf` | 652 | the `kalman` core of `canceller` (5.3), its decay prior and narrowband guard included |
| `lpc.h`: Levinson, `lpc_predictor`, `speech_predictor`, `warped_lpc_predictor` | 467 | `canceller`'s prewhitening policies (5.4); Levinson and the pitch search in the compiled core |
| `pem_afc.h`: `pem_afc`, its shadow | 449 | `canceller` with prewhitening (5.4), the guard's shadow (5.7) |
| `postfilter.h`: `residual_suppressor`, `aec_chain`, `aec_chain_preset` | 1,300 | `residual_suppressor` (6); `aec_chain` becomes `canceller | residual_suppressor`; its shadow comparator and rescue move into `canceller` (5.7), its receive guard into the suppressor (6.3); the preset into `make()` |
| `afc_chain.h`: `afc_chain`, `afc_stage_ref` | 536 | `feedback_loop` (7); the type-erased slots become the `Forward` chain |
| `afc_preset.h` | 157 | `canceller::make()` and `feedback_loop`'s design from a spec in seconds and hertz (5.9) |
| `howl_guard.h` | 1,240 | the `howl_guard` policy of `canceller` (5.8); its bus stage becomes the loop's bus gain (7.5) |
| `howl_detector.h` | 749 | `howl_detector`, an analyzer (8.2), held by the guard per microphone |
| `frequency_shifter.h` | 288 | `frequency_shifter`, a stage (8.1) |
| `spectral_reverb.h` | 384 | not carried: MuTap's measured negative result (choice F) |
| `reverb_stage.h`: `reverb_mix`, `shifted_dry_mix` | 296 | no code: `parallel` and `mix` (8.3) |
| `watchdog.h` | 166 | not carried: C10 and C13 replace it (5.12) |
| `nn_suppressor.h`, `nn_chain.h` | 588 | not in CX (C4) |
| `fft.h` | 184 | not carried: catenae's FFT (9.3) |
| `mutap.h` | 29 | not carried: `catenae/catenae.h` names the new headers |

And outside the library: `tests/support/` (section 11.2's list) and `tests/fixtures/` (four
modelled rooms: `rir_cabin`, `rir_hall`, `rir_rehearsal`, `rir_studio`) carry with the battery;
`tools/fixtures/` (the room generator) carries as a host tool beside `tools/reference/`, its
pyroomacoustics pinned, which MuTap's requirements file does not; `tools/capi/` and the notebooks
become catenae's C ABI sections and notebooks (12.9); `tools/ml/` stays with C4 and its wake-word
work with MuTap (choice N); `third_party/` is not carried (choice E); MuTap's prior-art record
(`THIRD_PARTY_NOTICES.md`, the literature search of 2026-10) is carried unchanged as
`docs/audits/2026-10-mutap-prior-art.md` if counsel sees no reason to keep it out of a published
repository (O5).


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
passes between stages passes forward, as channels of a port. MuTap had four links that went
another way, and each is placed so that none does:

| MuTap's link | Here |
|---|---|
| `aec_chain`'s rescue: the suppressor's `echo_explained()` arms it | the canceller computes its own explained ratio and owns the rescue (5.7) |
| `howl_guard::analyze()` reads each canceller's two statistics | the guard is a policy inside the canceller (5.8) |
| the guard's bus stage, after the reverb, reads the guard's ducks | the loop, which holds the canceller, applies the guard's bus gain to `Forward`'s output before the aux channels join (7.5) |
| `spectral_reverb::reshape()` reads the canceller's path estimate | not carried (choice F); a host that shapes anything from the path reads it from the canceller's state (5.11) |

**Gains from a second signal.** Two gains here depend on another signal: the suppressor's receive
guard on its reference channels (6.3), and the loop's bus gain on the guard's statistics of the
microphones (7.5). Each is computed and applied inside the stage that reads what it depends on, and
neither is a key or a control: neither takes a signal at the chain's call, and between stages
nothing passes but forward. So CX's decision does not decide the gain keyed by a second signal that
`PLAN.md` 3.5 leaves open (choice C, narrowed on 2026-12-09). The control design gives that
question to the key, a side port of audio with a design and a decision of its own (S4, S42,
control 8.1), and two decisions of one question would be two homes for one fact. Neither gain
would be the key's case if the key were decided first:

- each is latched on its own stage's state, which no signal at the call carries: the receive guard
  on the suppressor's own `echo_explained` (6.3), the bus gain the deepest duck the guard keeps in
  the canceller's state (5.8); a control is made upstream, from a signal (S6);
- the suppressor's references come out of the canceller beside the residual and the estimate they
  belong to, delayed with them. A signal given at the call lines up with the call's frames, not
  with the audio as the stages before delayed it (control 3.8); it enters only after stages that
  are frame-synchronous at a ratio of 1 (control 3.6, which 8.1 gives the key too); and the
  canceller and the suppressor are block stages, which take no control (control 3.2);
- in the loop the canceller's references are the loop's own feeds, delayed (7.2), which no caller
  has.

The bus gain is one value for the whole bus, so in the control design's terms it is a level (S8),
made inside a holder from one member's state and applied to another member's output. A holder that
makes a control and hands it to the stage it drives is that design's last part, a chain that holds
the chain that makes its control (S34, control 8.5), designed in a document of its own once the
rest of that work has landed. CX does not wait on it: the loop multiplies `Forward`'s output by the
gain itself (7.5). That document may say whether the loop becomes a case of its combinator, which
would let a caller place the gain inside `Forward` (O4).

Nor does the control design open a way for the guard out of the canceller, which C2 left open: the
guard reads the canceller's two statistics of each microphone, which are the canceller's state and
no port's, and writes a gain for each microphone, where a control is one value that drives every
channel of its stage (S4). The guard stays a policy.

### 4.2 Why the canceller is one stage

Overlap-save adaptive filtering goes between the domains twice inside every block: the reference
segment's spectrum times each partition's filter, summed, back to time, its second half the
estimate; the subtraction from the microphone in time; the error block zero-padded and
transformed; the update in frequency; and, with the gradient constraint, each partition back to
time and forward again (`fdaf.h` `process_block`, `fd_kalman.h` likewise). So it cannot sit
between `stft` and `istft`, whose frames are windowed and overlap-added. An STFT-domain canceller
could (`stft | canceller | suppressor | istft`), at the cost section 10.2 measures before anything
rests on it.

The suppressor stays a stage of its own too, for its framing: it estimates on `AnalysisBlocks *
Block` frames (MuTap's eight blocks, the resolution its double-talk combs need) and applies its
gains through a linear-phase filter of `2 Block` taps centred at one block, so it adds `Block`
frames of latency at that resolution (`postfilter.h:329-330`, 603-611). An STFT region at the same
resolution would add its segment.

### 4.3 The two chains, written

A sketch; the template arguments are section 5's and 7's. Designs come from `make()` at run time,
so nothing here is `constexpr`.

```cpp
// Echo: one far end and one microphone, channels 0 and 1.
using echo_canceller = catenae::canceller<float, 1, 1, 64, 16, catenae::kalman>;
using suppressor     = catenae::residual_suppressor<float, 1, 1, 64, 8>;
const auto aec = catenae::chain(catenae::steady{*echo_canceller::make(echo_spec)
                                                | *suppressor::make(post_spec)});    // 127 frames late

// Feedback: two microphones and a backing track in, one loudspeaker feed out.
using afc_canceller = catenae::canceller<float, 1, 2, 64, 16, catenae::kalman,
                                         catenae::speech_prewhitening<float, 16, 400, 1024>,
                                         catenae::howl_guard<float, 2>>;
const auto forward = catenae::mix<float, 5, 1>{residuals_to_bus}   // [ref | res1 res2 | est1 est2] -> bus
                     | voice;                                        // any frame-synchronous mono chain
using loop = catenae::feedback_loop<afc_canceller, std::remove_const_t<decltype(forward)>, 4800, 1>;
const auto afc = *loop::make(*afc_canceller::make(afc_spec), forward, loop_spec);  // 63 late, plus voice's
```

`voice` is a `frequency_shifter`, an EQ, a `compressor`, a `limiter`, a `delay`, or a chain of
them. The backing track is the loop's one aux channel: it does not pass through `Forward`, and the
loop adds it to the feed after the bus gain (7.2).


## 5. `canceller`

### 5.1 Its type and ports

```cpp
template <typename S, std::size_t Refs, std::size_t Mics, std::size_t Block, std::size_t Partitions,
          typename Core = kalman, typename Prewhitening = no_prewhitening, typename Guard = no_guard,
          std::size_t ShadowPartitions = (Partitions < 2 ? Partitions : 2)>
class canceller;
```

| | |
|---|---|
| Input | `port<S, Refs + Mics>`: the references, then the microphones |
| Output | `port<S, Refs + 2 Mics>`: the references as they came, then each microphone's residual, then each microphone's echo estimate |
| Formats | `float`, `double`; at q31 its contract compiles and its arithmetic is refused (9.1) |
| `Block` | a power of two, 16 to 2048 (so `2 Block` is a length every back end transforms, CMSIS-DSP's 32 to 4096 in `float` included) |
| `Partitions` | at least 1; the filter is `Partitions * Block` frames long per reference and microphone |
| `ShadowPartitions` | 0 (none) to `Partitions`; a guard needs at least 1 (asserted); with none the shadow rescue is absent |

The output port is the same whatever the policies, so a stage after it is written once: a guard
scales the residuals in place (5.8), and the estimates and references are what the suppressor
reads (6.1). In the feedback loop the first stage of `Forward` keeps what it needs, usually a
`mix` that sums the residuals. Interleaved, as catenae's stages are by default; the stage
de-interleaves its block into per-channel segments as `fft_fir` does.

### 5.2 Framing, arrival, latency, tail

A block stage, as `fft_fir` is: it gathers `Block` frames in its state and does all of a block's
work on the call that completes it.

| | |
|---|---|
| `input_group` | `Block` |
| `max_shortfall`, `max_lead` | `Block - 1`, 0 |
| `output_quantum` | `Block` |
| `is_in_place` | false |
| Latency | nominal 0 frames, the waiting for a block apart; no exact latency: a microphone reaches its residual at exactly 0 frames, but a reference reaches it through `-H^`, the adapted path, of any phase (as `fft_fir_any` states none) |
| Tail | `(Partitions + 1) * Block - 1` frames for a finite filter: the estimate of a block reads reference blocks back to `Partitions` before it, so after that many zero frames of every channel the estimates, and so every output, are exactly 0 |
| Residue | none |

**Limits.** A flush adapts the filter: zero frames through a canceller whose reference history is
not yet zero give a residual of minus the estimate, which the update takes as a path change toward
silence, so the filter after a flush is not the one before; a caller who means to keep it does not
flush. And a non-finite filter never falls silent: NaN times 0 is NaN, so the tail holds for a
finite filter only (5.12). Each is a requirement of kind Limit.

### 5.3 The cores

`Core` is a tag that selects the update and the state it needs; its parameters are in the
canceller's design (5.9). The arithmetic is MuTap's, and section 9.3 lists the rules that keep its
bits.

- **`kalman`**: `fd_kalman.h`'s diagonalized partitioned-block Kalman filter. Per bin, partition
  and reference: the state variance P, predicted by `A^2 P + (1 - A^2) |W|^2`; the innovation's
  power `sum |U|^2 P + Psi_s + eps`; the gain; P multiplied by `1 - (1/2) g |U|^2 nu`, the factor
  1/2 unconditional (`fd_kalman.h:502, 507, 517`) and `nu` the novelty discount's factor (1 where it
  is off). The near-end PSD `Psi_s` smoothed from the residual; the transient floor (off by
  default); the novelty discount (off by default); the **decay prior**, the initial uncertainty
  falling by `initial_uncertainty_decay` from one partition to the next, at reset and in the lift
  (138, 250, 317), which MuTap's preset sets to 0.5 for hops of 6 to 12 ms; the **narrowband
  guard**, which freezes adaptation for `narrowband_hold_blocks` when the reference's power is
  concentrated in few bins past `narrowband_guard` (164-168, 413-445), which MuTap's `float` preset
  always sets, at 0.8 with a hold of `max(8, 187 / ratio)` blocks (claims 117 and 119 rest on it);
  `uncertainty_ratio` (sum P over sum P at reset) and the uncertainty lift (5.7). No step size.
- **`nlms`**: `fdaf.h`'s normalized update with the gradient constraint, the per-bin power
  smoothing, the variable (relative) regularization, the IPC from smoothed coherence corrected
  for chance, IPC-scaled steps, the freeze threshold and the transient gate. The IPC is a reading.
- **`coupled_kalman`** (by the maintainer's J13 of 2026-12-16, `joint_update.md`): `kalman` with
  each partition's covariance between two references in each bin, predicted by `A^2`, its terms in
  the innovation's power, the gains and the downdate, which the references' least discount scales;
  a covariance past the product of its variances is scaled to it and an innovation's power below its
  floor held at it. Two references at most and no howl guard; at one reference it is `kalman`.

Every core runs the gradient constraint by default (two transforms per partition per block), as MuTap's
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
  is approximate even for references uncorrelated in a bin, whose covariance a joint update does not
  keep at 0, by a few tenths of a dB there (`joint_update.md` 3.3: this line said "exact" until
  2026-12-16), and more otherwise; with correlated
  references the filters are not unique (Sondhi, Morgan and Hall) and the diagonal form's
  behaviour then is what the measurement of 7.7 says, not something this design claims.
- `nlms`: the normalizer sums the regressor power over r and p, as `fdaf.h`'s sums it over p, and
  the IPC's chance level, `p_n / m_eff` (`fdaf.h:411`), becomes `Refs * Partitions` over the
  effective count.

Three statistics are each of one reference in MuTap and have no rule yet for several: the novelty
discount (`fd_kalman.h:355`, the newest and previous slots of one reference), the narrowband
guard's concentration, and the transient gate's reference power. Their rules are designed with
7.7's measurement, in 12.6, and stated on the card. At `Refs = 1` both cores are MuTap's arithmetic
exactly, under 9.3's rules of order, which the oracle checks. A joint update across references
(Buchner, Benesty and Kellermann; Malik and Enzner) is not designed here: it is what 7.7's
measurement could ask for. *It asked (12.6), and the joint update is `joint_update.md`'s, the core
`coupled_kalman` (5.3).*

### 5.6 Several microphones, one reference ring

MuTap's `afc_chain` runs one canceller per microphone, and each transforms the same reference
into a ring of its own. Here the raw reference ring is one, `Refs * Partitions` spectra, read by
every microphone's estimate in MuTap's slot order (the NLMS normalizer sums over the ring's slots
in its order, `fdaf.h:251-253`). It moves no bits: the spectra are the same values, computed once.
The prewhitened rings stay one per microphone (5.4), so the saving is a forward transform per
reference per block and one ring per microphone after the first, wholly in the echo chain, and
the cancellation ring only in the feedback loop.

### 5.7 The shadows, the latch and the rescue

The canceller owns everything that acts on its own state. MuTap has two shadows, and they are not
one:

| | The guard's shadow (`pem_afc.h:125-131`, 239-244) | The rescue's comparator (`postfilter.h:960-965`, 1167-1174) |
|---|---|---|
| Its core | the default configuration, `ShadowPartitions` partitions, transition 0.999 | the main core's configuration cloned (its novelty and narrowband guard included), `ShadowPartitions` partitions |
| Powers | mean squares, smoothed by `shadow_smoothing` (0.9742; MuTap's AFC preset `exp(-B / (fs 0.051))`) | block sums, smoothed by the core's `noise_smoothing` |
| Updated | only while the main core adapts | every block |
| Read as | the ratio of the main residual's power to the shadow's: D, which the guard reads | a test, main above `2 shadow + regularization`, its counter halving when it fails |

The canceller has one shadow state and the design says which form it runs: the guard's where
`Guard` is a `howl_guard`, the comparator where the shadow rescue is on. `make()` refuses a guard
together with any rescue (choice G): a lift raises every P to at least its initial value
(`fd_kalman.h:242-252`), the uncertainty ratio returns to 0 dB or above, and the guard re-arms at
-1 dB (`howl_guard.h:1016`) and ducks 30 dB; MuTap never composed the two, `pem_afc` having no
rescue and `aec_chain` no guard.

**The explained ratio.** MuTap's rescue reads the suppressor's `echo_explained()`, which is not
smoothed: the sum over bins of the estimate's power over the microphone's, each plus eps, on this
block's eight-block Hann-windowed analysis spectra (`postfilter.h:580`; the comment at 248 that
calls it smoothed is wrong). The canceller computes the same form over its own block, rectangular:
the sum of the estimate's squares over the microphone's, plus eps. On MuTap's fingerprint corpus
the latch below comes at block 99 with it, against MuTap's 104; with a one-pole smoothing of 20,
51 and 100 ms it comes at 105, 117 and 148, and with 0.2 or 0.5 s not within 400 blocks (the
audit's finding 26). So it is not smoothed.

From that ratio, per microphone:

- **the latch**: converged once the ratio has stayed above `converge_ratio` (MuTap's 0.9) for
  `converge_hold` consecutive blocks (MuTap's 20 at every geometry, not rescaled: 107 ms at block
  256 and 48 kHz, 320 ms at 16 kHz); it never unlatches;
- **the drop rescue**: once latched, receive active, and not cooling down, a counter that rises
  on each block whose ratio is above `1 / rescue_drop_ratio` (MuTap's ratio 0.5, so above 2) and
  halves on an active block that is not; at `rescue_hold` it lifts the core's uncertainty once
  (`reinflate_uncertainty()`) and cools down for `rescue_cooldown`, which zeroes the counter
  (`postfilter.h:1125-1138`);
- **the shadow rescue**: the comparator's counter at `shadow_hold`, the same lift and cooldown.

Receive activity is MuTap's tracker on the references' block power against a floor that falls
fast and rises slowly. Both rescues need the Kalman core (the lift is of its variance); with
`nlms` the design's rescue fields are refused by `make()`.

**What moves.** The ratio is taken on the canceller's block, not the suppressor's window, so the
latch and the drop rescue can fire on other blocks than MuTap's. MuTap's rescue is armed from the
first block when its receive guard is off (`guard_attenuation_db <= 0`, `postfilter.h:1007`); the
canceller's always waits for its own latch. MuTap resets the whole chain when either stage's
watchdog trips (1029-1032); here no stage resets itself (C10). The rescue is measured first on the
bare canceller in 12.1 (MuTap's `TracksAbruptPathChange` and G.168's path change without the
suppressor, choice L), and the G.168-adapted rows (claims 96 to 102) in 12.7, each paired with
MuTap's on one runner (choice M). The suppressor's own latch (6.3) is separate, and the battery
reports where the two disagree.

### 5.8 The guard

`Guard` is `no_guard` or `howl_guard<S, Mics, Bands = 32>`, MuTap's `howl_guard.h` as a policy.
Per microphone it holds a howl detector's state (8.2) and the guard's state machine (arming, open,
open capped, ducked, releasing, latched), its strikes, timers and ramps. Each block, after the
cancellation:

1. each microphone's detector runs over its residual;
2. each microphone's verdict is read from its two statistics, `uncertainty_ratio` (A') and the
   guard's shadow ratio (D), against its thresholds;
3. the guard's update runs across the microphones (the per-microphone attribution of a shared
   howl, the fallback);
4. each residual is scaled by its microphone's gain, ramped as MuTap ramps it.

So the guard needs the Kalman core and a shadow (asserted), and no rescue (5.7). Its policy (MuTap's
`guard_policy`), its cap, each microphone's two thresholds and the detector's numbers are part of
the canceller's design. The detector's resonator coefficients are not: `reset()` computes them into
the state from the bands' count, edges and Q, in the compiled core, with no maths-library call, so
they are the same bits on every target (choice B). The loop period the detector reads (MuTap's
`loop_period_s`, `howl_detector.h:471`) is the loop's to give: `B + d` frames plus `Forward`'s
nominal latency, which the loop's `make()` writes into the guard's design (7.2).

MuTap's guard computes in decibels every block, `log10` of signal-dependent values
(`howl_guard.h:536-537`) and `pow` of its state in its ramps (831, 1171, 1189). The port compares
in the linear domain where a threshold is a constant (a threshold in dB is a constant power ratio)
and ramps through catenae's own libm-free `log2` and `exp2` where a value in dB is needed, so the
audio path calls no maths library; the guard's decisions are re-measured and recorded as moved
(choice I).

**Commands.** MuTap's host calls `clear()` (strikes and level back to 0, the latch released) and
runs a soundcheck (`calibrate_begin()` and `calibrate_end()`, `howl_guard.h:403-470`: each
microphone's two statistics sampled once a block into histograms, whose medians plus a margin
become its thresholds). Each is a thing that happens, which a design, being a value, cannot say.
By O1 they are the control design's events (control 4.1): member functions of the
canceller's configuration that act on its state, `const noexcept`, bounded, allocating nothing,
called between calls on the thread that runs the chain. They are `clear(state&)`,
`begin_soundcheck(state&)` and `end_soundcheck(state&)`. The last computes each microphone's
calibration into a reading in the state (medians, 95th percentiles, maxima and the suggested
thresholds), bounded by the histograms' size; the host writes the thresholds it keeps back into
the design by `set_design()`, so MuTap's `calibrate_end(apply)` becomes an event and the one
setter. The histograms are state (MuTap's are 8 KB a microphone), and `reset()` clears them. An
event acts from the next block the canceller runs: for an event after frame k, the first block
that ends after frame k. That depends on k and not on how calls divide the frames, so the events'
promise holds (control 4.2). The block holds frames from before k, so the event acts up to B - 1
frames early, as control 4.2's Limit has it behind a stage that holds frames back (S72); for a
clear or a soundcheck that is immaterial. In the loop the
canceller and its state are reached through `loop.canceller()` and `canceller_state(state)` (7.6),
and in an echo chain through `steady`'s `.inner()` and its state's `inner`, as control 4.1's table
has it. The draft's proposal, a count for each command in the design acted on when it differed from
the state's, is dropped: the control design keeps a design and an event apart, `set_design()`
meaning a value that the same value again leaves unchanged. The C ABI carries no event: neither the
manifest's six kinds of row nor the control design's seventh (control 3.12) has one. If a notebook
drives the guard's commands, 12.9 adds a kind for one, a function of an entry's configuration and
state, and changes what that design's kind changes (control 3.12's list).

The guard's bus stage, which in MuTap ducks the bus after the reverb, is the loop's (7.5): the
guard publishes the deepest duck among its microphones as a gain in its state.

### 5.9 The design, the spec, `make()`

`canceller_spec<S, Refs, Mics, Core, Prewhitening, Guard>` is an aggregate with a `with_<member>()`
for each member (CAT-STAGE-015), in physical units: times in seconds, frequencies in hertz, at a
sample rate. It holds every value MuTap's configurations hold that is not a size: the core's (the
Kalman filter's transition, smoothing, initial uncertainty and its decay, regularization, transient
floor, novelty discount and narrowband guard with its hold; or NLMS's step, smoothing,
regularizations and IPC fields), the prewhitening's (order in use, ridge, lags, warping), the
shadow's form and numbers, the latch's and rescues' fields, whether to adapt, the guard's policy,
cap, thresholds and the detector's numbers.

`canceller_design` is a class, made only by `canceller<...>::make(spec)`, which returns the stage
or a status (CAT-STAGE-017), or by a checked `from_table()` (D37), as `agc_design` is. It holds the
same values in frames, blocks and coefficients. `make()` is MuTap's three presets (`pem_afc_preset`,
`aec_chain_preset`, `afc_guard_preset`) and every `validated()` of MuTap's configurations, each
refusal a status, and refuses a guard with a rescue (5.7). The designer is compiled
(`src/canceller_design.cpp`), in the stage's type; a `float` one links no software double (the link
gate, as `svf`'s designer).

MuTap computes its presets' fields in `double` and casts (`afc_preset.h:115`, `postfilter.h:1245`,
1284-1287, `howl_detector.h:512, 532-533`). So `make()` is held to MuTap's presets field for field
in `double`, and within a bound stated in units in the last place in `float`, at every geometry
MuTap certifies: computed in `float`, 2 of 6 fields differ at 16 kHz and block 256, and 10 of 90
over 15 geometries (the audit's finding 17), and each target's library may differ again. Pins are
taken over designs given as tables (choice I), so no target's library moves a pin. MuTap's
`tests/test_afc_preset.cpp` carries with that bound.

**Its size.** Counted as `sizeof` of structs with MuTap's configuration fields, values `S`, counts
in 32 bits (the audit's finding 5): in `double`, 392 bytes at one microphone with the guard and
without the detector, 408 at two and 440 at four, within 512 up to eight microphones; in `float`,
232 to 256. The detector's numbers in the design are a few (choice B) and come off that margin; its
coefficients, 768 bytes in `double` at 32 bands, are the state's. Section 15 says what stops the
work if a design does not fit.

### 5.10 State, workspace, and their size

The state holds, per channel and in total: the block being gathered (`(Refs + Mics) * Block`); the
references' overlap-save segments and their spectrum ring (`Refs * Partitions` frames of
`Block + 1` bins); per microphone the filter, the core's own (P and `Psi_s`; or the smoothed
powers and the IPC's spectra), the prewhitening's (its window, its coefficients, its filter
states for each reference and the microphone, its own ring), the shadow's, the latch's and
rescues' counters, the guard's and its detector's (the coefficients included), and the readings.
It is a plain aggregate (D34, D50), sized by the template arguments. It is not all zero at rest:
the Kalman variance starts at the design's initial uncertainty, so the stage writes `reset`.

Counted from that layout, not measured: `float`, one reference, one microphone, block 64, 16
partitions, speech prewhitening of order 16 with lags to 400 and a window of 1,024, a shadow of 2
partitions, no guard: about 41 KB (a recount from MuTap's members gives 10,057 to 10,317 `float`s);
`double` about twice. The workspace holds a frame of `Block + 1` bins for each transform in flight,
the pitch search's residual window, and the back end's scratch. The MPS2 boards leave a 64 KB stack,
less than a `double` canceller's state, so the battery holds states static, as `.bss` (D50). Each
image's `.bss` and stack are measured by the probes (12.9).

### 5.11 Readings and the path

`canceller<...>::reading(const state&)` returns a trivially copyable value, per microphone: the
explained ratio, `uncertainty_ratio` (Kalman), the IPC (NLMS), the shadow's statistic, whether it is
latched, the rescues so far, whether it has gone non-finite (5.12), and the guard's state, gain,
strikes, trips, ducks, re-arms and hints; and a count of the blocks processed, so a host can tell a
new reading from the last. A mailbox carries it off the audio thread, as a meter's reading leaves
(`PLAN.md` 6.2).

The path estimate is larger: `canceller<...>::path(const state&, workspace&, mic, ref, span<S> out)`
writes the `Partitions * Block` taps of one path by an inverse transform per partition, in the
stage's workspace, which holds the transform's. It runs between calls, as
MuTap's `copy_impulse_response()` does, and is an entry where a caller's numbers and buffers enter,
so its indices and spans are checked at the boundary level and CX's decision names it among D27's
entries. The host takes what it needs from it (the direct path's tap, 7.2).

### 5.12 A non-finite input

catenae's usual rule (C10): a non-finite reference or microphone frame reaches the filter through
the update, and the filter stays non-finite until `reset()`. The stage never resets itself and
writes what its arithmetic gives.

It says so (C13): each microphone's reading has a flag that a block went non-finite, set from a
sum the block computes anyway, one test of a value of type `S` a block and no conversion to
`double`. A sum of a block is non-finite if any of its terms is, so the test sees any non-finite
sample of the block it sums by itself:

- on the adapting path, the DC bin of the error spectrum the core transforms, which is the sum of
  that error block; with prewhitening that is the prewhitened error, not the raw residual;
- where adaptation is frozen (the freeze threshold, the transient gate, the narrowband guard's
  hold), the residual block's sum of squares, which the explained ratio computes anyway.

A non-finite filter reaches the residual: MuTap measured that a faulty bin in any slot leaves at
least half of the inverse transform's second half non-finite (`watchdog.h:67-68`), on its own engine
only (74-75: CMSIS-DSP and vDSP not measured); the battery measures it on each back end. The flag
stays set until `reset()`. The suppressor has its own, from its gain spectrum's DC
(`postfilter.h:617`), and the guard's gain is tested where it is applied; claim 120 covered every
stage.

In the feedback loop a non-finite frame out of `Forward` is a reference frame of a later block;
the loop's card tells a caller to end `Forward` with `sanitize`.

### 5.13 What runs where

| | Where | Why |
|---|---|---|
| the type, the traits, gathering and de-interleaving, the readings | `include/catenae/canceller.h` | compile-time sizes |
| the per-bin loops of both cores, the shadow, the IPC, the estimate's sum over partitions | `src/canceller.cpp`, explicitly instantiated for `float` and `double`, over runtime lengths | the bits on every target at contraction off (9.2) |
| autocorrelation, Levinson, the warped autocorrelation, the pitch search | `src/prewhitening.cpp` | the same |
| the detector's resonators and their coefficients at `reset()` | `src/howl_detector.cpp` | the same, with no maths library (choice B) |
| the transforms | catenae's FFT (`fft.h`), per format and back end | D28 |
| the designer | `src/canceller_design.cpp` | D4; `float`'s gated against software double |
| the guard's state machine | `include/catenae/howl_guard.h` | small, per block, its sums the detector's, which are compiled |

The compiled loops take spans and counts, as `detail/fft_fir_kernel.h` does: one instantiation per
format, whatever the geometry. Each header that holds a transform, and `feedback_loop.h`, which
holds a canceller, opens `CATENAE_BEGIN_FFT_NAMESPACE` around it (CAT-ABI-002).


## 6. `residual_suppressor`

### 6.1 Its type and ports

```cpp
template <typename S, std::size_t Refs, std::size_t Mics, std::size_t Block, std::size_t AnalysisBlocks>
class residual_suppressor;
```

Input `port<S, Refs + 2 Mics>`, the canceller's output; output `port<S, Mics>`, one send per
microphone. A block stage of the canceller's block: `input_group` `Block`, `Block - 1` behind,
quantum `Block`. In `canceller | residual_suppressor` it is fed whole blocks, so it adds no waiting
(the law of `PLAN.md` 3.2); its gains add `Block` frames of latency (6.2), so
`steady{canceller | residual_suppressor}` is `2 Block - 1` frames late. `AnalysisBlocks` (a power
of two; MuTap's default 8) sets the estimation's resolution: its analysis segment is
`AnalysisBlocks * Block` frames, a length the format's transform accepts (`fft_accepts<S>`; on
CMSIS-DSP's legs at most 4,096 in `float`, so block 256 there takes at most 16 analysis blocks), as
MuTap's `checked_fft_size` requires.

### 6.2 What it does

MuTap's `residual_suppressor`, per microphone: the coherence between the microphone (residual
plus estimate) and the estimate, on Hann-windowed spectra; the leakage learned only where the
coherence certifies a bin; the Wiener gain on the residual with its floor, attack, release and
release snap; the low-band cap with its sustained certification; the two-window minimum
statistics for the noise floor; and the comfort fill `sqrt(max(0, N - G^2 |E|^2))` times unit
noise. The gains are applied by a linear-phase filter of `2 Block` taps on the rectangular segment,
its zero-phase response centred at tap `Block` (`postfilter.h:603-611`): `Block` frames of latency,
which MuTap's claim 115 counts. Whether that latency is exact (each block's filter symmetric about
its centre) is shown by the battery before the card claims it.

The references are read for one thing, receive activity (6.3).

### 6.3 The receive guard

MuTap's `aec_chain` attenuates the send by a switched loss while the canceller is fresh and the far
end active, until its own convergence statistic latches (`guard_attenuation_db`, its activity
ratio, the 0.9 latch over 20 blocks). That is a loss on the send, so it is the suppressor's here,
latched on the suppressor's own `echo_explained`, which it computes as MuTap's does. It depends on
the stage's own reference channels and its own latch, and is neither a key nor a control (4.1,
choice C). The canceller's latch
(5.7) is separate: two statistics on two framings, and the battery prints both.

### 6.4 Tail, residue, seed

After zero frames the residual and the estimate are zero once the canceller's tail has passed, and
the gains act on zero; but the comfort fill follows the noise floor, a minimum of smoothed powers
that decays geometrically (by the smoothing, MuTap's 0.9 a block) and never reaches 0. So the
suppressor's tail is counted to a level its card states, computed by the designer from the
smoothing and the minimum-statistics window, and its residue is the fill's level there. Its noise
has a private default seed of its own, and an explicit seed in the design reproduces
(CAT-NOISE-004).

### 6.5 Windows and noise

Bits first: the carried suppressor keeps MuTap's symmetric Hann window (computed with `cos` in
`float` or `double` in MuTap's `reset()`, here a table generated on the host whose values are
glibc's at MuTap's geometries, checked whole on x86-64 Linux as the third-band tables are) and its
own xorshift for the fill, so that the oracle can match (9.3). Then catenae's (10.3): the periodic
Hann of `window.h`, constant in the core to 8,192, and `detail/xorshift.h` as `noise` uses it. Each
moves the suppressor's bits, and the ITU rows are re-measured, paired. *Done in 12.8.*

### 6.6 The learned suppressor's place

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
| Input | `port<S, Mics + Aux>`: the microphones, then the channels that reach the feeds without passing the canceller or `Forward` (a backing track) |
| `Canceller` | input `port<S, R + Mics>`, output `port<S, K>`; a block stage whose input group is its block, B |
| `Forward` | input `port<S, K>`, output `port<S, R>`: one channel per loudspeaker feed |
| Output | `port<S, R>`: the feeds |
| `MaxDelay` | the most frames the reference may lag beyond one block |

The aux channels join the feeds through a `mix_design<S, Aux, R>` in the loop's own design, after
`Forward` and after the guard's bus gain, as MuTap adds aux after its chain (`afc_chain.h:410-415`;
choice H). It is a combinator, as `oversample` is. Its 512 bytes follow `Forward`'s, as `agc`'s
follow its weighting's (`is_chain<feedback_loop<...>>` is `is_chain<Forward>`): where `Forward` is
not a chain, the loop's own fields and the canceller's design count within them (choice A).

### 7.2 One block

For each block of B frames, in order:

1. the reference block: the feeds of `B + d` frames ago, read from a ring of `(MaxDelay + B) * R`
   frames in the state, where `d` is the design's delay, at most `MaxDelay`;
2. the canceller runs on the references and the block's microphones: B frames in, B out;
3. `Forward` runs on the canceller's output: B frames in, B out;
4. the guard's bus gain, if the canceller has one, scales `Forward`'s output (7.5);
5. the aux channels are mixed in by the design's `mix_design`;
6. the feeds are the block's output and are written into the ring: what the loudspeakers play,
   aux included, is the reference.

The block the loop writes depends on that block's cancellation, so it can be the reference of the
next block at the earliest: the reference always lags the feeds by at least B. On a rig the delay
`d` is MuTap's `reference_delay_samples`: the measured round trip from a feed written to the same
frame at the microphone, less B, less a margin for its jitter, so that the filter's taps model the
room and not the buffers. It is measured per session and set by `set_design()` between calls (C3);
a change empties nothing and the canceller re-converges on the new alignment. The direct path's tap
is the host's check of it (5.11's `path()`, MuTap's `reference_aligned()`). A delay whose length is
set at run time is what D43 defers as a stage; this one is a value of the loop's own design within a
maximum of its type, and CX's decision decides it as such.

The loop's `make()` takes the canceller, `Forward` and a spec (the delay in seconds, the aux
routing, whether the loop is closed), and writes the loop period the guard's detector reads, `B +
d` frames plus `Forward`'s nominal latency, into the canceller's design (5.8).

### 7.3 What it asserts

When the type is formed: the canceller's input group is B and its format is `Forward`'s; `Forward`
is frame-synchronous or a block stage whose input group divides B (so fed a block it writes a block,
`PLAN.md` 3.2's law), with a ratio of 1:1; and the ports are as 7.1 says. A frame-synchronous chain
and an `fft_fir` of a block that divides B pass; a decimator does not.

`Forward` takes no control. It runs on whole blocks of the canceller's output, which are not the
call's own frames, so a control given at the call would have nothing to line up with, as after
`steady`'s block stage (control 3.6). By D61 the loop is one of the holders that refuse (control
3.10, where this design adds its row), with a message of its own beside `feeding`'s and `fed_by`'s,
`catenae: feedback_loop<> carries no control`, and a compile-fail case. Until D61's first pull
request lands, the loop calls `Forward`'s `run` of four arguments, which a stage with a control does
not have (S35), so a call of the loop around one does not compile (control 3.2). A stage of
`Forward` is moved by `set_design()` between calls (7.6), and the bus gain by the loop itself (7.5).

### 7.4 Arrival, latency, tail, flush

The loop is frame-synchronous itself, as `steady` makes a block stage: it gathers a block of
microphone frames and emits the block of feeds it computed from the last, so it is `B - 1` frames
late plus `Forward`'s nominal latency, and nothing wraps it in `steady` (choice A). From a
microphone to the feeds it is `F / (1 + F G^ z^-(B + d))`, a recursion around an adapting estimate,
so it has no exact latency, and `parallel<..., align::by_type>` refuses it, rightly.

A closed loop's tail is not a property of its parts. With its microphones at zero, the canceller
still estimates the feeds' return and subtracts it: the loop then runs on its own model of the
room, `u = -G F^ u`, whose gain is about the room's, and a loop run above its open-loop limit
(which is the reason it exists) need not decay. A flush in catenae is zero frames fed for the tail,
which a stage cannot tell from silence. So (choice A): the design holds `closed`, true by default;
open, the loop freezes its canceller and bypasses it, `Forward` reading each microphone as its
residual, and is `Forward` behind a delay line, whose tail it reports; `tail_frames()` is that open
loop's; CX's decision exempts a closed loop from CAT-STAGE-019, which the battery checks with the
loop open; and the card tells a caller to open the loop before a flush.

From outside, the loop is one leaf for the control design's rule of where a control may enter, as
`steady` is (control 3.6): frame-synchronous at a ratio of 1, it hands the next stage the call's
own frames. So a stage that takes a control may follow it in a chain, and `latency_before` (control
3.8) counts the loop's nominal latency ahead of that stage.

### 7.5 The guard's bus gain

MuTap's guard ducks each microphone before the forward stages and, through its bus stage, ducks
the bus again after the reverb, so that a ducked howl does not keep ringing in a charged reverb
(MuTap measured the voice 19.40 dB lower 0.5 s after a trip with the FAUST Dattorro plate, with the
bus stage than without, on macOS: `howl_guard.h:185`, `docs/howl-guard.md`). Here the loop applies
the guard's bus gain to `Forward`'s output, before the aux channels join (choice H). That is after
all of `Forward`, where MuTap's was before its output delay line; the row is re-measured on the
battery's own plate (choice E), paired. By O4 the place stands, and is looked at again when the
control design's last part is designed (4.1). The gain depends on
the guard's statistics of the microphones and is applied inside the loop that holds the canceller,
so it is neither a key nor a control (4.1, choice C). It is one value for the bus, the deepest of
the microphones' ramped ducks (5.8), multiplied by the loop and not by a stage of `Forward`.

### 7.6 State, and reaching inside

The state holds the canceller's state, `Forward`'s state, the ring, and the blocks being gathered
and emitted. `loop.canceller()`, `loop.forward()`, `canceller_state(state)` and
`forward_state(state)` reach the parts, as `stage<I>()` and `stage_state<I>()` reach a chain's, so a
host reads the canceller's reading and path, and sets a stage of `Forward` by
`apply_design<T>(loop.forward(), design)`. An event reaches a stage inside the loop the same way
(control 4.1): the guard's `clear` is `loop.canceller().clear(loop.canceller_state(state))`, and a
stage of `Forward` is reached through `loop.forward()` and `forward_state(state)`. The loop is a row
of control 4.1's table of holders, and of 3.10's, added by whichever of the two designs lands
second: this one, which adds them to `docs/design/control.md`.

### 7.7 Several feeds

With `R` feeds, `Forward` ends in R channels: a bus fanned out by a `mix`, then per feed a
`frequency_shifter` of its own shift and whatever else that feed has. Each microphone's filter is
R paths (5.5). The feeds are of one bus and so correlated: without a shift per feed the paths are
not unique, and the canceller can cancel their sum while it holds, and misidentify the paths. The
measurement, in its own pull request (12.6):

- the misalignment of each path and of their sum, with the shifts equal and with them apart (one
  feed +2 Hz, another -2 Hz, and others the battery chooses), on MuTap's rooms;
- the added stable gain against one feed's, by material;
- what a change in the monitor mix does (the non-uniqueness's failure): the residual's rise and
  the time to recover;
- each, Kalman and NLMS; and the rules for 5.5's three statistics, chosen by it.

What it finds decides whether the diagonal form of 5.5 is enough or a joint update is designed,
which is designed only if the measurement asks for it (O7), and whether the echo side's stereo far
end is in CX (O6, 12.8). *It asked for one: the joint update is `joint_update.md`'s, built as 12.6's
second part, and O6 is decided in 12.8 over it.*


## 8. The forward path's stages

### 8.1 `frequency_shifter<S, Ch>`

MuTap's single-sideband shifter: the analytic pair from two chains of four second-order allpass
sections in `z^-2`, the quadrature output delayed a frame; a recursive quadrature oscillator
renormalized by a Newton step every few frames; `out = re cos - im sin`. A 1:1 stage, its design
the shift in hertz at a rate, `set_design()` between calls continuous in phase; a shift of 0 a
bypass that keeps the chains running, the switch a discontinuity its card states. Its latency is
not exact (the allpass pair's group delay depends on frequency); its tail the allpass chains'. It
takes no control in CX. A shift moved by a signal would be the control design's frequency, a
fraction of Nyquist that is negative for a shift down (S7), on a stage outside the loop: inside it
none could reach the shifter (7.3).

**The coefficients.** MuTap's eight are Olli Niemitalo's, from his web page, which states no
licence (MuTap's `THIRD_PARTY_NOTICES.md` records how they came in). catenae implements from
published literature (D12). A two-path allpass half-band, shifted by a quarter of the rate, is an
allpass Hilbert pair, and catenae already designs and carries such half-bands (`iir_tables.h`).
By O2 the pair is designed by the table generator from a published method (Regalia, Mitra and
Vaidyanathan), read before it is written, with its image rejection measured against MuTap's
(44.25 dB at 30 Hz at 48 kHz, `include/mutap/frequency_shifter.h:60`, and the rest of
`tests/test_frequency_shifter.cpp:120`'s table).

### 8.2 `howl_detector<S, Ch, Bands>`

MuTap's detector, per channel: a bank of `Bands` resonators, per-band growth per loop pass with an
integrated rise, the level catch against a ceiling and against the programme's level. An analyzer
(`analyzer_traits`): its hop the block, its result the verdict and which path fired it, per
channel, so `tap{howl_detector{...}}` watches any signal for howl. Its design holds the bands'
count, edges and Q, its thresholds and times; `reset()` computes the resonators' coefficients into
the state (choice B), so the design fits a configuration and the analyzer fits `tap`. Its
resonators are written from the literature (Steiglitz; the cookbook band-pass), and its growth,
ceiling and level decisions stand as the stage's own, named so on its card (choice D). Its `log10`
per band every block (`howl_detector.h:343, 350, 417, 422, 639, 715`) becomes linear-domain
comparisons or catenae's own `log2` (choice I). Each moves MuTap's detector rows, which are
re-measured, paired.

### 8.3 The reverb mixes

`reverb_mix` (`y = (1 - w) x + w r`) is a fan-out `mix<S, 1, 2>`, then `parallel<dry, wet,
align::by_caller>` with a `gain` at unity as the dry arm and the reverb as the wet one (in `steady`
if it works in blocks), then `mix<S, 2, 1>`; `shifted_dry_mix` (the dry path shifted, so the
reverb's tail never recirculates through the shifter) is the same with a `frequency_shifter` as the
dry arm. Both are written in the example and the guide, with no code of their own. catenae has no
reverb engine, and the battery's reverb is a test fixture, a plate written from Dattorro's paper
(choice E).


## 9. Formats, bits and the oracle

### 9.1 `float`, `double`, and what q31 would need

`float` and `double`, the two MuTap pins. The format is the first template argument, so a later
fixed-point canceller is the same type. D47 has CI instantiate each stage's contract at q31
(`tests/q31_traits.cpp`): each new stage's traits compile there, and its arithmetic is refused at
compile time until a fixed-point design exists, which CX's decision states.

What a q31 canceller would need, so the types leave room and nothing here forecloses it:

- **Spectra.** catenae's q31 forward grows a segment by `log2 N + 1` bits and its inverse is block
  floating with an exponent (`PLAN.md` 5.2). The filter's partitions, the products summed over
  partitions and references, and the estimate's inverse each need a stated headroom; the sum over
  `Refs * Partitions` products grows by up to `log2(Refs * Partitions)` bits.
- **The Kalman variance.** P spans many decades between reset and convergence (the guard's factory
  threshold on A' is -23.842 dB, `docs/howl-guard.md`). A fixed-point P needs a mantissa and a
  shift per partition, or the log domain `detail/log_domain.h` gives the dynamics family.
- **The divisions.** The gain `P / denom` and NLMS's normalizer are a division per bin per block;
  `svf`'s seeded reciprocal (`docs/design/svf.md` 10.4) is the model.
- **Levinson.** In fixed point it is a solved problem in published speech codecs; its stability
  test (each reflection coefficient below 1) is exact in integers.
- **The suppressor.** Coherence and Wiener gains are ratios of smoothed powers, the same division.

Each would be new numeric design with its own floors, as C6 was. None is designed here.

### 9.2 One row of bits

MuTap pins its output bits per CI leg, and the rows differ (`tests/fingerprints/*.txt`): some legs
share a row (Clang's equals GCC's on x86-64; for `fdaf`, `fd_kalman` and `pem_afc` in `float`,
MSVC's equals x86-64's, Hexagon's equals macOS arm64's and the M33's the M55 split-radix leg's),
and the rest differ, the suppressor's on MSVC too. catenae pins one row on its own engines (choice
I), checked on every target in `float` and, by choice P, in `double` on the targets whose `double`
arithmetic rounds correctly (9.3):

- the per-bin loops, the predictors, the pitch search and the detector are in the compiled core at
  contraction off (5.13), where GCC's fused multiply-adds on the Arm FPUs cannot reach them;
- no maths library on the audio path. Every call MuTap makes on it: the guard's `log10` and `pow`
  (5.8) and the detector's `log10` (8.2), which become linear-domain comparisons or catenae's own
  `log2` and `exp2`, their decisions re-measured; `std::sqrt`, which IEEE 754 rounds exactly, stays
  (the IPC, the pitch search's normalization);
- the constants MuTap computes with the maths library (the suppressor's window with `cos`, the
  receive guard's loss and other levels with `pow`, `postfilter.h:264-269`, 958, 1110) are tables
  generated on the host whose values are glibc's at MuTap's geometries, checked whole on x86-64
  Linux, as the third-band tables are, so the oracle's lines can match;
- the designer calls the target's library in the stage's type (as `svf`'s does), so a design made
  by `make()` can differ by target: pins are taken over designs given as tables (`from_table()`),
  and `make()` is held to those tables within the bound of 5.9;
- no `double` in a `float` image: MuTap's 51 lines holding 56 casts to `double` in its headers
  (`grep -c 'static_cast<double>' include/mutap/*.h`, summed), three of them on the audio path
  (`fdaf.h:399`, `lpc.h:73, 83`), become tests in `S`, and the link gate holds each `float` image to
  no software double on the Arm keys;
- on the CMSIS-DSP and vDSP legs the transforms are the back end's, and an adaptive recursion's
  error has no bound from one transform's tolerance (MuTap measured vDSP failing two `float` rows,
  and builds its cancellers without it, `docs/itu-compliance.md`, "On Apple, MuTap uses Ooura for
  float32, not vDSP"). There the batteries check the claim groups' limits as measurements, not bits
  or a tolerance (choice J), and a limit that fails is a stop condition (15).

### 9.3 The oracle

catenae's own float and double FFT is DspTap's engine with the sign `exp(-i)` and D25's frame,
bit-equal to DspTap's output conjugated but for the sign of a zero (`NOTICE.md`, `src/fft_srdif.h`'s
row). DspTap's out-of-place inverse multiplies by `2 / N`, an exact power of two
(`include/tap/dsp/fft.h`, `inverse`), where catenae's returns an exponent; the port multiplies by
the same power, so the scaling moves nothing. Every per-bin operation in MuTap's cores commutes
with conjugation.

It holds as a measurement, before anything is built: MuTap's own fingerprint harness, compiled
against MuTap's headers with only its real FFT replaced by catenae's behind an adapter, prints
MuTap's committed x86-64 lines for its ten components that are not learned, as they are
(`docs/sketches/cancellers/oracle/run.sh /path/to/MuTap /path/to/DspTap` on x86-64 Linux, GCC
13.3.0, glibc 2.39: "oracle: the 10 lines are MuTap's linux-gcc row"). Hashing `x + 0` changes none
of them, and no sign of a zero differs. So the oracle is MuTap's committed lines
(`tests/fingerprints/linux-gcc.txt`, which Clang's equals), carried as catenae's pins with that
command, the compiler, the library and DspTap's pin (`2137d86`) recorded.

A port of the arithmetic, not of the headers, matches only if it keeps MuTap's order (the audit's
finding 28, measured: with these rules 0 samples differ in either format; with every bin through
the complex formulas and sums in natural order, 188,014 of 204,800 in `float`):

- the DC and Nyquist bins through their real-only expressions, associated as MuTap's are
  (`fd_kalman.h:478-481, 499-508`);
- every sum across bins in MuTap's order, DC, then Nyquist, then bins 1 to B - 1 (`fd_kalman.h:427-
  431`, `fdaf.h:339`, the explained ratio's);
- the NLMS normalizer's sum over the ring's slots in its order (`fdaf.h:251-253`), the shared ring
  included (5.6);
- the comfort noise's two draws per bin, DC and Nyquist included, the imaginary draw's sign as it
  is after conjugation (`postfilter.h:671-673`).

What each line exercises, and what none does:

| Line | Matched in | Exercises | Does not |
|---|---|---|---|
| `fd_kalman` (`aec_chain_preset`'s core, block 256, 8 partitions, 48 kHz) | 12.1 | the Kalman update, the gradient constraint | the narrowband guard (never tripped on the corpus), the decay prior (off at that hop) |
| `fdaf` | 12.2 | NLMS and its control stack | |
| `pem_afc` (speech predictor, NLMS core) | 12.3 | prewhitening, the pitch search | the Kalman core under prewhitening |
| `postfilter` | 12.7 | the suppressor, given a fixed pair | |
| `aec_chain` | 12.7 | the chain, the receive guard | the rescue: MuTap's makes no lift on the corpus, which latches at block 104, so the canceller's own rescue does not move the line if the receive guard is MuTap's exactly |

What no line reaches (the narrowband guard, the decay prior, the rescue, the guard, the detector,
the shifter, the loop) is checked by lines added to the corpus: scenes that trip each, run through
MuTap's own classes over the oracle's adapter and recorded with their command before MuTap retires
(choice M). Once matched, each line is catenae's pin, on every leg in `float` and on the legs choice
P names in `double`; a step that moves it re-pins it in the same change, with the reason, as
`docs/contracts/conventions.md`'s rule for pins has it.

MuTap's own `pem_afc` `double` line differs on the M33 from x86-64's (`e67db00b2fcdb383` against
`8be29a607cd6e387`), and the bisection of 11.5 found why: not MuTap's arithmetic but the target's.
The two part first in block 166 of the corpus, whose autocorrelation is the same bits on both and
whose Levinson-Durbin coefficients are not; in its 13th step `err *= 1 - k * k` (`lpc.h:94`)
subtracts k² = `0x3def3c18515724a1` from 1, and x86-64 gives `0x3fefffffffe0c3e8`, the value
correctly rounded, where the M33 gives `0x3fefffffffe0c3e7`, 0.68 of a unit in the last place away.
The M33 has no double-precision unit, so the subtraction is libgcc's `__aeabi_dsub`
(`libgcc/config/arm/ieee754-df.S`, `adddf3`, the same text from GCC 13 to its master). When the
exponents differ by exactly 33 it keeps one guard bit of the smaller operand and folds the rest into
a sticky bit, so a result that loses its leading bit has no rounding bit left and is rounded down.
Of 400 subtractions at each exponent difference from 0 to 60, half of them from the bottom of the
larger operand's binade, 58 differ from x86-64's at 33 and none at any other, on the M4 without its
FPU and on the M33 alike; the M0's Thumb-1 routine differs nowhere, nor does the `float` routine in
62,000 subtractions (`docs/sketches/cancellers/bisect/run.sh /path/to/MuTap`, Ubuntu 24.04's
arm-none-eabi-gcc 13.2.1 and qemu-system-arm 8.2.2). The routine's steps run in Python as its source
writes them give the M33's bits, so the emulator is not the cause. catenae's M4, M4F, M33 and M55
legs all do their `double` arithmetic in that routine. So catenae's core cannot by itself give the
M33 the x86-64 row for this line, or promise one row for any `double` line on those legs, and the
stop of section 15 was reached. The maintainer chose on 2026-12-10 (section 14, P (c)): the `double`
lines are pinned on x86-64, arm64, Apple's and Hexagon, whose `double` arithmetic rounds correctly;
the M4, M4F, M33 and M55 check every `double` limit and no `double` pin; every `float` pin is
checked on every leg; and the case goes to GCC (`docs/sketches/cancellers/bisect/gcc_report.md`,
with `gcc_case.c`).


## 10. The explorations

Each lands before MuTap retires (choice M), after the oracle has matched what it moves, with its
criteria stated before it runs, and records what moved by a comparison on one runner in one job.

### 10.1 The pitch search by transform

MuTap's speech predictor re-filters the window through the new short-term predictor and then, for
every lag from 32 to 400, sums three products over the window (`lpc.h`,
`speech_predictor::analyze`): about 894,000 multiply-adds a block at a window of 1,024
(`3 * sum over lags of (1024 - lag)`, 894,456). It dominates: MuTap measured `pem_afc` on the
speech cascade at 432 µs a 64-frame block against 46 for the Kalman core alone (`HANDOFF.md:21-25`,
Linux x86-64), and its ratchet at block 256 12.8, 5.7 and 3.6 times the core on the M55, the M33
and Hexagon (MuTap's `bench/baselines.json`, `afc_speech_256` over `fdkf_48k` per key: 12.84, 5.69,
3.59). In instructions per second of 48 kHz audio, `afc_speech_256` is about 843 million on the M55,
754 million on the M33 and 255 million on Hexagon, and at block 64 3,177, 2,603 and 822 million
(`bench/baselines.json`, setup included).

The cross term over all lags is exactly the window's autocorrelation (the residual starts from zero
state): a forward transform of the window zero-padded to `2 Window`, its squared magnitude, an
inverse. The two energies per lag are prefix and suffix sums of squares. The exploration's criteria
are MuTap's own for the same change: the lag chosen within one of the direct search's, at least 99 %
of blocks the same voicing, at most 0.5 % false voicing, and at least five times cheaper. It
measures the cost on every key and the rows that depend on it: claims 12 to 17, 21 to 27, 34 to 37
and 47 to 68, and the guard's thresholds, since a change in the prewhitened error moves D, whose
usable window is about 1 dB, and A' (MuTap's `docs/production-readiness-audit.md` 2). In `float`
the transform's error is relative to the zero lag, the window's energy, so the voicing threshold's
decisions near a tie are where it shows.

### 10.2 A subband canceller, measured

A throwaway sketch (`docs/sketches/cancellers/subband/`, C++ over catenae's `stft` and `istft`,
not library code, removed when CX is done): per bin of a windowed STFT, a canceller of a few
taps in that bin alone, and the suppressor's rule on the same frames. Measured against `canceller`
on MuTap's rooms and the ITU signals: the misalignment and residual echo it reaches on white and
coloured references (Avargel and Cohen bound the depth of filters within a band), double talk,
the suppressor's transparency at the STFT's resolution (MuTap needed eight blocks' resolution for
P.501's double-talk combs), latency, and cost per block. It decides nothing by itself: it is
evidence for or against a later STFT-domain stage the maintainer may want.

### 10.3 catenae's window and noise in the suppressor

6.5: the periodic Hann of `window.h` and `detail/xorshift.h`, each moving the suppressor's bits;
the ITU and G.168 rows re-measured, paired with the carried ones.

### 10.4 One reference ring

5.6. It moves no bits, so it is built in the first pull request, not after.


## 11. The evidence

### 11.1 MuTap's claims, and how each carries

MuTap's `docs/claims.md` has a row for each number its README quotes, 127, with the test that gates
it or none. Each becomes a requirement of kind Limit or a promise, cited by a test, in the pull
request that carries its piece. A row MuTap gates moves with its test. Of the rows whose gate is
"none" (1, 2, 6, 7, 25 to 27, 30, 32, 33, 35, 36, 38, 39, 41 to 43, 46, 49, 53, 55, 57, 69, 72, 74,
76, 79, 98 to 101, 103 to 105 and 118), the register calls 13 findings and 22 a document's table, a
fixture or a configuration constant (its Summary); each carried one gets a test or is dropped with
the reason, in the pull request that carries its piece. The rows the register marks `DRIFT` (16, 78,
80, 81, 108), and row 109, whose header and row comment disagree, take the value the carried test
measures in the paired run (choice M). Claims 86, 87, 111 and 112, whose measured values are only in
`docs/itu-compliance.md`, get a test that prints them. Most rows run the canceller with
prewhitening (MuTap's tests drive `pem_afc` around either core, `tests/test_aec.cpp` and
`tests/test_fd_kalman.cpp` included), so most carry in 12.3.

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
| The suppressor | 69 to 81 | 12.7 | CAT-RESIDUAL-SUPPRESSOR |
| The ITU suite and the G.168-adapted battery | 82 to 102 | 12.7 | CAT-RESIDUAL-SUPPRESSOR, CAT-CANCELLER |
| The proof notebook, the learned suppressor | 103 to 105 | 12.9 (the notebook); C4 (the rest) | |
| The compliance table and `float` | 106 to 119 | 12.7 (117 and 119 need the narrowband guard, 12.1) | CAT-RESIDUAL-SUPPRESSOR |
| The watchdog, the fingerprints, the ratchet | 120 to 122 | 120 replaced by 5.12's reading (12.1); 121 by the oracle (9.3); 122 by catenae's ratchet (12.9) | CAT-CANCELLER |
| The preset | 123, 124 | 12.3, `make()` against MuTap's presets within 5.9's bound | CAT-CANCELLER-DESIGN |
| The ratchet's ratios | 125 to 127 | 12.9, measured again on catenae's keys | |

And what MuTap's register does not number: the guard's rows (`docs/howl-guard.md`,
`tests/test_howl_guard*.cpp`, `tests/test_convergence_stats.cpp` for A' and D), the loop's
(`tests/test_afc_chain.cpp`), the two-microphone rows (`docs/two-mic-afc.md`), the decorrelation
rows (`tests/test_afc_decorrelation*.cpp`) and the reverb rows (`docs/reverb-afc.md`,
`tests/test_reverb_*`): 12.4 to 12.6, CAT-HOWL-GUARD, CAT-HOWL-DETECTOR, CAT-FEEDBACK-LOOP and
CAT-FREQUENCY-SHIFTER. Many of their headlines are sweeps no CI image can run
(`docs/howl-guard.md`'s `MUTAP_SLOW` sweeps of 245 to 2,079 s each; `docs/reverb-afc.md`'s of 67,810
to 106,197 CPU-seconds, with hours of audible rigs; `docs/two-mic-afc.md`'s Conditions of 12,462 and
2,747 s, some of whose tables no test prints). So each such number is classed (choice K): gated in
the default battery; a sweep, run once off CI and recorded with its command and host; or printed by
nothing, so given a test or dropped. `tests/test_spectral_reverb*` is not carried (choice F).

### 11.2 The harness

What carries into `tests/support/cancellers/`, rewritten to catenae's tests' conventions:
`closed_loop.h` (the loop with gain, delay and the loudspeaker's limit, howling detection, the
bisected stable gain, the phase-exact limit), `echo_scenario.h`, `rooms.h` and
`loudspeaker_band.h` (the 80 Hz high-pass and 16 kHz low-pass every closed-loop path runs
through), `portable_random.h` (the same rooms from any standard library), `itu_signals.h` and
`itu_levels.h` (P.501's synthetic signals from the recommendations' descriptions, dBm0(A)),
`itu_chain.h`, `window.h`, `guard_loop.h` and `guard_runs.h`, `howl_materials.h` and
`howl_runs.h`, `karaoke_asg.h`, `two_mic_loop.h`, `decorrelated_loop.h` and `reverb_rig.h`; and
`tests/fixtures/`'s four rooms with their generator. `reverb_rig.h` and `howl_runs.h` include
MuTap's FAUST-generated plate and faust-icc's code (`reverb_rig.h:44`, `howl_runs.h:48`); they carry
over a plate written from Dattorro's paper as a test fixture, and the faust-icc baseline comparisons
are dropped (choice E). The instruments where catenae has its own
(`tests/support/catenae_test/analysis.h`) are catenae's.

### 11.3 Where it runs

| Image | Label | Holds | Runs on |
|---|---|---|---|
| `catenae_tests_canceller` | (none) | the stage contracts (the generic harness, counts, chunking, the arrival numbers), `make()`'s refusals, the oracle's pins, the readings, non-finite, one single-seed check per claim group at a small geometry | every leg, both levels, and under QEMU |
| `catenae_tests_feedback` | (none) | `feedback_loop`, the guard, the detector, the shifter: contracts and single-seed checks | the same |
| `catenae_tests_suppressor` | (none) | the suppressor's contracts and single-seed ITU checks | the same |
| `catenae_tests_feedback_claims` | `claims` | every gated closed-loop and guard claim, medians over the seed sets | a job of its own (below) |
| `catenae_tests_echo_claims` | `claims` | every gated open-loop, suppressor, ITU and G.168-adapted claim, at 48 and 16 kHz | the same |

MuTap's default battery is 420 tests and 6,805 CPU-seconds by its own record, 24 of them over 60 s
costing 4,531 s, run serially on a host it does not state (MuTap's
`docs/production-readiness-plan.md:314`); on the hosted runner, at `c6ce7a7`, it is 445 tests in
3,818 s (11.5). MuTap then moved its claims to a nightly run. catenae's hosted tests have a CTest
limit of 300 s and a hosted job 180 minutes; every leg runs the whole suite at both levels, at C++20
and 23 on `main` too, and waf runs `--alltests`. So (choice K) the claims images run in a job of
their own, Linux GCC 13, Release, at `boundary`, on demand and nightly, their tests split under the
CTest limit and run in parallel; every other leg, the audit pass, the C++20 and 23 builds, waf's
`--alltests` and `docs.yml` exclude the label (`-LE claims`); the site shows their results from that
job's artifact, not by running them (`scripts/build_site.sh` runs each image `CATENAE_TESTS` names,
and `docs.yml` has 30 minutes). This departs from `PLAN.md` section 8, where every leg runs both
levels: CX's decision says so, and the CI table in `CLAUDE.md` and section 8 gain the row. Under
QEMU, by choice Q (section 14, on what 11.5 measured), the M55's two legs run each image's checks
whole and the M4, M4F and M33 legs its contracts and short checks, the long checks left out by the
core an image is built for; `CATENAE_TEST_EMULATED` thins their grids there as it thins others.

### 11.4 The requirements and the words

| Document | Prefix | Header |
|---|---|---|
| `requirements/canceller_design.sdoc` | CAT-CANCELLER-DESIGN | `canceller_design.h` |
| `requirements/canceller.sdoc` | CAT-CANCELLER | `canceller.h` |
| `requirements/howl_guard.sdoc` | CAT-HOWL-GUARD | `howl_guard.h` |
| `requirements/howl_detector.sdoc` | CAT-HOWL-DETECTOR | `howl_detector.h` |
| `requirements/residual_suppressor.sdoc` | CAT-RESIDUAL-SUPPRESSOR | `residual_suppressor.h` |
| `requirements/feedback_loop.sdoc` | CAT-FEEDBACK-LOOP | `feedback_loop.h` |
| `requirements/frequency_shifter.sdoc` | CAT-FREQUENCY-SHIFTER | `frequency_shifter.h` |

The glossary (`docs/contracts/glossary.md`) gains a row for each word these pages use in a fixed
sense, in the change that brings it: residual, echo estimate, path, shadow, latch, rescue, strike,
duck, soundcheck, feed. Two are taken: *guard* already names the guard band filter and guard bits,
so this one is always the *howl guard*; *reference* already names the leveler's level reference and
the scipy references, so this one is the *canceller's reference* where the page is not about it
alone.

### 11.5 What is measured before 12.1

Three numbers the plan rests on, measured before the first pull request (choice K): MuTap's
default battery timed per test on the hosted runner the claims job will use, which sets that job's
split, its limit and its cadence; MuTap's bare-metal selection built as an M4 without its FPU and
run under QEMU, which says what the soft-float leg can run of each claim group's check; and MuTap's
`pem_afc` `double` line on the M33 bisected, which 9.3 records.

The first two were taken on 2026-12-10 by run 48452292495 of MuTap's repository, on the runner
catenae's legs use (`ubuntu-24.04`, image 20261129.29.1, four processors of an AMD EPYC 7763):
`docs/sketches/cancellers/measure/mutap-workflow.yml`, run as `.github/workflows/cx-measure.yml` on
MuTap's branch `ccr-9a58574d-i0s8qp` at `f26ec91` (MuTap at `c6ce7a7` with that file added and its
own workflows held to `main`), its scripts read from catenae at `c0f447c`. Its two artifacts hold
each test's time and the totals `summarize.py` prints from them; the sketches' README says how to
run it again.

**The battery.** Built as MuTap's Linux GCC job builds it (GCC 13.3.0, Release) and run serially by
`ctest --output-on-failure`, which prints each test's seconds (CTest has no `--timing`): 445 tests,
417 passed and 28 skipped (the 26 sweeps behind `MUTAP_SLOW` and two of the spectral reverb's), in
3,818 s. Nineteen take over 60 s and cost 1,587 s; none reaches 300 s, the longest,
`ReverbStage.CancellerHoldsBehindThePlates`, taking 160 s. MuTap's own Linux GCC job took 66 minutes
at `c6ce7a7` (its run 38575653131). By 11.1's assignment the echo claims take 1,836 s (the
G.168-adapted battery 740, the ITU suites 1,077), the feedback claims 1,800 (the guard's host rows
1,082, the reverb's 241), what is not carried (choice F) 103, and the rest 80.

So the claims fit one job, and section 15's stop is not reached: no test needs splitting under
CTest's 300 s; the two claims images of 11.3 are about 1,800 s each, serially; the job's limit is
100 minutes, half as much again as the whole run serially, the margin catenae's legs keep, which
leaves room for a port slower than MuTap; and its cadence is choice K's, nightly and on demand. Run
four at a time, as 11.3 has it, the job is shorter by what four processors give, which its first
run measures.

**The bare-metal selection.** The image MuTap's M33 and M55 legs run (its `tests/CMakeLists.txt`'s
filter: the `float` suites, the `double` Kalman core, one seed of each closed-loop canary, the
contracts), built MinSizeRel by `measure/arm-cortex-m4-soft-mps2.cmake` with Ubuntu's
arm-none-eabi-gcc 13.2.1 (1,558,336 bytes of code) and run under qemu-system-arm 8.2.2 on
`mps2-an386`, each line timed by the host (`time_lines.py`): 136 tests, all passed, in 2,764 s. Ten
take over 60 s and cost 2,360 s; four take over 300 s, the longest,
`pem_afc_test/0.StabilizesTonalNearEndWhereNaiveHowls`, 434 s. Six suites take 2,606 s of it: the
guard's state machine 595 (20 tests), the preset's 551 (5), `pem_afc`'s 434 (1), the echo
canceller's 348 (2), the burst's 340 (1) and the Kalman loop's 338 (1); the other 130 tests take
158 s. With an FPU the same image took 997 s on MuTap's M33 leg and 295 s on its M55 (run
38575653131).

catenae's soft-float leg took 49 to 64 of its 100 minutes on the last three runs of `main` that ran
it (47954632030, 48052985317, 48141313756), each level's tests 1,058 to 1,437 s and its slowest
image, `catenae_tests_svf_emulated`, 239 to 324 s of the 600 s an image has. The selection as MuTap
runs it would add 92 minutes over the two levels, and its longest test alone is 72 % of an image. At
the leg's slowest recorded run, 66 minutes (run 47621932115), the canceller's three images would
have about 1,000 s a level, their builds included: the contracts and the short checks fit, the six
long checks do not, and four of them and the preset's, 2,011 s, are the canceller image's, which
has 600. So section 15's stop, the bare-metal images do not fit, is reached on the soft-float leg,
and the maintainer chose on 2026-12-10 (section 14, Q (a)) that the long checks run on the M55's
two legs alone. The M33's legs are at it too: the selection's 997 s there is 33
minutes over two levels, on a leg that took 43 to 51 of its 100 minutes and, with CMSIS-DSP, 44 to
67 of its 80, on the same three runs. The M55's 295 s fits each of its legs, which took 22 to 38.


## 12. The pull requests

Nine (choice L), keeping C8's order, and since 2026-12-16 ten, the sixth in two parts, its second the
joint update's core (`joint_update.md`, J5): the canceller in three, the feedback side in three, then the
echo side, the explorations, and the harness and pages. Each ends with its battery green on every
leg at both levels, its claims image green in its job, and its numbers on its cards from the run
that measured them; the scripts of `CLAUDE.md`'s list before each push. Each pull request that
moves a row records the comparison, paired, on one runner (choice M).

### 12.1 `canceller` with the Kalman core, open loop

`canceller.h`, `canceller_design.h`, `src/canceller.cpp`, `src/canceller_design.cpp`; `Refs` and
`Mics` general, the reference ring shared (5.6), no prewhitening, the decay prior and the narrowband
guard (5.3), the shadows, the latch and the rescues (5.7), the readings, the non-finite flag.
MuTap's `fd_kalman` line matched (9.3), and corpus lines that trip the narrowband guard and use the
decay prior. The rescue measured on the bare canceller's path change (MuTap's
`TracksAbruptPathChange`, and G.168's path change without the suppressor), where the stop condition
on C6 is decided. MuTap's own tests of the bare core (`tests/test_fd_kalman.cpp`'s white-noise
identification and abrupt path change, its configuration refusals), claim 120's replacement, and
the stage contracts. The harness's open-loop scenario (`echo_scenario.h`, `rooms.h`, the fixtures).
The link gate for the `float` designer and stage.

*Written on 2026-12-10, in the image `catenae_tests_canceller` (`requirements/canceller.sdoc` and
`canceller_design.sdoc` hold what it measured, each number the battery's own line). Where it
differs from the above:*

- *`ShadowPartitions` defaults to the lesser of 2 and `Partitions`, so that a filter of one
  partition is a type. With none, the shadow rescue is absent and the drop rescue runs alone:
  whether the rescues are on is the design's, a value, so nothing is asserted.*
- *`path(state, workspace, mic, ref, out)` transforms in the stage's workspace, which the caller
  holds for its calls, and not in a scratch of its own; its indices and its output's length are
  checked at the boundary under a code of their own, `check::path_out_of_range`.*
- *The shadow holds while the main filter holds, by the design's `adapt` or the narrowband guard:
  MuTap's comparator went on learning, but a filter held by the host is not compared with one
  that learns.*
- *`make()` in `float` is within 10 units in the last place of MuTap's preset for the near-end
  smoothing, at 8 kHz and block 1024, its counts within 1: the spec's 0.9 is a `float` raised to
  the ratio of the hops, a `float` too, which leave 9 units with a correctly rounded `powf`
  (glibc's, and newlib's on the M55); newlib's on the M4, the M4F and the M33 is 1 unit from it
  at some geometries, which takes the M4's to 10 (CAT-CANCELLER-DESIGN-007). The pins are taken
  over tables (choice I).*
- *G.168's composite source signal is converted a period at a time, within 4.6e-6 of the stream
  converted whole at 48 kHz, 13 times faster (`CssByPeriodIsTheStreamConvertedWhole`).*

### 12.2 The NLMS core

Its update, IPC and control stack; MuTap's `fdaf` line matched; claims 3 to 5, the open-loop
adaptation rows (18 to 20, 28, 29) and the Kalman core against NLMS (44 to 46).

*Written on 2026-12-10, in the same image (`tests/test_canceller_nlms.cpp`; `requirements/canceller.sdoc`
019 to 027 and `canceller_design.sdoc` 008 and 009 hold what it measured, each number the battery's
own line). MuTap's `fdaf` line is matched in both formats, and a second, unconstrained with its
powers smoothed, printed through MuTap's classes. Claim 46, which MuTap's header quoted and no test
of its measured, is measured and held: a step of 0.1 is 2.8 dB behind the Kalman core at block 30
and 1.9 at 300. Where it differs from the above:*

- *`canceller_spec<S, Refs, Mics, nlms>` is a spec of its own and holds NLMS's fields alone: the
  latch's, the rescues' and the narrowband guard's are not refused by `make()` (5.7, 5.9) but are
  not in it, so an NLMS canceller asked for a rescue does not compile. The latch and the rescues
  run for the Kalman core alone.*
- *MuTap's NLMS has no preset at a rate. `defaults(rate)` is its configuration's defaults, its two
  smoothings given at the hop its harness runs, 256 frames at 48 kHz, and `make()` raises them to
  the ratio of the hops as the Kalman core's preset raises its own (CAT-CANCELLER-DESIGN-009).*
- *The transient gate reads the error's power, not a reference's (5.5 counted it among the
  statistics of one reference): it is one per microphone and needs no rule at several references.
  The IPC's chance level counts `Refs * Partitions` cells, so a silent second reference adds nothing
  to the filter and lowers the IPC, 0.1647 to 0.0442 over 60 blocks of 32 frames
  (CAT-CANCELLER-021).*
- *A block the freeze threshold or the transient gate holds is flagged by the error spectrum's DC
  bin, which the IPC transforms anyway, and not by the residual's sum of squares (5.12).*
- *The reading has `transient`, whether the gate held the block, beside the IPC (5.11).*
- *A non-finite sample under a freeze threshold above 0 does not reach the filter: it spoils the
  IPC's spectra, the IPC reads 0 until reset and holds the filter, and the residual is finite again
  from the next block. Scaling the step by the IPC alone is no hold (CAT-CANCELLER-016).*

### 12.3 Prewhitening, and the closed loop

The three prewhitening policies, `src/prewhitening.cpp`; MuTap's `pem_afc` line matched, its M33
`double` difference bisected first; the closed-loop harness and its rooms; claims 6 to 17, 21 to 27,
30 to 39, 47 to 68, and the preset's 123 and 124 (`make()` against MuTap's presets). The loop here
is the harness's, around a bare `canceller`, as MuTap's tests drive `pem_afc`.

*Written on 2026-12-10: the three policies and their designer, the kernel compiled in the core
(`detail/prewhitening_kernel.h`, `src/prewhitening.cpp`), the closed-loop harness
(`tests/support/cancellers/closed_loop.h`, `loop_battery.h`, `loudspeaker_band.h`) and MuTap's
three modelled rooms; `requirements/canceller.sdoc` 028 to 045, `canceller_design.sdoc` 010 to 014
and `prewhitening_kernel.sdoc` 001 to 005 hold what it measured. MuTap's `pem_afc` line is matched
in both formats, and three more lines pinned from MuTap's classes: the Kalman core behind the speech
cascade, NLMS with the IPC behind a plain predictor, and the Kalman core behind the warped
predictor. Five rows MuTap's register found ungated are held: 25 (the gated loop contained in five
sets of five), 30 (the regularization, set by set), 33 (the warped predictor without the IPC's
scaling at the probe's floor in 2 of 25 sets), 53 (the ungated burst's excursion, a median of 2.37
dB) and 55 (the transient floor's cost, 6.25 dB). Ten are not tests: 7, 32, 49 and 57 describe the
seed sets, the material, the probe and the protocol, which the tests' constants are; 38 is the
warped predictor's defaults, which DESIGN-012 holds; 26, 35 and 36 are sweeps of ten sets MuTap ran
once; 27 is another standard library's rooms, which the portable rooms make moot; and 39 is a cost
MuTap never measured. MuTap's comments quote numbers measured on another host; its code at
`c6ce7a7`, built here at contraction off, gives the medians this battery prints, each compared,
and the tests' comments quote both. Where it differs from the above:*

- *The model's coefficients are fitted each block a microphone adapts, after it cancels, and used at
  once, so they are the workspace's and not the state's; a canceller that does not adapt fits and
  whitens nothing, its path, its window and its prewhitened ring standing still
  (CAT-CANCELLER-028).*
- *A rescue is refused with prewhitening, `unsupported` from `make()` and `check::table_rejected`
  from a table (5.7, 5.9): MuTap never ran one on `pem_afc`, and its explained ratio would read the
  raw pair while the core adapts on the whitened one. The latch still runs, a reading alone, and no
  shadow runs.*
- *Each microphone's prewhitened ring is its own (5.4), so the statistics a core keeps of a ring,
  the Kalman core's novelty spectrum and NLMS's regressor power and IPC spectra, are kept per
  microphone with prewhitening, and once without it (5.6).*
- *The speech cascade's long-term ring holds `MaxLag` frames for each stream it whitens, each
  reference of each microphone and the microphone itself. The window is given in seconds and taken
  to whole blocks, two at least, its count less 64 units in its last place before rounding up, so
  that 1024 / 48000 s at 48 kHz and block 256 is 1024 frames and not 1280 in either format, where
  MuTap's preset takes 1e-9 of a block off in `double`, which in `float` is no slack; `make()`
  refuses it past `Window` or under twice the longest lag (CAT-CANCELLER-DESIGN-011, 013).*
- *`feedback(rate, block)` takes the block, its calibration hop: MuTap's preset leaves the core's
  factors per block at every geometry, so `make()` rescales nothing, and only the prewhitening's
  lags and window move with the rate (CAT-CANCELLER-DESIGN-010).*
- *The claims images are built under `-DCATENAE_BUILD_CLAIMS=ON` alone, which only the claims job
  sets, and not built everywhere and left out by `-LE claims` (11.3): no leg builds what it does
  not run, and waf's one image holds the canaries. The job runs in the nightly and in a run on
  demand whose `claims` input is set (`scripts/ci_scope.py`); its tests are named `claims.` before
  the canary's name, since CTest keeps the first test of a name. The site shows the canaries'
  results; the job keeps the claims' JUnit record, which holds their medians, as its artifact.*
- *Under QEMU the M55's canceller image runs every canary whole, by choice Q, in 599 s at
  `boundary` (`ctest --test-dir build-m55 -R catenae_tests_canceller_emulated`, the image built
  MinSizeRel), within the leg's 1,200. The board's heap is 2 MB, so an open-loop scene holds one
  phase's signals at a time and a near end in `double` is normalized in place: the rooms' 3,000
  blocks are 1.5 MB, and held twice they did not fit.*
- *Hexagon runs MuTap's lines, whose `double` pins choice P holds there, and the short checks; the
  other long checks run on the hosts and under QEMU on the M55's legs alone, as choice Q words it
  (the maintainer's choice of 2026-12-11). 12.1 had put Hexagon with the legs that run every long
  check, and under qemu-hexagon a check takes about 300 times the host's time
  (`canceller_prewhitening_formats.MutapsPemAfcLines`, named `ItWritesItsPrewhitenedLines` since
  12.8, 0.37 s by `ctest --test-dir build -R '^(canceller|prewhitening)'` and 110 s in Hexagon's
  job of CI run 48667154189), so 12.3's closed-loop and echo canaries needed 330 to 780 s each
  there, past CTest's 300, where `main`'s Hexagon job already took 93 to 108 of its 120 minutes.
  Built in Hexagon's configuration on the host (`-DCMAKE_CXX_FLAGS=-DCATENAE_TEST_EMULATED=1`), the
  image runs 122 tests in 1.5 s.*

### 12.4 `feedback_loop` and the guard

`feedback_loop.h`, `howl_guard.h`; the guard's commands by O1 (events need no mechanism, so they
are written whether or not D61's first pull request has landed, and the generic harness checks their
promise, control 4.2, once it has), and the loop's refusal of a `Forward` with a control once that
design's first part has landed (7.3); the loop open and closed (choice A);
the bus gain and the aux routing (7.5, choice H); the battery's plate (choice E). The loop's rows
(`test_afc_chain.cpp`), the guard's (`docs/howl-guard.md`, `test_howl_guard*.cpp`,
`test_convergence_stats.cpp`), the reverb mixes' (`test_reverb_*`), each classed (11.1). The guard
reads a detector here that is MuTap's carried as it is, in the battery only, until 12.5.

*Written on 2026-12-11: `feedback_loop.h`; `howl_guard.h`, held in the canceller's design over a
detector given as a template parameter (choice R); the guard's parts of the canceller (its shadow
and the shadow ratio, its events `clear`, `begin_soundcheck` and `end_soundcheck`, its readings and
`bus_gain(state)`); MuTap's detector carried into the battery's support alone
(`tests/support/cancellers/howl_detector.h`); and the battery's plate, written from Dattorro's paper
(`tests/support/cancellers/dattorro_plate.h`, choice E). Their battery is an image of its own,
`catenae_tests_feedback`, 123 tests on the host (`build/tests/catenae_tests_feedback`), with
four compile-fail cases: the loop's refusal of a `Forward` with a control, and a guard on the NLMS
core, without a shadow, or of another count of microphones than its canceller's.
`requirements/feedback_loop.sdoc` 001 to 013, `howl_guard.sdoc` 001 to 016, `canceller.sdoc` 046 to
050 and `canceller_design.sdoc` 015 and 016 hold what it measured. With one microphone the loop is
MuTap's `afc_chain` around `pem_afc` bit for bit over 2,000 blocks. The rows, classed (11.1):
of `test_afc_chain.cpp`'s eight tests six are carried, four of them long, and its two closed-loop
rows are each a canary and a claim, its sweep not built; `test_howl_guard.cpp`'s 22 are carried, with a
watchdog's row of their own; `test_convergence_stats.cpp`'s seven are carried, three a canary and a
claim; `test_howl_guard_host.cpp`'s thirteen rows from `ColdStartWithBackingTrack` on are each a
canary and a claim over MuTap's seed sets, `ColdStartShiftedAndAtS3` and the shifted rows of
`AudibleCostOnStableMaterial` wait for the shifter (12.5), `CostPerBlock` is the ratchet's (12.9),
and its seven sweeps are not built; and of the reverb files the mix's rows are carried (its configuration's refusals and its
`noexcept` check dropped, there being no configuration and the stage contract holding the rest),
the plate's re-pinned for the battery's plate, `BusStageCutsTheReverbRing` carried as the guard's bus gain behind
it, `CancellerHoldsBehindThePlates` a canary and a claim, four rows that need the shifter wait for
it, and their four sweeps are not built. MuTap's sweeps ran only under its `MUTAP_SLOW`, for 245 to
24,684 s each (its `docs/howl-guard.md`, `docs/reverb-afc.md`). Every claim's figures stand beside
MuTap's in its requirement: the cold start, the walk's release and the soundcheck's thresholds are
MuTap's, and the loop above the canceller's limit holds where its twin howls 575 blocks, MuTap's
count. Where it differs from the above:*

- *The guard is `howl_guard<S, Mics, Detector>` (choice R), and MuTap's detector computes its
  coefficients at `reset()` with the maths library, in the battery alone; choice B is 12.5's
  detector's. A guarded canceller is exempt from the 512 bytes of a configuration by `is_chain`
  (choice S), and the loop's `is_chain` follows its canceller's as well as `Forward`'s (7.1), so a
  loop around a guarded canceller is exempt too.*
- *The loop period is 448 frames where MuTap's detector read 480. The loop is `B - 1` frames late
  itself (7.4), so the battery drives its room `D - (B - 1)`, 417 frames, behind the feeds to keep
  MuTap's round trip, and the design's delay `d` is 384: `B + d` is the 448. The detector's growth
  is then read over a period 7 % shorter; no decision a row gates moved with it, and the figures
  that moved (the cabin's louder coupling, 6 strikes and 2 latched where MuTap's had 5 and 1; the
  two microphones' attribution, 6 of 8 where MuTap's had 7; the late howl's strikes, 4 where it had
  5) are within a run's variation, which the battery does not separate from the period
  (CAT-HOWL-GUARD-011).*
- *Open, the loop gives `Forward` silence as its references, each microphone as its residual and no
  estimate (7.4 named the residual alone): the canceller is bypassed, and the references it would
  have passed through are the ring's, which an open loop does not keep.*
- *A microphone's thresholds set by `with_thresholds()` are counted in the design, a count for each
  microphone, and the guard's state keeps the count it last saw: a change of count makes the verdict
  wait for a fresh ok, as MuTap's `set_thresholds()` does. It is a value of the design, so setting the
  same design again changes nothing, and a soundcheck that sampled nothing suggests NaN, which
  `with_thresholds()` keeps as it is.*
- *MuTap's watchdog (`watchdog.h`) is the guard's: a microphone whose detector's power, uncertainty
  or shadow ratio is not finite resets its detector and arms again, counted in its reading.*
- *The guard's amplitudes are made as two powers of two, so that a threshold far below full scale
  (under about -596 dB in `float`) is not flushed to 0 on a thread that flushes to zero, and a time
  is taken to blocks with a tolerance of four `float` roundings, so that a trip hold of 0.3 s is
  MuTap's 225 blocks in `float` too.*
- *The battery's plate leaves out the paper's modulation, so that its impulse response, its T30 and
  its spectrum are those of a filter that does not move, as MuTap's FAUST plate had none either.
  It costs a bare loop more than MuTap's plate (+1.53 dB at decay 0.5 by the bound, MuTap's +0.30),
  and the canceller holds more gain behind it than alone, a median cost of -0.28 to -5.62 dB where
  MuTap's was +0.56 at most (CAT-FEEDBACK-LOOP-011 to 013). Behind it the bus gain cuts the feeds
  19.92 dB more half a second after a trip, MuTap's 19.40 (CAT-HOWL-GUARD-012). The plate's canary
  runs two of its five rows, the canceller alone and decay 0.5 at wet 0.30, 18.6 s on the host; the
  claim runs all five.*
- *Under QEMU the M55 runs 96 of the image's 123 tests, in 343 s at `boundary` (`ctest --test-dir
  build-m55 -R catenae_tests_feedback_emulated`, the image built MinSizeRel), within the leg's 1,200: the
  contracts, the guard's own rows, the loop's long checks and its two closed-loop canaries, the
  guard's cold start with a backing track and the plate's tail. Each runs whole: the loop's two
  bit-for-bit checks draw their near ends a block at a time (`white_stream`, `ar_stream`, the
  vectors' bits) and the plate's tail streams its blocks, since 2,000 blocks of signal, 100 calls
  three ways and 357,556 frames at decay 0.85, held in `double`, passed the 2 MB heap. The exact
  limit that sets a canary's gain is taken there over 2^15 bins, where the hosts' 2^20 are 16 MB;
  over the rooms the rows run the two differ by at most 0.035 dB (rehearsal's), and by 0.017 over
  the loop's (`ExactLimitOnTheM55sGridIsTheHosts` in each file, on the hosts). Where a build's
  `double` engine takes no transform of 2^20 frames, vDSP's (its longest 65,536), the spectrum is
  a radix-2 transform of the battery's own (`radix2_spectrum`), within 6.9e-16 of the own engine's
  largest bin at 2^15 (`RadixTwoSpectrumIsTheEngines`), and the image run with it in place of the
  engine prints what it prints with the engine. The other 24 run on
  the hosts and as claims, by choice T (the maintainer's choice of 2026-12-11), where choice Q has
  the M55's legs run every long check: twelve rows of the guard in a loop, whose `double` canceller
  is software there, and eight scenes of the convergence statistics and four plate rows at 48 kHz,
  past the heap. Each is gated `CATENAE_TEST_CANCELLER_LONG` and not `CATENAE_TEST_EMULATED`, its
  reason written beside it.*
- *The M4, the M4F and the M33 run the contracts and the short checks, by choice Q (a): the loop's
  eight long checks are compiled out there, as 12.3's are, a skip failing a bare-metal image; the
  guard's seven rows that take 20 s or more in either format on the soft-float M4, MuTap's ticks
  in software arithmetic (up to 208 s for one on the M33 in `double`, the image then past 900 s),
  are long checks; and a guarded canceller's stage contract runs in `float` alone there, as the
  guarded loop's does, since its `double` state is 32,592 bytes and the harness holds two on the
  boards' 64 kB stack (the M33's limit register caught it; the M4 has none). Each leg then runs 67
  of the image's tests at `boundary`, in 283 s on the M4, 175 s on the M4F and 220 s on the M33
  (`ctest --test-dir build-m4 -R catenae_tests_feedback_emulated`, and `build-m4f`, `build-m33`).*
- *The claims are 77 tests, 572 s four at a time and 1,994 s of processors on a host of four
  (`ctest --test-dir build -L claims --parallel 4`), the longest 193 s
  (`claims.howl_guard_loop.SoundcheckCalibrationSeesAWalk`). The claims job's runner took 1.18 to
  1.43 times as long as that host on 12.3's claims (CI run 48697856786), so a claim's CTest limit
  is 900 s where the other images' is 300.*

### 12.5 The detector and the shifter

`howl_detector.h` and `src/howl_detector.cpp` (choices B and D), `frequency_shifter.h` (its
coefficients by O2); the guard moved onto the library's detector and its rows re-measured, paired;
`test_afc_preset.cpp`'s `GuardPresetForcesTheDetectorsGeometry` without its comparison with
MuTap-Max; `test_frequency_shifter.cpp`, the decorrelation rows (`test_afc_decorrelation*.cpp`), the
two-microphone rows (`docs/two-mic-afc.md`).

*Written on 2026-12-12: `howl_detector.h` and `src/howl_detector.cpp`, MuTap's detector as an
analyzer, its resonators computed at `reset()` from the bands' edges and Q with no maths library
(choice B), its growth, ceiling and level decisions the stage's own (choice D), its levels in decibels
by catenae's `log2` and every threshold compared as its ratio (choice I), now the guard's default
detector, with MuTap's preset as `howl_guard_spec::feedback(rate, hop)`, its detector's geometry
forced by `howl_detector_spec::feedback(rate, hop)`; and `frequency_shifter.h` and
`src/frequency_shifter.cpp`, MuTap's structure and oscillator over a Hilbert pair the table generator
designs (O2): `hilbert_pair_design` in `iir_tables.h`, the nonlinear half-band of order 17 whose
passband ends 20/44100 below a quarter of the rate, its paths rotated by a quarter of the rate as
Regalia, Mitra and Vaidyanathan's section VI turns a half-band into a Hilbert pair. Their batteries
are in `catenae_tests_feedback`, 182 tests on the host (`build/tests/catenae_tests_feedback`),
with a compile-fail case more, a guard whose detector's hop is not its canceller's
(`canceller_guard_hop`). `requirements/howl_detector.sdoc` 001 to 012, `frequency_shifter.sdoc` 001
to 009, `iir_tables.sdoc` 004, `howl_guard.sdoc` 017 and `feedback_loop.sdoc` 014 to 017 hold what
it measured. The rows, classed (11.1): `test_howl_detector.cpp`'s scenes run on the analyzer beside
MuTap's detector, which stays in the battery as the oracle, each verdict at MuTap's hop, and its
harmonic readouts are not carried, since they gated nothing; `test_frequency_shifter.cpp`'s scenes are
carried, MuTap's figures quoted beside the generator's pair's; `test_afc_preset.cpp`'s
`GuardPresetForcesTheDetectorsGeometry` is carried without its comparison with MuTap-Max; the rows
that waited for the shifter, `ColdStartShiftedAndAtS3`, the shifted rows of
`AudibleCostOnStableMaterial` and the plate's four, are each a canary and a claim or a check of the
composed mix; `test_afc_decorrelation.cpp`'s two karaoke rows are each a canary and a claim, its two
rows of its harness's shifter alone measured by the library shifter's battery and its sweep not
built; and of `test_two_mic.cpp` the one microphone's open loop against the closed-loop simulation
(a difference of 0) and the dry limit of two (MuTap's +0.08 and +0.16 dB to the digit) run on the
hosts, the smoke through leakage is a canary and a claim, and its sweep, whose ratios
`docs/two-mic-afc.md` records, is not built. Where it differs from the above:*

- *The detector is `howl_detector<S, Ch, Bands, Hop, Slots>` where 8.2 has `<S, Ch, Bands>`: an
  analyzer's hop is its type's, and the ring a line is fitted over holds `Slots` hops, its state a
  fixed aggregate. Its factory is `from_spec(spec, rate)` and the guard's `from_spec(spec, rate,
  hop)` (the maintainer's choice of 2026-12-12); a guard over a detector whose hop is not its
  canceller's is refused where the canceller's state is formed.*
- *Its resonators are the cookbook's band-pass of unit peak gain at Q, each centre by
  `octaves_to_frequency`'s quotient and its tangent by the state-variable filter's fit. MuTap's
  comparisons in decibels are ratios, the hop's power linear, and a linearity below 0, which MuTap's
  checks let through, is refused, since it is compared as a sum of squares. On MuTap's scenes no
  decision moves, and every figure the guard's battery prints is the same on the library's detector
  as on MuTap's carried one, but the guarded design's size in `float`, 308 to 392 bytes where it was
  328 to 408.*
- *The shifter's pair is the generator's and not MuTap's, Niemitalo's: near it (their squares differ
  by 1.5e-7 to 1.2e-4 of each), its stopband, 44.2544 dB, the image's floor across the band. Paired
  with MuTap's at the same tones, the image's rejection agrees to 0.12 dB at worst and the delay
  table to its fourth decimal; `float` tracks `double` to 4.4e-5.*
- *The rows that shift run behind the library's shifter, where MuTap's ran its harness's, and are
  measured again (CAT-HOWL-GUARD-011 and 013, CAT-FEEDBACK-LOOP-014 and 015): the cold start shifted
  by 2 or 5 Hz or at S3 declares in every run with the track, open at a median of 1.77 to 1.78 s,
  and howls in none; the shift's audible cost on stable material stays under its gates, its maxima
  +7.54 to +9.42 dB with the track and +15.56 to +19.56 with speech; the whole-bus shift holds
  +2.53 dB more than the dry-only, MuTap's +3.09; on the held note at 2.7 ms a shift of 5 Hz holds
  +12.50 dB where MuTap's held +13.50, and at 10 ms the loop behind it is stable at the limit alone
  + 3 dB in 4 of 5 sets, MuTap's 5. MuTap's comment on the 2.7 ms row quotes another host's figures:
  its code at `c6ce7a7` gives here the canceller alone's -2.00, -2.50, -1.50, +0.00 and -2.00 dB,
  which the battery matches to the digit.*
- *The two microphones through leakage match MuTap's speech rows to the digit in every set; the
  unison pair, two held notes locked in phase, moves with the forward gain's last bit, which the
  loop's `gain` applies in `float` where MuTap's harness applies it in `double`: its medians are
  -10.83 and -13.11 dB where MuTap's are -11.18 and -13.60, and MuTap's harness with its gain in
  `float` gives the loop's values (CAT-FEEDBACK-LOOP-017).*
- *The rows this part adds that drive a loop, the guard's shifted rows, the whole-bus shift's, the
  held note's and the two microphones', run on the hosts and as claims alone, as choice T has the
  24 of 12.4; the detector's battery runs on every leg, and the shifter's but its ten minutes of
  the oscillator, 28.8 million frames, on the hosts. On the host the image's 182 tests take 139.9 s
  serially (`build/tests/catenae_tests_feedback`). Under QEMU the M55 runs 146 of them in 311 s at
  `boundary` (`ctest --test-dir build-m55 -R catenae_tests_feedback_emulated`, the image built
  MinSizeRel), and the soft-float M4 117 in 392 s (`build-m4`), each within its leg's 1,200. The
  claims are 82 tests, 553 s four at a time and 2,110 s of processors on a host of four
  (`ctest --test-dir build -L claims --parallel 4`), the longest 198 s
  (`claims.howl_guard_loop.AudibleCostOnStableMaterial`), within a claim's 900.*

### 12.6 Several feeds

7.7's measurement, and the rules for 5.5's three statistics. What it finds decides whether a joint
update is designed (O7) and whether 12.8 builds the stereo far end (O6).

*Written on 2026-12-12: the rules for 5.5's statistics over several references, in `canceller.h` and
`src/canceller.cpp`. Each reference's novelty discount is of its own newest and previous slots and
scales its own partitions; the narrowband guard reads the references' power summed bin by bin,
reference 0's first, and holds every reference; at one reference each is MuTap's expression, and no
pin moved. The designer no longer refuses either at more than one reference, and makes one
reference's numbers there (CAT-CANCELLER-DESIGN-005). The transient gate needs no rule: it reads the
error's spectrum, where 5.5 has it read a reference's power. The feedback preset runs neither
statistic, so the rules were chosen open loop on the echo preset, by the sketch
`docs/sketches/cancellers/feeds/`, which runs the library's rules beside reference 0's statistics
for every reference and a guard of each reference's own, on one talker through two far-room paths and
on two far ends of their own; its README gives what each printed. Their battery is
`tests/test_canceller_references.cpp` in `catenae_tests_canceller` (CAT-CANCELLER-051 to 055): a
silent reference leaves the canceller over the other bit for bit as one reference's, on every leg,
and the three measurements run where the long checks do.*

*7.7's measurement is `tests/test_feedback_feeds.cpp` over `tests/support/cancellers/feeds_loop.h`
(CAT-FEEDBACK-LOOP-018 to 021): the feedback preset behind the speech cascade at 48 kHz, hop 64 and
16 partitions, a round trip of S1, MuTap's rooms (the cabin's pair and mt5+mt9) and its three
materials, one feed playing the paths' sum shifted by 2 Hz against two feeds alike at 2 Hz and two
apart at 2 and -2 Hz (the "others the battery chooses" are none), each core's material a canary in
`catenae_tests_feedback` (the cabin, the feeds apart, one seed set; the six take 67 s on the host)
and a claim in `catenae_tests_feedback_claims` (both rooms, the three scenes, five sets; 8.5 minutes
on four threads, `build/tests/catenae_tests_feedback_claims --gtest_filter='feedback_feeds*'`). Each
stable gain is measured twice, the canceller adapting and held at 0, so what the canceller adds is
told from what the shifts hold alone. What it found, by the medians, in the cabin and in mt5+mt9:*

- *Alike, two feeds are one signal, and the Kalman core holds one feed's stable gain on every
  material (+21.67 and +22.39 dB against +21.31 and +22.03 on speech, +21.31 and +22.39 against
  +20.95 and +22.03 on music, +14.12 and +15.92 against +13.05 and +16.64 on the held note). It finds
  their sum (-9.77 and -10.20 dB on speech) and neither path (-2.18 to -3.14 dB), and a change of the
  monitor mix, the non-uniqueness's failure, raises the feedback by +2.34 and +3.47 dB going down and
  +6.46 and +7.81 going up, less than one feed's room changing as much (+4.63 to +8.99), back in
  0.4 s at most and howling in no set.*
- *Apart, each path is identified about as well as one feed's sum (-7.82 to -8.51 dB on speech,
  -5.49 to -6.67 on music), and a change of the mix going down raises nothing (-1.52 and -1.02 dB).
  On speech the stable gain holds one feed's (+22.75 and +22.03); on music it falls 4.0 and 7.2 dB
  below it (+17.00 and +14.84) and on the held note 1.1 and 7.2 (+11.97 and +9.45). With the
  canceller held at 0 the shifts apart hold more than one shift on every material (+2.98 to +4.06 dB
  against +0.83 to +1.55), so the loss is the canceller's: the diagonal form adds 6.5 and 9.7 dB less
  on music than with one feed, 3.6 and 9.3 on the held note, 1.1 and 1.8 on speech.*
- *The NLMS core identifies no path with one feed or two (every median over -4 dB). Alike on speech
  it is one feed's to the digit in every set, its normalizer the references' summed power; apart it
  falls below one feed's on every material, 2.5 to 2.9 dB on speech, 6.8 and 7.5 on music and 3.6 and
  4.7 on the held note. No change of the mix howls behind it.*
- *A stereo far end, open loop on the echo preset (CAT-CANCELLER-055): one talker through two
  far-room paths is not identified without decorrelation (-4.0 and -6.4 dB on speech), and when the
  talker moves the suppression falls from 48 dB to 11 for half a second and is back at 46 dB in 5 s.*

*With the six the claims are 88 tests, 1,030 s four at a time and some 4,100 s of processors on a
host of four (`time ctest --test-dir build -L claims --parallel 4`), the longest 310 s
(`claims.feedback_feeds.KalmanOnSpeech`, whose five sets share the host's processors with three
other claims), within a claim's 900.*

*So section 15's stop is reached: several feeds do not hold with a shift per feed in the diagonal
form, the stable gain falling below one feed's on music and the held note, though no change of the
mix howls. The maintainer chose (c) of section 14's U the same day: the rows stand as the diagonal
form's Limits, 12.7 goes on, and a joint update (O7) is designed within CX before 12.8, whose stereo
far end (O6) follows its measurement.*

*Its second part was written on 2026-12-16, after 12.7, by the joint update's design
(`docs/design/joint_update.md`, the maintainer's J1 to J17; J5 put it here):*

- *The core, `coupled_kalman` (`canceller_design.h`), its spec, numbers and designer `kalman`'s by a
  trait (`detail::canceller_spec_core`), and a Kalman core wherever the library asks
  (`detail::canceller_is_kalman`). Its covariances are in the state's `cross`, the member where the
  NLMS core holds its cross-spectra and a Kalman state one value (J17: J15's base of the state would
  not be standard-layout). Its update is section 9 of that design, in `src/canceller.cpp`
  (`canceller_coupled_predict`, `canceller_hold_floor`, `canceller_coupled_correct`): each
  reference's own terms as `canceller_correct` forms them, and the covariance's after them.*
- *The holds are J9's, with two cases its design left open: the clamp scales a covariance to 0 where
  the product of its variances is not above 0, and the floor holds an innovation's power that is not
  a number as it holds one below it. Three references are refused by an assertion of their own, and
  a guard by `kalman`'s assertion, unchanged, whose message names the Kalman core
  (`canceller_coupled_three_references`, `canceller_guard_coupled`).*
- *One reference, and a reference silent since reset first or second, are `kalman` bit for bit in
  `float` and `double`, with the discount and the narrowband guard on and off, over four seconds on
  the hosts and one under an emulator, where four took the soft-float M4 822 s of its image's 1,200
  and the M55, whose image runs near its limit, 73 to 126 s (CAT-CANCELLER-060). Every row of the design's 5.2, the stereo far end, is the library's to the
  digit, on the host and on the M55, where it takes 275 s; the M55's canceller image already takes
  803 to 891 s on CI against a limit of 1,200 (run 49677514739), so by 12.4's T the stereo far end,
  the two far ends and the alike scenes run on the hosts alone (`./build/tests/catenae_tests_canceller
  --gtest_filter='canceller_coupled.*'`, 130 s; CAT-CANCELLER-063 to 066).*
- *Two far ends (the design's 5.3) moved in one row with the order of the arithmetic: with the
  discount alone and the held note first the coupled core's speech path ends at -30.1 dB, where the
  sketch's order left -28.3, so it stands 0.1 dB from the diagonal form's -30.2 and not 1.9.*
- *The alike scenes in `float` (the design's 3.5) are finite in every set, 0 bins past their holds,
  and the library's order identifies the sum further than the sketch's: -92.0 to -110.3 dB on the
  feedback preset's paths of 64 with no noise (the sketch -58.1 to -93.3), -58.1 to -76.4 with noise
  (-54.1 to -77.4), -117.6 to -119.4 with paths of 1,024 (-117.7 to -119.3), and on the echo preset
  -125.1 to -127.6 with no noise (-67.5 to -116.6) and -58.5 to -61.5 with it (-55.6 to -58.4).
  Over vDSP's transforms, on the macOS leg whose `float` FFT is Apple's, the first row is -75.1 to
  -111.1 dB: with no near-end noise its last decibels are the rounding's, so its bound is -60, above
  both (CAT-CANCELLER-064; pull request 119's first run, job 153491688587).*
- *7.7's rows over the coupled core, its three claims 300 s on up to four threads
  (`./build-claims/tests/catenae_tests_feedback_claims --gtest_filter='*Coupled*'`): on speech every
  median is the design's 5.1 (apart +22.39 and +22.03, alike +20.95 and +22.03), and on music apart
  (+17.72 and +15.92); the held note moved, apart +14.48 and +13.41 dB (the sketch +13.41 and
  +13.05) and alike +10.89 in the cabin (+11.97), and music alike in the cabin +22.03 (+22.75).
  Apart, then, the coupled core recovers 2.5 and 4.0 dB of the held note's loss, the cabin 1.4 dB
  over one feed and mt5+mt9 3.2 under it, and 0.7 and 1.1 of music's, music 3.2 and 6.1 dB under one
  feed. No change of the mix howled (CAT-FEEDBACK-LOOP-022).*
- *The link gate's probe runs it at two references, and the M4F's image links no software double
  (`link_gate.CancellerImageHasNoSoftwareDouble`).*

### 12.7 `residual_suppressor`, and the echo claims

`residual_suppressor.h`; the receive guard (6.3); MuTap's `postfilter` and `aec_chain` lines (9.3);
the ITU and G.168-adapted suites at 48 and 16 kHz; claims 69 to 102 and 106 to 119; the rescue's
moved rows (5.7), paired.

*Written on 2026-12-12: `residual_suppressor<S, Refs, Mics, Hop, AnalysisBlocks>` (`residual_suppressor.h`,
the kernel `detail/suppressor_kernel.h` compiled in `src/residual_suppressor.cpp`), MuTap's
`residual_suppressor` and its chain's receive guard (6.3) as a segmented stage behind the canceller,
reading the canceller's frames, its references, residuals and estimates; and its design,
`residual_suppressor_design<S, Hop, AnalysisBlocks>` (`residual_suppressor_design.h`,
`src/residual_suppressor_design.cpp`), from a spec in hertz and seconds by `from_spec()` or from a table,
MuTap's defaults and the echo preset `echo(rate, hop)` at a calibration hop, its windows MuTap's
symmetric Hann, which the table generator writes into `src/suppressor_windows.cpp` and compares on
x86-64 Linux (`tablegen.SuppressorWindowsAreTheGeneratorsOutput`). MuTap's `postfilter` and `aec_chain`
lines (9.3) are matched bit for bit and pinned. *12.8 replaced the window and the fill's draw by
catenae's (10.3), and the table and its generator went; the two lines are pins of its own since.*
Its battery is an image of its own, `catenae_tests_suppressor`, with six compile-fail cases. MuTap's suites are carried over the ITU
support (`tests/support/cancellers/itu_signals.h`, `itu_levels.h` and `itu_chain.h`): `test_postfilter.cpp`'s
chain rows as `tests/test_suppressor_chain.cpp`, `test_itu_signals.cpp`, `test_itu_echo.cpp`,
`test_itu_doubletalk.cpp`, `test_itu_dynamics.cpp` and `test_g168.cpp` under their own names, and
`test_float32.cpp` as `test_itu_float.cpp`. Each ITU and G.168 row is a canary in
`catenae_tests_suppressor`, at 16 kHz in both formats, and a claim in `catenae_tests_echo_claims`, at 48
and 16 kHz; MuTap's rows are not medians over seed sets, and neither are these. The rows run on the
hosted legs, as MuTap's did, and so do the float rows (`test_itu_float.cpp`): MuTap's header has them
run on its targets, but its emulated selection names none of them, and a row's signals in double outgrow
the M55's 2 MB of heap (30 periods of the CSS at 48 kHz are 4.0 MB alone). Every row prints what it measured (the "[ itu ]" lines), and
`docs/sketches/cancellers/oracle/itu_rows.sh` builds MuTap's four ITU suites and its chain's rows
against a MuTap checkout and prints what its code measures on this host: MuTap's comments quote
another host's figures and earlier code. The requirements are `residual_suppressor.sdoc` 001 to 054 and
`residual_suppressor_design.sdoc` 001 to 006, with CAT-CANCELLER-056 to 059.*

*MuTap's claims (11.1), classed. Its suppressor's, 69 to 81, are CAT-RESIDUAL-SUPPRESSOR-014 to 018 (70,
71, 73, 75, 77, 78, 80 and 81), the rows MuTap marks `DRIFT` taking the value measured (1.52 and 3.39 dB
for 78 and 80, 15.77 ms for 81), and 69's bare core CAT-CANCELLER-057; 69's refit floor, a finding of
MuTap's Stage 2 against its PEM canceller, is not an echo row here, and 72, 74, 76 and 79, a clause and
its target, are each the rationale of the requirement that measures it. The ITU suite's, 82 to 89 and
106 to 115: 82 is structural, every row looping `required_rates()`; 83 to 88 are CAT-RESIDUAL-SUPPRESSOR-019
to 034 (86 and 87, whose values were only in MuTap's table, printed by their rows); 89, the targets missed
at 16 kHz, is each row's rationale; and 106 to 115 are 019, 020, 022, 023, 024, 026, 027, 032, 034 and 035,
108 and 109 taking the value measured. G.168's, 90 to 102: 90 is structural, the suite's 14 rows each
gated; 91 is 036, 92 CAT-CANCELLER-058, 93 to 95 are 041, 045 and 046, 96 and 97 are 037, its gates moved
(below), and 102 is 043 and 047. 98, that every other row is bit for bit what it was before MuTap's
rescue, is MuTap's history, a comparison this stage has no "before" for; 99 and 100, the shadow's two
partitions and its trigger of 3 dB held 0.3 s, are the echo preset's numbers, 2, 2 and 56 hops
(CAT-CANCELLER-DESIGN-001); and 101, no false fire of the comparator on the AM-FM and noise-pumping
batteries, which MuTap did not gate, is CAT-CANCELLER-059, held at no lift of either rescue on every row
whose path does not change. The `float` rows, 116 to 119: 116 is structural, every row typed over both
formats with a gate per format; 117 is CAT-CANCELLER-010, the guard on in `float` and off in `double`,
and a row that the guard holds the filter on a tone; 118, the deltas MuTap measured on its targets, is
not a figure here, each row stating both formats; and 119 is 052. The rows of the receive path,
P.1110's attenuation in double talk and its activation, have no test, as MuTap's had none: the chain
does nothing to the receive path. G.167's row (048) is run and reported, not claimed, at 48 kHz alone,
as MuTap's was. Where it differs from the above:*

- *The CSS is converted a period at a time.* MuTap converts it from 44.1 kHz whole; here each period
  is converted with the head of the next, 13 times faster (12.1), and differs from the whole by
  4.52e-6 at most at 48 kHz and 3.94e-12 at 16 on a CSS of peak 3.1
  (`CssByPeriodIsTheStreamConvertedWhole`). The rows that adapt through its double talk carry the
  difference into their figures: of the 200 that the rows print both ways, 60 move, by 0.81 dB at
  most (the hangover's recovery by 1.0 s in `double` at 48 kHz, 45.82 dB by period and 45.01 whole),
  none in `double` at 16 kHz, and every row holds its gates either way (`ctest --test-dir build -L
  claims` beside `WHOLE=1 itu_rows.sh`). Built with
  `CATENAE_TEST_ITU_WHOLE_CSS` (`WHOLE=1 itu_rows.sh`), the rows convert the CSS whole, and then of
  the 156 figures both print, 111 are what MuTap's code prints on this host to the hundredth and four
  are its reading of the steady residual printed as the margin over Figure 9; the other 41 are the 26
  of the rows on which the rescue lifts and 15 in `float` at 16 kHz, the next paragraphs'.*
- *The rescue reads the canceller's own explained ratio over its last hop, where MuTap's chain read
  its suppressor's over the suppressor's window of eight hops (5.7).* After G.168's path change, and
  into test 12's phase B, MuTap's chain fires 0.13 s after it at 48 kHz and 0.14 at 16, in both
  formats (`rescue_fires.sh`), and the canceller lifts 0.44 and 0.54 s after it (the rows print it);
  the shadow's lift on the return to A is 0.85 and 1.89 s into it in both. So test 2A's loss from 1 to
  2 s is 41.32 and 36.05 dB where MuTap's code gives 46.11 and 49.25 here, its residual from 8 to
  10.5 s in `double` -95.84 and -112.39 dBm0 where it gives -95.87 and -123.28, and test 12's phase B
  -63.81 and -72.25 dBm0 where it gives -67.48 and -83.09, its return to A -65.43 and -45.86 against
  -65.36 and -45.88. Each holds G.168's clauses; four of MuTap's gates on the two rows, tighter than
  the clauses, do not, and are moved within them: 2A's loss of 42 and 45 dB to 38 and 33, its residual
  at 16 kHz of -115 dBm0 to -105, and test 12's phase B at 16 kHz of -78 to -67
  (CAT-RESIDUAL-SUPPRESSOR-037 and 047). On every other row where either lifts, G.168's infinite ERL,
  its swings of the path, its tone and 3C and P.340's transfer row, the canceller lifts as often as
  MuTap's chain fires, scene by scene and in both formats, `float`'s 3C since V (below): `itu_rows.sh`
  prints MuTap's fires and the rows the canceller's lifts. At 48 kHz each of those rows' figures is
  MuTap's; at 16 kHz, in `double`, the infinite ERL's loss is 48.03 dB where MuTap's is 46.79, the
  swings' worst return -57.71 dBm0 against -57.53, the tone's residual -107.59 against -104.11 and the
  transfer row's worst band 1.48 dB against 1.52, each within its gate.*
- *Test 3B runs the canceller alone (CAT-CANCELLER-058).* MuTap's bare canceller has no rescue, and
  its row measures -62.60 dBm0 at 48 kHz and -67.00 at 16. This one's lifts once in the double talk and
  once after it at 16 kHz, as MuTap's chain does on the scene (`rescue_fires.sh`), and its residual is
  -60.45 in `float` and -60.29 in `double`, 6.6 and 6.7 dB above MuTap's and 22 dB under the target,
  Figure 11 + 5 dB; at 48 kHz neither lifts and both read -62.60. MuTap's claim 101 becomes
  CAT-CANCELLER-059: no rescue lifts on any row whose path does not change.*
- *The two latches.* MuTap's chain certified convergence once, on its suppressor's ratio, for both
  its receive guard and its rescue. Here the suppressor latches its guard on its own ratio and the
  canceller its rescues on its own, at 165.33 and 400.00 ms at 48 and 16 kHz against 448.00 and
  656.00 (CAT-RESIDUAL-SUPPRESSOR-054): the guard opens as MuTap's did, and a rescue is armed 283 and
  256 ms after it.*
- *The `float` designs at 16 kHz.* The designers work in the stage's type (12.1), and in `float` the
  ratio of a hop of 256 at 16 kHz to the calibration hop, 256 frames at 48 kHz, is 3.0000002
  (0x1.800002p+1), where MuTap's preset forms it in `double` and gets 3. A count rescaled by it and
  truncated fell a hop short, the rescue's hold 7 hops where MuTap's is 8 and its cooldown 124 where
  MuTap's is 125, and 3C lifted five times where MuTap's chain fires four, its worst peak -22.14 dBm0
  against MuTap's -22.08. By section 14's V, chosen after 12.7 and made in a change of its own, a
  `float` count whose quotient lies within 64 units in its last place below a whole number is that
  number, in both designers: the counts are MuTap's at every geometry their batteries run, 8 to 96 kHz
  and hops of 64 to 1024, and no number moves at 48 kHz or in `double` (CAT-CANCELLER-DESIGN-002 and
  007, CAT-RESIDUAL-SUPPRESSOR-DESIGN-002 and 006). The near-end smoothing and the gain's release,
  factors raised to the ratio, stand 2 ulps and 1 below MuTap's, whose preset raises `double`'s 0.9
  and 0.85 and rounds; every other number of the two designs is MuTap's, at both rates and in both
  formats (`preset_numbers.sh`). Given MuTap's two factors too (`WHOLE=1 NUMBERS=all itu_rows.sh`),
  the `float` rows at 16 kHz print MuTap's figures but where the rescue's ratio moves them, as
  `double`'s do; with the designs' own (`WHOLE=1`), 3C lifts four times as MuTap's chain fires and its
  worst peak is MuTap's -22.08 dBm0, and the factors' ulps move the other `float` figures at 16 kHz by
  up to 0.86 dB (the hangover's recovery by 1.0 s, 23.04 dB against 22.18; the others by 0.26 dB or
  less).*
- *MuTap's oracle (`mutap/fft.h`) calls `from_spec()` since D64 reached `AEC`.*
- *A NaN on Hexagon.* Hexagon's clang 22.1.8 writes `x > 1 ? 1 : x` at -O2 and above as `sfmin(x,
  1)`, which gives 1 for a NaN where C++ gives the NaN; at -O0 it keeps the NaN, as GCC 13 and Clang 18
  on x86 do at -O3 (`docs/sketches/cancellers/hexagon/run.sh`). The suppressor's ratio and gain are
  such clamps, so on Hexagon a NaN residual leaves its gains finite and its send non-finite through the
  residual's own spectrum: the flag, which read the gains alone, missed it (CI run 49041672668). It
  reads the residual's and the estimate's windowed sums, their spectra's DC bins, as well, so it is set
  by its hop on every target, as CAT-RESIDUAL-SUPPRESSOR-010 asks. A clamp of that form anywhere else
  meets the same rule on Hexagon.*

*With the echo claims the claims are 154 tests, 1,052 s four at a time and some 4,200 s of processors
on a host of four (`time ctest --test-dir build -L claims --parallel 4`), the 66 echo claims 186 s of
it and the longest still `claims.feedback_feeds.KalmanOnSpeech`, 340 s, within a claim's 900. The
canaries in `catenae_tests_suppressor` are 140 tests, 81 s on the host, and the M55's selection of
them, `catenae_tests_suppressor_emulated`, 42 tests in 9.49 s under QEMU (`ctest --test-dir build-m55
-R suppressor_emulated`). No stop of section 15 was reached; the float designs' counts were section
14's V, corrected after 12.7 by its choice.*

### 12.8 The explorations

The pitch search by transform (10.1); catenae's window and noise in the suppressor (10.3); the
subband measurement (10.2), as a sketch. Each a commit of its own with its moved rows, paired with
MuTap's classes. The echo side's stereo far end is built and measured here if 12.6 finds that the
diagonal form holds (O6), its decorrelator Benesty, Morgan and Sondhi's half-wave nonlinearity with
its audibility measured; otherwise it waits for a joint update. *The joint update is built, 12.6's
second part, and by the maintainer's J3 the stereo far end is decided here over the coupled core,
which the nonlinearity lets identify the paths where the diagonal form loses suppression to it.*

*catenae's window and noise in the suppressor (10.3) are written. The suppressor windows its two
frames by `window.h`'s periodic Hann, the half its constant holds mirrored, and fills by `noise`'s
centred draw, each microphone's generator started from the design's seed as before; MuTap's
symmetric Hann, the table of it the generator wrote and the generator are gone. Its `postfilter` and
`aec_chain` lines, MuTap's until then, are pins of its own (CAT-RESIDUAL-SUPPRESSOR-004 and 005).
Paired on one host, x86-64 Linux with GCC 13, `6e8ebab` against the change: of the 134 rows the
suppressor's image prints 63 moved, and of the echo claims' 232, 93, every one within its bound, no
rescue's count or time moving. A tone's residual from 10 s moved most, -113.61 to -104.25 dBm0 in
`float` at 16 kHz and -169.22 to -172.79 at 48, its bound -49.28; every other row moved 0.84 dB at
most, the return loss by 0.5 s after double talk at 16 kHz (`build/tests/catenae_tests_suppressor`
and `build-claims/tests/catenae_tests_echo_claims` at each commit print them). The requirements carry
the new figures.*

*The pitch search by transform (10.1) is written. A window's cross terms at the 369 lags are the
autocorrelation of its residual, which one real transform of the window padded to 2,048 frames gives
at once (`detail/pitch_search.h`, its correlations and selection in `src/prewhitening.cpp`), where
MuTap's direct sums took a dot product of up to 1,024 frames at each lag; the direct search stays in
the battery as its oracle (`tests/support/cancellers/direct_pitch.h`). On MuTap's own criteria for the
change, 9,229 windows of which the direct sums voice 2,731, the two agree in `double` on every window,
and in `float` on 2,728 of the voiced and on all but two of the rest (CAT-PREWHITENING-KERNEL-006). On
the M33 the search's share of `canceller_speech_f32`, its count less `canceller_lpc_f32`'s, fell from
101,397,915 instructions to 12,441,076, 8.15 times fewer (109,010,958 and 7,613,043 before, 20,054,117
and 7,613,041 after: `scripts/icount.py --key m33 --report-only --prefix catenae_icount_canceller_`
over a Release tree of each commit built for the M33 with the bench on), and the feedback claims
took 35 min 37 s of processor time on x86-64 where they had taken 82 min 38 s. In `double` the
transform's correlations differ from the sums in their last bits, and the speech prewhitening reaches
nearly every loop the battery closes, so MuTap's `pem_afc` line is now a pin of its own
(CAT-CANCELLER-029) and the loop's figures moved, each by whole steps of its bisection of the stable
gain.*

*Paired on one host, x86-64 Linux with GCC 13, `afd4027` against the change, the feedback claims'
five seed sets the same in each (`docs/sketches/cancellers/pitch/paired.py`): of their 775 stable
gains, 155 rows of five, 636 did not move, 79 rose and 60 fell, the median difference 0.00 dB, the
mean -0.008, the range -5.49 to +5.00; 8 rows' median difference is below -0.5 dB and 10 above +0.5,
all among the several feeds' rows and the prewhitened NLMS core's tonal row. The guard's A' on a held
note moved by -0.378 to +0.446 dB over its twelve values, the median 0.000, and D's largest before a
swap in `float` from -0.927 to -1.097 and from -1.555 to -1.595 dB, `double`'s not moving. The cabin's
loop now gives MuTap's medians to the digit, +19.80 and +16.29 dB where it gave +19.45 and +15.94; the
two microphones are forced alone 7 times of 8 with 1 howl hop, MuTap's figures, where they were 6 and
0; and at the canceller's limit - 6 dB one walk of 12 ducks, where none did. Four gates that 12.6 set
from its own figures failed, each where one median rose as another fell: two alike feeds under one
feed on speech in the cabin, the Kalman core's +20.95 dB against +22.03 where it was +21.67 against
+21.31, and the coupled core's +20.95 against +22.03 where it was +20.95 against +21.31, each gate 1
dB; the coupled core's two alike on the held note in MuTap's rooms, +13.77 against +17.72 where it was
+13.41 against +16.64, its gate 3.5 dB; and the NLMS core's two apart on the held note in MuTap's
rooms, +4.42 where it was +6.58, its gate 5 dB. By the maintainer's choice of 2026-12-16 the
transform search stands and the four gates are restated at what the battery prints, 1.25, 1.25 and
4.5 dB and over 4 dB: the paired comparison shows the change moving the loop's figures by the loop's
own sensitivity, both ways. The figures 12.3 to 12.6 give were measured with the direct search; the
requirements carry the transform's.*

*The echo side's stereo far end (O6) is built over the coupled core, by the maintainer's J3.
`half_wave_decorrelator<S, Ch>` (`catenae/half_wave_decorrelator.h`) is Benesty, Morgan and Sondhi's
nonlinearity as a stage of no memory in `float` and `double`, the positive half-wave added on its even
channels and the negative on its odd, its factor a its design's; an application puts it before its
loudspeakers, and the canceller's references are its output. Over 12.6's stereo far end, one talker
through two far-room paths moving at 15 s, the echo preset in `float` at 16 kHz, it lets the coupled
core find the paths the diagonal form loses suppression to: their misalignment ends at -13.1 and
-16.1 dB at a = 0.1, -20.9 and -23.2 at 0.2, -27.1 and -29.4 at 0.3 and -34.5 and -37.5 at 0.5, each
at least 3 dB under the Kalman core's, and the least suppression over 25 to 30 s is 45, 47, 50 and 54
dB against the Kalman core's 39, 37, 35 and 35 (CAT-CANCELLER-065; `canceller_coupled.AStereoFarEnd`,
on the hosts). Its corpus pin, written by hand at 12.6's second part, is the stage's bit for bit.
Whether what it adds is heard is measured, by the maintainer's choice of 2026-12-16, with Johnston's
masking model over Scharf's critical bands (`tests/support/catenae_test/masking.h`, whose own check
holds a masked noise, a tone and the threshold in quiet): at an RMS of -20 dB of full scale, P.501's
composite source at 16 kHz stays inside the threshold to a = 0.2 and passes it by 1.2 dB in 3 frames
of 38 at 0.3; at 48 kHz it passes it in 5 frames of 53 already at 0.1; and a chord and the closed
loop's speech-like and voiced near ends pass it in every frame at every factor, by 11.2 to 27.8 dB,
the added harmonics falling where a strong component's own spread does not reach
(CAT-HALF-WAVE-DECORRELATOR-004; `half_wave_decorrelator.ItsAudibilityByJohnstonsModel` prints them).
The model is a coder's threshold, the most noise that is inaudible, and not a listening test, which
Morgan, Hall and Benesty made: by it the half-wave is not inaudible on tonal material at any factor
measured, and the factor an application chooses trades that against the suppression above.*

*The subband measurement (10.2) is a sketch, `docs/sketches/cancellers/subband/`: each hop of 256
frames at 16 kHz one STFT of segment N carries the reference and the microphone, and in each bin alone
a Kalman canceller of ceil((1024 + N - 1) / 256) taps, Avargel and Cohen's band-to-band filter with no
crossband filter, predicts the echo, the suppressor's rule acting on the same frames. On single talk
over MuTap's two rooms it reaches the library's depth only with long segments: over 25 to 30 s the
library's canceller holds 41.7 to 42.7 dB of suppression, the subband canceller 15.0 to 18.3 dB at N
= 512, 39.3 to 40.4 at 1,024 and 42.0 to 42.5 at 2,048. On the coloured reference its misalignment
stays above the library's, -34.8 and -35.9 dB at 1,024 and -30.3 and -30.7 at 2,048 against -37.7
and -38.7, what crosses between bands left out, as Avargel and Cohen bound it. In double talk the
one transform's resolution holds the two talkers apart: on P.501's AM-FM pair at -1.7 dBPa the send's
worst band is attenuated by 0.36, 0.03 and 0.00 dB at the three segments against the library chain's
2.00, and the canceller holds 25.4, 37.3 and 46.6 dB of suppression against 12.8; under a near end
that overlaps the far end in frequency, the composite source, 17.9, 21.4 and 16.7 dB against 3.2 (5.0
with the rescues off). With a quiet near end, at -25.7 dBPa, its worst band's echo loss is 20.6, 28.4
and 38.9 dB against the library chain's 37.8. It pays in latency: its send is 256, 768 and 1,792
frames late, the library chain's 256, and its residual as late, the library canceller's on time. A hop
costs it 229,537, 532,978 and 1,355,356 instructions on x86-64 against the library chain's 1,501,659,
though it runs a second inverse transform for its measurement alone (`run.sh` counts them under
callgrind). It decides nothing; it is the evidence 10.2 asked for, for or against an STFT-domain stage
the maintainer may want. At a segment of 1,024 frames it holds single talk's suppression within 3 dB
of the library's and is transparent in double talk where the library's chain is not, but its echo
loss with a quiet near end is 9.4 dB less and its send 32 ms later at 16 kHz; at 2,048 its echo loss
is the library's and its send 96 ms later.*

### 12.9 The harness and the pages

The ratchet's scenarios (the core, the speech and warped cascades, the guard, the loop, the
suppressor, on catenae's keys), the probes and their ceilings, the link gates for each `float`
image, the C ABI sections and notebooks named for their pages, with a kind of row for an event if a
notebook drives the guard's commands (5.8) (`capi/echo.cpp` and `notebooks/echo.ipynb`,
`capi/feedback.cpp` and `notebooks/feedback.ipynb`, MuTap's `afc_demo` and `itu_compliance`
notebooks re-written over catenae's C ABI and re-measured), the guide's chapters Echo and Feedback
(each by a Fable-model agent, D53), `NOTICE.md`'s rows for every carried file, `bench.yml`'s time
per key with the new scenarios measured, and MuTap's retirement (13).

*The examples are written. `examples/echo.h` and `echo.cpp` run the canceller and the residual
suppressor behind it over a call at 16 kHz, its far end alone, then both ends talking, then the near
end alone, with the same path at 48 kHz and each canceller alone; `examples/feedback.h` and
`feedback.cpp` close the guarded loop at 48 kHz in hops of 64 frames over a room, run a soundcheck,
write its thresholds back into the guard, drive the loop past the room's limit and clear the guard.
A notebook drives the guard's commands, so by the maintainer's choice of 2026-12-16 the C ABI has a
kind of row for an event, `E(name, event)`, an event sent to the entry's state between calls
(CAT-CAPI-010). It is the tenth kind: the key's, which `key.md`'s K19 calls the eighth, reached
`AEC` first, and the backing's, the ninth, reached `main` first. The sections are `capi/echo.cpp`, the example's four chains with their readings and the
path's estimate, and `capi/feedback.cpp`, the example's loop with its gain, the guard's thresholds,
its reading and its three events, bare cancellers at a hop of 64 frames and 4 partitions made from
numbers for MuTap's notebook, and the loops of a talker who pauses.*

*Writing the feedback example found the loop thrown off by a talker who pauses. Each core's
feedback preset is MuTap's `pem_afc_preset`, which leaves the core's protection against a jump in
the near end off: the Kalman core's transient floor, the NLMS core's IPC step scaling and transient
gate. In a pause the microphone holds its own noise and the loop's residue, the core adapts on it,
and the talker's return throws the filter off. Closed at 20 dB under a room's limit, a white talker
at -26 dBFS RMS in syllables of 250 ms and gaps of 150 ms over the microphone's noise at -70 dBFS
RMS, the Kalman core's feed stands 68.7 dB over the talker at the gain over the last 3 s and the
NLMS core's is not finite; without the gaps the Kalman core's is +0.0 dB
(`tests/test_feedback_pauses.cpp`, on the hosts; `docs/sketches/cancellers/pauses/run.sh` prints
the scene over three rooms and two gains). The Kalman core's floor at 4 holds it at +0.0 dB and the
NLMS core's gates at +0.4, and the floor costs 8.44 dB of stable gain on CAT-CANCELLER-040's tonal
near end, its median over five seed sets falling from +7.19 to -1.25 dB. By the maintainer's choice
of 2026-12-17 the presets stay MuTap's, so the guard's rows, the several feeds' and the claims keep
their figures: CAT-FEEDBACK-LOOP-023 states the limit, the examples' spec turns the floor on at 4,
and the Feedback page says why.*

*And the soundcheck only suggests. Left at the guard policy's own thresholds, its verdict never
holds on the example's room, and the guard arms for all 13 s of the example, the system 30 dB down;
written back, the verdict holds and the guard opens at 5.5 s (`notebooks/feedback.ipynb`, "The
example's loop"). The example writes them back through the guard's design, and the page says so.*

*`notebooks/feedback.ipynb` is MuTap's `afc_demo` written again over catenae's C ABI: its rooms, its
sources, its loop and its bisection, measured in `float` where MuTap's classes ran in `double` with
the direct pitch search. Each figure is asserted against the page's from the notebook's own run,
none against MuTap's. What MuTap's notebook printed at `c6ce7a7`, its figures' labels among it
(`git show c6ce7a7:notebooks/afc_demo.ipynb` in MuTap), against what catenae's prints (`python3
scripts/notebooks.py execute feedback`), in dB but for the IPC and a burst's loudest hop:*

| Figure | MuTap | catenae |
|---|--:|--:|
| The howl's onset past the room's limit | +2.0 | +2.0 |
| Added stable gain behind the speech cascade: white, speech envelope, tonal, voiced | +9.7, +11.7, +11.4, +4.8 | +9.7, +11.7, +9.7, +3.9 |
| The same, the NLMS core alone | +7.4, -3.0, -8.5, -2.2 | +7.4, -1.6, -12.0, -12.0 |
| The same, the Kalman core behind the speech cascade | +19.2, +18.6, +6.8, +9.1 | +19.2, +18.6, +4.8, +8.8 |
| Music in rooms A, B and C: warped, the IPC's step scaling | +9.1, +7.8, +10.6 | +10.0, +14.7, +10.3 |
| The same, warped with plain steps | +4.7, +2.5, below -15 | +8.1, +6.9, +6.6 |
| The same, the speech cascade | +3.4, +6.3, +6.9 | +0.3, +4.7, +6.6 |
| Warped with the step scaling on the speech envelope | +15.3 | +15.3 |
| The mean IPC in the tonal loop, alone and behind the speech cascade | 0.78, 0.10 | 0.74, 0.07 |
| A burst's loudest hop: NLMS, gated, Kalman, Kalman with its floor at 8 | 71,240, 157.5, 31,995, 60.6 | 46,716.6, 46.6, 23,091.9, 9.5 |
| The loop cut open, single talk and double talk: NLMS alone | +51.3, +3.8 | +51.3, +3.8 |
| The same: NLMS gated; behind the speech cascade; Kalman behind it | +38.0, +19.1; +20.3, +5.6; +22.2, +14.1 | +38.0, +19.1; +20.1, +5.6; +21.5, +14.3 |

*The white and speech-envelope rows behind the cascade, the howl's onset, the warped predictor on
the speech envelope and the open loop's NLMS rows give MuTap's figures; the rest moved, both ways,
as 12.8's paired comparison found the loop's figures moving by the loop's own sensitivity. Every
burst's loudest hop is lower, in MuTap's order. Two of MuTap's conclusions do not hold here: the
NLMS core alone howls on the tonal and voiced sources at every gain searched, -12 dB the search's
lower end, where MuTap's figure gave -8.5 and -2.2; and in room C the warped predictor with plain
steps holds +6.6 dB where MuTap's howled below its search's floor of -15, so the step scaling is no
longer what keeps that room stable, though it is still the best of the three in every room.*

*`notebooks/echo.ipynb` measures the example's call, its reading, its send's delay and each entry's
memory, and then is MuTap's `itu_compliance` written again over the C ABI on the example's chains at
48 and 16 kHz, measured in `float` where MuTap's ran `double`: the steady state, convergence against
the clock, G.168's tests carried onto an acoustic path (2B, 2C, 3A, 3B, 9A and 9B, and the path change
on the canceller alone), double talk, comfort noise, a path that moves, P.1110's Annex E and the delay,
and G.167 run and reported. Each row's scene is the battery's, its signals and meters written again
in numpy, and each figure is the battery's float row to the hundredth
(`build-claims/tests/catenae_tests_echo_claims` prints them as "[ itu ]" lines). The example's tables
are `from_spec()` of `itu_chain.h`'s specs, so the rows run the battery's geometry. Not carried: G.168's
rows that run the chain with its comfort noise off (2A, the path change with the NLP, 3C, 4, 5A, 5B, 6,
7 and 12), since no entry has it off; the canceller with its rescue off; and the receive side, which the
chain leaves alone. It re-executes in 65 s (`time python3 scripts/notebooks.py check echo`), where
MuTap's notebook re-ran its battery live in some 6 minutes (MuTap's claim 103).*

*Against what MuTap's notebook printed at `c6ce7a7`, every row meets its requirement at both rates
here as there, and most figures are MuTap's or within a few tenths of a decibel. Four moved further.
The path change, carried on the canceller alone where MuTap ran its chain with the NLP, loses 12.1 and
41.3 dB in its first and second seconds at 48 kHz and 13.2 and 35.9 at 16, its residual -88.5 and
-103.9 dBm0, where MuTap's chain gave 12.7 and 46.1, 14.0 and 49.2, and -95.9 and -123.3. Test 3B's
residual at 16 kHz is -60.3 dBm0 where MuTap's was -67.0, a rescue firing in and after the double talk,
under the bound of -38.3. The stability at 48 kHz is 3.00 dB where MuTap's table gave 2.7, which the
battery puts to `float`'s rounding (MuTap measured 2.72 to 3.57 over seeds). And G.167's loss in
double talk, read over time with the room as it is, 10 dB louder and 10 dB quieter, settles at 23.5,
22.3 and 22.9 dB, within 1.14 dB of each other, where MuTap's settled at 23.3, 21.6 and 3.9: the
quieter room's fall does not reproduce. The delay each way is 10.65 and 31.94 ms where MuTap's table
gave 10.7 and 32.0, two hops, since a frame here waits a hop less one frame. MuTap's four targets
missed (stability at 16 kHz, the 0.6 s point, the hangover at 16 kHz, pumping) are missed here too, and
two more: the transfer function's constancy at both rates, 2.76 and 1.56 dB against 1.5, and the path
that moves at 16 kHz, -55.6 dBm0(A) against -58.*

*Writing the Echo page found the example's canceller lifted once in a room that never changes, and the
lift a false alarm. The latch asks that the estimate carry more than 0.9 of the microphone's power for
20 hops, and an estimate that overshoots carries more than all of it, so at 16 kHz it is set at hop 45,
0.72 s, the hop's ratio 21.43. The lift at hop 77, 1.23 s, is the shadow rescue's, not the drop
rescue's, whose count stays at 0 while the far end talks alone: the shadow, two partitions to the
filter's four, converges first, its smoothed residual power 53.81 times under the main filter's at
1.02 s, and stands under half of it for the 18 hops of far end its hold is at this hop and rate. Held
off, the main filter passes the shadow as soon, by 1.54 s, and the residual is 38.1 dB under the echo
from 2 s to 4 s where with the lift it is 36.7 (`docs/sketches/cancellers/rescue/run.sh`). The rule is
MuTap's chain's, carried in 12.1; CAT-CANCELLER-059 holds no lift where nothing changes on the rows it
names, and the example's call, from reset on a talker in syllables, is not among them. Nothing was
changed: `notebooks/echo.ipynb`
asserts the latch's time and the lift's, and the page says the lift does not mean the room changed.
Whether a shadow should be heard before the main filter has first converged is the maintainer's
question.*

*And `steady` does not take the echo path: a stage is in place only with one port type, an input
group of 1 and as many outputs as inputs, and this chain takes two values a frame and writes one
(the assertion's words). A host whose buffers are of another length than the hop gathers its frames
into hops itself, and the page says so.*

*The harness is written. The ratchet's 17 scenarios (`bench/icount/cancellers_main.cpp`) run the
examples' tables over MuTap's ratchet's corpus, their baselines Bench run 49956456973's, and
`bench/README.md`'s "The cancellers" gives their counts and checksums on the six keys. Claim 122,
MuTap's ratchet, is replaced by them, and claims 125 to 127 are measured again: the feedback core on
the speech cascade costs 1.63, 1.61 and 1.34 times the Kalman canceller at 48 kHz on the M55, the M33
and Hexagon, at MuTap's geometry, where MuTap's cost 12.8, 5.7 and 3.6, the pitch search by transform
(12.8) the difference; the warped predictor 1.24, 1.25 and 1.26 times, with no shadow, where MuTap's
with one cost 2.3, 2.0 and 1.9; and the guard's detector alone 228,390 instructions a hop of 256 on
the M55 and 62,990 a hop of 64, where MuTap's guard alone cost 274,327 and 79,091, the guard in the
canceller, its shadow, detector and policy, 378,800 and 97,431. The probe sets `canceller` (the
designer and each core, the coupled one at two references), `echo` (the example's echo path) and
`feedback` (its guarded loop with the soundcheck's events) hold their `float` images to no software
double (`link_gate.CancellerImageHasNoSoftwareDouble`, `EchoImageHasNoSoftwareDouble` and
`FeedbackImageHasNoSoftwareDouble`), and their ceilings are Bench run 49963432980's, the echo set's
on the Arm keys Bench run 50046575045's after `main`'s merge. Measuring them found two faults in
`scripts/ceilings.py`'s static stack bound, a branch into the middle of another routine charged
nothing and `sb` and `sl` read as floating-point registers, each mended with a test;
and on `m4-softfp` the canceller's painted stack, 920 bytes, passed its static bound, 912, its two
calls under one figure and the bound taken from the first's root alone, so the coupled core's call is
a figure of its own, `process_coupled`. `bench.yml` gives a key 90 minutes: Hexagon passed 45 with
these scenarios, and the same steps took twice as long on one runner as on another
(`bench/README.md`, "The cancellers").*

*The guide's chapters are written, each by an agent on the Fable model (D53): Echo
(`guide/src/echo.md`), around `examples/echo.cpp`, its numbers the notebook's assertions and the
example's lines, after The transform domain; and Feedback (`guide/src/feedback.md`), around
`examples/feedback.cpp`, after it. The glossary gains *speech cascade*, *transient floor* and *room's
limit* with Feedback, and *far end*, *send*, *double talk*, *residual suppressor*, *comfort noise* and
*return loss* with Echo.*


## 13. MuTap's retirement

As D15 retired DspTap and SampleRateTap: when 12.9 has passed (every claim carried, re-measured or
dropped with its reason, every moved row compared paired), the maintainer's decision retires MuTap,
and from then:

- MuTap's library is frozen at the commit `NOTICE.md` names; nothing depends on it;
- catenae's pins are its own (`docs/contracts/conventions.md`, "Pins"), and the oracle
  (`docs/sketches/cancellers/`) leaves catenae's tree, its result kept in the pins;
- no header, test name, guide page or requirement compares catenae with MuTap or MuTap-Max; where
  code or a number was carried, its comment and `NOTICE.md` say so, with the commit;
- MuTap-Max moves onto catenae: its externals' engines hold catenae's chains in place of MuTap's
  classes. That is MuTap-Max's work, in its repository, and is not part of CX; CX gives it what it
  needs (the readings, the commands, the path, the C ABI).


## 14. The choices, and what is open

**The audit's choices.** The maintainer agreed to all fourteen as recommended on 2026-12-09, and
asked that C be read first against the control design. Read against it, C is narrowed (4.1), and
he confirmed the narrowing the same day. All fourteen are decided. The response
(`docs/audits/2026-12-08-cancellers-design-response.md`) gives each problem and its findings.

| | The choice | Decided | Here |
|---|---|---|---|
| A | The loop's size, latency and tail | Frame-synchronous itself, `B - 1` late plus `Forward`'s, no exact latency; its 512 bytes follow `Forward`'s; a closed loop exempt from CAT-STAGE-019 in CX's decision, its reported tail the open loop's | 7.1, 7.4 |
| B | The detector's coefficients | Computed into the state at `reset()` with no maths library; the design a few numbers | 5.8, 8.2 |
| C | Gains from a second signal | Agreed as recommended: CX's decision decides both as gains keyed within their own stage's port. Then narrowed against the control design, and confirmed: each is computed and applied inside the stage that reads what it depends on, neither a key nor a control, and `PLAN.md` 3.5's keyed gain is left to the key's own decision (S42) | 4.1, 6.3, 7.5 |
| D | The detector's and the guard's sources | Resonators from the literature; the decisions the stages' own, named on their cards | 1, 8.2 |
| E | The battery's reverb | A plate written from Dattorro's paper; no FAUST material carried | 11.2 |
| F | `spectral_reverb` | Not carried | 1, 8 |
| G | A guard with a rescue | Refused by `make()` | 5.7 |
| H | The aux channels | Past `Forward`, added after the bus gain by the loop's `mix_design` | 7.1, 7.2 |
| I | One row of bits | Pins over designs given as tables; MuTap's constants as tables; no maths library on the audio path | 5.9, 9.2 |
| J | The back-end legs | Limits checked as measurements | 9.2 |
| K | The claims' job and the classing of numbers | A job of its own, nightly and on demand, excluded elsewhere; measured first; every number classed | 11 |
| L | Order and size | C8 kept; the rescue measured in 12.1; nine pull requests | 12 |
| M | Comparisons | Paired, on one runner, before MuTap retires, with criteria stated first | 9.3, 10, 12 |
| N | MuTap's wake-word work | Not in CX; it stays with MuTap | 1 |

**The design's own questions.** The maintainer decided all nine on 2026-12-09, each as proposed,
after he had made the audit's choices; O1's proposal was the one the control design had revised.

| | Question | Decided |
|---|---|---|
| O1 | How a one-shot command (the guard's `clear()`, a soundcheck) reaches a stage, when `set_design()` is the only setter | As the control design's events (control 4.1): `clear`, `begin_soundcheck` and `end_soundcheck`, member functions of the canceller's configuration on its state, between calls; the soundcheck's result a reading the host writes back by `set_design()`. The draft's counts in the design are dropped, since that design keeps a design and an event apart (5.8) |
| O2 | The frequency shifter's coefficients: Niemitalo's (a web page, no licence stated) or a pair designed from a published method | Designed, by the table generator, from a published method read first; image rejection measured against MuTap's (8.1) |
| O3 | What an open loop does with its canceller | Frozen and bypassed: its state untouched, each microphone passed as its residual (7.4) |
| O4 | The guard's bus gain after all of `Forward`, where MuTap's was before the output delay line | Kept after all of `Forward`, the row re-measured (7.5) |
| O5 | MuTap's prior-art record (its literature and patent search) | Carried as `docs/audits/2026-10-mutap-prior-art.md`, unchanged, as the record of a search done, not an opinion, if counsel sees no reason to keep it out of a published repository |
| O6 | The echo side's stereo far end: in CX, after several feeds, or a later milestone | In CX's 12.8, with a published decorrelator (Benesty, Morgan and Sondhi's half-wave nonlinearity) and its audibility measured, if 7.7 shows the diagonal form holds; otherwise after a joint update is designed. *7.7 did not; the joint update is built (12.6's second part), and the stereo far end is decided in 12.8 over it (J3)* |
| O7 | A joint update across references | Designed only if 7.7's measurement asks for it |
| O8 | CX and 1.0: whether C9's freeze waits for `feedback_loop`, a combinator | CX beside C9, nothing of it gating the freeze; `feedback_loop` frozen with its own milestone |
| O9 | The decision's text and number | As below, numbered when it lands (D60 went to the FFT's lengths on 2026-12-08, D61 to the control input on 2026-12-09); the charter's "In" list gains adaptive cancellation and the loop. Its sentence on events and controls rests on D61, which was made first |

**What is still open.** The decision is accepted: the maintainer accepted the text below on
2026-12-10, D70 in `PLAN.md` section 1, numbered when it lands, with CX's row in section 10. Two
things wait on something else: O5 on counsel, and O6 on 12.8, the joint update (O7) having been
designed within CX before 12.8 by U below, the choice of 12.6's stop, made on 2026-12-12. It is
designed in `docs/design/joint_update.md`, which the maintainer decided on 2026-12-16: a core of its
own, `coupled_kalman`, built in 12.6's second part, which amends D70 (the decision's text below
carries it), and O6 decided in 12.8 over it. And 11.5
reached two stops of section 15 on 2026-12-10, whose choices, P and Q below, the maintainer made the
same day as recommended: one row of `double` bits cannot be had on the soft-double legs, libgcc's
subtraction there misrounding at an exponent difference of 33 (9.3), and MuTap's long checks do not
fit the soft-float leg, the M33's legs at their limits (11.5); the claims job fits as 11.3 has it.
The question P raises for catenae's own `double` pins on those legs, which pass because their data
does not meet the case, is not part of the choice and stays his to take up.

| | The choice | Chosen on 2026-12-10, as recommended |
|---|---|---|
| P | One row of `double` bits where libgcc does the `double` arithmetic (9.3): (a) the soft-double legs pin the `double` lines too, and catenae's images there link an add and subtract of catenae's own, correctly rounded, in place of libgcc's, a consumer's image with libgcc's stated as a Limit; (b) those legs pin a second row of their own for each `double` line; (c) those legs check every `double` limit and no `double` pin, the pins held on the legs whose `double` arithmetic rounds correctly (x86-64, arm64, Apple's, and Hexagon, where MuTap's line is x86-64's), and every `float` pin on every leg. With any of them, the case reported to GCC with `run.sh` and the model | (c): it is what the evidence supports without carrying a soft-float routine into catenae, whose proof would be work of its own, and the `double` profile is the golden model on a host, where an embedded image runs `float`. The same routine serves every `double` pin catenae checks on those legs today; they pass because their data does not meet the case, which no requirement states, so (c) is also a question for those pins, the maintainer's to take up or not |
| Q | What the canceller's images run under QEMU (11.5): (a) the M55's two legs run the long checks whole, where MuTap's whole selection took 295 s, and the M4, M4F and M33 legs the contracts and the short checks, 158 s a level on the soft-float M4, chosen by the core an image is built for; (b) every leg runs the long checks, thinned by `CATENAE_TEST_EMULATED` to fit, on the soft-float M4 to about a quarter of their length; (c) every leg runs them whole, the images split further and the limits raised: the soft-float leg would take about 160 minutes, its long checks over five images or more, and the M33 with CMSIS-DSP about 100 at its slowest | (a): every check runs whole where it runs, the claims whole in their job, at about ten minutes more on each M55 leg and at most five on the others. Whether a quarter of a run still shows what a check is for (a howl that builds over most of it) is known only as each check is written, so (b) may not hold; and (c) spends about 90 more minutes of a runner on the soft-float leg alone, on each push, for checks the M55 already runs |

**12.4's questions and stops.** Writing 12.4 raised a question 12.4's row left open, how a library
policy reads a detector that is in the battery alone, and reached two stops of section 15, a design
past 512 bytes and a bare-metal image that does not fit. The maintainer made the three choices, R,
S and T, on 2026-12-11, as recommended.

| | The choice | Chosen on 2026-12-11, as recommended |
|---|---|---|
| R | How the guard holds its detector in 12.4 (5.8, 12.4): (a) as a template parameter, `howl_guard<S, Mics, Detector>`, a detector's design and state per microphone through a stated interface, MuTap's carried unchanged into the battery's support the only one until 12.5's meets the interface and becomes the default; (b) `howl_guard<S, Mics, Bands>` as 5.8 writes it, MuTap's detector and its `log10`, `tan` and `pow` in a library header until 12.5 replaces it; (c) 12.5's detector brought into 12.4 | (a): no maths library enters the library, which (b) breaks until 12.5 against choice I, and the two pull requests stay apart as choice L has them, which (c) merges, so the guard's rows and the detector's are re-measured one at a time. Until 12.5 the guard can be built only by the battery |
| S | A guarded design past 512 bytes (section 15): in `double` a speech-prewhitened Kalman canceller of one reference, block 64 and 16 partitions, with the guard and MuTap's detector in its design, is 536 bytes at one microphone, 552 at two, 584 at four and 648 at eight, 176 of them the detector's; in `float` 320 to 376. (a) A canceller with a guard exempt from the limit by `is_chain`, as `agc` with a chained weighting and `oversample` are, its guard inside its design; (b) the guard a configuration beside the design, held as `agc` holds its weighting, and exempt the same way; (c) the microphones bounded by a `static_assert` | (a): a soundcheck's thresholds are still written back by `set_design()`, which (b) would lose, and the configuration stays trivially copyable; (c) leaves `double` one microphone, and that only with the detector trimmed to the 152 bytes the guard reads, which 12.5's would have to meet too |
| T | What the feedback image runs on the M55 (choice Q, 12.4): of `catenae_tests_feedback`'s 120 tests the M55 runs 96 in 330 s, its limit 1,200; the other 24 are long checks, twelve rows of the guard in a loop over MuTap's `double` canceller, in software `double` there at about ten seconds of QEMU a second of audio and some 2,300 s together, and eight scenes of the convergence statistics and four plate rows at 48 kHz, whose transforms of 2^20 points and seconds of `double` signal pass the board's 2 MB heap. (a) Those 24 run on the hosts, as canaries, and as claims, the M55 the other 96; (b) the M55 runs every check whole over three or four images, about 45 minutes more on each of its legs at each level, the rows past the heap rewritten to stream through transforms of 2^15 points, whose limits differ from the hosts' by up to 0.035 dB; (c) the 24 run on the M55 shortened under `CATENAE_TEST_EMULATED`, as Q (b) proposed for the soft-float leg | (a): it costs no runner time, and each of the 24 runs whole where it runs. It departs from Q (a) for these 24, which the M55 does not run; (b) spends some 90 minutes of a runner a push for checks the hosts run whole, with limits of their own, and (c) would show less than the canary, which has to be judged row by row |

**12.6's stop.** 12.6 reached a stop of section 15: several feeds shifted apart do not hold one
feed's stable gain in the diagonal form on music and the held note (12.6). The stop says a joint
update is designed before the several-feed rows are fixed; when, and so whether O6's stereo far end
is in CX, was the maintainer's choice. He made it on 2026-12-12, as recommended.

| | The choice | Chosen on 2026-12-12, as recommended |
|---|---|---|
| U | Several feeds in the diagonal form (section 15, 12.6): shifted alike they hold one feed's stable gain on every material and their sum is identified, not their paths; shifted apart the paths are identified and the gain holds on speech, but falls 4.0 and 7.2 dB below one feed's on music and 1.1 and 7.2 on the held note, the canceller adding 6.5 to 9.7 dB less there; whether a joint update recovers it is not measured. (a) A joint update across the references, Kalman's covariance coupled in each bin and partition (Malik and Enzner; Buchner, Benesty and Kellermann), designed now in a document of its own, measured against these rows first, CX's later pull requests waiting for it; (b) the diagonal form in CX, its limit stated and one shift on the bus before it fans out named on the loop's card as what holds, the joint update and with it O6's stereo far end left to a milestone after CX; (c) as (b) for now, 12.7 going on, and the joint update designed within CX before 12.8, whose stereo far end then follows its measurement | (c): 12.7 reads one reference and does not wait on this; the loss is on one configuration, per-feed shifts apart, and the alike configuration holds on every material; and O6 stays decidable within CX by a measurement rather than by default. (a) holds 12.7 for work whose gain is not known, and (b) decides O6 without the measurement it names |

**12.7's question.** 12.7 found two of the `float` designs' counts at 16 kHz a hop short of MuTap's
preset (12.7). It is not a stop of section 15; whether the counts were corrected was the
maintainer's. He made the choice on 2026-12-15, as recommended, and its change, after 12.7's, is
recorded there.

| | The choice | Chosen on 2026-12-15, as recommended |
|---|---|---|
| V | The designers work in the stage's type (12.1, I), and in `float` the ratio of a hop of 256 at 16 kHz to the calibration hop is 3.0000002, so a count of hops rescaled by it and truncated falls a hop short where MuTap's preset, in `double`, gets 3: the canceller's rescue hold is 7 hops and its cooldown 124, where MuTap's are 8 and 125, and 3C lifts five times where MuTap's chain fires four; the near-end smoothing and the gain's release, factors, stand 2 ulps and 1 below MuTap's, the format's own, since the spec holds 0.9 and 0.85 in `float`. (a) Keep them: a time is what `float` makes of it, stated in 12.7 as measured; (b) in `float` alone, take a count whose quotient lies within 64 units in the last place below a whole number as that number, as the prewhitening's window already takes MuTap's slack under its ceiling, in both designers, which gives MuTap's 8 and 125 and moves no number at 48 kHz or in `double`; (c) form the ratio in `double`, which a `float` design may not link | (b), a change of its own after 12.7: given MuTap's two counts, 3C lifts four times as MuTap's chain fires and its peak is MuTap's (`preset_numbers.sh`; `WHOLE=1 itu_rows.sh` since the change, `NUMBERS=counts` before it); the counts are a hop short only because a whole number of hops was computed through a ratio `float` cannot hold, which (b) states and bounds. (a) leaves a design whose times differ from the same spec's in `double` by a hop, and (c) breaks the link gate |

**CX's decision, accepted 2026-12-10, D70.** Adaptive cancellation is in the charter. `canceller<S,
Refs, Mics, Block, Partitions, Core, Prewhitening, Guard, ShadowPartitions>` cancels the paths from
its reference channels to its microphone channels by a partitioned-block frequency-domain adaptive
filter, with its update rule (`kalman`, the diagonal Kalman filter; `coupled_kalman`, the same with
each partition's covariance between two references in each bin, of two references at most and with
no howl guard; `nlms`), its near-end prewhitening and its howl guard as policies; `residual_suppressor` follows it on the echo side; `feedback_loop<Canceller, Forward,
MaxDelay, Aux>` closes a loudspeaker-to-microphone loop around a canceller and a frame-synchronous
forward chain of ratio 1:1. References and microphones are channels of one port, and between stages
nothing passes but forward. Two gains are computed and applied inside the stage that reads what they
depend on: the suppressor's receive guard, from its references and its own latch, and the loop's bus
gain, from the guard inside the canceller it holds. Neither is a key or a control, and this decision
does not decide the gain keyed by a second signal that `PLAN.md` 3.5 leaves open. The guard's
commands are events, as D61 has them, and the loop carries no control into `Forward`. The loop's
reference delay is a value of its design within `MaxDelay`, a delay set at run time that D43's
deferral does not cover. A closed loop has no tail, and is exempt from CAT-STAGE-019 while closed;
open, it reports `Forward`'s behind its delay line. The canceller's `path()` is an entry where a
caller's numbers enter, checked at the boundary. Each stage's contract compiles at q31 and its
arithmetic is refused there; fixed point is deferred. The claims batteries run in a job of their own
on one Linux leg at `boundary`. `float` and `double`, one row of bits, pins taken over designs given
as tables: the `float` pins checked on every target, the `double` pins where the target's `double`
arithmetic rounds correctly, and every limit everywhere. Carried from MuTap at `c6ce7a7`, its
committed bits matched first where the arithmetic is unchanged, and MuTap retired when CX is done.


## 15. What would stop the work

Each is a place to stop and report, not to redesign in passing.

- **The oracle does not match** for a component whose arithmetic this design leaves unchanged,
  under 9.3's rules of order. Then either MuTap's arithmetic was not what 9.3 says or the port is
  wrong, and which it is is found before anything is built on it.
- **One row cannot be had on the soft-double legs**: MuTap's own `pem_afc` `double` line differs on
  the M33, and the bisection (11.5) finds an operation catenae's core cannot make the same there.
  *Reached on 2026-12-10: the operation is libgcc's `double` subtraction, which misrounds at an
  exponent difference of 33 (9.3); the maintainer chose (c) of section 14's P the same day.*
- **A design does not fit 512 bytes**: the canceller's in `double` with the guard at the microphone
  counts it admits (counted to fit up to eight without the detector's coefficients), or the
  detector's if its coefficients cannot be computed at `reset()` with no maths library. Then the
  guard's policy is a design of its own beside the canceller's, held as `agc` holds its weighting,
  or the microphone count is bounded: the maintainer's choice.
  *Reached on 2026-12-11 for the canceller's design in `double` with MuTap's detector, 536 to 648
  bytes at one to eight microphones; the maintainer chose (a) of section 14's S the same day, a
  guarded canceller exempt from the limit. As built, with a count of threshold sets for each
  microphone, it is 544 to 680 bytes on x86-64 (the battery's `AGuardedDesignIsExemptFromTheLimit`).*
- **The canceller's own explained ratio cannot carry the rescue**: on the bare canceller's path
  change in 12.1, or in G.168's rows in 12.7, the rows fall outside their clauses, not merely off
  MuTap's figures. Then the rescue's statistic is designed again within the canceller, and C6's
  premise is reported as weaker than stated.
  *Not reached in 12.1, on 2026-12-10: on MuTap's white-noise path change neither rescue fires,
  the two rooms carrying like power (the explained ratio 1.076 at most against the drop rescue's
  2, the shadow ahead by 2 in 67 of 300 blocks against its hold of 224), and the core re-converges
  to -26.8 dB by itself as without them; on G.168's path change without the suppressor the
  canceller's own ratio fires the rescue once at 48 and 16 kHz, and the loss in [1, 2] s is 41.3
  and 35.9 dB against 23.0 and 20.4 without it, the residual in [8, 10.5] s -88.5 and -103.9 dBm0,
  within G.168's clauses as adapted (CAT-CANCELLER-013, 014; `build/tests/catenae_tests_canceller
  --gtest_filter='*PathChange*'`). G.168's rows with the suppressor wait for 12.7.*
- **Several feeds do not hold** with a shift per feed in the diagonal form (7.7): the loop's stable
  gain falls below one feed's, or a change of the monitor mix howls. Then a joint update is
  designed (O7) before the loop's several-feed rows are fixed, and the types stay as they are.
  *Reached on 2026-12-12 for the stable gain with the feeds shifted apart, 4.0 and 7.2 dB below one
  feed's on music and 1.1 and 7.2 on the held note, the shifts alone holding more; on speech, and with
  the feeds shifted alike on every material, they hold, and no change of the mix howls (12.6). The
  maintainer chose (c) of section 14's U the same day: the joint update is designed within CX before
  12.8. It is `docs/design/joint_update.md`, decided on 2026-12-16 and built as 12.6's second part:
  over the coupled core the feeds apart recover part of the stable gain on music and the held note
  (12.6), and the rows stand as Limits of either core.*
- **A back-end leg fails a limit** (9.2): an adaptive recursion over CMSIS-DSP's or vDSP's transform
  misses a claim group's limit that catenae's own engine meets, as vDSP did for MuTap.
- **The claims do not fit their job** as 11.5 measures them, split and in parallel. Then the
  maintainer chooses between a second job and fewer seed sets. *Not reached: 11.5 measured
  MuTap's battery at 64 minutes serially, none of its tests near CTest's limit.*
- **The bare-metal images do not fit**: the M4 soft-float leg past its time as 11.5 measures it, or
  the M55's code and ITCM with the canceller's battery, as the main image once did not with others.
  Then the images are split further, as the converters' were, or the soft-float leg runs fewer
  checks, which the maintainer chooses. *Reached on 2026-12-10 for the soft-float leg's time, the
  M33's legs at their limits (11.5); the maintainer chose (a) of section 14's Q the same day. The
  M55's code and ITCM held the canceller's image (12.3). Reached again on 2026-12-11 for the M55's
  time and heap with the feedback image's 24 longest checks (12.4); the maintainer chose (a) of
  section 14's T the same day.*
- **The feedback default cannot run in real time on the embedded keys**: the speech cascade at
  block 256 is about 843 million instructions a second of audio on the M55 by MuTap's ratchet, and
  if 10.1 does not meet its criterion of five times cheaper, the speech predictor cannot be the
  embedded default. Then the maintainer chooses the embedded default among the predictors.
