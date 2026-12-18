# CLAUDE.md

Guidance for Claude Code when working in this repository.

## What this is

**catenae**: Chainable Audio Transforms for Embedded, Native & Accelerated Environments. A
C++17 library of audio processing *stages*, the *chain* that composes them, the *junctions*
that join chains across threads and clocks, and the *mailboxes* that carry a value between
threads.

`PLAN.md` is the specification. Its milestones (section 10) are done in order, C0a, C0b, C1,
CF, then C2 to C9. **C0a** (the builds, CI, the warning sets, the scripts and the harness) and
**C0b** (the contracts: the vocabulary, the checks and their handler, the traits a stage, a
junction and an analyzer meet, the compile-fail battery, the link tests and the generic
harness, with the contract pages in `docs/`) are done, and so is **C1**, in four pull requests:
the chain, its composition and its first stages (`map`, `gain`, `delay`, `interleave` /
`deinterleave`, `convert`); `steady` and `parallel`; `handoff`, `mailbox`, `feeding` and
`fed_by`; and the harness rows (the link-stage gate's first probe image, the layout benchmark,
the example chain's pinned numbers), with the guide's first five chapters. **CF** is done
too: throwaway skeletons of SampleRateTap's three engines and the first C ABI manifest, whose
findings (F1 to F19, now `docs/fit.md`) the maintainer decided, and the contract
changes they led to (`ratio_t`, `table_view` and `holds_view`, `outputs_from_rest` and the
exact largest pull, `fed_by`'s flush). **C2** is done too, in two pull requests: `unpack`
and `pack` over the ten wire formats of `catenae/wire.h`, their loops the first compiled code
past the handler (`src/wire.cpp`); then `dither` (TPDF), the `mix` matrix and `sanitize`.
**C3** is done too, in four pull requests: the recursive filters (the biquad kernel, `biquad`
and `butterworth`, the cookbook's nine designs and the Butterworth's, `from_table`'s check, the
host's flush-to-zero stated by `CATENAE_FLUSH_TO_ZERO` and checked at audit); the FIR
filters (the kernel's four partial sums, `fir` of exact latency and `fir_any`, the four
Kaiser-windowed designs, the fixed formats' row-sum-preserving taps, `from_table`'s symmetry
check); rate change (`resample` at a compile-time L/M over a Nyquist design that
`tools/tablegen` writes as a constant, its two machines, `up2` and `down2` pinned at economy's
half-bands, `oversample` with the delay that makes its latency whole, the overdrive example);
and dynamics (`compressor`, the look-ahead `limiter` and `expander`, in the log domain from
Giannoulis, Massberg and Reiss and from Reiss and McPherson, their channels linked, the dynamics
strip example). **C4** is done too, in two pull requests: the overlap-save FFT FIR (`fft_fir`,
a stage that works in blocks, its transforms and product in the compiled core so its bits are
the same on every target, its spectrum a design made in double or a table in ROM that
`tools/tablegen` writes, the long-filter example); then `planar_section`, a chain of mono stages
over each channel of a port, and the split-complex measurement, on which the maintainer froze
D25 as it stands. **C5** is done too, in three pull requests:
the analyzers (`tap`, `peak_meter` and `rms_meter` in every format, the peak programme meter with
the EBU's ballistics, `autocorrelation` and `cross_correlation`, the bus-meters example); then
true peak and loudness (ITU-R BS.1770-4: Annex 2's interpolator in every format, the
K-weighting carried to any rate, the gated integrated value from a histogram, the
programme-meters example); then `stft` and `istft` (Griffin and Lim's least-squares synthesis,
a hop that divides the segment and is at most half of it) with their windows (five named ones
constant in the core up to 8192 samples, `make()` beyond and for Kaiser's), and the spectral
gate of PLAN.md 9.5, an example, bare at its hop and inside `steady`. **C6** is done too, in
five pull requests (its row in `PLAN.md` lists them and the maintainer's choices): the first
gives the FFT its q15 and q31 plans, DspTap's integer engine ported (`src/fft_fixed.h`, q15's
forward through a caller's scratch, q31's inverse block floating), the windows and the STFT
their fixed-point profiles (`stft` in q15 for analysis only, `istft` in q31), and the FFT FIR its
q31 and Q4.27 profile; the second runs `biquad`, `butterworth`, K-weighting, the loudness meter and
the PPM in q15, q31 and Q4.27, DspTap's integer recursion ported (`detail/iir_fixed.h`), `make()`
scaling the sections by the L-infinity rule with a gain shift for a numerator past Q2.30; the
third runs `gain` and `mix` in q15, q31 and Q4.27, a Q4.27 level and linear ramps, and the
compressor, limiter and expander in an integer log domain (`detail/log_domain.h`: bits as Q7.24,
log2 and exp2 by polynomials that `tools/tablegen` writes); the fourth gives every format the
scratch its engine takes (`fft_scratch_size`, carried in `stft`, `istft` and the FFT FIR's
workspace), the CMSIS-DSP adapters for float, q15 and q31 (`src/fft_cmsis.cpp`, each holding
full scale as the maintainer chose) and the vDSP adapter for float and double
(`src/fft_vdsp.cpp`, its setup made at load), the parity battery
(`tests/test_fft_backend.cpp`) and the three CI legs that run the battery over them; the fifth
fixes the C ABI from its manifest (`capi/`: a section of rows per notebook, the shared target
`catenae_c` whose exports `capi/exports.txt` pins, its battery and C11 consumer in `tests/capi/`,
its reference `docs/contracts/c_abi.md`), puts an executed notebook beside each guide page with
measured numbers (`notebooks/`, through the bridge `notebooks/catenae_py.py`, each page linking
its own), and adds the pages on fixed point and on the FFT back ends with their examples.
**C7** is done too, in five pull requests (its row in `PLAN.md` lists them and the
maintainer's choices): the first gives `rational`'s FIR stages the four profiles, types in
`profile.h` over SampleRateTap's pins (`detail/rational_pins.h`, which the table generator
searches again), each design `nyquist_at<Profile, Band, Divisor>` and the stages
`rational` and `up2` to `down8` over them, with the history's slack a template argument
(F14); they are checked against their pins, fingerprints first recorded from SampleRateTap's own
stages (`tests/support/rational_fingerprints.h`) and against scipy (`tests/support/rational_vectors.h`, written by
`tools/reference/make_rational_vectors.py`), in an image of their own on every leg
(`catenae_tests_reference`), since with the battery they pass the M55's code and ITCM. The second
gives `rational` its chains (`rational_chain.h`): `rational_chain<S, Ch, Profile, Ratios...>`,
each stage at its design divisor, the 25 named chains as families and the eight by intent,
checked against their pins by fingerprint and against scipy, and the coverage
matrix's 92 rows within a family, carried as data (`tests/support/rational_matrix_rows.h`)
and pinned with catenae's own types. The third gives the
recursive stages (`iir_halfband.h`): the two-path allpass half-bands by 2, nonlinear and
near-linear, at the four profiles and the divisors 1, 2, 4 and 8, their designs and numbers
written by `tools/tablegen/iir_tables.cpp` into `iir_tables.h` (DspTap's closed forms over its
libm-free math, carried, and its committed rows), their cascades by 4, 8 and 16, and the guard
band filter (`guard_band.h`), a Chebyshev II or a type II FIR chosen by the half-band it serves;
checked against their pins and against scipy (`tools/reference/make_iir_vectors.py`), in an image of their own,
`catenae_tests_iir`. The fourth gives `bridge` (`bridge.h`): `bridge<S, Ch, Ratio, Profile,
Slack>` at 160/147 or 147/160 alone, `bridge_to_48k` and `bridge_to_44k1`, SampleRateTap's
converter over a symmetry-halved table, its eight designs written by
`tools/tablegen/bridge_tables.cpp` into `bridge_tables.h` (the profiles' numbers in
`detail/bridge_pins.h`); and the chains across the families (`bridge_chain.h`,
`bridge_chain<S, Ch, Profile, Ratios...>`), each rational stage at SampleRateTap's coverage
divisor, 147/160 below the lower end; checked against their pins, the coverage matrix's 90 rows
through bridge (`tests/support/bridge_matrix_rows.h`) and scipy (`tools/reference/make_bridge_vectors.py`),
in two images of their own, `catenae_tests_bridge` and `catenae_tests_bridge_chains`; on the M55
bridge's tables are placed in DDR, beside CMSIS-DSP's. The fifth gives the converters their pages
(`guide/src/rate_within_a_family.md` and `between_44k1_and_48k.md`), their examples
(`examples/rate_within_a_family.h`, `between_44k1_and_48k.h`), a section of the C ABI and an executed
notebook beside each of the first two, the ratchet's converter scenarios
(`bench/icount/converters_main.cpp`) and the probe sets `rational`, `iir` and `bridge`.

**C8**, the asynchronous converter, is done too, beside C7, in three pull requests (its row in
`PLAN.md` lists them and the maintainer's choices). The first gives it its banks
(`catenae/async_bank.h`: SampleRateTap's four profiles as `async_fast`, `async_balanced`,
`async_program` and `async_transparent`, tables in ROM that `tools/tablegen/async_bank_tables.cpp`
writes into `src/async_bank_*.cpp`, and any other made by `make()`) and its fractional resampler
(`detail/async_resampler.h`), checked against their pins in the images `catenae_tests_async` and
`catenae_tests_async_banks`. The second gives it its servo (`catenae/async_servo.h`, compiled in
float in `src/async_servo.cpp`) and the junction itself (`catenae/async.h`: `async<S, Ch, ...>` in
`float`, `double`, q15, q31 and Q4.27), its batteries (two clocks on one
thread in `tests/test_async_sim.h`, the quality scenario in `tests/test_async_quality.h` against
the reference recorded for it, `tests/support/async_converter_reference.h`, real threads, and a
timer interrupt on the bare-metal legs), and its ratchet scenarios and probe (`async`). The third gives
it its C ABI section (`capi/two_clocks.cpp`, the example's ring and converter in float and q15),
its notebook (`notebooks/two_clocks.ipynb`) and the guide's Two clocks around
`examples/two_clocks.cpp`, pins the block beat the estimate follows as a limit on its card, and
removes `fit/async`.

**SampleRateTap and DspTap are retired** (D15 as it now reads, the maintainer's choice of
2026-12-03, its wording accepted the day after), and catenae stands alone. The converters'
fingerprints and reference values are catenae's own pins (`docs/contracts/conventions.md`, "Pins"): the programs that recorded them
from the two libraries are gone from `tools/reference/`, which keeps the scipy generators, and a
pin moves only in a change that means to move the numbers, its new value taken from the battery's
own output. Each converter's quality, saturation and non-finite behaviour is measured on catenae's
own output, the two libraries' batteries carried (`NOTICE.md`) into four images,
`catenae_tests_rational_quality`, `catenae_tests_iir_quality`, `catenae_tests_async_quality` and,
within `catenae_tests_bridge`, bridge's, over the instruments of
`tests/support/catenae_test/analysis.h`. No header, test name, guide page or requirement compares
catenae with either library; where code or a number was carried from one, its comment and
`NOTICE.md` still say so, with the commit.

**CG**, generators and the TapTools trial, follows the audit of 2026-12-01 (`docs/audits/2026-12-01-library.md`,
findings 39 and 41) and is under way. Its first part gives the generator contract (D55, accepted on
2026-12-09 with D61, which amends it so that a generator may declare control ports): `catenae/generator_traits.h`,
the stages `emit` and `inject` that put a generator in a chain, the contract page
(`docs/contracts/generator.md`), and the test signals `tone`, `noise`, `pink_noise` (at a set RMS
and crest factor, its designer in `src/pink_noise_design.cpp`) and `impulse_train`, in `float` and
`double`, with the guide's Test signals around `examples/test_signals.cpp`. Its second part is
`trial/`: one of TapTools' kernels (`delay`; its `svf` went when CS's landed, its `vco` when D62's
oscillator did) as a throwaway stage on catenae's contracts, built with
`-DCATENAE_BUILD_TRIAL=ON` (`-L trial`), compared with TapTools' own kernel where
`-DCATENAE_TRIAL_TAPTOOLS=` names a checkout, the three kernels' findings (T1 to T14) in
`trial/README.md` for the maintainer to decide. Its third part is done too: the example's chains are
constants in `examples/test_signals.h`, the C ABI has a section for them (`capi/test_signals.cpp`:
the example's four chains, a tone in `float` and `double` and white noise), the notebook
(`notebooks/test_signals.ipynb`) measures the page's numbers and draws its figure, the clip's tilt,
and the ratchet has five rows (`tone_f32`, `noise_f32`, `pink_noise_f32`, `pilot_f32` and
`callmax_design_pink_noise`, `bench/icount/generators_main.cpp`), the probe set `generators` and
`link_gate.GeneratorsImageHasNoSoftwareDouble`, Bench run 47980779055's. T5, the one decision of
the trial's that neither D61 nor D62 made (D62 closed T8 and decided T14, the two helpers public
in a change of their own), is decided too: D67, *Storage the caller supplies*, numbered when it
lands, its work the milestone CL, below.

**CT**, recursive stages by 3 (D57, the maintainer's choices of 2026-12-04, numbered after the
ramped biquad's D56 reached main first), follows CG: a
three-path stage beside the half-band, `iir_thirdband<S, Ch, Ratio, Profile, Divisor, Phase>`
with `iir_up3` and `iir_down3`, in six pull requests that its row in `PLAN.md` lists. Its
exploration (`docs/sketches/third-band/`: the plan, its audit, the findings B1 to B24 and the
maintainer's responses) is throwaway evidence, as `docs/sketches/config-state/` is: nothing is
copied from it unread, and its designer and skeleton are rewritten for the library. Its first
part is written: the designer (`tools/tablegen/iir_thirdband_design.h`: Lawson's reweighted least
squares over `cx_math.h` from a fixed start in fixed counts, so its designs are the same bits on
every host) and the sixteen `nonlinear_thirdband_design` tables that `iir_tables.cpp` writes into
`iir_tables.h` with their delay at DC, its deviation and their windows, each pinned by
fingerprint and measured on its stopband by the battery (CAT-IIR-TABLES-002). The designer is
most of the generator's run, about fifteen seconds at `-O2`; a change to one of its counts or to
the order of an operation moves the pins.
Its second part is written too: the stage (`catenae/iir_thirdband.h`) in `float` and `double`,
nonlinear alone, a decimator's two inputs between outputs in latches and its mean the sum times
the format's 1/3; `catenae/iir_phase.h`, what it shares with the half-band (the phase variant,
the format index, the residue bound), moved out of `iir_halfband.h`; and its battery in an image
of its own, `catenae_tests_iir_thirdband`: the machines against the card's formula, its pins
(`tests/support/iir_thirdband_fingerprints.h`, which the battery prints as "[ pin ]" lines),
scipy's direct form (`tests/support/iir_thirdband_vectors.h`, a second header that
`tools/reference/make_iir_vectors.py` writes), its stopband and the card's two limits (2/3 at 1/6
of the higher rate, 1/3 at its Nyquist), non-finite input and flush-to-zero.
Its third part is written too: fixed point. `detail/iir_allpass.h` takes its count of guard bits as
a template argument (`allpass_arithmetic<V, Guard>`: two, the half-band's, whose bits did not
move, or three), and the stage by 3 runs q15 on Q3.28 joints and q31 and Q4.27 on Q3.59, its
decimator's mean of three exact, round half up and saturating (`output_mean3`, a multiply by
0x55555556 and no division; CAT-IIR-THIRDBAND-009). Its battery gains
`tests/test_iir_thirdband_saturation.cpp` (the mean against the definition's own inequality, DC,
each joint driven to its own worst case, which reaches 4.341 full scales at transparent and so
needs the third bit, the output's rail, the floor against the double stage, the tail) and the pins'
Q15 and Q31 columns.
Its fourth part is written too: near-linear. Its sixteen designs are committed rows
(`tools/tablegen/iir_thirdband_rows.h`), written by `tools/reference/make_iir_thirdband_rows.py`
in the notebooks' pinned environment (about six minutes, and CI's `--check` beside the scipy
references'): at each key the fewest multiplies, then the shortest delay, that hold A + 1 dB, a
phase fit and then Lawson's reweighted least squares, the chosen structure designed again over
mpmath's cosines and exact sums so the rows are the same text on any host. `iir_tables.cpp`
carries them into `near_linear_thirdband_design` with their windows (CAT-IIR-TABLES-003). The
stage's path 0 is a delay of K path frames, a ring, and paths 1 and 2 second-order sections
behind a ring where the design pads one; its latency is K frames down and 3K up within the
design's deviation; its residue is the half-band's, a zero-input cycle at transparent and
divisor 1 under flush-to-zero. The battery runs again in that phase, with its own pins (the
"[ pin near ]" lines) and scipy cases, and measures what D57 left to this part: no second-order
section cycles at three guard bits and no joint reaches 4 full scales; the guard band filter's
orders hold the power sum of the two folds at -A/2 behind either variant; and on the M4F the
near-linear stage stands to the FIR as the near-linear half-band does to its own, above it in
Q15 at transparent (`docs/sketches/third-band/findings.md`, B25 to B27, with the commands). A
path's index is a template argument in the stage, so its count of sections is a constant where
it runs.
Its fifth part is written too: the cascades. `iir_up_by` and `iir_down_by` are
`catenae/iir_cascade.h`'s, moved out of `iir_halfband.h` with their types unchanged (a source
that names them includes that header: `iir_halfband.h` no longer brings them), and take 3,
6, 12 and 24 beside 2 to 16: one stage by 3 at the high-rate end, first going down and last going
up, at the divisor Factor / 3, and the half-bands below it (CAT-IIR-CASCADE-001 to 006). Their
battery is an image of its own, `catenae_tests_iir_cascade`: the chains they are, the stage
contract, the latency against the response's delay, the 48 cascades by 6, 12 and 24 against their
pins (`tests/support/iir_cascade_fingerprints.h`, the battery's "[ pin by3 ]" lines, checked by
`tests/test_iir_chain_reference.h` as the half-bands' are), the near-linear round trip, and what
folds onto a passband frequency. Two limits are the card's: a near-linear round trip with a stage
by 3 cancels a tone anywhere to the passband's edge to -55 dB where the half-bands alone hold -60
(and to -106 dB at transparent), measured over 200 tones, and the folds' power sum stands up to
3.2 dB above -A (CAT-IIR-CASCADE-005 and 006; findings B28 and B29). The guard band filter's card says it
serves both stages, its orders holding a stage by 3's two aliases as a power sum in either form
(CAT-GUARD-BAND-007), and `tests/test_iir_composition.cpp` runs 8 to 48 kHz all recursive.
Its sixth part is written too: the harness and the pages. The
ratchet has six more scenarios (`iir_up3` and `iir_down3` at economy, stereo, in float, Q15 and
Q31, `bench/icount/converters_main.cpp`), and the stage a probe of its own, `iir_thirdband`, with
`link_gate.IirThirdbandImageHasNoSoftwareDouble`, so the `iir` probe's figures stay the
half-band's. `examples/rate_within_a_family.h` gains its codec paths (`to_16k`, the stage down by
3 and the guard band filter; `to_8k`, the cascade by 6 and the same filter; `fir_to_16k`, the FIR
stage they stand in for), the C ABI's section for the page eleven rows, its notebook two sections
and a row of floors, and the guide's page a section. The six scenarios' baselines, the probe's
ceilings, their tables in `bench/README.md` and the page's counts are Bench run 47521691455's,
copied from its artifacts. CI ran CT's batteries first on its pull request, where AppleClang 21 asked one test
for a single named return, the sanitizer, Hexagon and CMSIS-DSP jobs took longer limits
(`.github/workflows/ci.yml`) and Hexagon's clang 19.1.5 miscompiled one test's caller at -O3, whose
body was held out of line until the pin moved to 22.1.8 (findings B32); the generator's coefficients for the nonlinear third-bands are
compared on the arm64 leg too (`tablegen.IirThirdbandDesignsAreTheDesignersOutput`), the whole
header on x86-64 Linux alone. The requirements' move to StrictDoc reached main first, so CT made
it in the merge on its pull request: its requirements are `requirements/iir_thirdband.sdoc` and
`iir_cascade.sdoc`, with CAT-IIR-TABLES-002 and 003 in `iir_tables.sdoc`, its cards are in that
form, and the limits those cards state are requirements of their own (CAT-IIR-THIRDBAND-010,
CAT-IIR-CASCADE-005 and 006).
**CS**, the state-variable filter, is under way (D58, accepted 2026-12-05 with five choices of its
design document: Simper's names for the responses, a spec in the designer's type, a fixed-point
design made in `float`, `a1` and `a2` held in the design, a bell or shelf refused at two or four
sections). `svf<S, Ch, Sections>` is the filter whose design moves: its design holds each
section's `g`, `k` and mixes, made by a designer that works in the stage's own type (a `float`
design links no software double, and its latency and tails come from the words the stage holds,
not from `biquad_design`'s searches), and a design set between calls is ramped to, `g`, `k` and
the mixes moving linearly, with no maths library on the audio path. It is written from the
literature, not ported from the trial. Its design document is `docs/design/svf.md`, the detail
it is written from, over a numpy model (`docs/sketches/svf/model.py`, throwaway evidence) that
prints each number the document quotes; the document's section 15 lists what the maintainer chose
of it. It was audited on 2026-12-06 (`docs/audits/2026-12-06-svf-design.md`, 18 major findings;
the lead's checks are `docs/sketches/svf/audit_checks.py`, over the model as it was audited,
`model_as_audited.py`), the maintainer agreed to that record's ten choices the same day, and the
document is revised by them (`docs/audits/2026-12-06-svf-design-response.md` says what was done for
each finding). Its row in `PLAN.md` lists its four pull requests. The first is done: the stage in
`float` and `double` (`catenae/svf_design.h`, `catenae/svf.h`, the kernel
`catenae/detail/svf_kernel.h`, the designer `src/svf_design.cpp`), its requirements
(`requirements/svf_design.sdoc`, `requirements/svf.sdoc`), its battery in an image of its own,
`catenae_tests_svf`, an image that links the `float` designer held to no software double by the
link-stage gate (`bench/probe/svf_float_designer_probe.cpp`), its ratchet scenarios
(`bench/icount/svf_main.cpp`, and the designer's in `design_main.cpp`), the trial's `svf` removed
and PLAN.md section 13's question on a float filter's low-frequency gain answered with the
measured tables. The second is done too, pull request 59: fixed point (part of this work by the
maintainer's word), q31 and Q4.27 on a kernel of 64-bit states in `detail/svf_kernel.h`, its
sums exact in limbs of its own (`svf_sum`), its two states saturating at 180 full scales and its
joint at 64, and q15 on the same kernel over 32-bit states, 6 bits above full scale and 10 below
the sample, at 45 and 16, its sums exact in an int64; `make()` counting the sums of magnitudes it
accepts by and refusing mixes whose output sum it cannot hold, its exact tail the frames to a
1,024th of the sample's last bit and its residue a bound of the output from each of the kernel's
roundings; `a1` a quotient and a Newton step and a ramp frame's two steps from the frame
before's, and the ramp's words 10.7's law in integers; its battery is in
`tests/test_svf_fixed.cpp` and its scenarios in `svf_main.cpp`. The maintainer read what it
measured (`docs/design/svf.md` 10.9 and 10.10) on 2026-12-07 and answered it (section 15, P1 to
P6: the count and the two Newton steps kept, such mixes refused, q15 on 32-bit states, accepted
below a response's lowest corner with the bits it misses stated, CAT-SVF-030, and one pull request
for the three formats); 10.11 is what was built of P1 and P5, and the sketch it was measured on
is gone (commit 4bdf6f0 holds it). Reading 10.11's costs the same day, he kept the residue's
bound in q31 and Q4.27 too, where it is 0 at every design measured and costs `make()` 6.2 to 7.3
times its largest q31 call (P7). The third is done too, the harness and the pages under the one
name `filter_sweep` (`svf.md` 14.3): the probe set `svf`, the guide's low-pass from its table with a
design posted through a mailbox (`bench/probe/svf_probe.cpp`, `link_gate.SvfImageHasNoSoftwareDouble`,
its ceilings Bench run 47857373010's, `hexagon`'s with clang 22.1.8 Bench run 47960778983's); `examples/filter_sweep.cpp`, a control thread sweeping the
cutoff by posting designs through a mailbox while the audio thread ramps to each, its tables checked
against `make()` by `tests/test_svf_design.cpp`; the C ABI's section (`capi/filter_sweep.cpp`); the
executed notebook (`notebooks/filter_sweep.ipynb`: the ten responses against scipy's `freqz`, the
sweep with a ramp and without against a filter designed every frame, the low-frequency gain and
dead-band tables in `float`); and the guide's page, A filter that moves, after Leveling. The
fourth, a cutoff at signal rate, is CC's third part, below. The control input, and events, are
designed in `docs/design/control.md`: what the maintainer settled on 2026-12-08 (its S1 to S24),
the design written out over a throwaway sketch (`docs/sketches/control/`, a model, a skeleton over
the library's kernel and its counts on the four Cortex-M keys and Hexagon), and his answers of
2026-12-09 to the ten questions writing it out raised (its S25 to S34). By the last of them a
chain that holds the chain that makes its control is this work's last part, mandatory, designed
in a document of its own when the rest has landed. It was audited on 2026-12-09
(`docs/audits/2026-12-09-control-design.md`, 16 major findings; the lead's checks are
`docs/sketches/control/audit_checks.py`, over the sketch as it was audited, kept beside the
revised one as `model_as_audited.py`, `control_sketch_as_audited.h` and
`control_main_as_audited.cpp`). The maintainer made that record's seventeen choices the same day
(the document's S35 to S51, sixteen as recommended; S50, that `octaves_to_frequency` gives
exactly 1 at and above 0 octaves in `float` and `double`, is his own choice over the
recommendation), and the document and its sketch are revised by them
(`docs/audits/2026-12-09-control-design-response.md` says what was done for each finding).
Twelve smaller things the revision decided that no answer covered he went through the same day
and kept, the document's S52 to S63, and its section 9 has no question open. By his answers the
key and the MIDI queue each get a design document and a decision of their own. Much having
changed, he asked for a second audit before deciding, and it was made the same day
(`docs/audits/2026-12-09-control-design-second.md`, 7 major findings; the lead's checks are
`docs/sketches/control/audit2_checks.py` and `audit2/`, which keeps a reviewer's prototype of
the entries as a patch). It found S44's count stepping over a shelf's peaks, whose poles are not
at the control's corner, S60's figure for the deviation 7.00 % and not 0.13 %, and 3.2's second
refusal refusing the holders 3.10 carries. The maintainer made its eleven choices the same day
(the document's S64 to S74, ten as recommended; S74, that the controlled stage stays in `svf.h`
and that card's budget is raised, is his own choice over the recommendation), and the document
and its sketch are revised by them (`docs/audits/2026-12-09-control-design-second-response.md`
says what was done for each finding). By S69 the model then searched for a range the
fixed-point count accepts with a steady corner past a limit, and found one in q15, a morph
cascade of two sections, which the library's own `make()` and kernel confirm
(`build-control/promise_witness`); the count's largest miss over 252 designs is 5.43 %, past
the margin of 1/32 and under 1/16. So the margin was his to choose again, and he chose it the
same day with what S74 had left open and six smaller things the revision had decided (the
document's S75 to S82): the margin is 1/16 for every range wider than a point, and a header
comment's budget becomes 72 lines for every header, his own choice over the recommendation,
made in the work's third step. With no question open he decided the design the same day: it
is D61, *Controls and events*, numbered when it lands, and its work is the milestone CC, whose
row in `PLAN.md` lists the design's pull requests (the contract; the units' stages; `svf`'s
cutoff at signal rate, which is CS's fourth; the generators' amendment; then the key and the
MIDI queue by decisions of their own, and last the chain that holds the chain that makes its
control). By S24 D55 is accepted with it. The rows and sections D61 amends keep their words
until the pull request that changes the header each describes. Where CC stands to C9's freeze
he has not yet said. Its first part is written: the contract. `catenae/unit.h` (the four units)
and `control_port<Format, Unit>` in `port.h`, the fourth signal kind, joining a plain mono
interleaved port of its format in either direction; a stage's `controls`
(`control_list<...>`), its `run` that takes each control after `out` and its `run_held`, and no
`run` of four arguments (`stage_traits.h`); the chain's entries, `process(..., out,
control<Stage, Unit>(values)...)` in any order, eight refusals each printing alone,
`check::control_length` (code 10) at the boundary and `buffers_overlap` at audit, the rule of
where a control may enter, `latency_before<T>()`, a flush run held (`chain.h`); `named` and
`steady` carrying a control, and `parallel`, `planar_section`, `oversample`, `agc`'s weighting,
`feeding` and `fed_by` refusing one. Its battery is `catenae_tests_control`
(`tests/test_control*.cpp`, the fixtures `tests/fixtures/catenae_fixtures/controlled.h`, the
harness's five control checks and its event check, each failing its broken fixture), with 28
compile-fail cases (`tests/compile_fail/control_*`, `joint_control_*`, over `cf_control.h`); its
requirements are `requirements/unit.sdoc` and `control.sdoc` with rows in thirteen others; its
page is `docs/contracts/control.md`, the event an assumption (AOU-017); the ratchet's rows are
`bench/icount/control_main.cpp`'s five, their baselines Bench run 48463408036's.
Its second part is written too: the units' stages. `q7_24` is a named format (`sample_format.h`),
a control of octaves; `octaves_to_frequency<S>` (`catenae/octaves_to_frequency.h`) takes octaves
below Nyquist to a frequency in `float`, `double` and `q7_24`, the last in q31 by the log
domain's `exp2_q31` (`detail/log_domain.h`), `float` by the log domain's quotient and no `exp2f`,
`double` by a quotient of degree 10 in `catenae/detail/control_tables.h`; `offset<S, Ch>`
(`catenae/offset.h`) adds its design's value, saturating in fixed point; and `gain` and `convert`
take `q7_24`. The tables are committed rows, `tools/tablegen/control_rows.h`, written by
`tools/reference/make_control_tables.py` in the notebooks' pinned environment (CI's `--check`)
and carried by `tools/tablegen/control_tables.cpp` into the header. Its battery is an image of its
own, `catenae_tests_units`; its requirements are `octaves_to_frequency.sdoc`, `offset.sdoc` and
`control_tables.sdoc`, with rows in `sample_format.sdoc`, `log_domain.sdoc`, `gain.sdoc` and
`convert.sdoc`; the probe set `octaves` with `link_gate.OctavesImageHasNoSoftwareDouble`, and
the ratchet's rows `octaves_f32`, `octaves_q7_24` and `offset_q7_24`
(`bench/icount/octaves_main.cpp`), their baselines and the probe's ceilings Bench run
48581606621's.
Its third part is written too: `svf`'s cutoff at signal rate, CS's fourth.
`svf<S, Ch, Sections, svf_control::frequency>` (`svf.h`) takes a control of `unit::frequency`, a
fraction of Nyquist, in every format `svf` has; `g` is the fit of the control every frame,
`c R(c^2) / ((1 - c)(1 + c))` over the tangent's quotients in `detail/control_tables.h` (its rows
in `control_rows.h`; the fit kept over `tan`, which costs more on every key, Bench run
48633116468), `k`, the mixes and a shelf's factor ramping as the designed filter's do; a control is
clamped to the range and one not a number taken as its lowest end. Its design,
`svf_controlled_design<S, Sections>` (`catenae/svf_controlled_design.h`, the designer in
`src/svf_design.cpp`), holds an `svf_design`, the range (`svf_control_range`, cycles per sample), the
rest corner and a shelf's factor, by `make(spec, range)` or `from_table()`; in fixed point `make()`
counts the sums over the range (its ends, two points to the octave, the fractions to 24ths and a
64th of an octave either side) and refuses a range wider than a word whose largest sum raised by
1/16 passes a limit, and its numbers are the largest over stated points, what lies between them a
Limit. Its battery is an image of its own, `catenae_tests_svf_control`; its requirements
`svf_controlled_design.sdoc` and rows in `svf.sdoc`, `control_tables.sdoc` and `c_abi.sdoc`. A
header comment's budget is 72 lines. The C ABI has a seventh kind of row, a chain whose stage takes
a control, each control's values and count after `written` (status 10, `CATENAE_C_CONTROL_LENGTH`),
and its section `capi/lfo_sweep.cpp`; `examples/lfo_sweep.h` and `.cpp` are an LFO's chain making a
frequency and the filter swept by it, with its notebook (`notebooks/lfo_sweep.ipynb`) and the
guide's page, A filter an LFO sweeps, after A filter that moves. The probe set `svf_control`, with
`link_gate.SvfControlImageHasNoSoftwareDouble`, and the ratchet's six ranged `make()` rows
(`callmax_design_svf_ranged*`, `design_main.cpp`) are Bench run 48650692988's, and its 33 rows of
the controlled filter (`svf_ctl_*` and `svf_long_ramp_*`, `bench/icount/svf_control_main.cpp`)
Bench run 48659255941's: in `float` a frame costs the same wherever the control is, 78.9
instructions on the M4F at one channel against the designed filter's 101.3 inside a ramp.
Its fourth step, the generators' amendment and an oscillator with frequency modulation and sync,
is D62, decided on 2026-12-10 and numbered when it lands: `docs/design/oscillator.md`, written by
the maintainer's answers that day (its O1 to O17, among them a part for fixed point and one for
phase modulation), over a numpy model and a C++ skeleton counted on the five keys
(`docs/sketches/oscillator/`, throwaway evidence). It was audited the same day
(`docs/audits/2026-12-10-oscillator-design.md`, 49 findings, 5 major; the lead's checks are
`docs/sketches/oscillator/audit_checks.py` and `audit/`, over the sketch as audited, kept as
`as_audited/`); the maintainer took that record's eleven choices as recommended (its Q1 to Q11),
the design and its sketch are revised by them (`docs/audits/2026-12-10-oscillator-design-response.md`),
and the maintainer's answers to the revision (its O18 to O27) decided it: the fixed-point milestone covers
every generator, and the later parts go fixed point, phase modulation, a pulse's width, a second
kernel. Its pull requests are the design's section 9, the amendment first. A synced pair is the
*sync source* and the *synced oscillator*; the literature's older words for them are used
nowhere. Its first part is written: the amendment. A generator may declare `controls`, a list of
control ports, and then has `generate` with their views after `out` and `generate_held`, and no
`generate` of two arguments, the traits refusing each of five mistakes with its own message
(`generator_traits.h`); `emit` and `inject` take their `run` from a base chosen by that list
(`detail::emit_forms`, `detail::inject_forms`), so with no control each is the type it was, and
with controls each declares them as its own, `inject` giving each block its part. The stage traits
now refuse a stage that declares an empty list and no `run` (the audit's note 29). Its battery is
`tests/test_generator_controls.cpp` in `catenae_tests_control`, over the fixtures `leveled`,
`counted` and `sloped` (`tests/fixtures/catenae_fixtures/controlled.h`), with eight compile-fail
cases (`generator_control*`, `generator_controls_*`, `control_empty_list_without_run`, over
`cf_generator_control.h`); its requirements are CAT-GENERATOR-004 to 006, CAT-EMIT-004 and
CAT-INJECT-004, and the generator contract page has the held form's own section.
Its second part is written: `oscillator` and `phasor` in `float` and `double`
(`catenae/oscillator.h`, `catenae/phasor.h`, the kernel `catenae/detail/oscillator_kernel.h`): the
shapes over a 32-bit phase, each edge the two-point polynomial at its fraction of a frame, a turn
of the increment a sixth on its sample, the free sine `tone` bit for bit, a frequency control
c times 2^31 toward zero, sync where the source's word rises through 0 the short way, and a
controlled type's rest made in a constant expression. Its battery is an image of its own,
`catenae_tests_oscillator`: every sample against the shape's path through the triangle in long
double (`tests/oscillator_support.h`), its pins (`tests/support/oscillator_fingerprints.h`, the
"[ pin oscillator ]" lines, the same under GCC 13 and Clang 18), the phasor's battery, and the
limits measured on the output (`tests/test_oscillator_limits.cpp`: the droop, a saw's lines,
a synced sine's closed form, the chain at twice the rate into `down2` and `iir_down2`, following a
phasor); its requirements are `requirements/oscillator.sdoc` and `phasor.sdoc`, with three
compile-fail cases. The probe set `oscillator` holds a voice of constant designs to no software
double (`link_gate.OscillatorImageHasNoSoftwareDouble`), and a fixture shows a design made at run
time links it where double is software (`link_gate.AnOscillatorRetunedAtRunTimeLinksSoftwareDouble`);
the ratchet's 25 rows are `bench/icount/oscillator_main.cpp`'s, their baselines and the probe's
ceilings Bench run 48702973388's.
Its third part is written: the pages. `examples/voice.h` holds the example's chains as constants (a carrier
under a frequency control and the modulator's chain that makes it, a sync source and its synced oscillator,
and the saw at twice the rate into `down2` and `iir_down2`), `examples/voice.cpp` runs them in callbacks of 64
frames; the C ABI has their section (`capi/voice.cpp`, seven rows, the voice and the synced oscillator of the
seventh kind, each made from numbers too); the notebook (`notebooks/voice.ipynb`) measures each shape's lines
on the shipping stage, equal to the design's tables of 4.5 and 7.1 to 0.05 dB, draws the spectra of section 7
and the cost of a frame by its edges from the ratchet's record; and the guide's page, A voice, after A filter an
LFO sweeps, says what an edge costs and where each shape passes `tone`.
The guide's page on writing a controlled stage, which the design promised once `svf`'s cutoff existed, is written
too: `examples/amplifier.h`, a reader's own amplifier whose level is a control of `unit::level`, with its battery
(`examples/amplifier_battery.cpp`, in the main image: the generic tests driven with a signal, the three control checks,
a steady control against `gain` bit for bit, and the card's), `examples/tremolo.h` and
`examples/writing_a_controlled_stage.cpp`, the C ABI's section, its notebook and the page, after Writing a stage.
The key, a second audio signal a stage reads and does not output (a ducker's voice, a gate's
kick), is designed in `docs/design/key.md`: the maintainer's K1 to K30 of 2026-12-11, over a
throwaway sketch (`docs/sketches/key/`: a patch over the library, the keyed dynamics over its
kernel, and their counts on four cores). It was audited the same day
(`docs/audits/2026-12-11-key-design.md`, 6 major findings among 60; the lead's checks are
`docs/sketches/key/audit/`), he took the record's seven choices as recommended (K31 to K37), and
the design and its sketch are revised by them (`docs/audits/2026-12-11-key-design-response.md`).
He decided it the same day: it is D65, *A key*, numbered when it lands (D63 is CA's, on its own
branch), its four pull requests in CC's row, the detector first.
Its first part is written: the detector. `catenae/detect.h` holds `detect::input<>`, the input
itself, and `detect::input<F>`, a copy of it that a stage F has filtered; `compressor` and
`expander` take a `Detect` and a `Chunk` (`compressor<S, Ch, Detect, Chunk>`), the default the stage
they were, a filter held by value and run a chunk at a time over the input in `float`, `double`
and Q4.27 and in place over a Q4.27 copy in q15 and q31, the audio never passing through it, and
`holds_view` and `is_chain` following it; `agc`'s third argument takes the same form, a second type
with the same bits. Its battery is an image of its own, `catenae_tests_detect` (the de-esser among
its limits), with eleven compile-fail cases (`detect_*`, `control_in_detect_filter`); its
requirements `requirements/detect.sdoc` and rows in the three stages'; the ratchet's de-esser
(`deesser_f32`, `deesser_q31`) runs `examples/dynamics_tables.h`'s tables.
Its second part is written too: the key's port. A stage declares `key_port`, a `port<S, K>`
interleaved in its input's storage, and the traits fold it first into the list they publish as
`control_at<Stage, keyed<port<S, K>>>` (`port.h`); `has_key` says whether a stage takes one and
`has_controls` whether it takes a control besides, and its `run` takes the key after `out` and
before the controls. The chain takes `key<Stage>(values)` among the controls, its refusals asked
after the controls' and printed in a key's words, its length checked at the boundary
(`check::key_length`, code 11), handed on a chunk at a time and through `steady`; a flush runs a
keyed stage held, its key silent. `parallel`, `planar_section`, `agc`'s weighting, `feeding`,
`fed_by`, a detector's filter and a generator refuse one. Its battery is `tests/test_key.cpp` in
`catenae_tests_control`, over `tests/fixtures/catenae_fixtures/keyed.h`, with 26 compile-fail cases
(`key_*`, over `cf_key.h`); its requirements are CAT-CONTROL-012 to 016 and CAT-PORT-005, and
`docs/contracts/control.md` has its section.
Its third part is written too: the keyed stages. `compressor`, `expander` and `agc` take
`detect::key<K>` and `detect::key<K, F>` in every format each has: the stage declares `key_port`,
`port<S, K>`, its level the key's or a filter's copy of it, and given its input as its key it is
the stage it was, bit for bit; held, in a flush, its key is silence, a filter fed zeros (from a
chunk of the stage's own in the workspace where the filter does not run in place); a keyed
leveler's design is `agc_design<S, K>`; and the expander copies its input open and at rest (K34).
Its battery is `tests/test_keyed_dynamics.cpp` in `catenae_tests_detect`, over
`tests/detect_support.h`, which `test_detect.cpp` shares, with four compile-fail cases
(`detect_key_*`, `agc_key_*`); its requirements CAT-DETECT-007 and 008, CAT-COMPRESSOR-013 to 016,
CAT-EXPANDER-013 to 016 and CAT-AGC-068 to 070; the ratchet's rows the keyed compressor, expander
and leveler in `float` and q31, the compressor in q15, the unkeyed `expander_q31` and the strip
with its compressor keyed (`dynamics_main.cpp`, `agc_main.cpp`), their baselines Bench run
49009343411's.
Its fourth part is written too: the harness and the pages. `examples/ducking.h` and `.cpp`, a
voice-over: the voice, its rumble cut, de-essed (`detect::input<biquad<float, 1>>`) and held under
a ceiling 48 frames ahead, is the mono key of a compressor on the stereo music, which a
`delay<float, 2, 48>` aligns with it (`latency_before<T>()` says so; the design spoke of a
high-pass, whose delay is a fraction of a frame), the duck's design a table that `test_detect.cpp`
checks against `from_spec()`; `examples/leveling.h`'s programme leveler in the `detect` form (K37).
The C ABI has an eighth kind of row, `Y`, a chain whose stage takes a key, its values and their
count after `written` and then each control (status 11, `CATENAE_C_KEY_LENGTH`), and its section
`capi/ducking.cpp`; the notebook `notebooks/ducking.ipynb` draws the duck against the voice and the
de-esser with its filter and without; the guide's page, A key, follows A filter an LFO sweeps
(K29), and the Leveling page says the `detect` form. The probe set `key` with
`link_gate.KeyImageHasNoSoftwareDouble`, its ceilings Bench run 49667298123's.
The MIDI queue, which carries Universal MIDI Packets from a UART or any other source to the
thread that runs a chain, each applied at an exact frame, is designed in `docs/design/midi.md`:
the maintainer's M1 to M21 of 2026-12-16, over a throwaway sketch (`docs/sketches/midi/`: the
queue, the frame clock, the parser, the translation into the MIDI 2.0 protocol and the helper
`play`, their checks, a mutation runner, the counts on four cores and a UART's receive interrupt
under QEMU). It was audited the same day (`docs/audits/2026-12-16-midi-design.md`, 12 major
findings among 50; the lead's checks are `docs/sketches/midi/audit/`, over the sketch as audited),
he took the record's eight choices as recommended (M22 to M29), and the design and its sketch are
revised by them (`docs/audits/2026-12-16-midi-design-response.md`). He decided it the same day:
it is D69, *The MIDI queue*, numbered when it lands (D66 to D68 are main's),
its four pull requests in CC's row after the key's, the queue first.
Its first part is written: the queue. `queue<T, Capacity>` (`catenae/queue.h`) carries every item,
in order, from one thread to one other, a push into a full queue dropping its item and counting it;
it is a configuration, empty, and a state, a ring and three 32-bit words empty when all zero, its
item trivially copyable and trivially default constructible and holding no view, its capacity a
power of two at most 2^31. Its contract page is `docs/contracts/queue.md` (`PLAN.md` 6.5), its
requirements `requirements/queue.sdoc` (CAT-QUEUE-003 its memory orders, Lamport's argument); its
battery an image of its own, `catenae_tests_midi` (`tests/test_queue.cpp`, a million items between
two threads, each weakened order caught by the thread sanitizer), with the timer interrupt's
bare-metal test pushing into one too and four compile-fail cases (`queue_*`); its ratchet row
`queue_push_take` (`bench/icount/queue_main.cpp`).
Its second part is written too: the frame clock, the parser and the translation, each compiled in
`catenae`. `frame_clock` (`catenae/frame_clock.h`, `src/frame_clock.cpp`) stamps a counter's
reading with the frame it falls in, exactly over the counter's range by a ratio of ticks to frames
in integers, the fraction by a multiply and no division; the audio side alone publishes each
buffer (`begin`, `end`) through two slots and a count, and any number of producers read them by
release and acquire, again where the count moved (CAT-FRAME-CLOCK-004). `byte_parser` turns MIDI
1.0's bytes into packets of types 1 to 3 by MIDI 1.0's rules, and `translator` the channel voice
messages into the MIDI 2.0 protocol's by M2-104-UM's D.3 (`catenae/midi.h`, `src/midi.cpp`: `parse`
and `translate` compiled, `feed` the header's over them; the group refused above 15 with
`invalid_argument`). The clock has its section of `docs/contracts/queue.md`; the requirements are
`frame_clock.sdoc` and `midi.sdoc`, AOU-021 and 022 new; the battery is `tests/test_frame_clock.cpp`
(every frame's edge over 2^32 ticks at six ratios, a torn read read again under two threads) and
`tests/test_midi.cpp` in `catenae_tests_midi`; on the Cortex-M legs two images of their own,
`catenae_midi_uart` and `catenae_midi_uart_small` (`tests/bare_metal/uart.cpp`), take a stream of 380
bytes through the board's UART under QEMU, its receive interrupt parsing, translating, stamping
and pushing, the main loop draining a buffer at a time without the helper; and the ratchet's five
producer rows are `bench/icount/midi_main.cpp`'s (`midi_isr_f32`, `midi_isr_two_f32`,
`midi_translate`, `midi_stamp`, `midi_stamp_behind`).
**CL**, storage the caller supplies (D67, decided on 2026-12-16), answers T5: a *backing*, storage the
caller supplies for one state, which the state views, bound at the chain's reset by
`backing<Stage>(values)`, and its first user `delay_line<S, Ch, Read>`, a delay whose time and
longest time are numbers of its design, its read truncated, linear or Hermite, a change of time a
crossfade of two reads. Its design is `docs/design/caller_storage.md` (the maintainer's M1 to
M25), over a throwaway sketch (`docs/sketches/caller_storage/`: the stage, a patch of the contract
through the library's chain, and their counts on five keys); it was audited the same day
(`docs/audits/2026-12-16-caller-storage-design.md`, 10 major findings among 63; the lead's
checks are `docs/sketches/caller_storage/audit/`), the maintainer took the record's nine choices
as recommended (M17 to M25), and the design and its sketch are revised by them
(`docs/audits/2026-12-16-caller-storage-design-response.md`). Its four pull requests are in CL's
row, the contract first.
Its first part is written: the contract. A stage declares `backing_value`, `backing_size()` and
`reset(state&, span<backing_value>)`, and neither `reset(state&)` nor `rests_at_zero`; the traits
publish `backings` (`backing_list<backing_at<Stage, Value>...>`), `has_backing` and
`owns_backing` (`stage_traits.h`), and `stage_traits<T>::reset` refuses such a stage. A chain that
holds one is reset only with each, `reset(state, backing<Stage>(values)...)` in any order, nine
refusals each printing alone, its length checked at the boundary (`check::backing_length`, code
12); at the audit level its state records each backing's size and place, every call and flush
checks the sizes against the designs (`check::backing_changed`, code 73), and the reset and the
entries refuse a backing over another, the state or a call's buffers (`check::buffers_overlap`)
(`chain.h`). `named`, `steady` and `parallel` carry one, each with `backing_sizes()` and a
trusted `reset_backings`; `planar_section`, `oversample`, `agc`'s weighting, a detector's filter,
`feeding`, `fed_by` and a generator refuse one. The generic harness's driver gives each backing
the test's byte, and is no longer copied. Its battery is `tests/test_backing.cpp` in
`catenae_tests_control`, over `tests/fixtures/catenae_fixtures/backed.h` (a delay of whole
frames, and its twin whose reset leaves its line as it was), with 25 compile-fail cases
(`backing_*`, `generator_backing`, over `cf_backing.h`); its requirements are CAT-STAGE-025 and
026 and CAT-CHAIN-025 to 031, and the stage and chain contract pages have their sections.
Its second part is written too: `delay_line<S, Ch, Read>` in `float` and `double`
(`catenae/delay_line.h`), its design `delay_line_design<S, Read>` made in the stage's own type
from a `delay_line_spec<S>` in frames, constant or at run time; its reads truncated, linear or
Hermite (Keys' cubic at a = -1/2), each a fixed filter of 1, 2 or 4 weights, and a change of time
a linear fade, a third read against the held blend, a fourth design waiting for the third fade's
frame. Its battery is an image of its own, `catenae_tests_delay_line` (`tests/test_delay_line.cpp`
and `test_delay_line_limits.cpp`, over `tests/delay_line_support.h`: a model in long double over
the whole input and no ring, Keys' kernel factored so that it holds where long double is double);
its requirements `requirements/delay_line.sdoc`, CAT-DELAY-LINE-001 to 023, its limits 014 to 023;
the ratchet's eight rows `bench/icount/delay_line_main.cpp`'s, the probe set `delay_line` with
`link_gate.DelayLineImageHasNoSoftwareDouble`, their baselines and ceilings to be copied from the
first Bench run that measures them. US 5,781,461, the prior art the design's section 11 named,
ended in 2016 at the latest (the design's 2.2).
Its third part is written too: the pages. `examples/slapback.h` and `.cpp`, a slapback in a dry
and wet pair (a `mix` to four channels, `parallel` by the caller of the dry `gain` and the delay,
a `mix` to two) whose design a host makes in milliseconds at a rate it learns at run time, its
line two seconds at that rate, sized from `backing_sizes()` and bound at the reset. The C ABI has
a ninth kind of row, `B`, a chain that holds a backing, its `_init` taking each backing's values
and their count after the state (status 12, `CATENAE_C_BACKING_LENGTH`) and `_backing_sizes`
writing each size, and its section `capi/slapback.cpp`, the slapback and the delay alone in each
read made from frames (CAT-CAPI-009); the bridge's `reset` takes the caller's own array for a
backing. The notebook `notebooks/slapback.ipynb` measures the reads' responses and the fade's comb
on the stage; the guide's page, A line the caller owns, follows Ducking and de-essing.
Its fourth part is written too: fixed point, by the design's section 5 and the maintainer's choices
of 2026-12-17 (M26 to M29). In q15, q31 and Q4.27 a spec's `fraction` is a `std::uint32_t`
counting 2^-32 frames and the designer works in integers alone; the weights are Q1.30, the largest
adjusted so they sum to 1 exactly; a read's products are summed exactly in an `int64`, faded there
with the gain `floor(k 2^32 / L)`, carried by quotient and remainder, and rounded once, half up,
and saturated. Its battery is `tests/test_delay_line_fixed.cpp` in `catenae_tests_delay_line`, bit
for bit against a model written again from the requirements, its floors against `double` 0.5001,
6 and 1 of the last bit (CAT-DELAY-LINE-024 to 028); the model the choices were measured on is
`docs/sketches/delay_line_fixed/model.py`, throwaway evidence. Its ratchet rows are
`delay_line_hermite_*_q31`, `_q15` and `callmax_design_delay_line_q31`.
**CD**, a feedback delay (D68, decided on 2026-12-16), follows CL: `feedback_delay<S, Ch, Read,
Loop, Chunk, Control>`, a delay whose line is a backing, whose repeats return through a stage the
caller names (its default `dc_blocker`), and whose read point glides to a new time, so the pitch
bends as a tape loop's does; its time at signal rate a control of a fifth unit, `unit::frames`
(Q23.8, `q23_8`, in fixed point). *Echo* is the example's word: the tape-loop echo built from it.
Its design is `docs/design/feedback_delay.md` (the maintainer's E1 to E24), over a throwaway
sketch (`docs/sketches/echo/`: the stage, its measurements and its counts on five keys); it was
audited the same day (`docs/audits/2026-12-16-echo-design.md`, 9 major findings among 43; the
lead's program is `docs/sketches/echo/audit/`), the maintainer made the record's seven choices
(E17 to E23, six as recommended, E21 the maintainer's own), the design and its sketch are revised
by them (`docs/audits/2026-12-16-echo-design-response.md`), and E24 named the stage. Its three
pull requests are in CD's row, the stage in `float` and `double` first, with which `trial/` goes.
**CX**, adaptive cancellation (D70, accepted 2026-12-10, numbered when it lands; it was proposed
as D60 and its milestone as CC, and then as D62, as D65, as D66 and as D67, and each went first to other work, and
D68 and D69 are taken or claimed by others), carries
MuTap's echo and feedback cancellers at `c6ce7a7`, redesigned so they compose as stages:
`canceller<S, Refs, Mics, Block, Partitions, Core, Prewhitening, Guard, ShadowPartitions>`, a
partitioned-block frequency-domain adaptive filter with its update rule, prewhitening and howl
guard as policies; `residual_suppressor` behind it on the echo side; `feedback_loop<Canceller, Forward, MaxDelay,
Aux>`, which closes a loudspeaker-to-microphone loop around a canceller and a forward chain; and
`howl_detector` and `frequency_shifter`. Its design is `docs/design/cancellers.md`, over the
sketch `docs/sketches/cancellers/` (MuTap's oracle), audited on 2026-12-08
(`docs/audits/2026-12-08-cancellers-design.md`, 58 findings, 25 major, with the response); the
maintainer's choices, C1 to C18, the audit's fourteen and O1 to O9, are its sections 2 and 14.
It is based on D61: the guard's commands are D61's events, and the loop refuses a `Forward` with
a control. Its work lands on the branch `AEC` (the maintainer's choice of 2026-12-10), cut that
day with `main` at `c4051a0`, D61's pull request, 79, and the design: CX's pull requests are
opened into `AEC`, `main` is merged into it as `main` moves, and it reaches `main` in a pull
request of its own. Its row in `PLAN.md` lists its ten pull requests. Its first is written:
`canceller<S, Refs, Mics, Block, Partitions>` with the Kalman core, open loop, in `float` and
`double` (`catenae/canceller.h`, `catenae/canceller_design.h`, the kernel
`catenae/detail/canceller_kernel.h`, `src/canceller.cpp`, the designer `src/canceller_design.cpp`,
which works in the stage's type), MuTap's arithmetic expression for expression with its spectra in
MuTap's convention, so that MuTap's `fd_kalman` line is matched bit for bit and two lines of its own
(the narrowband guard tripped, the decay prior on) are pinned from MuTap's classes
(`docs/sketches/cancellers/oracle/scenes.sh`); the latch and the rescues read the canceller's own
explained ratio, and on G.168's path change without the suppressor fire once and hold its clauses,
so the stop on C6 was not reached; `path()` is checked at the boundary under a code of its own,
`check::path_out_of_range`. Its requirements are `requirements/canceller.sdoc` and
`canceller_design.sdoc`, its battery an image of its own, `catenae_tests_canceller`, over the
open-loop harness carried from MuTap (`tests/support/cancellers/`, MuTap's rooms in
`tests/fixtures/rooms/` and their generator `tools/fixtures/make_rooms.py`), its long checks under
QEMU on the M55's legs alone and G.168's rows on the hosted legs, and the link gate holds its
`float` designer and stage (`bench/probe/canceller_probe.cpp`); its ratchet and ceilings are 12.9's.
Its second is written too: the NLMS core in the same stage, `canceller<S, Refs, Mics, Block,
Partitions, nlms>`, its spec a specialization of its own (`canceller_spec<S, Refs, Mics, nlms>`,
MuTap's `partitioned_fdaf` defaults, its two smoothings given at a calibration hop and rescaled to
the block), its update, the IPC corrected for chance over `Refs * Partitions` cells and its two
gates (the freeze threshold and the transient gate) carried from MuTap's `fdaf.h` expression for
expression, so that MuTap's `fdaf` line is matched bit for bit and one line of its own (unconstrained,
its powers smoothed) is pinned from MuTap's classes; MuTap's NLMS tests and its claims 3 to 5, 18 to
20, 28, 29 and 44 to 46 are measured in `tests/test_canceller_nlms.cpp` (CAT-CANCELLER-019 to 027,
CAT-CANCELLER-DESIGN-008 and 009), with the open-loop helpers the two cores share in
`tests/support/cancellers/battery.h`; the probe runs both cores. The latch and the rescues are the
Kalman core's alone, and the NLMS spec has none of their fields. The design's 12.2 says where it
differs from the design.
Its third is written too: prewhitening and the closed loop. `canceller<S, Refs, Mics, Block,
Partitions, Core, Prewhitening>` runs either core behind `lpc_prewhitening`, `speech_prewhitening`
(with a pitch tap) or `warped_prewhitening`, MuTap's `pem_afc`: it cancels on the raw pair, fits
each microphone's model to its residual's window each block it adapts, and adapts on the pair
whitened by it, each microphone's prewhitened ring its own; a rescue is refused with prewhitening.
The prewhitening's spec is in hertz and seconds (`prewhitening_spec<Policy>`), and
`canceller_spec<...>::feedback(rate, block)` is MuTap's `pem_afc_preset`, the core at its defaults
per block. The kernel (`detail/prewhitening_kernel.h`, compiled in `src/prewhitening.cpp`) is
MuTap's `lpc.h`; MuTap's `pem_afc` line is matched and three lines of its own pinned from MuTap's
classes. The closed-loop harness is `tests/support/cancellers/closed_loop.h`, `loop_battery.h` and
`loudspeaker_band.h`, around a bare canceller as MuTap's tests drive `pem_afc`. Each claim's
source builds twice: its canary, one seed set, in `catenae_tests_canceller`, and its medians over
five sets in the claims images `catenae_tests_feedback_claims` and `catenae_tests_echo_claims`,
built only under `-DCATENAE_BUILD_CLAIMS=ON` (label `claims`, each test named `claims.` before the
canary's name), which `ci.yml`'s claims job runs in the nightly and in a run on demand whose
`claims` input is set. Its requirements are CAT-CANCELLER-028 to 045, CAT-CANCELLER-DESIGN-010 to
014 and `requirements/prewhitening_kernel.sdoc`; MuTap's comments quote numbers from another host,
its code at `c6ce7a7` giving here what the battery prints, and the tests quote both. The design's
12.3 says which of MuTap's rows are not tests and where it differs from the design.
Its fourth is written too: `feedback_loop<Canceller, Forward, MaxDelay, Aux>` (`catenae/feedback_loop.h`),
a canceller and a forward chain closed around a loudspeaker path, frame-synchronous through a FIFO
of B - 1 frames, its references the feeds of B + d frames ago, the loop period written into the
canceller's design, refusing a `Forward` with a control; and the howl guard,
`howl_guard<S, Mics, Detector>` (`catenae/howl_guard.h`), MuTap's guard held in the canceller's
design and run in its block, its gains through catenae's log2 and exp2, the canceller's shadow
ratio, readings, bus gain and events (`clear`, `begin_soundcheck`, `end_soundcheck`) with it. By the
maintainer's choices of 2026-12-11 (the design's R, S and T) the detector is a template parameter, MuTap's
carried into the battery alone (`tests/support/cancellers/howl_detector.h`) until 12.5's, a
guarded canceller is exempt from a configuration's 512 bytes (`is_chain`), and the image's 24
longest checks, past the M55's time or heap, run on the hosts and as claims alone, the M55 96
of its 123 tests. A claim's CTest limit is 900 s, as is every test's under a sanitizer (from 12.7,
where one of the plate's rows passed 300 s under TSan), the other images' 300. Its battery is an image
of its own, `catenae_tests_feedback`, with the battery's plate written from Dattorro's paper
(`tests/support/cancellers/dattorro_plate.h`) and MuTap's guard rows carried
(`guard_loop.h`, `guard_runs.h`, `howl_materials.h`, `howl_runs.h`, `reverb_rig.h`), each claim's
canary there and its medians in `catenae_tests_feedback_claims`; its requirements are
`requirements/feedback_loop.sdoc` and `howl_guard.sdoc`, CAT-CANCELLER-046 to 050 and
CAT-CANCELLER-DESIGN-015 and 016. The design's 12.4 classes MuTap's rows and says where it differs.
Its fifth is written too: `howl_detector<S, Ch, Bands, Hop, Slots>` (`catenae/howl_detector.h`,
`src/howl_detector.cpp`), MuTap's detector as an analyzer, its resonators computed at reset with no
maths library and its thresholds compared as ratios, the guard's default detector, the guard's preset
`howl_guard_spec::feedback(rate, hop)`; and `frequency_shifter<S, Ch>` (`catenae/frequency_shifter.h`),
MuTap's structure over a Hilbert pair the table generator designs (`hilbert_pair_design` in
`iir_tables.h`, a half-band rotated by a quarter of the rate after Regalia, Mitra and Vaidyanathan).
Their batteries are in `catenae_tests_feedback`, the detector's beside MuTap's, which stays in the
battery as its oracle, every figure of the guard's the same on either; the rows that waited for the
shifter, the held note's (`tests/test_canceller_decorrelation.cpp`) and the two microphones' run
there, each claim's canary there and its medians in `catenae_tests_feedback_claims`. Its requirements
are `requirements/howl_detector.sdoc` and `frequency_shifter.sdoc`, CAT-IIR-TABLES-004,
CAT-HOWL-GUARD-017 and CAT-FEEDBACK-LOOP-014 to 017. The design's 12.5 classes MuTap's rows and says
where it differs.
Its sixth is written too: several feeds. Over several references each reference's novelty discount
is its own and the narrowband guard reads their power summed bin by bin, holding every reference
(`canceller.h`, `src/canceller.cpp`), the rules chosen open loop on the echo preset by the sketch
`docs/sketches/cancellers/feeds/` (its `run.sh`); the transient gate reads the error alone. Their
battery is `tests/test_canceller_references.cpp` in `catenae_tests_canceller` (CAT-CANCELLER-051 to
055). The design's 7.7 is measured by `tests/test_feedback_feeds.cpp` over
`tests/support/cancellers/feeds_loop.h`, each core's material a canary in `catenae_tests_feedback`
and a claim in `catenae_tests_feedback_claims` (CAT-FEEDBACK-LOOP-018 to 021): one feed against two
shifted alike and two apart, each stable gain with the canceller adapting and held at 0. It reached
the design's stop on several feeds, the feeds apart below one feed's stable gain on music and the held
note; the maintainer chose the design's U the same day, as recommended: the diagonal form stands, 12.7
goes on, and a joint update across the references is designed within CX before 12.8, the echo side's
stereo far end following its measurement. The design's 12.6 gives the figures. The joint update is
designed in `docs/design/joint_update.md` (the maintainer's J1 to J8 of 2026-12-16, over a throwaway
sketch, `docs/sketches/cancellers/joint/`: a patch over the library, its drivers and their counts on
the M55 and the M4F). It was audited the same day (`docs/audits/2026-12-16-joint-update-design.md`,
12 major findings among 49; the lead's checks are `docs/sketches/cancellers/joint/audit/`), he took
the record's seven choices as recommended (J9 to J15), and the design and its sketch are revised by
them (`docs/audits/2026-12-16-joint-update-design-response.md`). He decided it the same day: a core
of its own, `coupled_kalman`, Kalman's covariance coupled between two references in each bin and
partition, its covariance clamped to its bound and its innovation's power held to its floor on the
audio path, a guard and three references refused, built in 12.6's second part, which amends D70; the
NLMS core's counterpart designed and not built (J8); and O6, the echo side's stereo far end,
decided in 12.8 over it. Malik and Enzner's letter, the form's origin, could not be reached, and by
his J16 of the same day the form stands on Zhu et al.'s account, which writes it out. 12.6's second
part is written: `coupled_kalman` (`canceller_design.h`, its spec and numbers `kalman`'s by a trait;
`canceller.h` and `src/canceller.cpp`), each microphone's partitions' covariances in the state's
`cross`, where the NLMS core holds its cross-spectra and a Kalman state one value (his J17: a base of
the state chosen by the core, J15's, would not be standard-layout), the covariance's terms formed
after each reference's own in the Kalman core's order, so one reference and a silent reference are
`kalman` bit for bit. Its battery is `tests/test_canceller_coupled.cpp` in `catenae_tests_canceller`
(its pins the "[ pin canceller ] coupled_kalman" lines; the stereo far end, two far ends and the alike
scenes on the hosts alone, the stereo far end taking 275 s on the M55), two compile-fail cases
(`canceller_coupled_three_references`, `canceller_guard_coupled`), and 7.7's rows over it in
`test_feedback_feeds.cpp`; its requirements are CAT-CANCELLER-060 to 066, CAT-CANCELLER-DESIGN-017 and
CAT-FEEDBACK-LOOP-022, and the link gate's probe runs it at two references.
Its seventh is written too: `residual_suppressor<S, Refs, Mics, Hop, AnalysisBlocks>`
(`catenae/residual_suppressor.h`, `catenae/residual_suppressor_design.h`, the kernel
`catenae/detail/suppressor_kernel.h`, `src/residual_suppressor.cpp`, the designer
`src/residual_suppressor_design.cpp`), MuTap's postfilter as a segmented stage behind the canceller,
its receive guard latched on its own explained ratio; MuTap's `postfilter` and `aec_chain` lines were matched
bit for bit, and since 12.8 its window is catenae's periodic Hann and its fill `noise`'s draw, the two lines
pins of its own. Its battery is an image of its own,
`catenae_tests_suppressor`, with MuTap's chain rows (`tests/test_suppressor_chain.cpp`) and its ITU and
G.168-adapted suites carried over `tests/support/cancellers/itu_signals.h`, `itu_levels.h` and
`itu_chain.h`, each row a canary there at 16 kHz and a claim in `catenae_tests_echo_claims` at 48 and
16, on the hosted legs, as MuTap's were; its float rows (`tests/test_itu_float.cpp`) run on the hosts
too, their signals past the M55's heap. Its requirements are `requirements/residual_suppressor.sdoc`
and `residual_suppressor_design.sdoc`, with CAT-CANCELLER-056 to 059. The rescue reads the canceller's
own ratio over its last hop, so after G.168's path change and in its acoustic scene it lifts 0.3 to
0.4 s later than MuTap's chain, and four gates MuTap set on two of G.168's rows moved within its
clauses; elsewhere it lifts as often as MuTap's chain fires, and where the path does not change neither
lifts (CAT-CANCELLER-059; `docs/sketches/cancellers/oracle/rescue_fires.sh`). The design's 12.7 gives the
figures beside what MuTap's code prints on the same host (`docs/sketches/cancellers/oracle/itu_rows.sh`).
In `float` at 16 kHz the designers' ratio of the hops is 3.0000002, so by the maintainer's V of 2026-12-15,
a change of its own after 12.7, a `float` count whose quotient lies within 64 units in its last place
below a whole number is that number, and the counts are MuTap's preset's (`preset_numbers.sh`).
Of its ninth, the explorations (the design's 12.8), the pitch search by transform is written: a window's
cross terms at every lag are the autocorrelation of its residual, one real transform of the window padded
past the longest lag (`detail/pitch_search.h`, `src/prewhitening.cpp`), MuTap's direct sums the battery's
oracle (`tests/support/cancellers/direct_pitch.h`), the two agreeing on MuTap's criteria for the change
(CAT-PREWHITENING-KERNEL-006) and the search 8.15 times cheaper on the M33. MuTap's `pem_afc` line is a pin
of its own since, and the loop's figures moved by its bisection's steps, both ways, paired over the same
seeds by `docs/sketches/cancellers/pitch/paired.py`; by the maintainer's choice of 2026-12-16 four of 7.7's
gates are restated at what the battery prints, and the requirements carry the transform's figures where
12.3 to 12.6 give the direct search's.
The echo side's stereo far end is built too, over the coupled core (O6, by J3): `half_wave_decorrelator<S, Ch>`
(`catenae/half_wave_decorrelator.h`), Benesty, Morgan and Sondhi's half-wave nonlinearity as a stage of no memory
in `float` and `double`, the positive half on its even channels and the negative on its odd, put before the
loudspeakers, through which the coupled core finds a stereo far end's paths (CAT-CANCELLER-065); its audibility
measured by Johnston's masking model (`tests/support/catenae_test/masking.h`, CAT-HALF-WAVE-DECORRELATOR-004), a
coder's threshold and not a listening test. Its battery is `tests/test_half_wave_decorrelator.cpp` in
`catenae_tests_canceller`, with one compile-fail case (`half_wave_decorrelator_format`); its requirements
`requirements/half_wave_decorrelator.sdoc`.
And the subband measurement is recorded, a sketch (`docs/sketches/cancellers/subband/`, its `run.sh`): per bin of one
STFT at the library's hop a Kalman canceller of a few taps and the suppressor's rule, measured against the library's
chain; it decides nothing, the evidence for or against an STFT-domain stage the maintainer may want. With it the
ninth is written.
Its tenth is written too: the harness and the pages. The ratchet's 17 scenarios are
`bench/icount/cancellers_main.cpp`'s, their baselines Bench run 49956456973's (MuTap's claims 125 to 127 measured
again on catenae's keys, in `bench/README.md`, "The cancellers"); the probe sets `canceller`, `echo` and `feedback`,
with `link_gate.CancellerImageHasNoSoftwareDouble`, `EchoImageHasNoSoftwareDouble` and
`FeedbackImageHasNoSoftwareDouble`, their ceilings Bench run 49963432980's and the echo set's on the Arm keys 50046575045's, the canceller's call by the coupled core
a figure of its own; `bench.yml` gives a key 90 minutes. `examples/echo.h` and `.cpp` are a call at 16 kHz through
the canceller and the suppressor behind it, and `examples/feedback.h` and `.cpp` the guarded loop at 48 kHz, a
soundcheck's thresholds written back into the guard, the Kalman core's transient floor on (by the maintainer's
choice of 2026-12-17 the feedback presets stay MuTap's, which a talker who pauses throws off,
CAT-FEEDBACK-LOOP-023). The C ABI has a tenth kind of row, `E(name, event)`, an event sent to an entry's state
between calls, and its sections `capi/echo.cpp` and `capi/feedback.cpp`; the notebooks `notebooks/echo.ipynb` and
`notebooks/feedback.ipynb` are MuTap's `itu_compliance` and `afc_demo` written again over the C ABI and measured
again in `float`; and the guide's pages Echo and Feedback follow The transform domain. The design's 12.9 compares
each notebook's figures with MuTap's and records what the pages found, among it the example's shadow rescue lifting
once in a room that never changes (`docs/sketches/cancellers/rescue/`). MuTap's retirement is the maintainer's
decision, the design's section 13.
The three numbers of the design's 11.5 were measured on 2026-12-10 (MuTap's `pem_afc` `double`
line on the M33 bisected to libgcc's soft-float subtraction, which misrounds at an exponent
difference of 33; MuTap's battery on the hosted runner, 3,818 s serially; its bare-metal selection
on the soft-float M4, 2,764 s), and two reached stops of its section 15, whose choices, P and Q of
its section 14, the maintainer made the same day: `double` pins only on the legs whose `double`
arithmetic rounds correctly (x86-64, arm64, Apple's, Hexagon), every limit and every `float` pin on
every leg, the case reported to GCC; and the canceller's long checks under QEMU on the M55's two
legs alone. When it is done the maintainer's decision retires MuTap, as D15 retired DspTap and
SampleRateTap. Its names follow D64 from 2026-12-12, when D64 reached `AEC`: the stage is
`canceller<S, Refs, Mics, Hop, Partitions, ...>`, a segmented stage whose hop the sentences above
call its block, every factory is a `from_spec()` (the loop's `from_spec(spec, canceller,
forward)`, the guard's `from_spec(spec, rate, hop)` and the detector's `from_spec(spec, rate)`, its hop in its type, the battery's plate's
`from_design()`), the preset is `feedback(rate, hop)`, and the two compile-fail cases are
`canceller_hop_not_power_of_two` and `canceller_fixed_point_from_spec`; the design document keeps
its words, as D64's rule keeps a design's.
**Level control** (D59, `PLAN.md` 3.5, numbered when it lands: the ramped biquad's D56, CT's D57
and CS's D58 reached main first), the leveler `agc`, was built ahead of what remains of
CG, the maintainer's choice of 2026-12-06, in three pull requests. The first gives the design
(`catenae/agc_design.h`: `agc_spec`, `agc_numbers` and `agc_design`, its designer in
`src/dynamics_design.cpp`) and the stage (`catenae/agc.h`: `agc<S, Ch, Weighting, Block>` in
`float` and `double`, its level taken of the input or of a weighting stage's copy of it, such as
K-weighting), its requirements in `requirements/agc.sdoc` and its battery in an image of its own,
`catenae_tests_agc`. A stage
with a `design_type` that holds another is constructible from its design together with that
stage (CAT-STAGE-014). The second is done too: the example (`examples/leveling.h`, a
microphone's strip and a programme's, each ahead of a `limiter`, their designs as tables that
`tests/test_agc_design.cpp` checks against `make()`), with its C ABI section
(`capi/leveling.cpp`), its notebook (`notebooks/leveling.ipynb`, which draws the battery's
signals, so its numbers are the battery's) and the harness's rows (`agc_f32`, `agc_k_f32`,
`callmax_design_agc`, the probe set `agc` and `link_gate.AgcImageHasNoSoftwareDouble`, Bench
run 47717061163's), and the guide's page, Leveling, after Dynamics. The third is done too: q15,
q31 and Q4.27 by an integer method (the detector's copy in Q4.27, the power floored once below
2^62, the means and the gain stepped by Q0.32 complements with a carry each, the gate in units
of the power, the level in Q7.24 by `detail/log_domain.h`'s log2 and the gain applied by its
exp2 in Q4.27), the numbers `agc_numbers<std::int32_t, Ch>`, and its battery
(`tests/test_agc_fixed.cpp`, in the same image: bit for bit against a model in 128-bit integers
written again from the requirements; the float battery's limits run in q31 too); the example's
microphone in q31, its strip in Q4.27 between two converts (`microphone_strip_q31`, its tables
beside the float ones); the C ABI's q31 rows, the notebook's section, the harness's rows
(`agc_q31`, `callmax_design_q31_agc`, the probe set `agc_fixed` and
`link_gate.AgcFixedImageHasNoSoftwareDouble`, Bench run 47747251111's) and the guide's pages. The
leveler is done; its design and its models stand at `e35c621` (`docs/designs/agc.md`,
`docs/sketches/agc/`), where its audits in `docs/audits/` find them.
**CM**, FFT lengths beyond powers of two (D60, accepted 2026-12-08), is done, before C9 (the maintainer's choice), in two pull requests, 62 and 64: STFT segments of 480 and 960 frames, 10 and 20 ms at 48 kHz, and
160 and 320, the same at 16 kHz, the own floating engines taking N = 2^k f with f one of 1, 3, 5 and
15, a multiple of 8, beside the powers of two, whose bits do not move, in place and with no scratch,
the format entering through `fft_accepts<S>` and `fft_accepts_constant<S>` alone, and the windows
and the STFT following in `float` and `double`. Its design is `docs/design/fft_lengths.md`, over a
sketch on the library's own private headers (`docs/sketches/fft_lengths/`, throwaway evidence, whose
`measure.sh` prints what the document quotes, the revised design's output in `revised.txt`). It was
audited on 2026-12-07 (`docs/audits/2026-12-07-fft-lengths-design.md`, 9 major findings among 45, the
mathematics holding; the lead's checks are `docs/sketches/fft_lengths/audit_checks.sh`) and revised
the same day by the eight choices of that record the maintainer made and by every finding
(`docs/audits/2026-12-07-fft-lengths-design-response.md`); the design's section 14 lists the
choices, and a tone's error at a new length, up to 1.15 times the powers of two's worst in `float`
and 1.18 in `double`, the maintainer confirmed on 2026-12-08 as CAT-FFT-011 states it.
Its first part is written: the engine. `src/fft_mixed.h` is the radix-3, 5 or 15 pass (Good and
Thomas's map for 15), the kernel on each of the f blocks, the transpose in place by its cycle leaders
and the post-pass, a constant plan calling only its length's path and a plan made at run time
choosing by its length; its tables follow the post-pass's (the module's four constants, the kernel's
own table of length 2L, the transpose's count and leaders), its angles within 0.5036 ulp in double
and correctly rounded in float (CAT-FFT-013). The windows and the STFT were held at powers of two
until the second part. Its battery is an image of its own, `catenae_tests_fft_lengths`: the set
against the predicates, a compensated DFT, the pins at every length the image runs
(`tests/support/fft_fingerprints.h`, the "[ fingerprint ]" lines, the same under GCC 13 and Clang
18), and the tones limit (CAT-FFT-011, 900 tones a length: 1.032 in float and 1.158 in double); the
power of two pins did not move. Two link-gate tests on the Arm legs hold the mixed path out of a
power-of-two image and in one that makes a plan at run time (CAT-FFT-012, `scripts/link_gate.py
--refuse`). The engine is compiled in a unit of its own, `src/fft_mixed.cpp`: beside the
power-of-two kernel in `src/fft.cpp` it spent GCC's growth budget for inlining, and the M55 counted
the powers of two a third higher, the same bits (Bench run 47961073548). The same run counted
Hexagon's 960 at 1.81 times 1024 per N log2 N, so the pass was tuned, no bit moving: each column's
twiddles a quarter turn at a time, a loop each with its rotation fixed, and the transpose's next
index f j - (M - 1)(j / L). The ratchet's `fft_f32_960` and `fft_f32_1024`, the probe `fft_set` and
the `fft` probe's ceilings are Bench run 47986160689's, 960 at 1.13 to 1.49 times 1024 per N log2 N
(Hexagon's the highest). A power of two's trigonometry has an entry of its own that divides nothing,
so a fixed-point plan made at run time links no division (`src/fft_trig.h`).
Its second part is written too: the windows and the STFT. In `float` and `double` a window takes
the set to 16384 (`window_accepts<S>`, and `window_accepts_constant<S>` for a named window's
constant, to 8192: the set's 24 lengths from 24 to 7680 in `src/window.cpp` beside the powers of
two, whose bits did not move), each asking the format and not the build's engine; Kaiser's
argument is 4i(n - i)/n^2 from integers, exact at a power of two (CAT-WINDOW-001, 003, 004). Every
window's bits are pinned (`tests/support/window_fingerprints.h`, the "[ window pin ]" lines). The
STFT takes a segment where `fft_accepts_constant<S>(N)` and `window_accepts<S>(N)` hold, its hop
dividing N and at most N/2, so 960 by 320 is legal; `guard_bits` is q31's alone. Its battery
(`tests/test_stft_lengths.cpp`, over `tests/stft_support.h`, which `test_stft.cpp` shares) runs
in `catenae_tests_fft_lengths` at 960 by 480, 320 and 240, 480 by 240, 320 by 160 and 1920 by
480, the pair within the powers of two's floors (5.36e-7 and 1.11e-15 at worst, CAT-STFT-003).
The C ABI has the pairs at 960 by 480 and 320 (`pair_960_*`), the notebook a section at 960, and
the ratchet `stft_f32_960`, its baseline Bench run 48054125781's.
After the maintainer's review of ergonomics (2026-12-02) three things changed across the library:
`catenae/stage.h` is what a stage's header includes (the chain, the ports, the ratio, the span, the
traits, the formats and `sample_traits`, `table_view`, the namespace macros and the checks, and the
eight standard headers a stage commonly names, so a stage's header lists none of those and only
`<cmath>` where it calls the maths library; the library's own stage headers include it) and
`catenae/catenae.h` is every public header, kept whole by `scripts/check_umbrella.py`; `dither`,
`noise` and `pink_noise` each have a private default seed of their own (dither's value unchanged), so
default generators do not share a sequence (CAT-NOISE-004); and a fixed block through a
frame-synchronous chain returns nothing, its count being its type's (CAT-CHAIN-015), so such a call
is written without a cast to void.
After the review three more things changed, each the maintainer's choice. A library file opens
catenae's namespace with `CATENAE_BEGIN_NAMESPACE` and closes it with `CATENAE_END_NAMESPACE`
(`catenae/namespace.h`, public, where `detail/abi.h` was), its contents at the left margin; the
conversion is the one commit `.git-blame-ignore-revs` lists. The inline namespace is the check
level alone (`catenae::boundary::gain`), and the FFT back ends are a second inline namespace,
`CATENAE_BEGIN_FFT_NAMESPACE`, around the transforms and the classes that hold one, where a
header's `detail` opens it inside `detail` and a trait is specialised after it closes
(`scripts/check_fft_namespace.py`). And the examples, the guide, the bench and the trial are held
to the public surface: no `catenae/detail/` header, no `catenae::detail` name and neither macro
(`scripts/check_detail.py`); a trait is specialised in plain `namespace catenae`.
Then two more, the maintainer's choices of 2026-12-03 (PLAN.md 3.3, "One surface for
parameters"). Every stage and generator whose parameters can change names a `design_type`, is
made from one and has `design()` and `set_design()`, the only setter the library has
(CAT-STAGE-014): `gain`, `mix`, `tone`, `noise` and `impulse_train` are configured with the
aggregates `gain_design<S>`, `mix_design<S, In, Out>`, `tone_design<S>`, `noise_design<S>` and
`impulse_train_design<S>`, beside their short constructors, so a parameter changes as
`stage.set_design(stage.design().with_level(0.5f))`. And each spec and each such design has a
`constexpr` `with_<member>()` for each member (`catenae/with.h`, CAT-STAGE-015), so one is written
by name, `compressor_spec{}.with_threshold_db(-18.0).with_ratio(4.0)`, and is still an aggregate;
`tests/test_designs.cpp` pins both. A new spec or aggregate design gets its setters with it.
Then one more, the same day (D24 as it now reads). A stage is one template, its sample type the
first template argument in every case and always written: `gain<float, 2>`, `gain<double, 2>`,
`gain<q31, 2>`. There is no `basic_<name>` and no format alias (`gain<2>`, `gain_f64`, `gain_q31`
are gone); the conversion is one commit, which `.git-blame-ignore-revs` lists. A new stage,
generator, analyzer or junction is written the same way.
And five that shorten what is written, none changing a contract (PLAN.md 3.3, "Less to write, by
the same contracts"). A frame-by-frame stage derives from `one_to_one`, or from
`one_to_one_immediate` when it has no latency and no tail (`catenae/one_to_one.h`,
CAT-STAGE-016), and declares only what is its own; a wrapper whose first member is a stage does
not derive. A chain reaches a stage by type, `strip.stage<gain<float, 2>>()` and
`stage_state<T>(state)` (CAT-CHAIN-016). A chain's type is written `decltype(strip)`, the traits
reading a const type as the type (CAT-CHAIN-017), so no test or example writes
`std::remove_cv_t<decltype(...)>` except to compare types; what holds a stage (a chain, `parallel`,
`steady`) names its own type, deduced or `std::remove_const_t`, and a const one there does not
compile; a mutable copy names its own type too. `tap{analyzer}` deduces its channel
count (CAT-TAP-004). And a stage whose design a designer makes has a static `from_spec()` (`make()`
before D64) that returns the stage or the designer's status (`catenae/made.h`, CAT-STAGE-017); a
new such stage gets one, and it takes a spec.
Both helpers are public since T14's change (D62, CAT-WITH-001 and CAT-MADE-001), and
`catenae/stage.h` brings them, so an author outside the library writes a setter or a `from_spec()`
in one line as the library does. `with` takes its value's type from the member alone, so it
takes what the setter it backs takes, `3u` for a `std::uint32_t` on every target (the
maintainer's choice of 2026-12-11, CAT-WITH-002).
And four names, the maintainer's choices of 2026-12-11 (D64), which rename and change no behaviour:
`inject` is `overlay`; a stage's and a designer's factory is `from_spec()`, every one taking a spec
(`butterworth_spec`, `loudness_spec`, `fft_spec`, and `async_servo_spec` holding the rate), the FFT
FIR's `from_taps()` and the constant tables' private builders `build()`; the guide's `strip` is
`channel_strip`; and *block* is gone in every sense: what one call passes is a *buffer*, a stage
that takes a group of frames at a time a *segmented stage* (the FFT FIR's `Block` its `Hop`), a
buffer whose count of frames is in its type a *fixed extent*, and the most frames a chain hands its
stages at a time its *chunk* (`with_chunk<N>`, `chunked_chain`, `chain::chunk`), and how a caller
cuts its input into calls a *split* (`splitting_is_bit_exact`). Earlier text in this
file, `PLAN.md` and `docs/` keeps the old words; new text uses these. The C ABI's names and the
bench's record keys did not change.
And what else the review left, the maintainer's choices the same day. `named<Name, Stage>`
(`catenae/named.h`) is a stage with a name a chain finds it by, `strip.stage<Name>()`, the name a
type, at no byte and no instruction (CAT-NAMED-001 to 003); `name<Name>(stage)` deduces the
stage. `narrow`, `round_sat` and `clamp_sat` are public (`catenae/narrow.h`, brought by
`catenae/stage.h`), so library code writes them unqualified; the signed shifts stay in `detail`.
An explicit seed reproduces: two generators given one draw one sequence, and no salt is added.
The bench is built at `boundary` only, and `-DCATENAE_BUILD_BENCH=ON -DCATENAE_CHECKS=audit` is
refused at configure. A guide page's budget is 1700 words (1600 until 2026-12-08).
And the layout of a file, the maintainer's choices of 2026-12-03 from his own edit of `mix.h`
(`STYLE.md` sections 2 and 3). A function with a body is never on one line, and constructor
initializers stand at the constructor's indent (`.clang-format`). Two blank lines set off each
definition at the left margin and the inside of the namespace macros; one stands inside a
namespace's braces and above a `///` comment; `@brief` is written under `@file` only, a
declaration's comment opening with its summary sentence; and the banner is a bare `//`, the
copyright line and a blank line (`scripts/check_layout.py`, which `--fix` makes, then
`clang-format`). The conversion is the one commit `.git-blame-ignore-revs`
lists. A generator writes its output in this layout itself: its raw strings are its own text,
which the check does not read. `catenae/detail/convert.h` is gone: `k_never` is `chain.h`'s.
And the words, the maintainer's choices the same day (PLAN.md 11.2, rule 6). The glossary
(`docs/contracts/glossary.md`) has a row for each word the pages use in a fixed sense, in five
tables, and the guide prints the same rows as its Glossary page. A length or a time is counted
in frames, never in samples; the N frames a transform reads are its *segment*; a *design* is what
a stage is configured by, a *spec* what a *designer* is asked for; and *profile* has the two
senses its row tells apart, a format's and a converter's quality tier. A new word gets its row
in the change that brings it. The examples and the trial are written in the
shortest forms the library has: `catenae/stage.h` alone in a stage's header, a stage found by
its name or its type, the stage's own `from_spec()`, a container passed where a span is taken, and no
wrapper or cast the library does not ask for; an example that changes keeps to them. The
analyzers' tests are an image of their own, `catenae_tests_analyzers`.
And one from the review of the converters' proof, the maintainer's choice of 2026-12-04. What
holds stages (a chain, `parallel`) never compares their residues with the floating-point unit, to
which a subnormal one (a double stage's, stated as float's smallest positive value) is zero on a
thread that flushes to zero: a residue that is its stage's type's is compared in a constant
expression, any other by its bits (`catenae/detail/residue.h`, CAT-CHAIN-018). The bits are read
back through a volatile: Clang 19 compiles a test of a float's bits against zero to a
floating-point compare, which such a thread answers wrongly. A test that asks whether a residue
is stated reads its bits the same way, or the stage's type in a constant expression, and makes
no subnormal by arithmetic on the thread.
And the requirements, the maintainer's choice of 2026-12-04 (D32 and PLAN.md 11.2, rules 2 and
3), piloted on `handoff` and `gain` and then carried to every header and contract page. A
header's requirements are a StrictDoc document, `requirements/<stem>.sdoc`, and a contract
page's `requirements/<page>.sdoc` (grammar `catenae.sgra`, configuration `strictdoc_config.py`,
StrictDoc pinned in `tools/strictdoc/requirements.txt`), each a WHEN and a THEN with its reason
in words, and each limit on a card a requirement of kind Limit that a test pins; the tests cite
them with `// @relation(CAT-..., scope=function)` above the test, `scope=line` in a
compile-fail case's or a link probe's opening comment; and a header opens with a paragraph of
words, the card's table without `Method` or `Rationale`, one row to a line, and a line of
`@reqref{...}` links. No header names a decision, a section of the plan or an assumption by
number; a `DEV-nnn` stays beside the construct it excuses. The site carries the requirements'
pages at `/requirements/`, with the results of the tests that cite them. The earlier form,
`@req` in a header and `// Verifies` above a test, is retired, and the trace refuses it.
And one that takes a keyword away, the maintainer's choice the same day (PLAN.md 3.3, "A stage
of a chain without `template`"). `catenae::stage<I>(chain)` and `catenae::stage<T>(chain)` give
the stage the members `chain.stage<I>()` and `chain.stage<T>()` give, and
`catenae::apply_design<I>(chain, design)` and `catenae::apply_design<T>(chain, design)` are its
`set_design(design)` (CAT-CHAIN-020, `chain.h`). They are functions of the namespace, so where a
chain's type depends on a template parameter nothing writes `.template stage<...>()`: library
code, a test, the bench or an example in that position calls the function. The members stay
for a chain whose type is known.
And one for a host whose buffers are planar, the maintainer's choices of 2026-12-04 and the day
after (PLAN.md 3.3, "A planar chain's channels in the caller's own containers"). A chain whose
input and output ports are planar takes its channels in the caller's own containers, `Ch` of
them in a `std::array` or a class derived from one, each a container a span views, and `flush`
takes a planar output's the same way (CAT-CHAIN-019, `chain.h` and `detail/views.h`). The entry
takes part only where the entry over spans cannot take the arguments, and an output that is
const or a temporary holds views.
And a redesign that ramps (D56, the maintainer's choices of 2026-12-04, the row accepted the same
day). `ramped_biquad<S, Ch, Sections>` (`catenae/ramped_biquad.h`, with
`ramped_butterworth`) is `biquad` at rest, bit for bit, and ramps every coefficient linearly to a
new filter over the length its design holds (`ramped_biquad_design`, a `biquad_design` and
`ramp_frames`), each frame's rows computed from the goal and not accumulated; after the ramp it is
`biquad` of the new filter. A length set shorter than what a running ramp has left gives its rest
that length, so the tail the design reports covers any ramp that is running (the maintainer's
choice of 2026-12-05, CAT-RAMPED-BIQUAD-006). Its header was written in the moved form and its
requirements are the third StrictDoc document (`requirements/ramped_biquad.sdoc`), its limits
measured and pinned there (CAT-RAMPED-BIQUAD-011 to 013 and 015): a swell under a constant input
that falls more slowly than the click, rows between two filters that are no design and can be
louder than either, stability while they move, which is not proven, and coefficients further apart
than the format's largest value, whose ramp is not finite. Its ratchet rows are
`ramped_biquad_rest`, whose output is `recursive`'s, and `ramped_biquad_ramp`, a new filter before
every block.
Then the maintainer's choices of 2026-12-06, on an exploration whose findings are
`docs/sketches/fixed-ramp/` (R1 to R13, throwaway evidence as the third band's are), in one pull
request. `ramped_biquad` is in every format `biquad` is: in q15, q31 and Q4.27 a ramp runs at the
larger of the two filters' gain shifts, its rows integers computed from the goal with steps of
Q2.60, and every channel's last joint and its previous value are taken to the shift of the rows
that read them where the ramp starts and where it ends, so a jump of length 0 keeps the output's
level where `biquad`'s does not (CAT-RAMPED-BIQUAD-016). And a fixed-point section's overflow is a
value template parameter of `biquad`, `butterworth` and the two ramped stages, `biquad_overflow {
unchecked, saturates }` (`biquad.h`): `unchecked`, the default, wraps as the kernel always has;
`saturates` clamps a joint to its word in `detail/iir_fixed.h`'s saturating sections, a coarse sum
of the products' top bits deciding first, the same bits wherever no joint leaves its word
(CAT-IIR-FIXED-004, CAT-BIQUAD-018); a float or double stage takes only the default. The limits
measured for both (CAT-BIQUAD-010, 013, 017 and 020; CAT-RAMPED-BIQUAD-018 to 020): saturating
keeps an overload's sign where wrapping inverts it; a redesign under a live signal can leave
either arithmetic wrong until a reset; the fixed-point ramp leaves a constant all but alone, keeps
the battery's adjustments inside the word, and between unlike filters can take a joint past it.
Its battery is `tests/test_ramped_biquad_fixed.cpp`, in an image of its own with the float one,
`catenae_tests_ramped_biquad`: with it the main image passed the M55's 2 MB of code at the audit
level. Hexagon's clang 19.1.5 miscompiled the ramp's start inlined into one of its tests at -O3,
its post-RA scheduler renaming a register into a pair whose other half was live (findings R13).
The maintainer chose a newer toolchain (2026-12-07): the Hexagon leg and the ratchet's key are
pinned to CodeLinaro's clang 22.1.8, with Ubuntu's libc++ installed beside it, since its 23.1.2
and its 22.1.8 hosted on musl do not run on the runner. With it the two tests and the C ABI are
built as they are elsewhere, every workload prints the checksum it printed with 19.1.5, and its
`hexagon` records, with the guide's Hexagon rows, are Bench run 47820068078's, the fixed-point
state-variable filter's, which reached main beside it, Bench run 47861319082's, and the
leveler's in fixed point Bench run 47907675227's.
**CB**, the dynamics' breakout (D66, the maintainer's choices of 2026-12-16), is under way:
`compressor`, `limiter`, `expander` and `agc`, with `detect` and everything of theirs, move to
`tap/catedyn`, a library of its own in namespace `catedyn::`, started fresh, its `NOTICE.md` naming
the commit of catenae each file came from. A spike found the stages reaching for twelve names of
`catenae::detail`, and its first part makes them public here, the seam: `check_always` and
`check_audit` are `catenae::`'s (`check.h`, CAT-CHECK-007), so library code writes them
unqualified; the shifts are `catenae/shift.h`, `catenae::shift_left` and `shift_right` (the choice
of 2026-12-03 that kept them in `detail` is replaced); the integer log domain is
`catenae/log_domain.h` (`log2_q7_24`, `exp2_q4_27`, `exp2_q31`, `apply_q4_27`, `leading_zeros`, and
its ones `one_q7_24` and `one_q4_27`, which were `k_log_one` and `k_gain_one`; its polynomials and
Horner step stay in `detail`, CAT-LOG-DOMAIN-005); `held_t` is `catenae::`'s (`stage_traits.h`,
CAT-STAGE-024, with the compile-fail case `held_const_stage`); and `ieee_fields` is
`catenae/ieee_fields.h`, its members `exponent` and `magnitude` (CAT-IEEE-FIELDS-001), out of
`sanitize.h`. A value converted was public already (`convert<From, To, Ch>::value`), and `agc` and
`detect` call it. `catenae/stage.h` brings `shift.h` and `ieee_fields.h`. No bit of any output
moved. Earlier text in this file, `PLAN.md` and `docs/` keeps the old homes (`detail/shift.h`,
`detail/log_domain.h`, `detail::check_audit`); new text uses these. Until the stages leave, which
is last, they are still built and tested here. Its plan is `docs/design/breakout.md`, over two
spikes (`docs/sketches/breakout/`, throwaway evidence: the dynamics lifted out with no name of `detail`, and carried whole into `catedyn::`
with their batteries passing). It was audited the same day
(`docs/audits/2026-12-16-breakout-plan.md`, 17 major findings among 46; the lead's checks are
`docs/sketches/breakout/audit/checks.sh`): the spikes held, and what did not was around them.
The maintainer answered the record's thirteen questions the same day, twelve as recommended,
and the plan and the seam are revised by them (`docs/audits/2026-12-16-breakout-plan-response.md`).
They are the plan's E10 to E22. Of what an earlier revision had worded as his he confirmed one
thing, that catedyn is to grow (a noise gate, a multiband compressor, a ducker and a broadcast
chain on its roadmap); the rest he chose afresh. `tap/catedyn` stays. The line: a stage that
measures a level, of its input or of a key, computes a gain from it and applies it belongs
outside, and `limiter` and `agc` go with the other two. The decision after the proof is a way out
if the proof fails, not a fork. The check level reaches a library outside by a public word,
`CATENAE_CHECKS_NAMESPACE` (CB's second pull request), spelled into an inline namespace of that
library's own, since a function outside carries no level in its name and two levels would link
silently. The test support is offered public and provisional, outside C9's freeze. catenae's
source checks and ratchet are taught a second tree's names and stay its workshop, promised to no
one. While there are two copies catenae's is the source and catedyn's a script's output at the
pin, never edited by hand; cost is compared exactly, in one job. The gate, `expander`'s sibling
with hysteresis, gets catedyn's first design, and the seed's battery composes a compressor of
two bands. No band split is asked of catenae. The key's fourth pull request is split, catenae's
half (the harness's checks of a key, a keyed example with its page and notebook, the C ABI's
eighth kind of row, the probe set `key`) taken up ahead of the MIDI queue. The seam's
corrections from the audit are made: an audit check's condition is an argument, evaluated at
either level (CAT-CHECK-007); the log domain's accuracy is stated (CAT-LOG-DOMAIN-006 and 007)
and its edges are stated, checked or refused (CAT-LOG-DOMAIN-008: a zero reads as one, an
exponent of 4 bits or more is an audit check, and `apply_q4_27` takes a signed sample of 32 bits
at most). The plan's own questions he answered the same day too (its E23 to E34, nine as
recommended), and none is open. The seam's spellings stand. The statement of the line and the
rule that catenae names no outside library are the plan's section 2, as written. catedyn builds
against a checkout of catenae at a pinned commit, found beside it (`../catenae`) or named by a
cache variable, with no submodule and no `FetchContent`, his own choice; an including project's
own catenae target wins, and configure stops off the pin unless told not to. There are two
guides. catedyn's requirements are `CDY-`, their numbers kept while the carry script runs and
closed up once at the removal, his own choice. The proof comes before C9's freeze; the removal
may fall either side. catenae's CI does not build catedyn. catedyn has its own `PLAN.md`,
`CLAUDE.md` and workflows, adopts catenae's rules by name, builds with CMake alone and runs
every leg; its licence is as catenae's, none. Its roadmap runs the gate, the broadcast chain,
the ducker, the multiband compressor, his own choice. Its `main` is seeded, by his permission
for that one push, with a `README.md` and a `NOTICE.md` alone (`ca412f1`); everything else
reaches it by pull request, and until the removal its carried files are the script's output.
Its second part is written too: what the build offers an author, public and provisional
(`docs/contracts/outside.md`, `requirements/outside.sdoc`). `CATENAE_CHECKS_NAMESPACE` is the level's
word, `boundary` or `audit` (CAT-ABI-003), where the private `CATENAE_DETAIL_NAMESPACE_LEVEL` was.
`CATENAE_TEST_SUPPORT`, on wherever the battery is built, includes `cmake/catenae_testing.cmake`:
the targets `catenae::test_support` (the generic harness and the instruments) and
`catenae::check_trap` (the battery's `check_failed`), and the functions `catenae_add_test_image`
(the battery's registration helper, moved there and renamed, its `OWN_HANDLER` for an image with a
handler of its own, as the C ABI's), `catenae_add_compile_fail_cases` and `catenae_add_link_case`,
which take the calling project's directories; the link cores and their headers at each level are
made there, their `config.h` under the build's `testing/`. The flags and the warning sets have
`catenae::` aliases. `tests/consumer/` is a project of its own, `outside`, that adds this checkout as
a subdirectory: a stage `outside::trim` in a namespace opened with the word, its battery through the
generic harness, a compile-fail case and four link cases, its object at one level refused by an
image at the other. CTest configures, builds and tests it with the build's toolchain and choices
(`consumer.BuildsAndPassesItsTests`, `-L consumer`), and the trace and `check_detail.py` read it.
catenae's keyed example is a ring modulator (the plan's E35, the maintainer's choice of
2026-12-16): the ducking example is built on `compressor` and leaves with the stages, with the
de-esser and Leveling in the `detect` form. A cross-synthesis of transforms waits for a design of
its own, since a key reaches no segmented stage.
Its third part is written too: the key's last part, catenae's half. `examples/ring_modulator.h` is
a stage of the reader's own, `ring_modulator<Ch>`, a stereo input times a mono key, frame by frame,
its held form silence; the example's chains put `fir_tables.h`'s low-pass ahead of it
(`modulated`), so the sums with the key stay under Nyquist, and delay the key by the low-pass's 31
frames (`key_path`), which `latency_before<T>()` reads. `examples/ring_modulator.cpp` runs them;
its battery, `examples/ring_modulator_battery.cpp`, is in the main image beside the amplifier's
(the generic tests and the key checks of the harness, a steady key against `gain` bit for bit, the
card's tests and the chains'). The C ABI's section is `capi/key.cpp` (`modulated` and
`modulator_alone`, rows of the eighth kind, and `key_delayed`), and its key-length test runs over
it; the notebook is `notebooks/key.ipynb`; the guide's page A key (`guide/src/key.md`) is the ring
modulator's, and the voice-over is the page Ducking and de-essing after it, with its notebook and
its section, until it leaves. The probe set `key` is the ring modulator's chains,
`link_gate.KeyImageHasNoSoftwareDouble` with it, its ceilings Bench run 49879716563's.
Its fourth part is written too: the workshop takes a second tree. `workshop.toml` at the root names
the tree's guard prefix, include directory, umbrella, namespace macros' prefix, the code held to
catenae's public surface and its requirements' prefix, with each other prefix its tests cite and the
checkout that declares it; `check_guards.py`, `check_umbrella.py`, `check_layout.py`,
`check_detail.py` and `check_requirements.py` (`--checkout PREFIX=DIR`) read it, a tree without one
read as catenae's, and `icount.py` gates the prefix it is given. The dynamics' tests name no
`catenae::detail` and include no fixture of catenae's (`short_writer` is `test_agc.cpp`'s).
Its fifth part is written too, in catedyn, on its branch: the seed. `scripts/carry.py` carries 63 files from
catenae at the commit `catenae.pin` names (the dynamics' headers, kernel and designer, their batteries, 34
compile-fail cases, the table headers and the requirement documents, each requirement `CDY-` with its number
kept), its `--check` in catedyn's CI; catedyn builds over a checkout at the pin (`../catenae` or
`CATEDYN_CATENAE_ROOT`, `scripts/fetch_catenae.sh`), with three images, four link cases, a compressor of two bands
composed from `mix`, `parallel`, the cookbook's sections and `catedyn::compressor`, and every leg at both levels,
with a nightly against catenae's `main`. catenae's source checks read it by its `workshop.toml`. Nothing of it is
catenae's to build.
Its sixth part is written too, in catedyn, on its branch: the rows. The carry takes the ratchet's three workloads
of the dynamics (66 files in all), catedyn's `bench/CMakeLists.txt` builds their 29 rows as `catedyn_icount_`, and
its Bench job builds catenae's rows of the same names at the pin with the same toolchain on each of the six keys,
records them with `icount.py --report-only --record` and gates catedyn's with `--compare-json`, a difference of one
instruction or a checksum a finding; on the host the 21 rows are equal.

## How to work here

- **The decisions in `PLAN.md` section 1 are the maintainer's, and settled.** Do not reopen
  one, re-derive one, or work around one. If something cannot be built as the plan words
  it, stop and report what you tried and what you saw; do not change the decision to fit.
- **One home per fact.** `PLAN.md` says what is decided. `docs/audits/` says why, and holds
  the three audits and the response to each. `docs/sketches/config-state/` is throwaway
  evidence for some of the contracts: it is not library code, and nothing is copied from it
  unread.
- **A measured number is quoted with the command that reproduces it.** A number that cannot
  be reproduced is not written down.
- **A contract header has one owner** and changes only by a decision in section 1. Work that
  finds a contract wrong raises it; it does not patch it in passing.
- A milestone ends with its battery green on every CI leg and its numbers recorded.

## The rules that bind (each with its decision)

- Strict C++17, one code path, no C++20 feature even behind a test; the same files compile
  clean at C++17, 20 and 23. catenae writes its own `span` and `expected` (D2).
- No exceptions, no RTTI, no heap, ever: every build is `-fno-exceptions -fno-rtti`, and
  what can fail returns a `status` or an `expected`, outside the audio path (D21, D22).
- A stage is a *configuration*: a small, trivially copyable constant. What an instance
  remembers is a separate *state*, and what a call needs is a *workspace*; both are plain
  aggregates with no constructor, in `.bss` when static (D34, D50, D54).
- The configuration resets the state before its first use; all-zero storage means "not yet
  reset". A stage writes `reset(state&) const noexcept` or declares `rests_at_zero = true`,
  exactly one (D49).
- Channel counts, sample formats, ratios and layouts are compile-time; a chain is a type the
  caller writes with `a | b | c`, and joints are proven when that type is formed (D13, D6,
  D42, D29).
- A stage publishes how its output arrives (`input_group`, `max_shortfall`, `max_lead`,
  `output_quantum`); nothing is inferred from a missing member (D35, D10).
- Run-time checks exist only where a caller's buffers enter (the *boundary* level, always
  on); the library's own promises are checked at the *audit* level, a build option (D27).
- Two threads meet only through a junction, a mailbox, or a queue and its frame clock, one thread per
  side, the clock's producers any number (D19, D44, D69).
- `float` is the default profile and accumulates in `float`; `double` is the golden model;
  fixed point is a tag over raw integers. A stage is `<name><S, ...>`, the sample type first
  and always written; no name stands for a format (D24, D36, D29).
- Not header-only: templates whose compile-time numbers matter are headers, the rest is one
  static library (D4). FFT back ends are chosen per sample type at build time (D28).
- Include guards, not `#pragma once`: `CATENAE_<PATH>_<FILE>_H` (D40). Tap naming and
  formatting; public constants have no `k_` prefix (D20, D30).
- Warnings are errors under the strict sets of section 7.3; a suppression is a recorded
  deviation (D31). Written with MISRA C++:2023 and ASIL B in mind; nothing is claimed (D23).
- catenae is not a Tap-family library and has no submodules. DspTap and SampleRateTap were
  its sources and are retired: what was carried in by copy or ported is recorded in
  `NOTICE.md` with the commit it came from, and nothing depends on either (D3, D14, D15).
- **No license is chosen yet (D33).** Add no license file and no SPDX or other license
  identifier. The banner is `Copyright 2026 Timothy Place`.
- Published literature only, cited; honest limits stated and pinned by a test (D12).

## The guide's chapters (D53)

Every chapter of the guide is written by a spawned agent on the Fable model, whatever model
this session runs on: use the Agent tool with `model: "fable"`, and give it the compiled
examples and the contract pages the chapter rests on. The chapter lands in the same change
as its code. Reference comments in headers and the per-stage contract cards stay with
whoever writes the code. The guide's reader and its three-step chapter shape are in
`PLAN.md` section 11.3.

## Git

- Commit messages follow the log: a one-line subject that says what changed, then a body in
  plain sentences. A change reaches `main` through a pull request whose three gates passed
  (Build and test, below), by convention while `main` is not protected; nothing is pushed to
  `main` itself. CX's pull requests are opened into the branch `AEC` instead, by the same
  gates, and `main` is merged into `AEC` as it moves (its row in `PLAN.md`).
- Push only when the session has been told it may, and never open a pull request unless asked.

## Build and test

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release            # -DCATENAE_CXX_STANDARD=20 or 23,
cmake --build build                                       # -DCATENAE_CHECKS=audit,
                                                          # -DCATENAE_FLUSH_TO_ZERO=off
ctest --test-dir build --output-on-failure                # -L compile_fail, -L '^link$' for those
                                                          # -DCATENAE_BUILD_TRIAL=ON, -L trial: CG's

python3 waf configure --std=17 --gtest=/path/to/googletest   # waf from waf.io; GoogleTest at
python3 waf build --alltests                                 # f8d7d77 (v1.14.0); --checks=audit

scripts/tidy.sh                                              # clang-tidy, every finding an error
python3 -m unittest discover -s scripts/tests                # the scripts' own battery
python3 scripts/check_naming.py -p build-tidy                # D30 (needs a Clang compile database)
python3 scripts/check_shifts.py -p build-tidy                # raw signed shifts
python3 scripts/check_guards.py                              # D40
python3 scripts/check_layout.py                              # STYLE.md 2: blank lines, the banner (--fix makes them)
python3 scripts/check_slots.py                               # CAT-MAILBOX-003, DEV-013
python3 scripts/check_umbrella.py                            # catenae/catenae.h names every public header
python3 scripts/check_detail.py                              # no catenae::detail in examples, guide, bench or trial
python3 scripts/check_fft_namespace.py                       # CAT-ABI-002: what holds a transform says so
python3 scripts/check_suppressions.py                        # D31, against docs/deviations.md
python3 scripts/check_requirements.py                        # the trace: requirements/*.sdoc and the markers
python3 scripts/check_budgets.py                             # the length budgets
scripts/build_site.sh                                        # StrictDoc + Doxygen + mdBook, links checked
guide/print/build.sh                                         # the guide's PDF, US Letter (pandoc 3.6.4, typst 0.13.1)
CATENAE_TESTS="$(cat build/tests/catenae_test_images.txt)" scripts/build_site.sh   # with every image's results
pip install -r notebooks/requirements.txt                    # the notebooks' pinned environment,
sudo apt-get install fonts-inter                             # the figures' font (Inter), then
python3 scripts/notebooks.py check                           # each re-executed against build/capi
python3 scripts/notebooks.py execute NAME                    # after a change a notebook measures
python3 tools/reference/make_rational_vectors.py --check     # the scipy reference, in that environment
python3 tools/reference/make_iir_vectors.py --check         # the recursive stages' scipy reference
python3 tools/reference/make_bridge_vectors.py --check      # bridge's scipy reference
python3 tools/reference/make_iir_thirdband_rows.py --check  # the near-linear third-bands' rows (six minutes)
python3 tools/reference/make_control_tables.py --check      # the controls' rows (mpmath)
```

The four bare-metal legs: `-DCMAKE_TOOLCHAIN_FILE=cmake/arm-cortex-m4-mps2.cmake` (with
`-DCATENAE_M4_FPU=ON` for the M4F), `arm-cortex-m33-mps2.cmake` or `arm-cortex-m55-mps3.cmake`,
`-DCMAKE_BUILD_TYPE=MinSizeRel`, with `gcc-arm-none-eabi` and `qemu-system-arm` installed; CTest
runs the battery once under QEMU and judges its printed summary. Hexagon:
`scripts/fetch_hexagon_toolchain.sh DIR` (with CI's two `HEXAGON_TOOLCHAIN_*` variables), then
`-DCMAKE_TOOLCHAIN_FILE=cmake/hexagon-linux-musl.cmake` with `HEXAGON_TOOLCHAIN_ROOT` set and
`qemu-hexagon` on `PATH`. Coverage: Clang, `-DCATENAE_COVERAGE=ON`, then
`scripts/coverage.py --build-dir build`. The amalgamation: `-DCATENAE_AMALGAMATION=ON`, or
`scripts/amalgamate.py --out DIR` alone.

The check level (`CATENAE_CHECKS`, `boundary` by default, or `audit`) is written into the
generated `catenae/config.h` and spelled into the inline namespace, so each level is its own
build tree. The library defines no `check_failed`: an image links `catenae::trap_handler` (CMake)
or `catenae_trap_handler` (waf), or its own; the battery's is `tests/support/catenae_test/`. A
compile-fail case (`tests/compile_fail/`) is a source with an `// Expect: ` regex that CTest
builds and must see fail, its control (the case without its defect) in the ordinary build; the
link tests (`tests/link/`) build the core and the handler again at both levels, and scan them and
a probe (`tests/support/no_heap_probe.cpp`) for an allocator (`link.no_heap.<level>`,
`scripts/link_gate.py --allocators`; on the bench's Arm images
`link_gate.CoreAndProbesReferenceNoAllocator`); the scan cites no requirement, none yet stating
the promise. Both are CMake's,
and run on every CMake leg; waf compiles the controls.

**What CI runs** (PLAN.md section 8: the combinations are written down). A leg runs `boundary`
and, where the table says so, `audit` after it in the same job, the battery, the compile-fail
cases, the link tests and the header checks each time, CTest four tests at a time (coverage's
one at a time); the measurements are of the shipping level, `boundary`. What a run builds is its
kind's (`scripts/ci_scope.py`, the maintainer's choices of 2026-12-10): a pull request runs every
leg at C++17 and `boundary`, `audit` too on the legs whose row says so, and waf on Linux GCC 13
alone; a push to main runs every leg at C++17 and both levels, waf on every hosted leg; the
nightly (12:17 UTC, when main has a commit from the last day) runs GCC, Clang and MSVC at C++20
and 23, both levels and waf, and the cancellers' claims (the job `claims`, which a run on demand
also runs when its `claims` input is set), and nothing else.

| Leg | Compiler | C++ | Build | Levels |
|---|---|---|---|---|
| Linux GCC 13, Linux Clang 18 | each | 17; 20 and 23 nightly | CMake and waf (a pull request: waf on GCC alone), Release | both, a pull request too |
| Windows MSVC | MSVC | 17; 20 and 23 nightly | CMake and waf (a pull request: CMake), Release | both (a pull request: boundary) |
| macOS AppleClang | AppleClang | 17 | CMake and waf (a pull request: CMake), Release | both (a pull request: boundary) |
| ASan + UBSan; TSan; RTSan | Clang 18; RTSan Clang 20 (`-DCATENAE_REALTIME_SANITIZER=ON`) | 17 | CMake, RelWithDebInfo | both (a pull request: ASan + UBSan both, TSan and RTSan boundary) |
| Linux arm64, native and under TSan, a job each | the runner's GCC | 17 | CMake | both (a pull request: boundary) |
| Cortex-M4 (soft float), M4F, M33, M55, under qemu-system-arm | arm-none-eabi-gcc | 17 | CMake, MinSizeRel (-Os, --gc-sections) | both (a pull request: the M55 both, the others boundary) |
| The FFT back ends: the M55 with CMSIS-DSP (float, q15, q31 on Helium) and the M33 (q15, q31), under qemu-system-arm; macOS with vDSP (float, double) | arm-none-eabi-gcc; AppleClang | 17 | CMake, MinSizeRel; CMake and waf (a pull request: CMake), Release | both (a pull request: boundary) |
| Hexagon, under qemu-hexagon | CodeLinaro clang 22 | 17 | CMake, Release | both (a pull request: boundary) |
| The amalgamation | GCC 13 | 17 | CMake over `catenae.cpp`, and the compiler alone | both (a pull request: boundary) |
| The notebooks, re-executed in `notebooks/requirements.txt`'s environment, and the scipy reference written again | GCC 13, Python 3.12 | 17 | CMake, Release, the shared target | boundary |
| Coverage | Clang 18 | 17 | CMake, Release | boundary |
| The cancellers' claims (`-DCATENAE_BUILD_CLAIMS=ON`, `ctest -L claims`), the nightly and on demand | GCC 13 | 17 | CMake, Release | boundary |
| The ratchet and the ceilings (`bench.yml`, six keys) | each key's | 17, 20, 23 (counts); 17 (sizes) | Release; MinSizeRel | boundary |

macOS builds C++17 alone (the maintainer's choice of 2026-12-04): its three standards in one job
had passed two hours, hosted macOS runners are scarce, and C++20 and 23 are built by GCC, Clang
and MSVC.
A pull request built C++17 alone on the Linux and Windows legs from 2026-12-05, and a push to
main all three. On 2026-12-10 the maintainer made the rest of a pull request's scope above, moved
C++20 and 23 to the nightly, and made a run on demand a pull request's unless its `like` input
names `push` or `schedule`, a second one on a branch cancelling the first (in all four
workflows). The account runs 20 jobs at once, and from 2026-12-08 to 12-10 its jobs kept 16.9
runners busy on average: a run on demand at all three standards was some 1,400 runner-minutes, a pull
request's 930, of which 368 were CTest one test at a time and 125 waf (run 48487242358). D2 is
checked by the nightly, and by `bench.yml`, whose workloads compile at all three on every run. A
change that should see every leg at both levels before it merges (a milestone's last pull
request, a change to the checks or to a leg) runs `ci.yml` on demand with `like: push`, and one
that should see C++20 and 23 with `like: schedule`.
A change to prose alone builds and measures nothing (the maintainer's choice of 2026-12-05): when
every file a push or a pull request changes is `PLAN.md`, `CLAUDE.md`, `NOTICE.md`, `STYLE.md`,
under `docs/` or a page of `guide/src/`, `ci.yml`'s first job, `changes`
(`scripts/prose_only.py`), says so and its other jobs are skipped, and `bench.yml` is skipped by a
path filter over the same list. `style.yml` and `docs.yml` still run, and check and build the
ones they read (the guide's pages, `docs/contracts/`, `docs/assumptions.md`,
`docs/deviations.md`); no workflow reads the rest. `README.md` and the guide's figures are not in
the list: a build compiles the first and a CTest check reads the second. `bench/README.md` is not
either, by choice: it is the harness's record.
`ci.yml`, `style.yml` and `docs.yml` each end with a gate, `CI gate`, `Style gate` or `Docs
gate`, which needs every other job of its workflow and passes when each passed, or was skipped by
its own condition (in `ci.yml`, a change to prose alone, or a job the nightly does not build; in
`docs.yml`, the deployment off main):
the one check of each that a protected `main` would require. `main` is not protected for now (the
maintainer's choice of 2026-12-08), so a change reaching it through a pull request whose three
gates passed is a convention; the workflows' comments speak of the gates as `main` requiring them.
`ci.yml` skips by a job and not by a path filter because a check whose workflow a filter skips
stays pending, which would hold a required check. `bench.yml` would not be required. The scripts' battery holds
each gate's `needs` to every other job of its workflow and `bench.yml`'s list to
`prose_only.py`'s; a new job is added to its gate's `needs` in the change that brings it.
The back-end legs fetch CMSIS-DSP v1.18.0 and CMSIS_6 v6.4.0 at pinned commits
(`scripts/fetch_cmsis.sh DIR`, then `-DCATENAE_FFT_Q15=cmsis ... -DCATENAE_CMSIS_DSP_SOURCE=`
and `-DCATENAE_CMSIS_CORE=` as it prints them); the M55's image places CMSIS-DSP's tables in the
board's DDR. The `constinit_dynamic` case is GCC's and Clang's only: on MSVC the macro is empty (DEV-001).
The battery is built with contraction off (`catenae_contraction`), as the compiled core is: the
numeric contracts are pinned there, and a header template under a consumer's flags may differ
by what a fused multiply-add moves. Two stages of another namespace join through
`catenae::chain(a) | b` or `using catenae::operator|;`: argument-dependent lookup finds
catenae's `|` only when one operand is a catenae type.

The harness (`bench/README.md`): `-DCATENAE_BUILD_BENCH=ON` builds the ratchet's workloads,
the size and stack probes (`version`; the example strip, whose memory, start-up and stack are
C1's pinned numbers; the strip as a heap object, the guide's strawman; and `c1`, every C1
stage in one float path, the link-stage gate's first image), the layout benchmark and the
link-gate fixtures; `scripts/icount.py` counts and gates the workloads against
`bench/baselines.json`, `scripts/icount.py --prefix catenae_layout_ --report-only` counts
the layout benchmark and gates nothing, and `scripts/ceilings.py measure` measures the probes
against `bench/ceilings.json`. A number is never typed in: it is copied from the CI run that
measured it, and the run is named in `bench/README.md`.

Where things are: `include/catenae/` and `src/` are the library (`src/handler/` the default
handler); `capi/` the C ABI (the manifest, the C header, a definitions file per notebook) and
`notebooks/` the executed notebooks, their bridge and `figures.py`, the figures' style and the
export of the guide's figures into `guide/src/figures/<notebook>/` (PLAN.md section 11.1: a
notebook is its page's measurement record and the source of its figures, each chapter at least
one); `tests/` the battery, with `tests/fixtures/` (the fixture stages, junction and
analyzer) and `tests/support/` (the check trap and the generic harness every stage runs);
`examples/` what the guide includes (its strip, three stages of the reader's own, the second with a
control and the third with a key, each with its battery,
the run-time graph the guide measures the chain against, a block stage bare and in
`steady<>`, whose trace `scripts/figure_steady.py` draws `guide/src/figures/steady.svg` from, a
CTest check failing when the committed figure is not what they draw, and a mailbox and a
`handoff` between threads; `racy_level.cpp`, the race they replace, is built and run only
under the thread sanitizer, by a check that passes only on its report); `tests/bare_metal/`
what only the Cortex-M legs build (a timer interrupt as the mailbox's poster and the
junction's producer); `docs/fit.md` CF's findings (its skeletons, `fit/`, were removed on
2026-12-03, C7 and C8 having replaced them); `bench/` the harness's workloads
and records; `cmake/` and `platform/` the targets; `tools/warnings/` the warning sets, read by
both builds; `tools/tablegen/` the table generators, whose outputs
`include/catenae/nyquist_tables.h`, `examples/fft_fir_tables.h` and
`include/catenae/detail/log_domain_tables.h`, `include/catenae/iir_tables.h`,
`include/catenae/bridge_tables.h` and `include/catenae/detail/control_tables.h` are and CTest checks
(`tablegen.TablesAreTheGeneratorsOutput`, `tablegen.FftFirTablesAreTheGeneratorsOutput`,
`tablegen.LogDomainTablesAreTheGeneratorsOutput`, `tablegen.IirTablesAreTheGeneratorsOutput`,
`tablegen.BridgeTablesAreTheGeneratorsOutput`, `tablegen.ControlTablesAreTheGeneratorsOutput`; the
asynchronous converter's banks, `src/async_bank_*.cpp`, `tablegen.AsyncBanksAreTheGeneratorsOutput`);
`tools/reference/` the generators of the converters' scipy references; `scripts/` the checks and the harness; `guide/` the mdBook source (`guide/print/` its print edition) and
`docs/Doxyfile` the reference's, over the headers and `docs/contracts/` (the stage, chain,
junction, mailbox and analyzer contract pages, the glossary, the card and requirement conventions),
`requirements/` the StrictDoc documents of the requirements, `docs/design/` the design documents
a stage is written from (`svf.md`, `fft_lengths.md`; `control.md`, D61's, its first part built;
`oscillator.md`, its fourth step's, D62's; `key.md`, the key's, D65's; `midi.md`, the MIDI queue's, D69's;
`breakout.md`, CB's plan; `caller_storage.md`, D67's; `feedback_delay.md`, D68's; `cancellers.md`, D70's,
every part built; and `joint_update.md`, its coupled core's, built),
`docs/assumptions.md` (AOU-nnn) and `docs/deviations.md` (DEV-nnn); `.github/workflows/` CI
(`ci.yml`, `style.yml`, `bench.yml`, `docs.yml`).
`docs/sketches/config-state/` is still throwaway evidence for the plan: none of the above
builds on it, and its own `verify.sh` and `measure.sh` still print what `PLAN.md` section 9
quotes. `docs/designs/` holds a stage's working design while it is built, with the models its
numbers come from under `docs/sketches/`, throwaway as the other sketch is; both go when the
stage's last pull request lands. There is none now: the leveler's, `agc.md`, went with its third.
