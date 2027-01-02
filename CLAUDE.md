# CLAUDE.md

Guidance for Claude Code when working in this repository.

## What this is

**catenae**: Chainable Audio Transforms for Embedded, Native & Accelerated Environments. A
C++17 library of audio processing *stages*, the *chain* that composes them, the *junctions*
that join chains across threads and clocks, the *mailboxes* that carry a value between
threads, the *exchanges* that carry a design that views a table and say when an earlier table is
free, and the *queues* that carry every item.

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
`trial/`: three of TapTools' kernels as throwaway stages on catenae's contracts, compared with
TapTools' own; its `svf` went when CS's landed, its `vco` when D62's oscillator did and its `delay`,
with the directory, when CD's feedback delay did (E22). Its findings, T1 to T14, each decided or
answered, are `docs/trial.md`, which names `681de78` as the last commit that holds the trial. Its third part is done too: the example's chains are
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
requirements `requirements/queue.sdoc` (CAT-QUEUE-003 its memory orders, Lamport's argument, 007 and
008 Limits: a `pop` that no `front` gave an item for, and a message of several items a full queue
splices); its
battery an image of its own, `catenae_tests_midi` (`tests/test_queue.cpp`, a million items between
two threads, each weakened order caught by the thread sanitizer), with the timer interrupt's
bare-metal test pushing into one too and six compile-fail cases (`queue_*`), one for each refusal's message; its ratchet row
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
`frame_clock.sdoc` and `midi.sdoc`, AOU-021, 022 and 025 (one translation is one group's) new; the
clock refuses a latency of 2^31 frames or more; the battery is `tests/test_frame_clock.cpp`
(every frame's edge over 2^32 ticks at six ratios, a torn read read again under two threads) and
`tests/test_midi.cpp` in `catenae_tests_midi`; on the Cortex-M legs two images of their own,
`catenae_midi_uart` and `catenae_midi_uart_small` (`tests/bare_metal/uart.cpp`), take a stream of 380
bytes through the board's UART under QEMU, its receive interrupt parsing, translating, stamping
and pushing, and a third, `catenae_frame_clock_interrupt`
(`tests/bare_metal/frame_clock_interrupt.cpp`), has the clock's audio side in SysTick's handler and
its reader in the main loop, run with `-accel tcg,one-insn-per-tb=on`; and the ratchet's five
producer rows are `bench/icount/midi_main.cpp`'s (`midi_isr_f32`, `midi_isr_two_f32`,
`midi_translate`, `midi_stamp`, `midi_stamp_behind`).
Its third part is written too: the helper. `play` (`catenae/play.h`) takes a chain's call as `process`
takes it, with its `sources` (`sources_of<Queues...>`, any queue whose item has a `stamp` and a
`what`; `sources<Capacities...>` for MIDI queues) and the counter's reading, publishes the buffer
to the clock and runs the chain up to each due item's frame, calling the caller's handler between
the pieces, bit for bit the same calls split by hand; it checks the whole call once at its entry by
the chain's codes and refuses one longer than the clock's latency with `check::call_above_latency`,
code 13 (D67's backing took 12 first); an item whose frame
has passed is applied where the call stands and counted in `sources::late`; a chain whose
`input_group` is above 1 does not compile. Its requirements are `requirements/play.sdoc`
(CAT-PLAY-001 to 010, its Limits 008 at f R behind an integer rate, 009 the four reasons an item is
late, 010 the signed distance's edge), AOU-010 reworded and AOU-023
new, and `docs/contracts/queue.md` has its section. The entry's checks are the chain's own,
`check_call`, which runs nothing, and the pieces run by `run_call`, which trusts them (`chain.h`,
CAT-CHAIN-033 and 034). Its battery is `tests/test_play.cpp` in
`catenae_tests_midi`, with seven compile-fail cases (`play_*`); `catenae_midi_uart`
now plays a voice by `play`, its counter SysTick, each packet handed over at its stamp plus the
latency or later and counted late, the chain cut there; and the ratchet's six rows are
`bench/icount/midi_play_main.cpp`'s (`midi_play_process_f32`, `midi_play_none_f32`,
`midi_play_1_f32`, `midi_play_split_1_f32`, `midi_play_16_f32`, `midi_play_split_16_f32`), their
baselines Bench run 50158465272's, the three `play` rows' 51348446614's, each `play` row's checksum its split's on every key.
Its fourth part is written too: the harness and the pages. `examples/midi_voice.h` and `.cpp`, a voice
played from a phrase of 58 MIDI 1.0 bytes, each byte parsed, translated, stamped and pushed as it
arrives and each callback of 64 frames played by `play`, whose handler opens a ramped `gain` at a Note
On, sets the pitch's `offset` and writes the frequency and cutoff controls from the packet's frame on
through two chains: every message lands 64 frames after its last byte. The C ABI has an eleventh kind
of row, `Q`, a chain played from a MIDI queue (CD's `BK` took the tenth): its state holds the frame
clock, the queue, the parser's and the translation's states and a late count beside the chain's, its
`_init` taking the clock's spec, `_feed` and `_push` the producer's, `_process` `play` with a
`catenae_c_handler` and its user pointer before the controls, `_dropped` and `_late` the counts
(CAT-CAPI-011, status 13, `CATENAE_C_CALL_ABOVE_LATENCY`); its section is `capi/midi_voice.cpp`, and
the battery plays the phrase through it bit for bit against `play`. The notebook
`notebooks/midi_voice.ipynb` plays the phrase with a handler in Python and draws it, and the same
phrase taken at each callback's start, 4 to 64 frames late; the guide's page, A voice from MIDI,
follows A voice, and Threads and clocks names the queue. The probe set `midi`, the voice played from
a queue and the producer's side, with `link_gate.MidiImageHasNoSoftwareDouble`, its ceilings Bench run
50293038462's; and the rest of `midi.md`'s section 8 (the
charter, the opening line, `PLAN.md` 7.5, 11.2's rule 6, 11.3's table, D61's sentence, CC's row,
section 13 and `control.md` 4.4).
What was built was audited on 2026-12-22 and 23, at `2c88668e` (`docs/audits/2026-12-22-midi-implementation.md`,
7 major findings among 52; the lead's checks are `docs/sketches/midi/audit-implementation/`). No wrong
output was found at the shipping level. Six of the major findings are tests that cannot fail for the
sentence they cite, and one is `play` making three of the chain's audit checks after a handler has run.
The maintainer took the record's ten choices as recommended on 2026-12-23, and what was built is
corrected by them and by every finding (`docs/audits/2026-12-22-midi-implementation-response.md` says
what was done for each): `play` makes the chain's whole entry once, before it publishes the buffer;
the clock refuses a latency of 2^31 frames or more; `min_center_max` takes one bit's 1 to all bits
set; a stamp that is no `std::uint32_t` does not compile; and the batteries fail for each of the
audit's mutants. The bridge's test, `tests/capi/bridge.py`, runs in CI's notebooks job.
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
for bit against a model written again from the requirements, its error against `double` for any
input (Q4.27's to 1.0) at most 0.5002, 8.5 and 1 of the last bit at rest and 0.5002, 11 and 1.2 in a fade
(CAT-DELAY-LINE-024 to 028; the weights' part over all 2^32 fractions,
`docs/sketches/delay_line_fixed/every_fraction.cpp`); the model the choices were measured on is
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
Its first part is written: the stage in `float` and `double`. `unit::frames` is the fifth unit and
`q23_8` a named format (`unit.h`, `sample_format.h`); `catenae/dc_blocker.h` is the default loop
stage, a zero at DC and a pole at 0.999, its gain 1 at Nyquist; `catenae/feedback_delay.h` is the
stage, its design `feedback_delay_design<S, Read, Chunk>` made in its own type by the compiled
designer (`src/feedback_delay_design.cpp`: the glide's two words and the tail's count of repeats),
its line a backing of `longest_frames` and the read's span, its reads `delay_line`'s weights
(`detail::delay_float_weights`, factored out with no bit moving), a glide a critically damped
second-order step on a signed Q32.32 read point, its feedback and mix ramped, the mix an
equal-power fit whose rows `tools/reference/make_feedback_delay_rows.py` writes in mpmath
(`tools/tablegen/feedback_delay_rows.h`, CI's `--check`, about four minutes) and
`tools/tablegen/feedback_delay_tables.cpp` carries into `detail/feedback_delay_tables.h`
(`tablegen.FeedbackDelayTablesAreTheGeneratorsOutput`); and `feedback_delay_control::frames`, its
time a control of `unit::frames`. Its battery is an image of its own, `catenae_tests_feedback_delay`
(`tests/test_dc_blocker.cpp`, `test_feedback_delay.cpp`, `test_feedback_delay_limits.cpp`, over
`tests/feedback_delay_support.h`, which holds TapTools' delay as a model in `double`, compared within
1e-5 of the peak in `float` and 1e-11 in `double`), with eleven compile-fail cases
(`feedback_delay_*`); its requirements are `requirements/dc_blocker.sdoc`, `feedback_delay.sdoc` and
`feedback_delay_tables.sdoc`; its ratchet rows `bench/icount/feedback_delay_main.cpp`'s, the probe
set `feedback_delay` with `link_gate.FeedbackDelayImageHasNoSoftwareDouble`, their baselines and
ceilings Bench run 50179671259's. Its battery found that a `glide_frames` changed mid-glide can
carry the read point past its range, which reads hold to it
(CAT-FEEDBACK-DELAY-008); the design's 4.3 says so of a fixed glide alone.
Its second part is written too: the pages. `examples/tape_echo.h` and `.cpp`, a tape-loop echo whose time a
host turns as a knob between calls, its repeats darkened by a `svf` low-pass at 3 kHz in its loop, its line two
seconds at 48 kHz bound at the reset; and beside it a chorus and a flanger, `feedback_delay_control::frames` each,
an LFO's chain (`emit` of a `tone`, `gain`, `offset`) making the time every frame, the flanger's chunk 8 so that
its least time is 9 frames. The C ABI has a tenth kind of row, `BK`, a chain that holds a backing and whose stage
takes a control, `_init` taking each backing and `_process` each control after `written` (CAT-CAPI-010), and its
section `capi/tape_echo.cpp`, the echo, the chorus and the flanger with their LFOs, and the feedback delay alone,
made from frames, and controlled in each read. The notebook `notebooks/tape_echo.ipynb` measures the repeats
through the loop, the mix's power, the glide's path and pitch, a moving read and its fold, and the flanger's comb
against its formula; the guide's page, A tape-loop echo, follows A line the caller owns.
Its third part is written too: fixed point, by the design's 8.2 and the maintainer's choices of 2026-12-17
(E25 to E27). In q15, q31 and Q4.27 a spec's fraction counts 2^-32 frames and its feedback and mix are Q1.30,
its longest time at most 8,388,607 frames, and the designer works in integers alone (the glide's word from w t in
Q3.61, the count of repeats a bound by bit-by-bit logarithms); a read's products are summed exactly and rounded
once half up, the repeats rounded toward zero so a line comes to rest, the glide's speed one `int64` at 32 + sigma
bits, taken to the new scale where a design of another sigma is taken up, the ramps by quotient and remainder,
the mix five rows in Q0.31 from the generator, and `dc_blocker` one section of the fixed biquad kernel. Its battery is `tests/test_feedback_delay_fixed.cpp` in
`catenae_tests_feedback_delay`, bit for bit against a model written again from the requirements
(`tests/feedback_delay_fixed_support.h`), its floor, its rest and its glide against `double` Limits
(CAT-FEEDBACK-DELAY-025 to 035, CAT-DC-BLOCKER-006 and 007, CAT-FEEDBACK-DELAY-TABLES-002); the model the
choices were measured on is `docs/sketches/feedback_delay_fixed/model.py`, throwaway evidence. Its ratchet rows
are `feedback_delay_*_q31`, `_q15` and `callmax_design_feedback_delay_q31`, and its probe set
`feedback_delay_fixed` with `link_gate.FeedbackDelayFixedImageHasNoSoftwareDouble`, their baselines
Bench run 50288154457's and the probe's ceilings, recorded again with the speed's rescale where a design is
taken up, Bench run 50335598205's.
**CH**, several reads of one line (D72, the maintainer's choices of 2026-12-18 and 2026-12-19 on issue
130, numbered when it lands), follows CD: the line over a backing made public, and a multitap over it.
Its design is `docs/design/taps.md` (the maintainer's H1 to H18), over a throwaway sketch
(`docs/sketches/taps/`: a patch that makes the line public and moves both stages onto it, a multitap
over it, and their counts in the ratchet's build on five keys); it was audited the same day
(`docs/audits/2026-12-18-taps-design.md`, 8 major findings among 46), the maintainer took the
record's nine choices as recommended (H9 to H17), the design and its sketch are revised by them
(`docs/audits/2026-12-18-taps-design-response.md`), and H18 kept its section 9 as written. Ahead of
it, and not its own, pull request 152 saturates `feedback_delay`'s read point in `float` and
`double` (H12). Its four pull requests are in CH's row, the line first.
Its first part is written: the line. `catenae/line.h` holds `line<S, Ch>`, an aggregate of the
backing's pointer, its length and the frame written next, with `bind`, `push`, `after`, `before`,
`frame`, `sum`, `read` and `rounded`, a read's time counted from a frame the stage names; beside it
the read's numbers (`delay_read_points`, `delay_read_before`, `delay_read_after`,
`delay_read_longest`), `line_frames_for`, `line_least_frames` and `line_most_frames`, and
`delay_weights`, with `delay_read` and `delay_line_read` moved there. It checks its indices at the
audit level alone; a stage holds each time to the line (AOU-024). `delay_line` and `feedback_delay`
keep theirs as `line`s (`line_type`, since GCC refuses a member named as its type), every pin of
both batteries the same bits. Its requirements are `requirements/line.sdoc` (CAT-LINE-001 to 011),
its battery `tests/test_line.cpp` in `catenae_tests_delay_line`, every read the line holds against a
model in every format; the cards' "reach" and "span" are `delay_read_before<Read>`; and the outside
project has a second stage, `outside::scrub`, which reads back through its own frames, frozen or
not. GCC 13 warned of an array bound at `-O3` in that stage, where it sees the backing's size, in
the read's branch around the line's end, so that branch steps by a less-than where the sketch's
compared for equality, no bit moving. Two loops in its place had silenced it too, and cost the
host 22 % on `feedback_delay_control_f32`. Through its state Hexagon's clang loaded the line's
length again after every frame's stores, and `delay_line_truncated_f32` rose 5.79 % (Bench run
50464406597), the design's section 11 stop; so `delay_line` at rest reads through a copy of its
line, as the card allows, its next frame written back, no bit moving. Its rows and ceilings come
from its Bench run (the design's section 9, item 14).
Its second part is written too: the multitap in `float` and `double`. The glide is
`detail/glide.h`'s, its two words made in `src/glide_design.cpp`, and `feedback_delay` glides by it
with no bit moving. `multitap<S, Ch, Taps, Read, Chunk>` (`catenae/multitap.h`) reads one line at
each of its taps' times, tap t's channel c the output's channel t Ch + c, its latency 0 and not
exact, its tail the longest time and the read's frames before it; its design,
`multitap_design<S, Taps, Read>`, is the spec and the glide's two words, at most 512 bytes (62
taps in `float`, 30 in `double`), and only a tap whose time is new takes a design up, gliding to
it or, at a glide of 0, jumping. A Hermite read writes a chunk of frames and then reads them tap
by tap through one copy of the line; the sketch's second copy for each chunk counts no less on
any key (the design's 3.6). A tap at rest is `delay_line`'s read bit for bit and a gliding tap's
point `feedback_delay`'s. Its battery is an image of its own, `catenae_tests_multitap`
(`tests/test_multitap.cpp`, `test_multitap_limits.cpp`, over `tests/multitap_support.h`), with
four compile-fail cases (`multitap_*`); its requirements `requirements/multitap.sdoc`
(CAT-MULTITAP-001 to 018, its limits 012 to 018: a moving read's error, the fold, reading
backward, the settling, the corner, `mix`'s dip, non-finite input); its ratchet rows
`bench/icount/multitap_main.cpp`'s, the probe set `multitap` with
`link_gate.MultitapImageHasNoSoftwareDouble`, their baselines and ceilings from its Bench run.
Its third part is written too: the pages. `examples/freeze.h` and `.cpp`, a stage of the reader's
own over the line, its input passed until a host freezes it and then the frames before the newest
played round as a loop at any speed either way, each time held to the line where it enters (its
battery `examples/freeze_battery.cpp`, in `catenae_tests_delay_line`); `examples/multitap_pattern.h`
and `.cpp`, `multitap | mix`, four taps at a pattern's beats, their times moved by a host between
calls and their places along the equal-power path, a new matrix every 64 frames, since `mix` ramps
coefficients and not a pan. The C ABI's sections are `capi/freeze.cpp` (`freeze`, `freeze_mono`)
and `capi/multitap.cpp` (`pattern` and `taps`, rows of the ninth kind, and `pan`); the notebooks
`notebooks/freeze.ipynb` and `notebooks/multitap.ipynb`; the guide's pages A line of your own, after
Writing a controlled stage, and Several reads of one line, after A tape-loop echo.
Its fourth part, fixed point, follows a model (`docs/sketches/multitap_fixed/`, throwaway evidence,
reviewed, which commit `5d14a8e` is the last to hold) and the maintainer's reading of it on 2026-12-23 (H19 to H25,
`taps.md` 5.1). The model found the two orders of the loop the same bits, a tap at rest
`delay_line`'s read and a gliding tap's point `feedback_delay`'s, and found the library's
fixed-point glide step leaving int64 for designs the designers accept, in `feedback_delay` itself.
Ahead of the fourth part, and not its own, the step is held in a pull request of its own (H19, H20):
`detail::glide_step_fixed` moves the point by `glide_moved` and holds the new speed to 2^61, and
the stage gives it its error from `detail::glide_error`, so no sum of it can leave int64
(CAT-FEEDBACK-DELAY-036, with 008 and 027 reworded); the battery's model holds the same, and
`tests/test_feedback_delay_fixed.cpp` runs the chain that carried the point past its word, both
ways, and the step at its corners. No bit moves where the step was defined; its two ratchet rows
that glide in fixed point and the probe set `feedback_delay_fixed` were recorded again from that
pull request's Bench run, 51376635260, on every key but `hexagon`.
In the same pull request the glide that never ended is mended in the same step (H26, the
maintainer's choice of 2026-12-23): from rest, a time 2^-20 frames or more away, to 1.42e-3 frames
at the longest glide, at a glide of 13,593 to 16,383 frames or of 19,222 and more, gave a speed
that rounds to 0 and stays 0, and such a speed is now one unit toward the time, so the point crawls
there, 2^-32 frames a frame, and the glide ends, the step changing nowhere else
(CAT-FEEDBACK-DELAY-027, its tests the band over every glide length and the frames the crawls end
on); the two rows that glide in fixed point and that probe set are recorded once more, on every
key, from the Bench run that counted the mend, 51403090592. CAT-FEEDBACK-DELAY-037 is a Limit
beside 035: past 035's glides and jumps a fixed glide rests on another frame than `double`'s,
2.8 % sooner at 480,000 frames over one frame and 53 % later at 48,000 frames over 6.7e-6 frames,
four measured glides and no bound; and 035 says that a glide of its own range can end the frame
after `double`'s.
The fourth part is written too: `multitap` in q15, q31 and Q4.27 (`taps.md` 5.2), its fractions
2^-32 frames, its designer and its glide in integers alone, at most 61 taps. Each tap keeps its own
glide's word, and a new time takes its speed to the new word's scale before the word; every read is
frame by frame there, Hermite's too, where `float` and `double` read Hermite tap by tap. Its battery
is `tests/test_multitap_fixed.cpp` in `catenae_tests_multitap`, bit for bit against a model written
again from the requirements, whose glide is the feedback delay's battery's
(`tests/feedback_delay_fixed_support.h`); its requirements are CAT-MULTITAP-019 to 024, the last
three limits: a gliding point within 2e-6 + G 2^-33 + J 2^-32 frames of `double`'s, G the glide's
length and J its jump, a point more than 2^31 frames under its time, and the corner. Its ratchet rows
are `multitap_*_q31`, `_q15` and `callmax_design_multitap_q31`, and its probe set `multitap_fixed`
with `link_gate.MultitapFixedImageHasNoSoftwareDouble`, their baselines and ceilings Bench run
51475970650's. In `float` the glide's two words are written to a tap a member at a time: copied as a struct
they cost `multitap_truncated_f32` 8 % on the M4F and the M33.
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
`docs/sketches/agc/`), where its audits in `docs/audits/` find them. By D66 it left the library with
the dynamics on 2026-12-18 (CB's eighth part, below); `fdbd0bb` is the last commit of `main` that holds it.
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
(`scripts/check_fft_namespace.py`). And the examples, the guide and the bench are held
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
in the change that brings it. The examples are written in the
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
`ramp_frames`), each frame's rows computed from the goal and not accumulated, and in `float` and
`double` each coefficient read in the frame its product is used, b1 and a1 a frame ahead and b2 and a2
two (the maintainer's choice of 2026-12-31), so a frame's output is direct form I's by its own rows, the
next two frames keep theirs when a design is set, and a length below 3 is 3; after the ramp it is
`biquad` of the new filter. A length set shorter than what a running ramp has left gives its rest
that length, so the tail the design reports covers any ramp that is running (the maintainer's
choice of 2026-12-05, CAT-RAMPED-BIQUAD-006). Its header was written in the moved form and its
requirements are the third StrictDoc document (`requirements/ramped_biquad.sdoc`), its limits
measured and pinned there (CAT-RAMPED-BIQUAD-011 to 013, 015 and 021 to 023): a constant left by the
rows' rounding alone, a change of a cut's order between odd and even included; a short ramp to a low
corner loud under a tone above it, where `biquad`'s step is quieter; a tone heard through a change of
order, where a host's fade of two `biquad`s, the new one run ahead, is quieter; rows between two filters
that are no design and can be louder than either, and a jump that can be; stability while they move,
which is not proven; and coefficients further apart than the format's largest value, whose ramp is not finite. Its ratchet rows are
`ramped_biquad_rest`, whose output is `recursive`'s, and `ramped_biquad_ramp`, a new filter before
every block.
Then the maintainer's choices of 2026-12-06, on an exploration whose findings are
`docs/sketches/fixed-ramp/` (R1 to R14, throwaway evidence as the third band's are), in one pull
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
leveler's in fixed point Bench run 47907675227's. Clang 22.1.8 drops the last frame of a loop it
unrolls in part and leaves half way through (findings R14, found by the nightly in
`steady(octaves_to_frequency)` at the audit level); the maintainer chose (2026-12-28) to build
Hexagon's audit level with `-mllvm -unroll-allow-partial=0` (`cmake/hexagon-linux-musl.cmake`) and
the shipping level as it was.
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
`detail/log_domain.h`, `detail::check_audit`); new text uses these. The stages left in its eighth
part, below, and the text above that describes them is the record of what was built here. Its plan is `docs/design/breakout.md`, over two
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
two bands. No band split was asked of catenae, which D76 amends (**CQ**, below). The key's fourth
pull request is split, catenae's half (the harness's checks of a key, a keyed example with its page
and notebook, the C ABI's eighth kind of row, the probe set `key`) taken up ahead of the MIDI queue.
The seam's corrections from the audit are made: an audit check's condition is an argument, evaluated at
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
every leg; its licence is as catenae's, none. Its roadmap ran the gate, the broadcast chain,
the ducker, the multiband compressor, his own choice, the last now ahead of the ducker by D76. Its `main` is seeded, by his permission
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
The proof is whole, and the maintainer decided on 2026-12-17 that the stages leave (the plan's E36): the removal's
three parts follow, the workshop's second part here, catedyn's pages and probes, then the removal. What the gate found in
the carried code (F14, a fixed-point release whose first step floors to 0, and F15, the ratchet's comment) is catedyn's,
mended there once its copy is the source (E37); until then catenae's copy is not changed for them.
Its seventh part is written too, the workshop's second part. The probe sets, their calls, the probes' prefix and
roots' namespace, the core's libraries, the record and its page are `workshop.toml`'s `[ceilings]`, and
`scripts/ceilings.py measure` and `docs` take `--root`; `link_gate.py` needed nothing. The C ABI's names are pasted
under a prefix, `catenae_c_` for catenae's (`capi/catenae_c_abi.h`, `catenae_c_entries.h`), and `catenae_c.cpp`
compiles the library's five functions for another manifest by `CATENAE_C_HEADER` and three more macros; catenae's
exports did not move. `notebooks/catenae_py.py` loads a library by its path and prefix, `scripts/notebooks.py` runs
another tree's notebooks with `--root` and `scripts/build_site.sh DIR` builds another tree's site, the requirements
of each tree its `workshop.toml` cites beside its own and its links read against its guide's `site-url`. The consumer's
project proves them: its probe set `trim`, measured by its own `workshop.toml` on the Cortex-M legs
(`outside.ProbesAreMeasured`, `outside.ProbeHasNoSoftwareDouble`), and its shared target `outside_c` under the
prefix `outside_c_`, run from C11 and through the bridge (`outside.ItsCAbiRunsFromC`, `outside.ItsCAbiRunsFromPython`).
Its eighth part is written too: the removal. `compressor`, `limiter`, `expander`, `agc` and `detect`, with their
designs, kernel, designer, batteries, compile-fail cases, requirements, examples, guide pages, notebooks, C ABI
sections, ratchet rows and probe sets, are gone from catenae (the plan's 3.1); `fdbd0bb` is the last commit of `main`
that holds them, and catedyn's copy is their source. What stayed and named them is reworded (the plan's 3.3): the
Fixed point example's codec path is the unpack, the 20 Hz high-pass, a trim of 0.5 in Q4.27 and the pack, in q31 and
in float, with three corners taken from octaves to frequencies by the log domain's `log2_q7_24` and
`octaves_to_frequency` in q7_24 (`examples/fixed_point.h`, `.cpp`), the C ABI's row `octaves_q31` beside the path's
and the notebook measuring both; the ratchet's rows `codec_path_q31` and `codec_path_f32`
(`bench/icount/codec_path_main.cpp`) count the path; the probe set `dynamics_fixed` is `gain_fixed`, the q31 gain
and the mid/side mix, with `link_gate.GainFixedImageHasNoSoftwareDouble`; the designers' probes hold no dynamics
(the two rows' baselines and the three sets' ceilings Bench run 50377860390's);
the tests, requirements and contract pages that took a dynamics stage as an example take one that stays (a fixture
`weighted` in `test_designs.cpp` for a design that holds a stage), and AOU-016 is withdrawn, its number not used
again. The traits' private header of member detection is `detail/detector.h`. D66's amended rows say what happened. What the names still match is listed, each with its reason, in
`docs/design/breakout_names.md` (the plan's rule 7), with the search that finds nothing else.
And one thing since, which catedyn's broadcast chain asks (its Y17, the plan's F20): BS.1770-4 Annex 2's
interpolator is public, `catenae/true_peak_interpolator.h`, `true_peak_interpolator<S>` with its `point_type`, its
`taps` and `points` of a channel's last 12 frames (CAT-TRUE-PEAK-INTERPOLATOR-001 to 004), so a stage outside reads
the points the meter reads; `true_peak_meter` reads its `taps`, its instructions what they were on every key, its tests in `catenae_tests_analyzers`.
**CN**, Getting started (D70, the maintainer's choices of 2026-12-17 over the spike
`docs/sketches/getting-started/`, its findings G1 to G11), is under way: a fourth document beside
the guide, five pages of at most 600 words each that take a newcomer from nothing to a sound
(a first sound, a bass line, the same in a host's callback, the library's `feedback_delay`, a
stage of the reader's own, a VCA), written by D53's rule, over a `tutorial/` project that opens
a sound card through RtAudio; before C9, which waits for all of it. `gain` takes no control (G7,
chosen and withdrawn the same day). Its first part is written: a generator's type names what
holds it (G3), by a design note of its own, `docs/design/generator_name.md`, over a throwaway
sketch (`docs/sketches/generator-name/`), read by two reviewers, the second the revision
(`docs/audits/2026-12-17-generator-name-design.md`, 4 major findings among 9, then 2 among 8),
and decided the same day (its N1 to N8 and R2 to R10, then R11 and R12). An `emit`, an `overlay` and a `tap` with
no name answer to the type of what they hold: `stage<G>()`, `stage_state<G>()`,
`apply_design<G>()`, `latency_before<G>()` and a call's `control<G, Unit>(values)` find the
holder, the published entry still the holder's own, so no chain's type moves
(CAT-EMIT-005, CAT-OVERLAY-005, CAT-TAP-005). A type finds one stage or is refused, and none
is preferred (R11 and R12, the maintainer's choices on reading the pull request, in place of
R9's "a type or a name first"): `stage<T>()`, `stage_state<T>()`, `apply_design<T>()` and
`latency_before<T>()` do not compile where `T` is the type or the name of one stage and a holder
with no name beside it holds a `T`, nor does a lookup that would find a holder where a call's
control or key of `T` reaches another stage, each message saying to name the holder
(CAT-CHAIN-016, CAT-CHAIN-023). The first refuses lookups that compile on `main`; a name hides what
its stage holds (CAT-NAMED-002). One type or name finds one stage with a control or a key, by
every type a stage answers to, where no order can be given (CAT-CONTROL-004): two holders with
no name over one controlled generator type, such a holder beside a controlled stage named by its
generator's type, and a controlled stage named by another's whole type, which the library let
through, are refused, each remedied by a name. And a holder takes its held thing's design, whole
or not at all (CAT-EMIT-006, CAT-OVERLAY-006, CAT-TAP-006): made from exactly its
`design_type`, at the default seed, with the held thing's `design()` and `set_design()`. The
mechanism is private, specialisations in `detail` for the library's holders (three then, and
`steady` since CV's first part; `holds_a`, `entry_key`, `held_design` in `chain.h`); a holder
written outside is given a name. Its battery
is `tests/test_held_type.cpp` in `catenae_tests_control`, with sixteen compile-fail cases
(`held_type_*`, `control_stage_named_by_a_named_type`, `chain_latency_before_none`), the six that
pinned the reworded messages' openings now pinning their new words too. The examples, the bench and the
C ABI that name an emit keep their names; the first code in the short form is Getting started's.
Its second part is written too: the two frequency helpers (G4). `catenae/frequency.h` has
`cycles_per_sample(hertz, rate)`, what a design or a spec takes, and
`fraction_of_nyquist(hertz, rate)`, what a control of `unit::frequency` takes, each `constexpr`
and one division in the type `hertz` is written in, `float` or `double`, which is the type it
returns; the rate is any arithmetic type, converted inside; an integer `hertz` and a rate that is
not a number are refused, each message alone; neither checks a range, and neither makes a
control's q31. The header is the umbrella's and not `catenae/stage.h`'s. Its requirements are
`requirements/frequency.sdoc` (CAT-FREQUENCY-001 to 003), its tests `tests/test_frequency.cpp` in
`catenae_tests_surface`, with three compile-fail cases (`frequency_*`), and the glossary has the
two units' row. The examples and the guide keep the quotients they have; the first code that
calls the helpers is Getting started's.
Its third part is written too: a spec's defaults and a status in words (G5). Fifteen specs'
members have defaults in their headers, as `async_servo_spec`'s had: `Spec{}` is made by its
designer in every format the stage has and is what its name says, a frequency, a time or a rate
among its values a conventional one at 48 kHz (1 kHz as 1/48 of a cycle per sample, 10 ms as 480
frames; the maintainer's choice of 2026-12-18), each spec's comment saying what it is, and a
member whose zero means none (a ramp, a fade, a glide, a hold, a knee, a gain in dB) still zero
(CAT-STAGE-027, pinned by `tests/test_designs.cpp`). The maintainer read the values on
2026-12-18 and set the echo's repeats at 0.8, in Q1.30 the nearest word. The dynamics left for
catedyn before this landed, so their four specs' defaults are catedyn's to take: the three the
change had written, and `agc_spec{}` as a microphone's leveler, the maintainer's choice the same
day in place of the stage that does nothing (`PLAN.md` section 13 has the values).
`svf_control_range`'s zero stays the spec's own corner. `status_words(status)` (`expected.h`,
CAT-EXPECTED-007) is a status's name and what it means, a string constant for a program to print,
"not a status" for a byte that is no code's. A new spec gets defaults by the same rule, and a
spec written by position still names every member. The one place that leaned on a default's zero,
the chorus of `examples/tape_echo.h`, names its feedback. With defaults on `svf_spec`, whatever their
values, GCC at `-Os` keeps `from_spec` out of line in the `designers` probe, which reads no design:
its `svf` figures, the designer unchanged, are Bench run 50440547929's (`bench/README.md`).
Its fourth part is written too: `tutorial/` and the five pages. `tutorial/` is a project of its own
that adds the checkout, as a reader's does: `first_sound.cpp`, `bassline.cpp`, `bassline.h` with
`live.cpp` (RtAudio 6.0.1 fetched at its commit; `-DTUTORIAL_LIVE=OFF` leaves it out), `echo.cpp`
(the bassline into `feedback_delay`, its line a `std::vector` bound at the reset) and `vca.h` with
`bassline_vca.cpp`, each writing a WAV file by `wav.h`, flushing subnormals on its thread by
`flush_to_zero.h` (AOU-008: the audit level stops one that does not) and linking the tutorial's own
handler, `check_failed.cpp`, which prints the failed check's code and stops
(`tutorial.a_failed_check_says_which`, over `short_output.cpp`, which no page shows), and `same_sound.cpp`, the check that step 3's
callbacks of 256, 1, 480, 63, 512, 1024 and 7 frames write step 2's file bit for bit; the steps link
`catenae::contraction`, without which two programs' bits differ where GCC fuses a multiply and an add.
CTest builds it at the build's standard under the test warnings as errors and runs each step and the
check (`tutorial.BuildsAndSoundsTheSame`, `-L tutorial`); the Cortex-M boards run step 1 and build the
rest, 4 MB of data (the M55's 2) holding its 1.5 MB and no other step's 6, which stands (the
maintainer's choice of 2026-12-23). `ci.yml`'s hosted job compiles `live.cpp` on a push to
main on Linux GCC, macOS and MSVC (`scripts/ci_scope.py`'s `live`). The pages are
`guide/src/getting_started/`, the guide's book's first part, 600 words each (`check_budgets.py`),
written by D53's rule; the guide's About page points to them first, and they have a print edition of
their own (the maintainer's choices of 2026-12-23, D46 as it now reads): `guide/print/build.sh` sets two
PDFs from the one book, `catenae-guide.pdf` and `catenae-getting-started.pdf`, `scripts/build_site.sh`
builds both and puts them at the site's root, published with the site, and the About page and Getting
started's first page link to them. The chapter on a library built on
catenae is catedyn's own Getting started (its Y16).
**The cancellers** (D71, the maintainer's choices of 2026-12-18, numbered when it lands): MuTap's
echo and feedback cancellers, built as stages on the branch `AEC` (CX, its design
`docs/design/cancellers.md` there), move once from its head `4a3c42d` to `tap/cat-af`, a library
of their own written on catenae as catedyn is, in namespace `cat_af::`; `AEC` does not merge into
`main` and stays as the record. `frequency_shifter<S, Ch>` (`catenae/frequency_shifter.h`,
`src/frequency_shifter.cpp`) stays: MuTap's structure over a Hilbert pair the table generator
designs (`hilbert_pair_design` in `iir_tables.h`, a half-band rotated by a quarter of the rate
after Regalia, Mitra and Vaidyanathan), its battery an image of its own,
`catenae_tests_frequency_shifter`, its requirements `requirements/frequency_shifter.sdoc` and
CAT-IIR-TABLES-004. The seam: `catenae/xorshift.h` is public (CAT-XORSHIFT-001 to 003), `noise`
and `pink_noise` drawing from it with no bit moved; `check::argument_out_of_range` is code 14 (the
MIDI helper's `call_above_latency` took 13 first); the FFT back ends' word is public,
`CATENAE_FFT_NAMESPACE` (CAT-ABI-004), where the private
`CATENAE_DETAIL_NAMESPACE_FFT` was, `tests/consumer/` holding a function in it that does not link
for other back ends, by `catenae_add_link_core`; the controlled filter's tangent is public,
`svf_fit_g` (`svf_controlled_design.h`, CAT-SVF-CONTROLLED-DESIGN-010), no bit moved; and
`catenae_add_test_image` takes `TIMEOUT`,
`EMULATED_TIMEOUT`, `TEST_PREFIX` and `NOT_ON_SITE`, which `tests/consumer/` uses and checks. Three tools were mended with them: the trace refuses a
test defined twice, the ceilings' bound of the runtime's routines charges a branch into another
routine's body to that routine and counts `sb` and `sl` as core registers, and the site runs its
images four at a time (`CATENAE_SITE_JOBS`). Then the C ABI took a twelfth kind of row, `E`, an
entry's event sent to its state between calls (CAT-CAPI-012, `send()` in the bridge), which the
cancellers' feedback notebook drives as a host does; catenae's own manifest has none, and the
consumer's project's `delayed` pins it from C, from Python and against its chain
(`tests/consumer/tests/test_capi.cpp`). Every manifest's sections take one more argument, `E`, after the MIDI queue's `Q`.
**Pitch** (D73, the maintainer's choices of 2026-12-23 and 2026-12-30 on issue 132, numbered when it
lands): a pitch shifter (TD-PSOLA, a phase vocoder with its LPC envelope) is a library's, written on
the public surface, as the charter had a process with its own framing, and a pitch detector is that
library's too, the choice of 2026-12-30, which replaces the earlier one that it was catenae's:
`tap/catinuum`, a library for pitch and time, on catenae as catedyn and cat-af are, its repository
made that day, its first pull request YIN by D75's design (below).
`PLAN.md` section 13 has what a reading of DspTap's three found such a library to meet (no unit
for a transposition, issue 133; no control at or after a segmented stage; an LPC that reads the
segment in time).
**The detector** (D75) is designed and is not catenae's to build: `yin<S, Ch, Longest, Hop,
Window>`, steps 1 to 5 of de Cheveigné and Kawahara with the period read by a 16-lag sinc, behind a
chain of the caller's that brings any rate near 12 kHz. Its design is catinuum's
`docs/design/yin.md` (the maintainer's Y1 to Y12 of 2026-12-26 and 2026-12-27, and Y13 and Y14 of
2026-12-30, the move and the detector cleared), over a throwaway sketch (`docs/sketches/yin/`
there), read twice (`docs/audits/2026-12-26-yin-design.md` there) and revised by what was found,
and the maintainer decided it on 2026-12-27. The three were written here and catinuum carries them,
its first pull request having taken them from `528ee164`; they are gone from catenae, the
maintainer's choice of 2026-12-31, and that commit of `main` holds them as they stood here. C9 does
not wait for the detector. No code of it was to be written, here or in catinuum, until the
maintainer said that a reading by someone qualified was done, which included looking up FR 2825505
at its register; **on 2026-12-30 he said that the detector is cleared, and its code may be written,
in catinuum.** The partitioned FIR's hold (CV, below) is its own and is not changed by it.
**CP** is what of it was catenae's, and is done: the analyzer contract's mend, the maintainer's
choice of 2026-12-26: an analyzer that declares a public type named as a stage's backing, `controls` or
`key_port`, or a `hop_frames` of 0, does not compile, each with its own message, and its hop and
window are constants (CAT-ANALYZER-004 and 005); its results are the same bits under any split and
over whatever its storage held (CAT-ANALYZER-006 and 007); a tap over an analyzer that rests at zero
is zeroed where it stands, with no second state on the stack (CAT-TAP-007, its test a source that
Clang builds at `-O0`, `tests/test_tap_reset.cpp`); and the generic checks of an analyzer are public
and provisional, `catenae_test/analyzer_harness.h` (CAT-OUTSIDE-004, `docs/contracts/outside.md`),
which each of the library's analyzers runs and the consumer's project runs over one of its own,
`outside::crossings`.
**CV**, a response of any length (D74, the maintainer's choices of 2026-12-23 to 2026-12-25 on issue
131, numbered when it lands), comes before C9: `partitioned_fir<S, In, Out, Hop, Change>`, a matrix
of paths each convolved with a response whose length a host learns at run time, its partitions 3
hops of taps, its input's spectra a ring on a backing and its responses' a table the design views by
a view whose length is a number, `sized_table_view<T>`; and `exchange<T>` with `exchange_slots<N>`,
by which a control thread hands over a design that holds a view and learns when its table may be
written again, a fourth place where two threads meet. Its design is `docs/design/partitioned_fir.md`
(the maintainer's V1 to V23, Q1 to Q14 and R1 to R9, and its N1 to N41 as written), over throwaway
sketches (`docs/sketches/partitioned_fir/`); it was audited on 2026-12-23
(`docs/audits/2026-12-23-partitioned-fir-design.md`, 3 major findings among 66), the design and its
sketch are revised by the answers and by every finding
(`docs/audits/2026-12-23-partitioned-fir-design-response.md`), and the maintainer decided it on
2026-12-25. **No code of the stage is written until the maintainer says that a reading by someone
qualified is done.** On 2026-12-30 the maintainer had the exchange built ahead of it, with the
`settled(state)` that `fft_fir` gains and `steady` passes on (V23). Its six pull requests are in CV's
row, the change to `steady` first, which did not wait.
Its first part is written: `steady` and a holder's name, by a note of its own,
`docs/design/steady.md` (R4 to R6, its W1 to W13 and its Q1 to Q4), over a throwaway sketch
(`docs/sketches/steady/`). `steady` is in place only where its configuration's two ports are one
type and out of place where they differ, so it holds a region that widens and a multitap of any
count of taps (CAT-STEADY-001, CAT-MULTITAP-011). With no name it answers to the type or the name of
the stage it holds, as an `emit` does to its generator's type, and takes that stage's design, whole
or not at all: over a stage its design alone does not make, the tape echo's, it has none, and
`inner()` reaches the stage (CAT-STEADY-007 and 008). A holder's name binds the one backing inside
it, `backing<Name>(values)` (CAT-NAMED-005). And a lookup that would find a holder by what it holds
is refused where a backing of that type or name reaches another stage, as it was for a control or a
key (CAT-CHAIN-016). `control<Name>` and `key<Name>` over a named holder are an item of their own,
not built (`PLAN.md` section 13).
And a mend beside it, which does not wait for `partitioned_fir` either: a mailbox refuses two values
it had let through, since `holds_view` is now true of a `fir_design` that views its table (CAT-FIR-DESIGN-003)
and of `fft_plan<S>`, whose length is known when it runs, on every engine (CAT-FFT-014), and an
`expected`, a `map`, an `emit` and an `overlay` say what they hold says (CAT-EXPECTED-008,
CAT-MAP-002, CAT-EMIT-007, CAT-OVERLAY-007); a `tap`'s is CQ's (MB69).
Its third part is written, ahead of its second: the exchange. `catenae/exchange.h` has `exchange<T>`,
two of the mailbox's triple buffers (`catenae/detail/triple_buffer.h`, factored out of `mailbox.h`
with no instruction of the mailbox moving), a design with its 64-bit generation one way and a
generation back, and `exchange_slots<N>`, the control thread's record of its N tables. The audio
thread makes one call before a run, `take_into(stage, states...)`, which names every state that runs
through the stage; a table may be written again once a design posted after the one that views it was
taken and every state named answers `settled(state)`, which `fft_fir` gives as always true
(CAT-FFT-FIR-008), `steady` passes on (CAT-STEADY-009) and no stage is asked for by its contract.
Its requirements are `requirements/exchange.sdoc` (CAT-EXCHANGE-001 to 013, its limits from 011: the
rate a fading stage takes designs at, the exchange's own reset beside slots, what it cannot see),
its page `docs/contracts/exchange.md`, its assumptions AOU-028 to 032, and code 14 a slot's number
that is none. Its battery is an image of its own, `catenae_tests_exchange`
(`tests/test_exchange_model.cpp`, every interleaving of the two sides over the code itself;
`test_exchange.cpp`; `test_exchange_threads.cpp`, whose race under the thread sanitizer is
`exchange_state_elsewhere.cpp`), over the fixture `table_reader.h`, with a timer interrupt as the
audio side on the bare-metal legs and nine compile-fail cases (`exchange_*`); its ratchet rows are
`bench/icount/exchange_main.cpp`'s, their baselines Bench run 52761743734's.
**CQ**, bands (D76, the maintainer's choices of 2026-12-23 to 2026-12-28, numbered when it lands),
comes before C9, which waits for all of it and for catedyn's first pull request on the holder: lists
of band centres; `crossover<S, Ch, Bands, Order, Redesign>`, whose bands stand side by side as
channels and sum to the input through an all-pass, in a static form and one that ramps to a new
design, `redesign` in its type saying which; `band_sum`; `each_band<Stages...>`, a stage of any kind
in each band, and `multiband`, an alias for the three in a chain; `filter_bank`, a band-pass at each
centre in the same two forms; and `band_meter`, an analyzer over it. The multiband compressor is
catedyn's, on that holder. So D76 amends what the breakout plan's E12 said, that no band split is
asked of catenae, and E34's roadmap, where the multiband compressor comes forward to follow the
holder, ahead of the ducker, as both rows and what repeats them now say. Its design is
`docs/design/multiband.md` (the maintainer's MB1 to MB79, and MC40 and MC44 of catedyn's), over a
throwaway sketch (`docs/sketches/multiband/`); it was audited on 2026-12-25
(`docs/audits/2026-12-25-multiband-design.md`, 2 major findings among 48), the design and its sketch
are revised by the maintainer's answers and by every finding
(`docs/audits/2026-12-25-multiband-design-response.md`), and the maintainer decided it on 2026-12-28.
Its nine pull requests are in CQ's row, in two runs, the crossover and the holder and then the bank
and the meter.
Its first part is written. `catenae/bands.h` has the lists: `bands<R, N>`, N centres
in hertz and a Q each, and `normalized_bands<R, N>`, the same in cycles per sample, a type of its
own; `standard_bands<N>(low, high)`, the exact base-10 centres between two nominal labels, matched
exactly from 1 Hz to 100 kHz, `spaced_bands<N>(low, high)`, any count log-evenly through the two
numbers, and `explicit_bands`; and `at_rate<S>()`, `crossover_frequencies()` and `band_edges()`.
Every one is a constant expression in the list's own type, with no maths library, its powers of ten
51 constants the battery checks against the formula (CAT-BANDS-001 to 013, 006 a Limit, a spaced
list's drift between its ends). `catenae/redesign.h` is `redesign { steps, ramps }`
(CAT-REDESIGN-001). Their battery is an image of its own, `catenae_tests_crossover`
(`tests/test_bands.cpp`, `test_redesign.cpp`), with twelve compile-fail cases (`bands_*`) and
`link_gate.BandsImageHasNoSoftwareDouble`. The labels were read against ISO 266:1997's table 1;
IEC 61260-1:2014's Annex E, its own table of them, was not read, and the maintainer accepted the one
in the other's place on 2026-12-28. And the 512 bytes are each stage's
and not what holds them: `is_size_exempt<T>` (`stage_traits.h`), public, is a chain's by default,
true of `parallel`, and in `steady`, `named` and `feedback_delay` that of the stage they hold
(CAT-STAGE-007; AOU-026, an outside author's promise). The seam is `svf`'s
advance apart from its mix: `svf_advance` (`detail/svf_kernel.h`) moves a section's states on and
returns its two nodes, in `float` and `double` and in both fixed forms, and `svf_frame` mixes them, no
bit moving. The fixed advance over 64-bit states is `CATENAE_CLANG_ALWAYS_INLINE` (`compiler.h`):
under GCC, forced, one of `svf`'s q31 rows rose past the ratchet's tolerance on three keys, and under
Hexagon's clang, left to choose, fourteen did, either of which would have sent MB39 back by the design's
section 16. No pin had held the fixed kernel's bits, and one does now (CAT-SVF-041,
`tests/support/svf_fixed_fingerprints.h`). Over it, private, `detail/band_nodes.h` has a section's low,
band and high nodes, `svf`'s in value while they are finite, the first-order section, and the
sections of a split's side and of its all-pass for orders 1 to 16 (CAT-BAND-NODES-001 to 008, its
battery `tests/test_band_nodes.cpp` in the same image), and `src/svf_design_parts.h` the tangent
and the Butterworth Qs the designers share.
Its second part is written: the crossover and the band sum, in `float` and `double`.
`crossover<S, Ch, Bands, Order, Redesign>` (`catenae/crossover.h`) writes 2 to 16 bands side by side,
band b's channel c its output channel `b * Ch + c`, by Linkwitz-Riley pairs of order 4 or 8 in a tree
whose branches are compensated (`detail/crossover_kernel.h`, over `detail/band_nodes.h`'s sections),
so the bands sum to the input through one all-pass; every other order and every fixed format is
refused in words that say what there is. `redesign::steps`, the static form, runs a
`crossover_design`, each crossover's words and the numbers its stage reports, and rests at zero;
`redesign::ramps`, the default, runs a `ramped_crossover_design`, that and `ramp_frames`, which is
always written, 0 for a jump, each crossover's `g` moving linearly and its other words derived from it
frame by frame; at rest it is the static form bit for bit with contraction off, and the static form is
its oracle. The designs (`catenae/crossover_design.h`) are made from a `crossover_spec`, the
frequencies in cycles per sample, 0.49 at most, written or taken from a list by `from_bands()`: by the
compiled designer (`src/crossover_design.cpp`), for each type and working in it, or by
`from_table()`, a constant expression. `band_sum<S, Ch, Bands>` (`catenae/band_sum.h`) adds the bands
from the lowest up, and `splits_into_bands<T>` (`catenae/splits_into_bands.h`), a trait an outside
author specialises, is the count of bands a stage writes side by side. Their battery joins the lists'
in `catenae_tests_crossover` (`tests/test_crossover.cpp`, `test_crossover_design.cpp`,
`test_crossover_ramp.cpp` and `test_crossover_limits.cpp`, over `tests/crossover_support.h`); their
requirements are `requirements/crossover_design.sdoc`, `crossover.sdoc`, `band_sum.sdoc` and
`splits_into_bands.sdoc` (CAT-CROSSOVER-DESIGN-001 to 026, its limits from 023; CAT-CROSSOVER-001 to
047, from 033; CAT-BAND-SUM-001 to 006, its limit 006; CAT-SPLITS-INTO-BANDS-001 to 005), with 29
compile-fail cases (`crossover_*`, `band_sum_*`). `tools/tablegen/band_tables.cpp` writes the words and numbers a table design
is made from, its first output `examples/three_bands_tables.h`; the ratchet's rows are
`bench/icount/crossover_main.cpp`'s and `callmax_design_crossover`, and the probe set is `crossover`,
with `link_gate.CrossoverImageHasNoSoftwareDouble`, their baselines and ceilings Bench run
52453364036's.
Its third part is written: the holder of bands and the multiband. `each_band<Stages...>`
(`catenae/each_band.h`) runs a stage a band, each on its own channels of one port, nested `parallel`'s
output bit for bit from one level: a chunk at a time and in it a band at a time, through one buffer
that the bands take in turn, so its buffers do not grow with their count. It aligns by type, each
band ahead held back to the latest on its output, and a band of no exact latency is refused there;
`each_band_by_caller<Stages...>` holds none back. A band is found as a chain's stage is, two hops from
the chain (`apply_design<low>(stage<1>(chain), design)`), a band's backing is carried, and a control or
a key in one is refused. `multiband<Crossover, Stages...>` (`catenae/multiband.h`) is an alias of the
chain `crossover | each_band<...> | band_sum`, made by `multiband_of(crossover, stages...)`, and
`multiband_by_caller<...>` the same over the other holder; the alias and the maker refuse what the
chain written out does not, a band that is not the crossover's width and a first part that does not say
it writes bands, and ahead of the holder what the holder would: thirteen reasons asked in order, one
message printed. Its first part is any stage of `splits_into_bands<T>` bands, a caller's own among
them. And a chain's state names its chain, `state::chain_type` (`chain.h`, CAT-CHAIN-035), which
catedyn's reading of a multiband asks.
Their battery is an image of its own, `catenae_tests_each_band` (`tests/test_each_band.cpp`,
`test_each_band_generic.cpp`, `test_multiband.cpp`, `test_multiband_generic.cpp` and
`test_multiband_limits.cpp`, over `tests/each_band_support.h` and `multiband_support.h`, its pins
`tests/support/multiband_fingerprints.h`); their requirements are
`requirements/each_band.sdoc` (CAT-EACH-BAND-001 to 013, its limits from 012: a wait is in the state, and
a tail with no end wraps beside one) and `multiband.sdoc` (CAT-MULTIBAND-001 to 010, its limits from 008:
the input beside a multiband nulls, bands not aligned sum as they arrive, and the chain written out
checks the total of the channels alone), with 43 compile-fail cases (`each_band_*`, `multiband_*`), and
the consumer's project runs a stage of its own in a band (CAT-OUTSIDE-005). The ratchet's rows are
`bench/icount/multiband_main.cpp`'s, and the probe set is `multiband`, with
`link_gate.MultibandImageHasNoSoftwareDouble`, their baselines and ceilings Bench run
52512098913's.
Its fourth part is written: the pages. `examples/three_bands.h` and `.cpp`, a stereo bus in three bands
at 250 Hz and 4 kHz, its crossover from `three_bands_tables.h`, a `gain` in each beside the band's own
dry signal (`mix | parallel | mix`), whose crossovers a host moves between calls over 480 frames, by one
hop, and whose levels and dry share it sets by two. The C ABI's section is `capi/three_bands.cpp`, five
rows of the first kind, each with a maker that sets a new design with the state kept: the bus
(`three_bands`) and the crossover alone, a channel in and three bands out, at orders 4 and 8, at order 4
in `double` and at order 4 in the static form (`split_lr4`, `split_lr8`, `split_lr4_f64`,
`split_steps`). The notebook `notebooks/three_bands.ipynb` measures each band against its formula and
the sum's flatness, five orders beside each other with the sum's delay, a tone's largest step as the
crossovers step and as they ramp, the loudest a move down from 20 kHz can be with the input that reaches
it, and half the input beside the bands, which cancels, and inside each band, which does not. The
guide's page, Splitting into bands, follows A filter an LFO sweeps.
Its fifth part is written: Q4.27, by the design's section 11 and the maintainer's choices of 2026-12-30
(MB80 to MB85), over a model, `docs/sketches/crossover_fixed/`, throwaway evidence. The crossover in both
forms at orders 4 and 8, its spec and designs, the band sum and the multiband take `q4_27`; q15 and q31 do
not compile, the message saying to convert. The tree is over `svf`'s fixed kernel (`svf_advance`, 64-bit
states), every node summed exactly, rounded once and held, a band rounded once at its port; from 7 bands a
side of the tree is a function of its own, so that Clang's sanitizers build it in seconds; the spec is in
`float`, the designer rounds each `g` to Q5.26 and derives `a1` and `a2` in integers, its residue a bound in
closed form; and a ramp's `a1` is the static form's quotient every frame, so a frame is the static form of
its words. A step from the top can pass a band's port, 16.0, from two bands, and the kernel's limits from 12
bands of order 4 and 7 of order 8 for an input within 1.0, each held with its sign: Limits, not refusals. Its
battery is an image of its own, `catenae_tests_crossover_fixed` (`tests/test_crossover_fixed.cpp`, over
`tests/crossover_fixed_support.h`, a model in 128-bit integers written again from the requirements), beside
the typed batteries in Q4.27; its requirements are CAT-CROSSOVER-048 to 056 (limits from 051),
CAT-CROSSOVER-DESIGN-027 to 031 (031 a limit), CAT-BAND-SUM-007 and CAT-BAND-NODES-009. The example's
`three_bands_q31` is the bus of a q31 programme between two converts, with three rows of the C ABI
(`three_bands_q31`, `split_lr4_q4_27`, `split_steps_q4_27`) and sections of the notebook and the page; the
ratchet's rows are `crossover_*_q4_27`, `multiband_3_q4_27` and `callmax_design_crossover_q4_27`, and the
probe set is `crossover_fixed`, with `link_gate.CrossoverFixedImageHasNoSoftwareDouble`, their baselines and
ceilings Bench run 52806836737's.
Its sixth part is written: the remaining orders. The crossover takes every order from 1 to 16 in `float` and
`double`, an odd one a Butterworth pair and an even one Linkwitz-Riley, and 4, 8, 12 and 16 in Q4.27, wherever
its design holds in 512 bytes (at order 16, 14 bands in `float` and Q4.27 and 7 in `double`,
CAT-CROSSOVER-060). At orders 2, 6, 10 and 14 a side opens with a section of Q 1/2 and the high side is
inverted; an order with a real pole holds a word more, derived each frame of a ramp. The designer is
`src/crossover_design.cpp` for the orders of pairs alone and `src/crossover_design_pole.cpp` for the others,
over `src/crossover_design_parts.h`, so an image of orders 4 and 8, whose code did not move, links nothing of a
first-order section (`link_gate.CrossoversOfPairsLinkNoPoleDesigner`). An odd order is for two bands: past two
its neighbours are not a quarter turn apart and gains on them leave their range (CAT-CROSSOVER-061 and 062); at
order 1 the sum is the input (059). In Q4.27 at rest a band can pass its port from 12 bands of order 12 and 9
of 16, and the sum from 7 and 6 (063 and 064, limits), searched by `docs/sketches/crossover_fixed/room.cpp`.
Their battery is an image of its own, `catenae_tests_crossover_orders` (`tests/test_crossover_orders.cpp`,
`test_crossover_orders_forms.cpp` and `test_crossover_orders_limits.cpp`, over
`tests/crossover_orders_shapes.h`, its pins `tests/support/crossover_orders_fingerprints.h`), and
`tests/test_crossover_fixed_orders.cpp` in the fixed-point image; their requirements are CAT-CROSSOVER-057 to
064 (limits from 061) and CAT-CROSSOVER-DESIGN-032, a limit. The C ABI's section has the splits of orders 2, 3
and 16, the notebook sets five orders side by side and the page has a section on choosing one. The ratchet's 15
rows are `crossover_*` at four bands of orders 2, 3 and 16 and of 16 in Q4.27, `crossover_steps_lr8_4_f32`,
`callmax_design_crossover_pole` and `callmax_design_crossover_lr16`, their baselines Bench run
52916046627's.
Its seventh part is written: the filter bank, in `float` and `double`.
`filter_bank<S, Ch, Bands, Sections, Redesign>` (`catenae/filter_bank.h`, over
`detail/filter_bank_kernel.h`) puts a Butterworth band-pass of one to four sections at each band of a
list, its peak 0 dB, band b's channel c its output channel `b * Ch + c`; the bands do not sum to the
input. `redesign::steps`, its default, runs a new design from the next frame and rests at zero;
`redesign::ramps` moves each section's `g`, `k` and `m1` linearly over a length that is always
written, and at rest is the static form bit for bit with contraction off; under GCC the loop both run
at rest is kept from straight-line vectorizing, which had put the moving form 6.76 % over the static one
on the host against the design's 3 % (the maintainer's choice of 2026-12-30). The designs
(`catenae/filter_bank_design.h`) are made from a `filter_bank_spec`, a list and how it is read,
`band_fit::edges`, a band's -3 dB edges where the list puts them and the upper one held at 0.49 of the
rate, or `band_fit::centre`; by the compiled designer (`src/filter_bank_design.cpp`), for each type and
working in it, or by `from_table()`, a constant expression. A design holds its sections by value where
they are at most 512 bytes, 24 in `float` and 12 in `double`, and views a table its caller keeps
beyond, which is written between calls alone (AOU-027); `filter_bank_table` owns the words, for a
generator's constant and for a mailbox, so a mailbox's documents name two ways to replace a table
design (CAT-MAILBOX-004). Every fixed format and a Q under 1/16 are refused. Their battery is an image
of its own, `catenae_tests_filter_bank` (`tests/test_filter_bank_design.cpp`, `test_filter_bank.cpp`,
`test_filter_bank_ramp.cpp` and `test_filter_bank_limits.cpp`, over `tests/filter_bank_support.h`, its
pins `tests/support/filter_bank_fingerprints.h`); their requirements are
`requirements/filter_bank_design.sdoc` (CAT-FILTER-BANK-DESIGN-001 to 031, its limits from 023) and
`filter_bank.sdoc` (CAT-FILTER-BANK-001 to 035, from 027), with 26 compile-fail cases
(`filter_bank_*`). `tools/tablegen/band_tables.cpp`'s second output is
`examples/third_octaves_tables.h`; the ratchet's rows are `bench/icount/filter_bank_main.cpp`'s and
`callmax_design_filter_bank`, and the probe set is `filter_bank`, with
`link_gate.FilterBankImageHasNoSoftwareDouble`, their baselines and ceilings Bench run
52677943089's.
Its eighth part is written: the band meter, in `float` and `double`, with its pages.
`band_meter<S, Ch, Bands, Sections, Hop, Channels>` (`catenae/band_meter.h`) is an analyzer over the
static bank's own kernel (`detail/filter_bank_kernel.h`) and memory: each band's square under an
exponential time weighting, a result of mean squares every `Hop` frames, 480 by default, band b's lane c
at `b * lanes + c`, a level a channel or, `meter_channels::summed`, one a band. A level under the smallest
normal value reads 0, asked at a result alone, so no result depends on the split. Its
`band_meter_design` is the bank's design and a coefficient, by `from_spec()` from a time constant in
frames, or by `from_table()` from a bank's design and a `coefficient_of(T)`, T such as
`time_weighting_fast()`'s or `time_weighting_slow()`'s, so a change from F to S designs no band; its
designer is in `src/filter_bank_design.cpp`. It views a table where the bank's design does, and `holds_view` of a
`tap` now follows its analyzer (CAT-TAP-008), so a mailbox refuses the tap of one. Its battery joins the
bank's in `catenae_tests_filter_bank` (`tests/test_band_meter.cpp`, `test_band_meter_limits.cpp`, over
`tests/band_meter_support.h`, its pins `tests/support/band_meter_fingerprints.h`), with ten compile-fail
cases (`band_meter_*`); its requirements are `requirements/band_meter.sdoc` (CAT-BAND-METER-001 to 018,
its limits from 014: the bands' delay, noise through a low order, a held band, a long time constant's
dead band in `float`, not finite). The ratchet's rows are the four `band_meter_*` of
`bench/icount/filter_bank_main.cpp`, the probe set `filter_bank` holds the analyzer as a fourth call,
their baselines and ceilings Bench run 52704125502's, and
`link_gate.FilterBankDoublePathLinksNoMathsLibrary` asks the bank's and the meter's audio path in
`double` for the maths library alone, by `scripts/link_gate.py --maths`.
`examples/third_octaves.h` and `.cpp` are the stereo analyzer of the 31 third-octaves, a constant over
`third_octaves_tables.h` with F and S at 48 kHz as constants, or made at a rate learnt at run time into its
host's table (`analyzer_at`; in `float` at the usual rates from 44.1 to 176.4 kHz, a status at 32 and at 192), its levels posted
through one mailbox and a weighting taken through another, both emptied when the rate changes. The C
ABI's section is `capi/third_octaves.cpp`, four rows: the analyzer and the bank it runs, each at three
sections a band and at one (`third_octaves`, `third_octaves_one_section`, `third_octave_bank`,
`third_octave_bank_one_section`). The notebook `notebooks/third_octaves.ipynb` measures the bands against
their formula, tones, white and pink noise and how far a reading wanders, F and S, and the 20 kHz band at
48 and 44.1 kHz. The guide's page, A real-time analyzer, follows Loudness and true peak.
Its ninth part is a record, and with it CQ is done: the bank and the meter were modelled in fixed point
(`docs/sketches/bank_fixed/`, throwaway evidence, `reading.md` what it found) and by the maintainer's choice of
2026-12-31 are not built in it (the design's MB86). They stay in `float` and `double`, their messages saying to
convert, which on a core with an FPU costs about a tenth of a bank in Q4.27. The ramp of order 10, 2.76 times its
rest on the host and with no row, stays as it is (MB87).
**The companion libraries** (D77, the maintainer's choices of 2026-12-31). *A library built on
catenae* is anyone's; a *companion library* is one the maintainer keeps beside it, one subject to
each: catedyn, cat-af, catinuum and cateq (`tap/Cateq`, lowercase in prose). The guide's About page
lists them, the glossary has both words, and `docs/design/breakout.md`'s rule 7 is worded *catenae
needs no library built on it*. Equalizers are cateq's, the graphic one that D76 deferred with them,
and no code of catenae's moved. Earlier text in this file, `PLAN.md`'s dated rows and the records
keep the words they were written in; new text uses these.
**What a library built on catenae meets** (the maintainer's choices of 2026-12-31), three things.
Each call that a type of a caller's can send through argument-dependent lookup is qualified, in the
headers, the test support and the C ABI's definitions, `operator|` alone found by lookup on purpose
(CAT-OUTSIDE-006, issue 166): a new such call is written qualified, and its name is added to
`tests/consumer/include/outside/names.h`, whose functions of those names do not compile where a call
finds one. `scripts/check_fft_namespace.py --root` reads a second tree by its `workshop.toml`: a file
that opens the tree's namespace and includes a header of catenae's through which `fft.h` is included,
the umbrella among them, opens that tree's own FFT namespace; the check reads the includes and the
macros alone, not what stands between them, and not a namespace opened by hand
(`docs/contracts/outside.md`). And `flush_to_zero_as_stated<S>()` is `catenae::`'s (`compiler.h`,
CAT-COMPILER-005), out of `detail`, so a recursive stage of such a library checks its thread's setting
at the audit level as the library's do, inside `if constexpr (CATENAE_CHECKS == CATENAE_CHECKS_AUDIT)`,
since a check's condition is evaluated at either level and this one reads the control register; the
consumer's `outside::settle` does.
**A negative latency for an FIR of any phase** (the maintainer's choice of 2026-12-31): such an FIR may
state a nominal latency below 0. `fir_any_design::from_table()` and `fft_fir_any_design::from_table()`
take any finite nominal latency, as a biquad's and an `svf`'s tables did, and still refuse one that is
not finite and a deviation that is negative or not finite (CAT-FIR-DESIGN-004, CAT-FFT-FIR-DESIGN-002):
a minimum-phase FIR of a bell that boosts has a negative group delay at DC, which both had refused.
Nothing downstream needed a change: a
chain, `latency_before<T>()`, `steady`, `parallel`, `each_band`, `planar_section` and `oversample` add,
scale and compare the number in `float` as it is, and `tests/test_fir_negative_latency.cpp`, in
`catenae_tests_each_band`, holds each to it over such a bell, whose delay is taken from its taps and,
through the two stages, a chain and `steady`, measured on a ramp, which comes out ahead by it, in
`float` and `double`, and through the two stages in q31. A table's design states its deviation as
given, -0 as 0, and what of a latency is refused is refused under either flush-to-zero setting, its
bits read (CAT-FIR-DESIGN-006, CAT-FFT-FIR-DESIGN-005); the same file runs both settings, each value
loaded from its bits. A holder's latency is finite where each sum and
rate conversion along the way is representable in `float` (CAT-CHAIN-008).
**CE**, what equalizers built on catenae ask of the filters (the maintainer's choices of 2026-12-31;
its design is D78, numbered when it lands), comes before C9, which waits for all six pull requests
of its design, the maintainer's own choice over the recommendation, which for those six was the mend
and the ramp alone. Its first two pull requests are the two paragraphs above, merged, 195 and 196.
The rest is one design, `docs/design/filter_surface.md`: a *reading*, `response_at(design, f)` and
`group_delay_at(design, f)`, the response and the delay of the words a design holds, at any
frequency; a designer over a caller's own rows, `from_rows(rows)`, which works out their latency,
tails and residue and returns a status; and low and high cuts of 6 to 48 dB an octave in both
`biquad` and `svf`, the choice between the two the application's, so that no page, card or default
steers it. It is written over throwaway sketches (`docs/sketches/filter-surface/`: the reader and a
mend of the designers' latency, the rows and the cuts, each a patch over the library), was audited
the same day (`docs/audits/2026-12-31-filter-surface-design.md`, 4 major findings among 37) and
revised by every finding (`docs/audits/2026-12-31-filter-surface-design-response.md`). The
maintainer answered its 32 questions that day (its section 6: thirty as recommended, one moot, and
Q28, that all of it stands before 1.0, his own) and decided it. Its six pull requests, in his order:
the mend (the biquad's and the svf's designers state the delay of the words they hold, by one scan
over the reader's kernel, tuned so that the svf's `float` designer does not double, and each number
that states one is recorded again); the ramp (the `float` and `double` `ramped_biquad` in the form
the design calls *ahead*, which moves every such ramp's bits); the reader; the rows; the cuts in
`biquad` (every order from 1 to 16, and an `order` in the spec); and the cuts in `svf` (three
sections beside 1, 2 and 4, and an `order` in its spec), with the page. The first is written, below,
the second, the ramp, whose record is D56's paragraph above, the third, the reading, after the mend,
the fourth, the rows, after the reading,
the fifth, the cuts in `biquad`, after the rows,
and the sixth, the cuts in `svf` with the page, which ends it.
The rows and sections it amends (D56, D58, `PLAN.md` 3.3) keep their words until the pull request
that changes the header each describes. Beside the design the maintainer chose the same day two
small pull requests of their own, each as recommended: what a table may state, which is written and is
the next paragraph, its compiler builtin his own choice over the recommendation, which was not to; and
`check_detail.py`, `check_layout.py` and `check_umbrella.py` read includes and macros as
`check_fft_namespace.py` does. Whether C9 waits for these two he has not said.
**The mend**, the first of CE's six: every recursive designer but the crossover's and the filter bank's
states the group delay of the rows or words it holds, by one scan (`src/latency_scan.h`) over a private
response kernel (`catenae/detail/response_kernel.h`): `biquad`'s, the Butterworth's and the
K-weighting's in `double`, `svf`'s in its own type, so a `float` one links no software double. The band
is one rule for all, a power gain at least 0.4921875 of the largest. A floating biquad's residue is the
larger of 256 smallest normal values and a bound from its rows (CAT-BIQUAD-DESIGN-015), an argument and
no proof, held to the stage by `catenae_biquad_residue` (`tools/residue/`), whose wide run is the
requirement's and whose sample is CTest's; CAT-BIQUAD-015 is withdrawn by it. A float biquad's
resonance at a very low corner is another filter than the one asked for and is still made
(CAT-BIQUAD-DESIGN-011), and a float `svf`'s latency follows its words there (CAT-SVF-DESIGN-034), a
high-pass's, a notch's and a peak's read with no middle term in the numerator, where a `float` stage's
own has the roundings' (CAT-RESPONSE-KERNEL-007, a Limit); a `float` or `double` controlled `svf`'s
deviation is read from the words that run, whose `g` is the fit's (CAT-SVF-CONTROLLED-DESIGN-006).
Stated latencies, deviations and residues moved, and no output did. Its battery is
`tests/test_response_kernel.cpp` in `catenae_tests_svf`; its requirements are
`requirements/response_kernel.sdoc`, `latency_scan.sdoc`, CAT-BIQUAD-DESIGN-014 and 015,
CAT-K-WEIGHTING-003, CAT-SVF-DESIGN-033 and 034 and CAT-SVF-CONTROLLED-DESIGN-006, 007 and 012.
The designers' counts, and the ceilings of the probe sets `designers`, `designers_fixed` and
`svf_float_designer`, are Bench run 53116255737's: a cookbook section on the M33 is 909,244 instructions
where it was 28,189,561.
**The reading**, the third of CE's six. `catenae/response.h` has `response_at(design, f)` and
`group_delay_at(design, f)`, constant expressions in the frequency's type, `float` or `double`, over the kernel the
designers' scan reads (`catenae/detail/response_kernel.h`), so a design's stated nominal is the reading at its reference bit
for bit (CAT-RESPONSE-008, with contraction off); they read a `biquad_design`, a `ramped_biquad_design` at the filter it goes to, an
`svf_design`, an `svf_controlled_design` at `at_control(c)`, a `gain_design` and a `fir_design`, its sums in two words of the reader's
type (`catenae/detail/fir_response.h`) and its delay from its taps, and `in_series()` multiplies two responses. An `fft_fir_design` is read at any frequency by
`catenae/fft_fir_response.h`, in the FFT namespace, its response alone. A stage, a chain and any other design are refused,
each by a message that prints alone; a finite frequency is folded onto 0 to 1/2, and one that is not finite reads as not a
number. A numerator's zero on the unit circle takes the delay's limit and one beside it does not (CAT-RESPONSE-006 and 007;
CAT-RESPONSE-KERNEL-004 reworded). Whether an `svf` row's numerator has a middle term is asked in one function,
`detail::svf_middle_is_zero` (CAT-RESPONSE-KERNEL-007), so a `float` notch reads deeper than its words and its stage are
(CAT-RESPONSE-022). Its battery is an image of its own, `catenae_tests_response`
(`tests/test_response.cpp`, `test_response_fir.cpp` and `test_response_limits.cpp`, over `tests/response_support.h`, which
reads the same words in long double), with eleven compile-fail cases (`response_*`); its requirements are
`requirements/response.sdoc` (CAT-RESPONSE-001 to 023, its limits from 017: `float` to a Q of 90, a delay beside a zero, an
FIR's in `float` and beside zeros, what a reading leaves out, a notch's depth and a control too low for its square); the ratchet's nine rows are
`bench/icount/response_main.cpp`'s, and the probe set is `response`, with `link_gate.ResponseImageHasNoSoftwareDouble` and
`link_gate.ResponseImageLinksNoMathsLibrary`, their baselines and ceilings Bench run
53174750517's. The outside project reads its strip through the header and
declares functions of the four names.
**A caller's own rows**, the fourth of CE's six. `biquad_rows<K>` (`catenae/biquad_rows.h`, in `double` whatever the format)
and `svf_rows<S, K>` (`catenae/svf_rows.h`, in the designer's type) are sections alone, with the reference the nominal latency is
read at and a `latency_band`, `everywhere`, the default, or `passband` (`catenae/latency_band.h`); `from_rows(rows)` on
`biquad_design`, `biquad`, `ramped_biquad`, `svf_design` and `svf` works out the latency, the tails and the residue from the words the
design holds, or returns a status, and `from_rows(rows, latency)` takes the latency as stated. None stops the program, and none
makes a design that stops a chain asked for its tail: an exact tail of 2^31 frames or more, a ramp's frames with it, is `out_of_range`. Their scan is
`src/rows_scan.h`, which reads a cascade between the designers' points and has a floor of a millionth of the largest gain
under `everywhere`, a power of 1e-12 (CAT-ROWS-SCAN-001 to 004, 003 and 004 Limits), and whose walk raises the peaks a fixed-point
biquad cascade is scaled to; the biquad's guards are `src/biquad_rows.cpp`, numerators that multiply to 1e50 or more, a fixed-point
cascade whose words peak at 4 at a joint and a numerator held as zeros among them, and a loud cascade's tail is sought over couplings
rounded once. A `double` biquad design's exact tail, `from_spec()`'s too, is the larger of the search and its slowest
pole's decay, and the search counts to half of what a `std::size_t` holds on every target (CAT-BIQUAD-DESIGN-004). Their battery is an image of its
own, `catenae_tests_rows` (`tests/test_biquad_rows.cpp`, `test_svf_rows.cpp` and `test_rows_scan.cpp`, over
`tests/rows_support.h`), with two compile-fail cases (`biquad_rows_of_nine`, and `svf_rows_of_three`, which the cuts in `svf` replaced) and the survey
`tools/rows/rows_survey.cpp` (`catenae_rows_survey`, a sample of whose round trip CTest runs, `rows.ASampleOfSpecsComesBackFromItsRows`);
their requirements are `latency_band.sdoc`, `rows_scan.sdoc`, `biquad_rows.sdoc` (CAT-BIQUAD-ROWS-001 to 014, its limits from 010: the
words of a low corner, a nominal where nothing passes, what does not come back, one fixed-point row's words past 4, an input that
adds up in a cascade of all-passes) and `svf_rows.sdoc` (CAT-SVF-ROWS-001 to 011, 011 a limit).
The ratchet's seven rows are `bench/icount/rows_design_main.cpp`'s (`callmax_design_biquad_rows_*`, `callmax_design_svf_rows_*`), and the
probe set is `svf_rows`, with `link_gate.SvfRowsImageHasNoSoftwareDouble`, their baselines and ceilings Bench run 53179439336's. The outside project makes a smoother and
a resonator from rows of its own.
**The cuts in `biquad`**, the fifth of CE's six. `butterworth_design`, `butterworth` and `ramped_butterworth` take every order from 1 to 16, in
(order + 1) / 2 sections, an odd order's one pole a plain row at the front; `butterworth_spec` has a `response` (`butterworth_response`, `lowpass` or
`highpass`) and an `order` after its cutoff, 0 the type's own, by which a type makes the Butterworth of any order up to its own, the sections it does
not need passing their input. Such rows are in no tail and no scaling, by one path with a caller's trailing rows (`detail::active_tails`,
`biquad_design.h`), and every number of an order in the spec is its own type's bit for bit. `biquad` stepped from an odd order to an even one is loud in
`float` and `double`, and from even to odd is not. Their battery is an image of its own, `catenae_tests_cuts`
(`tests/test_cuts_design.cpp`, `test_cuts.cpp`, `test_cuts_limits.cpp`, over `tests/cuts_support.h`), with two compile-fail
cases (`butterworth_order_0`, `_17`); its requirements are CAT-BIQUAD-DESIGN-016 to 018, CAT-BIQUAD-021 to 025 (limits from 023) and CAT-RAMPED-BIQUAD-024 to
026 (025 and 026 limits: a change of order through the ramp under a tone is loud, up to 18.8 full scales, and a host fades two stages). `tools/cuts/design_bits.cpp` (`catenae_design_bits`) prints every bit of the designs a seed draws, for two trees to be compared by,
`tools/cuts/design_distance.cpp` (`catenae_cut_distance`) is the wide run behind a cut's stated accuracy, and `catenae_biquad_residue --cuts N` holds the residue's bound over every order and both responses. The ratchet's rows are `cut_f32`, `cut_ramp_f32`, `cut_q31` and
`cut_ramp_q31` (`bench/icount/cuts_main.cpp`) and `callmax_design_cut`, `callmax_design_cut_16` and `callmax_design_q31_cut`, their baselines Bench
run 53216168823's.
**The cuts in `svf`**, the sixth of CE's six. `svf`, `svf_design`, `svf_controlled_design` and `svf_rows` take 1 to 4 sections, and `svf_spec` has an `order`, its last member, 0 the type's own: 1 to
twice the sections makes a low-pass or a high-pass the Butterworth of that order, `q` not read and `resonance` scaling its sharpest pair, the sections it does not need passing their input by {g, 2, 1, 0, 0}. They are in
no number of the design and in the fixed-point count of sums (`active_of` and `within_limits` in `src/svf_design.cpp`). Its output is its own type's in value in `float` and `double`, for an input of at most 2^100 and 2^900 (CAT-SVF-048 is what happens near the largest value), and in fixed
point within one of the last bit, a Limit whose rates `tools/cuts/svf_last_bit.cpp` (`catenae_svf_last_bit N`) counts; a caller's rows that pass their input are counted as sections, so a lower
order's rows given back in fixed point can state a residue of one more (CAT-SVF-ROWS-012). `tools/cuts/svf_design_bits.cpp` (`catenae_svf_design_bits`) prints the designs a seed draws, the controlled ones with them, for two
trees to be compared by. Their battery is an image of its own, `catenae_tests_cuts_svf` (`tests/test_cuts_svf_design.cpp`, `test_cuts_svf.cpp`, `test_cuts_svf_limits.cpp`, over
`tests/svf_cuts_support.h`), and how near its words stand to the formula's is bounded by a wide run, `tools/cuts/svf_distance.cpp` (`catenae_svf_distance 50000 1`), with five compile-fail cases (`svf_sections_0`, `_5`, `svf_five_sections`, `svf_rows_sections_0`, `_5`, in place of `svf_rows_of_three`); its requirements are CAT-SVF-DESIGN-035 to 040 (limits
from 038), CAT-SVF-042 to 048 (from 044), CAT-SVF-CONTROLLED-DESIGN-013 and 014 and CAT-SVF-ROWS-012, a limit. The ratchet's rows are `svf_3`, `svf_ramp_3` and the same in q15 and q31, `svf_idle_f32` and `svf_idle_q31`, the
filter of order 4 in a type of three sections, and `callmax_design_svf_cut` and `callmax_design_svf_cut_q31`, their baselines to be copied from the first Bench run that measures them.
**The cuts' page.** `examples/cuts.h` and `.cpp` are a channel's low cut and high cut in either family behind one structure's name, `in_biquad` or `in_svf`,
their slope the spec's `order`; the C ABI's section is `capi/cuts.cpp`, the notebook `notebooks/cuts.ipynb` and the guide's page Low cuts and high cuts, which
sets the two families side by side and recommends neither (FD3). The notebook reads its costs from `bench/baselines.json`, so it is executed again
wherever a row it prints is recorded. Its ratchet rows, `callmax_design_q31_cut_100hz`, `_20hz` and the same of `callmax_design_svf_cut_q31`, count one q31 low cut's design in each family, since `svf`'s count of its sums grows as the corner falls.
**What a table may state** (the maintainer's choices of 2026-12-31): a table's deviation is finite and
not below 0 in every design that takes one. `biquad_design`, `svf_design`, `svf_controlled_design` and
`crossover_design` with its ramped form had asked only that it be finite, so one below 0 was accepted
and stated; each now refuses it as the FIR tables do, in a constant and at run time
(`check::table_rejected`), and states -0 as 0; of a residue those four still ask only that it is finite,
so one below 0 is stated as given, where the filter bank's table refuses it. The rule is one private
helper, `detail/stated_bound.h`, which the FIR and the filter bank's tables use too, the bank's for its
residue besides; each
`from_table()` states the bound in the design it has made, in place, since a copy of the numbers cost
the filter bank's probe 16 bytes of stack on the M4F, past its ceiling.
And the library may read a float's bits in a constant expression by a compiler's builtin where every
compiler of CI's has it: `__builtin_bit_cast`, recorded as DEV-022 and named in one place,
`detail/float_bits.h`, since `__builtin_is_constant_evaluated()` is refused by Clang's `-Weverything`
for a branch that cannot run. Through it these are refused under either flush-to-zero setting: a subnormal
deviation or residue below 0, taps symmetric but for a subnormal and a subnormal imaginary
part at DC or Nyquist, each of which a comparison on a thread that flushes read as zero; what
were Limits (CAT-FIR-DESIGN-006, CAT-FFT-FIR-DESIGN-005) are promises, with CAT-BIQUAD-DESIGN-013,
CAT-SVF-DESIGN-032, CAT-CROSSOVER-DESIGN-033, CAT-SVF-CONTROLLED-DESIGN-011 and
CAT-FILTER-BANK-DESIGN-032 beside them. The bits are read out of line but under GCC: Clang 22 compiles
an inlined test of them against zero to a floating-point compare, which such a thread answers wrongly.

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
- Two threads meet only through a junction, a mailbox, an exchange, or a queue and its frame clock,
  one thread per side, the clock's producers any number (D19, D44, D69, D74).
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
  `main` itself.
- Push only when the session has been told it may, and never open a pull request unless asked.

## Build and test

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release            # -DCATENAE_CXX_STANDARD=20 or 23,
cmake --build build                                       # -DCATENAE_CHECKS=audit,
                                                          # -DCATENAE_FLUSH_TO_ZERO=off
ctest --test-dir build --output-on-failure                # -L compile_fail, -L '^link$' for those

python3 waf configure --std=17 --gtest=/path/to/googletest   # waf from waf.io; GoogleTest at
python3 waf build --alltests                                 # f8d7d77 (v1.14.0); --checks=audit

scripts/tidy.sh                                              # clang-tidy, every finding an error
python3 -m unittest discover -s scripts/tests                # the scripts' own battery
python3 scripts/check_naming.py -p build-tidy                # D30 (needs a Clang compile database)
python3 scripts/check_shifts.py -p build-tidy                # raw signed shifts
python3 scripts/check_guards.py                              # D40
python3 scripts/check_layout.py                              # STYLE.md 2: blank lines, the banner, a namespace macro's line (--fix makes them)
python3 scripts/check_slots.py                               # CAT-MAILBOX-003, DEV-013
python3 scripts/check_umbrella.py                            # catenae/catenae.h names every public header
python3 scripts/check_detail.py                              # no catenae::detail in examples, guide or bench
python3 scripts/check_fft_namespace.py                       # CAT-ABI-002: what holds a transform says so (--root)
python3 scripts/check_suppressions.py                        # D31, against docs/deviations.md
python3 scripts/check_requirements.py                        # the trace: requirements/*.sdoc and the markers
python3 scripts/check_budgets.py                             # the length budgets
scripts/build_site.sh                                        # StrictDoc + Doxygen + mdBook + the two PDFs, links checked
guide/print/build.sh                                         # the two PDFs alone, US Letter (pandoc 3.6.4, typst 0.13.1)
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
python3 tools/reference/make_feedback_delay_rows.py --check # the feedback delay's mix (mpmath, four minutes)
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
kind's (`scripts/ci_scope.py`, the maintainer's choices of 2026-12-10 and, for the audit level,
2026-12-18): a pull request runs every leg at C++17 and `boundary`, `audit` too on the five legs
whose row says "every run", and waf on Linux GCC 13 alone; a push to main runs the same, with waf
on every hosted leg and Getting started's `tutorial/live.cpp` compiled on Linux GCC, macOS and MSVC; the nightly (12:17 UTC, when main has a commit from the last day) runs GCC,
Clang and MSVC at C++20 and 23, both levels and waf, and its sweep, every other leg at C++17 and
`audit` alone (macOS and macOS with vDSP with waf too), and builds no notebook, no coverage, and
nothing on the ASan and UBSan leg or the M55.

| Leg | Compiler | C++ | Build | Levels |
|---|---|---|---|---|
| Linux GCC 13, Linux Clang 18 | each | 17; 20 and 23 nightly | CMake and waf (a pull request: waf on GCC alone), Release | both, every run |
| Windows MSVC | MSVC | 17; 20 and 23 nightly | CMake and waf (a pull request: CMake), Release | both, every run; waf `boundary` alone |
| macOS AppleClang | AppleClang | 17 | CMake and waf (a pull request: CMake), Release | boundary; audit nightly |
| ASan + UBSan; TSan; RTSan | Clang 18; RTSan Clang 20 (`-DCATENAE_REALTIME_SANITIZER=ON`) | 17 | CMake, RelWithDebInfo | ASan + UBSan both, every run; TSan and RTSan boundary, audit nightly |
| Linux arm64, native and under TSan, a job each | the runner's GCC | 17 | CMake | boundary; audit nightly |
| Cortex-M4 (soft float), M4F, M33, M55, under qemu-system-arm | arm-none-eabi-gcc | 17 | CMake, MinSizeRel (-Os, --gc-sections) | the M55 both, every run; the others boundary, audit nightly |
| The FFT back ends: the M55 with CMSIS-DSP (float, q15, q31 on Helium) and the M33 (q15, q31), under qemu-system-arm; macOS with vDSP (float, double) | arm-none-eabi-gcc; AppleClang | 17 | CMake, MinSizeRel; CMake and waf (a pull request: CMake), Release | boundary; audit nightly |
| Hexagon, under qemu-hexagon | CodeLinaro clang 22 | 17 | CMake, Release | boundary; audit nightly |
| The amalgamation | GCC 13 | 17 | CMake over `catenae.cpp`, and the compiler alone | boundary; audit nightly |
| The notebooks, re-executed in `notebooks/requirements.txt`'s environment, and the scipy reference written again | GCC 13, Python 3.12 | 17 | CMake, Release, the shared target | boundary |
| Coverage | Clang 18 | 17 | CMake, Release | boundary |
| The ratchet and the ceilings (`bench.yml`, six keys) | each key's | 17, 20, 23 (counts); 17 (sizes) | Release; MinSizeRel | boundary |

macOS builds C++17 alone (the maintainer's choice of 2026-12-04): its three standards in one job
had passed two hours, hosted macOS runners are scarce, and C++20 and 23 are built by GCC, Clang
and MSVC.
MSVC's waf builds `boundary` alone (the maintainer's choice of 2026-12-18): in run 50136047256 its
job took 115 minutes, CMake 36 at each level and waf 43 at both, and waf's `audit` is CMake's
`audit` built again by the same compiler (`scripts/ci_scope.py`, `WAF_BOUNDARY`).
A pull request built C++17 alone on the Linux and Windows legs from 2026-12-05, and a push to
main all three. On 2026-12-10 the maintainer made the rest of a pull request's scope above, moved
C++20 and 23 to the nightly, and made a run on demand a pull request's unless its `like` input
names `push` or `schedule`, a second one on a branch cancelling the first (in all four
workflows). The account runs 20 jobs at once, and from 2026-12-08 to 12-10 its jobs kept 16.9
runners busy on average: a run on demand at all three standards was some 1,400 runner-minutes, a pull
request's 930, of which 368 were CTest one test at a time and 125 waf (run 48487242358). D2 is
checked by the nightly, and by `bench.yml`, whose workloads compile at all three on every run.
On 2026-12-18 the maintainer kept `audit` on every run on the five legs that had each caught what
`boundary` does not (a compiler's front end: GCC 13, Clang 18 and MSVC, whose failure alone had
reached main; the M55's flush-to-zero and 2 MB of code; the checks under the sanitizers) and
moved the rest to the nightly's sweep, some 320 of a push's 1,090 job-minutes (run
50136047256). A change that should see every leg at both levels, or C++20 and 23, before it
merges (a milestone's last pull request, a change to the checks or to a leg) runs `ci.yml` on
demand with `like: schedule` beside its pull request's own run, and one that should see waf on
every hosted leg with `like: push`.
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
`tutorial/` Getting started's programs, a project of their own; `examples/` what the guide includes (its strip, four stages of the reader's own, the second with a
control, the third with a key and the fourth over the line, each with its battery,
the run-time graph the guide measures the chain against, a block stage bare and in
`steady<>`, whose trace `scripts/figure_steady.py` draws `guide/src/figures/steady.svg` from, a
CTest check failing when the committed figure is not what they draw, and a mailbox and a
`handoff` between threads; `racy_level.cpp`, the race they replace, is built and run only
under the thread sanitizer, by a check that passes only on its report); `tests/bare_metal/`
what only the Cortex-M legs build (a timer interrupt as the mailbox's poster, the exchange's audio side and the
junction's producer); `docs/fit.md` CF's findings (its skeletons, `fit/`, were removed on
2026-12-03, C7 and C8 having replaced them) and `docs/trial.md` the trial's (`trial/`, removed
with CD's first part); `bench/` the harness's workloads
and records; `cmake/` and `platform/` the targets; `tools/warnings/` the warning sets, read by
both builds; `tools/tablegen/` the table generators, whose outputs
`include/catenae/nyquist_tables.h`, `examples/fft_fir_tables.h`, `examples/three_bands_tables.h`, `examples/third_octaves_tables.h`,
`include/catenae/detail/log_domain_tables.h`, `include/catenae/iir_tables.h`,
`include/catenae/bridge_tables.h`, `include/catenae/detail/control_tables.h` and
`include/catenae/detail/feedback_delay_tables.h` are and CTest checks
(`tablegen.TablesAreTheGeneratorsOutput`, `tablegen.FftFirTablesAreTheGeneratorsOutput`,
`tablegen.ThreeBandsTablesAreTheGeneratorsOutput`,
`tablegen.ThirdOctavesTablesAreTheGeneratorsOutput`,
`tablegen.LogDomainTablesAreTheGeneratorsOutput`, `tablegen.IirTablesAreTheGeneratorsOutput`,
`tablegen.BridgeTablesAreTheGeneratorsOutput`, `tablegen.ControlTablesAreTheGeneratorsOutput`,
`tablegen.FeedbackDelayTablesAreTheGeneratorsOutput`; the
asynchronous converter's banks, `src/async_bank_*.cpp`, `tablegen.AsyncBanksAreTheGeneratorsOutput`);
`tools/reference/` the generators of the converters' scipy references; `tools/rows/` the survey behind
the limits of a design made from a caller's rows; `tools/cuts/` the programs behind a cut's stated accuracy and its unmoved bits; `scripts/` the checks and the harness; `guide/` the mdBook source (`guide/print/` its two print editions, the guide's and Getting started's) and
`docs/Doxyfile` the reference's, over the headers and `docs/contracts/` (the stage, chain,
junction, mailbox, exchange and analyzer contract pages, the glossary, the card and requirement conventions),
`requirements/` the StrictDoc documents of the requirements, `docs/design/` the design documents
a stage is written from (`svf.md`, `fft_lengths.md`; `control.md`, D61's, its first part built;
`oscillator.md`, its fourth step's, D62's; `key.md`, the key's, D65's; `midi.md`, the MIDI queue's, D69's;
`breakout.md`, CB's plan; `caller_storage.md`, D67's; `feedback_delay.md`, D68's; `taps.md`, D72's;
`partitioned_fir.md`, D74's, and `steady.md`, the change to `steady` ahead of it;
`multiband.md`, D76's; `filter_surface.md`, D78's, CE's; D75's, the pitch detector's, is catinuum's
`docs/design/yin.md`),
`docs/assumptions.md` (AOU-nnn) and `docs/deviations.md` (DEV-nnn); `.github/workflows/` CI
(`ci.yml`, `style.yml`, `bench.yml`, `docs.yml`).
`docs/sketches/config-state/` is still throwaway evidence for the plan: none of the above
builds on it, and its own `verify.sh` and `measure.sh` still print what `PLAN.md` section 9
quotes. `docs/designs/` holds a stage's working design while it is built, with the models its
numbers come from under `docs/sketches/`, throwaway as the other sketch is; both go when the
stage's last pull request lands. There is none now: the leveler's, `agc.md`, went with its third.
