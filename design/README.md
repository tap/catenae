<!-- Copyright 2026 Timothy Place -->

# Design notebooks

`design/` holds the library's design notebooks. A design notebook is the detailed design of a
component, or of a group of components that share one design: a MyST Markdown notebook, executed
against the C++, written by the code's author. `svf.md` and `threads.md` are written. This page
records, for each of the 99 public headers in `include/catenae/`, the verdict of the depth rule: whether the header
belongs to a group that gets a notebook, and which of the rule's criteria it meets, each with a line
of its card (the header's opening comment) or of the code as evidence. The verdicts move into the
architecture model's parts in PR 4 of the milestone CA.

The plan is `docs/sketches/models-and-design/plan.md`: the levels in section 3, a notebook's form
in section 6.1 and the rule in section 6.2. This page was written from an agent's draft,
`docs/sketches/models-and-design/depth_verdicts.md`, made at `77d0171`. Every `path:line` below was
read again at `e3ad4c3`, and read once more at `4435b95`, when main was merged into `architecture`:
each quote is the text at that line there. The nine headers main had brought by then (`made.h`,
`octaves_to_frequency.h`, `offset.h`, `oscillator.h`, `overlay.h`, `phasor.h`,
`svf_controlled_design.h`, `unit.h` and `with.h`) were given their verdicts at that merge.

## The rule

A component, or a group of components that share one design (a stage and its designer, or a family
that shares a kernel), gets a notebook when at least one of these holds:

- **(a)** Its designer searches or iterates. The designer is a `from_spec()` (`make()` before
  D64), a function in `src/` that computes a design, or a generator in `tools/tablegen/` that
  writes its tables. A search, a bisection, a reweighted least squares, or a count run until a
  value falls to a stated level counts. Evaluating closed forms once does not, nor does calling a
  numeric function that loops inside, such as a Bessel I0 series, a Taylor sine or an FFT.
- **(b)** In fixed point it rounds inside a recursion (a value rounded and fed back into a state the
  next frame reads), or it keeps a state across calls that is wider than the sample, with a stated
  bound on its growth.
- **(d)** It runs on two threads or two clocks.
- **(e)** It is carried from another library (`NOTICE.md`), and the literature it cites does not
  fully state its method.

There is no (c). It was dropped, and the letters are kept so the audit's references still read.

Where the words read two ways, the maintainer settled each kind of case on 2026-12-08:

- A greedy correction loop, which hands out unit steps until a residual is zero, is not (a).
- A search that a generator runs is (a), even where it designs at carried pins. A search that ran
  only in another library is covered by (e).
- Headroom without feedback is not (b).
- A method carried only through a helper that a component uses is not (e). The helper's owner
  explains it.
- One side of a two-thread contract is (d) for a stage, not for traits or macros.
- Components that share a kernel keep their own notebooks. The kernel's units are declared in the
  first notebook written that covers a component using it, and later notebooks cite them.

Below the rule a component is one software unit, written "one unit" in the tables. Its card, its
requirements and its code are its design.

A header's letters are those it meets itself or through its own designer: a stage meets what the
designer of its design meets, as `biquad` meets (a) through `biquad_design`. A composition of
stages (a chain, a cascade, `oversample`) is given only what it adds of its own. A notebook's
letters are the union of its headers' letters.

## The notebooks

The 15 notebooks cover 44 headers. "When" is the plan's: the two pilots in PR 3, `agc` in PR 6,
and each of the rest when its component next changes in design, or by C9.

| Notebook | Headers | What they own | Met | When |
|---|---|---|---|---|
| `svf` | `svf.h`, `svf_design.h`, `svf_controlled_design.h` | `detail/svf_kernel.h`, `src/svf_design.cpp` | a (the tail counted to a level; the fixed-point headroom counted), b | Pilot, PR 3: written; the controlled design (D61), which reached main after it, written as its section 17 |
| `threads` | `handoff.h`, `mailbox.h`, `feeding.h`, `fed_by.h` | nothing else | d; e (`handoff`, SampleRateTap's ring, no literature cited) | Pilot, PR 3 |
| `agc` | `agc.h`, `agc_design.h` | it declares the units of `detail/dynamics_kernel.h`, which it shares | b (a mean's floor carried inside its recursion) | PR 6 |
| `dynamics` | `compressor.h`, `limiter.h`, `expander.h`, `dynamics_design.h` | `src/dynamics_design.cpp`; it cites the kernel's units | b | Later |
| `biquad` | `biquad.h`, `biquad_design.h`, `ramped_biquad.h` | `detail/biquad_kernel.h`, `detail/iir_fixed.h`, `detail/recursive_tail.h`, `src/biquad_design.cpp` | a (the peak scans and their golden-section refinement; the tails' binary lifting), b, e (DspTap's fixed-point sections and tail) | Later |
| `loudness` | `loudness_meter.h`, `loudness_design.h` | `src/loudness_design.cpp` | a (through `biquad_design`), b | Later |
| `ppm` | `ppm_meter.h`, `ppm_design.h` | `src/ppm_design.cpp` | a (the attack found by an Illinois search), b | Later |
| `windowed_sums` | `rms_meter.h`, `autocorrelation.h`, `cross_correlation.h` | `detail/meter.h`, `src/meter.cpp` | b (each rounded square added into a hop's running sum, with s = floor(log2 Window) bits of headroom) | Later |
| `rational` | `resample.h`, `rational_chain.h`, `nyquist_tables.h`, `profile.h` | `detail/rational_pins.h`; the Nyquist generator, `tools/tablegen/nyquist_tables.cpp` | a (the generator's taps-per-phase search), e | Later |
| `fir` | `fir.h`, `fir_design.h`, `sample_traits.h` | `detail/fir_kernel.h`, `src/fir_design.cpp` | e | Later |
| `bridge` | `bridge.h`, `bridge_chain.h`, `bridge_tables.h` | `detail/bridge_pins.h`; the generator `tools/tablegen/bridge_tables.cpp` | e (its search ran in SampleRateTap) | Later |
| `iir_rate` | `iir_halfband.h`, `iir_thirdband.h`, `iir_cascade.h`, `iir_phase.h`, `iir_tables.h`, `guard_band.h` | `detail/iir_allpass.h`; the designers in `tools/tablegen/` (`iir_tables.cpp`, `iir_numbers.h`, `iir_design.h`, `iir_thirdband_design.h`, `iir_carried.h`, `iir_thirdband_rows.h`, `cx_math.h`) | a (Lawson's reweighted least squares), b, e | Later |
| `async` | `async.h`, `async_bank.h`, `async_servo.h` | `detail/async_resampler.h`; `src/async_bank_design.cpp`, the four banks `src/async_bank_*.cpp` and their generator `tools/tablegen/async_bank_tables.cpp`; `src/async_servo.cpp` | d, e | Later |
| `fft` | `fft.h` | `src/fft.cpp`, `fft_fixed.cpp`, `fft_mixed.cpp`, `fft_cmsis.cpp`, `fft_vdsp.cpp`, and the private `fft_plan.h`, `fft_backends.h`, `fft_fixed.h`, `fft_mixed.h`, `fft_srdif.h`, `fft_trig.h` (not `fft_fir.cpp`, which is `fft_fir`'s) | e | Later |
| `pink_noise` | `pink_noise.h` | `src/pink_noise_design.cpp` | a | Later |

The other 55 headers are one unit each, by the families of
`docs/sketches/models-and-design/families.py`:

- the umbrella, `catenae.h`;
- the contract layer but `sample_traits` (23): `analyzer_traits`, `chain`, `check`, `compiler`,
  `expected`, `fwd`, `generator_traits`, `junction_traits`, `made`, `named`, `namespace`, `narrow`,
  `one_to_one`, `port`, `ratio`, `sample_format`, `span`, `stage`, `stage_traits`, `table_view`,
  `unit`, `version`, `with`, with the shared detail headers whose contract no component defines,
  `detail/shift.h` and `bits.h` (the plan's section 3; `with.h` and `made.h` were among them until
  main made them public): `shift`'s requirement,
  CAT-SHIFT-001, and its 20 includers have their home there, and the contract layer has no
  notebook (section 7);
- composition (6): `emit`, `overlay`, `parallel`, `planar_section`, `steady`, `tap`;
- the simple stages (11): `convert`, `delay`, `dither`, `gain`, `interleave`, `map`, `mix`, `pack`,
  `sanitize`, `unpack`, `wire`;
- the controls' stages and generators (4): `offset`, `octaves_to_frequency`, `oscillator`, `phasor`;
- and 10 more: `oversample`, `peak_meter`, `true_peak_meter`, `fft_fir`, `fft_fir_design`, `stft`,
  `window`, `tone`, `noise` and `impulse_train`.

The counts, from the repository's root: `ls include/catenae/*.h | wc -l` prints 99;
``grep -cE '^\| `[a-z0-9_]+\.h` \| `' design/README.md`` prints 43, the rows of the table below
whose notebook is named; and ``grep -cE '^\| `[a-z0-9_]+\.h` \| one unit' design/README.md``
prints 55.

## The 99 headers

Each quote is the text at its line. "Not met" names the settlement or the reading that rules a
criterion out where the draft weighed it.

| Header | Notebook | Met | Evidence |
|---|---|---|---|
| `agc.h` | `agc` | b | (b) `include/catenae/agc.h:15` "each mean and the gain carry what a step's floor took"; `include/catenae/agc.h:325` "A one-pole of x with its carry r: y + floor((a (x - y) + r) / 2^32)". (a) not met: its design is closed forms (`agc_design.h`). |
| `agc_design.h` | `agc` | none | (a) not met: `include/catenae/agc_design.h:9` "each time constant tau, in frames, is held as the one-pole's step -expm1(-1 / tau), made in"; its arithmetic, `src/dynamics_design.cpp:266` "expected<agc_scalars, status> agc_scalars_of(const agc_spec& spec) noexcept {", is in a file with no loop; `include/catenae/agc_design.h:170` "constexpr int agc_ceil_log2(std::size_t n) noexcept {" computes ceil(log2 Ch), not a design. |
| `analyzer_traits.h` | one unit | none | traits and detection only. |
| `async.h` | `async` | d, e | (d) `include/catenae/async.h:4` "joins a producer thread at the input clock to a"; (e) `include/catenae/async.h:19` "It is SampleRateTap's `basic_converter` at 4496888", and its card cites no literature for the fill, the prime, the resync or the fade-in. (b) not met: the step is the same in every format, `include/catenae/detail/async_resampler.h:5` "Q0.64 phase and eps a signed Q0.64 step, set once a call", so its rounding is no fixed-point profile's. |
| `async_bank.h` | `async` | e; a open | (e) `include/catenae/async_bank.h:15` "is DspTap's `design_prototype`, `design_prototype_compensated` (`kaiser.h`) and"; the card cites only Kaiser 1974, `include/catenae/async_bank.h:7` "(Kaiser 1974) cut off at (passband + stopband) of the rate", which states neither the compensation nor the quantization. (a) open: `src/async_bank_design.cpp:233` "DspTap's design_prototype_compensated: fit, build, probe the passband, correct the", two fixed passes of a direct solve. Its `async_spread`, `include/catenae/async_bank.h:126` "while (residual != 0) {", is a greedy correction loop, not (a). |
| `async_servo.h` | `async` | d, e | (d) one side of the two-clock contract, a stage's: `include/catenae/async_servo.h:2` "The asynchronous converter's clock servo"; `include/catenae/async_servo.h:318` "float alone, on the consumer's thread". (e) `include/catenae/async_servo.h:18` "It is SampleRateTap's `pi_servo` at 4496888"; no literature cited for the loop or its stages. (a) not met: the poles' exp is a series, `include/catenae/async_servo.h:158` "exp(x) for x at most 0, in a constant expression: halved until small, summed as". |
| `autocorrelation.h` | `windowed_sums` | b | (b) `include/catenae/autocorrelation.h:9` "a 32-bit format's each rounded half up by s = floor(log2", into sums the state keeps across calls. |
| `biquad.h` | `biquad` | a, b, e | (a) through its design, `include/catenae/biquad.h:5` "from a `biquad_design`". (b) `include/catenae/detail/iir_fixed.h:7` "y = trunc((b0 v + b1 v1 + b2 v2 - a1 y1 - a2 y2) / 2^30), toward zero", y the next frame's y1. (e) `detail/iir_fixed.h` is DspTap's, `NOTICE.md:56` "its arithmetic bit for bit"; the card's Jackson 1969, 1970, `include/catenae/biquad.h:11` "rounded once (Jackson 1969, 1970)", does not state the Q2.29 and Q2.60 joints or the gain shift. |
| `biquad_design.h` | `biquad` | a, e | (a) `src/biquad_design.cpp:183` "the golden-section steps that refine a scan's largest point"; `include/catenae/detail/recursive_tail.h:8` "found by binary lifting". (e) `NOTICE.md:43` "so one search gives the exact and the practical tail of any cascade", a tail search the cookbook and Oppenheim and Schafer do not state. (b) not met: a design holds no state. |
| `bridge.h` | `bridge` | e | (e) `include/catenae/bridge.h:18` "It is SampleRateTap's bridge at 4496888"; the card cites no literature for the schedule, the halved table or the walk. (a) not met: its taps per phase, `include/catenae/detail/bridge_pins.h:11` "the taps per phase the smallest even counts whose Kaiser designs meet the stopband", are a search that ran only in SampleRateTap, covered by (e); the loop of `quantize_row`, `include/catenae/resample.h:149` "while (residual != 0) {", is a greedy correction loop. |
| `bridge_chain.h` | `bridge` | e | (e) `include/catenae/bridge_chain.h:7` "Each rational stage is designed at its own rate by SampleRateTap's"; `NOTICE.md:91` "The coverage rule's design divisor across the families", with no literature. (a) not its own: it composes stages, and the 147/160 pins its rational stages run are searched by `rational`'s generator, `tools/tablegen/nyquist_tables.cpp:438` "The divisor 147/160". |
| `bridge_tables.h` | `bridge` | e | (e) `include/catenae/bridge_tables.h:5` "sinc (Kaiser 1974) of L T taps at L times the input rate"; `tools/tablegen/bridge_tables.cpp:6` "Each design is SampleRateTap's design_prototype"; Kaiser 1974 states neither the taps per phase nor each branch's unity at DC. (a) not met: the generator designs at the pins with no search; theirs ran only in SampleRateTap. |
| `catenae.h` | one unit | none | the umbrella: every public header, nothing of its own. |
| `chain.h` | one unit | none | composition by type; residues compared by their bits (`detail/residue.h`). |
| `check.h` | one unit | none | the checks and the handler's declaration. |
| `compiler.h` | one unit | none | (d) not met: macros and atomic words, not a stage, `include/catenae/compiler.h:22` "the words a junction's two sides share". (e): see "For the maintainer", `include/catenae/compiler.h:13` "DspTap's `subnormals.h`, NOTICE.md". |
| `compressor.h` | `dynamics` | b | (b) `include/catenae/compressor.h:20` "one-pole is y += (2^31 - alpha)(x - y) / 2^31 floored". (a) not met: `src/dynamics_design.cpp:11` "coefficient exp(-1 / tau)", closed forms. |
| `convert.h` | one unit | none | `include/catenae/convert.h:6` "rounded once", with no state. |
| `cross_correlation.h` | `windowed_sums` | b | (b) `include/catenae/cross_correlation.h:11` "format's each rounded half up by s = floor(log2 Window) bits", into sums the state keeps across calls. |
| `delay.h` | one unit | none | a ring of samples, a copy. |
| `dither.h` | one unit | none | `include/catenae/dither.h:9` "It adds only": no error feedback. |
| `dynamics_design.h` | `dynamics` | none | (a) not met: `include/catenae/dynamics_design.h:21` "a few `exp` and `expm1` in double"; `src/dynamics_design.cpp` has no loop. |
| `emit.h` | one unit | none | puts a generator in a chain. |
| `expander.h` | `dynamics` | b | (b) `include/catenae/expander.h:19` "one-poles floored toward less reduction". |
| `expected.h` | one unit | none | a vocabulary type. |
| `fed_by.h` | `threads` | d | (d) one side of a junction's contract: `include/catenae/fed_by.h:5` "on the junction's consumer thread". |
| `feeding.h` | `threads` | d | (d) one side of a junction's contract: `include/catenae/feeding.h:5` "on the junction's producer thread". |
| `fft.h` | `fft` | e | (e) the fixed-point engine is DspTap's, `NOTICE.md:53` "`include/tap/dsp/fft/fixed_point.h` (`detail::fixed_point_rdft`)"; Welch 1969 does not state the fixed policy's schedule and bound, `src/fft_fixed.h:57` "exceeds sqrt(2) of full scale plus half an LSB a rounding". (b) not met: the stages' scaling is headroom without feedback, inside one call. |
| `fft_fir.h` | one unit | none | (e) not met: `include/catenae/fft_fir.h:4` "by overlap-save (Oppenheim and Schafer, 3rd ed., 8.7.3;", which the literature states; its transforms are `fft`'s, whose owner explains them. (a) not met: its taps are `fir_design`'s. |
| `fft_fir_design.h` | one unit | none | (a) not met: `include/catenae/fft_fir_design.h:28` "one double transform of N", an FFT. |
| `fir.h` | `fir` | e | (e) its fixed-point dot is DspTap's, `NOTICE.md:48` "The scalar mac chain alone", and the card cites no literature. (b) not met: `include/catenae/fir.h:10` "The sum is the kernel's", within one output; the history holds samples. |
| `fir_design.h` | `fir` | e | (e) `NOTICE.md:47` "its correction loop as `fir_spread`"; `include/catenae/fir_design.h:10` "1974; Oppenheim and Schafer, 3rd ed., 7.5-7.6)" states neither the row-sum-preserving quantization nor its odd centre. (a) not met: `include/catenae/fir_design.h:255` "while (residual != 0) {", a greedy correction loop. |
| `fwd.h` | one unit | none | forward declarations. |
| `gain.h` | one unit | none | (b) not met: `include/catenae/gain.h:219` "the goal less that many steps", the level recomputed from the goal each frame, headroom without feedback. |
| `generator_traits.h` | one unit | none | traits and detection only. |
| `guard_band.h` | `iir_rate` | a, b, e | (a) `tools/tablegen/iir_numbers.h:359` "recursive_tail.h's search over its sections". (b) `include/catenae/guard_band.h:12` "Q2.29 or Q2.60 joints with Q2.30 rows in fixed point". (e) `include/catenae/guard_band.h:18` "SampleRateTap's rational/guard_band.h at 4496888, over DspTap's designs and rows at 4b30a02"; the card cites no literature for the orders, the windows or the Q15 rows. |
| `handoff.h` | `threads` | d, e | (d) `include/catenae/handoff.h:4` "A producer thread pushes up to `Push` frames at a time"; (e) `NOTICE.md:83` "`async/include/tap/sr/async/spsc_ring.h`", and no literature is cited for its protocol. |
| `iir_cascade.h` | `iir_rate` | open | (e) `include/catenae/iir_cascade.h:10` "half-bands' cascades are SampleRateTap's rational/iir_chain.h at 4496888"; (a) and (b) only through its stages, `include/catenae/iir_cascade.h:4` "and nothing of its own". |
| `iir_halfband.h` | `iir_rate` | a, b, e | (a) its designs' windows counted by the generator, `tools/tablegen/iir_numbers.h:190` "while (u != 0 && n < 100000) {". (b) `include/catenae/detail/iir_allpass.h:14` "with floor truncation at a first-order". (e) `include/catenae/iir_halfband.h:13` "and the windows are SampleRateTap's rational/iir_stage.h at 4496888"; its rows' method, `tools/tablegen/iir_carried.h:8` "an LP and SLSQP minimax for the near-linear half-bands", is not in the cited papers. |
| `iir_phase.h` | `iir_rate` | open | (e) `NOTICE.md:96` "moved out of `iir_halfband.h` unchanged"; (a) and (b): no designer and no arithmetic, `include/catenae/iir_phase.h:2` "the phase variant, the format index, the residue bound". |
| `iir_tables.h` | `iir_rate` | a, e | (a) `tools/tablegen/iir_thirdband_design.h:13` "coefficients are found numerically: Lawson's reweighted least squares". (e) `include/catenae/iir_tables.h:28` "the near-linear half-bands and the FIRs: DspTap's committed rows", whose method is DspTap's script, `tools/tablegen/iir_carried.h:8` "an LP and SLSQP minimax". |
| `iir_thirdband.h` | `iir_rate` | a, b | (a) through its designs, `include/catenae/iir_tables.h:13` "reweighted toward equal ripple in fixed counts (Lawson)". (b) `include/catenae/iir_thirdband.h:13` "on Q3.28 states in Q15 and Q3.59 in Q31 and Q4.27". (e) not met: `NOTICE.md:96` "SampleRateTap has none"; its sections are `detail/iir_allpass.h`'s, whose owner explains them. |
| `impulse_train.h` | one unit | none | no designer; float and double. |
| `interleave.h` | one unit | none | a copy between layouts. |
| `junction_traits.h` | one unit | none | (d) not met: traits, not a stage, `include/catenae/junction_traits.h:4` "one thread pushes, one other thread pulls". |
| `limiter.h` | `dynamics` | b | (b) `include/catenae/limiter.h:22` "the release floored", by `include/catenae/detail/dynamics_kernel.h:168` "One step of a one-pole of coefficient `alpha` (Q0.31) from y toward x, floored". |
| `loudness_design.h` | `loudness` | a | (a) its `from_spec()` runs `biquad_design`'s searches: `include/catenae/loudness_design.h:16` "In fixed point `biquad_design`'s L-infinity rule scales the sections"; `include/catenae/loudness_design.h:22` "its tails and residue are as `biquad_design` computes them". (e) not met: the tail search it runs is `biquad_design`'s, whose owner explains it. |
| `loudness_meter.h` | `loudness` | a, b | (a) through its design, `loudness_design`. (b) `include/catenae/loudness_meter.h:8` "rounds the square by floor(log2 Hop) bits and sums in 64 bits"; its K-weighting, `include/catenae/loudness_meter.h:6` "fixed point it runs the Q31 ladder", is `detail/iir_fixed.h`'s recursion. |
| `made.h` | one unit | none | a stage from its designer's result, or the designer's status: `include/catenae/made.h:2` "the stage of the design its designer made or the"; no design of its own. |
| `mailbox.h` | `threads` | d | (d) `include/catenae/mailbox.h:4` "carries a value from a poster thread to a taker thread". (e) not met: not in `NOTICE.md`. |
| `map.h` | one unit | none | a function applied to each sample, no state. |
| `mix.h` | one unit | none | (b) not met: `include/catenae/mix.h:9` "frame k of R applies goal - step x", each coefficient recomputed from the goal, headroom without feedback. |
| `named.h` | one unit | none | a name on a stage, no code of its own. |
| `namespace.h` | one unit | none | the namespace macros. |
| `narrow.h` | one unit | none | the three deliberate conversions to an integer type. |
| `noise.h` | one unit | none | `include/catenae/noise.h:6` "xorshift32 with the triple 13, 17, 5"; float and double, no designer. |
| `nyquist_tables.h` | `rational` | a, e | (a) a search the generator runs at carried pins: `tools/tablegen/nyquist_tables.cpp:332` "the smallest m whose design with Kaiser's beta for A + 4 dB has its worst". (e) `include/catenae/nyquist_tables.h:7` "beta for the attenuation plus 4 dB (DspTap's design_nyquist)", a rule Kaiser's window does not state. |
| `octaves_to_frequency.h` | one unit | none | (a) not met: no designer; its quotients are Chebyshev interpolants solved once (`tools/reference/make_control_tables.py`), not a search. (b) not met: `include/catenae/octaves_to_frequency.h:20` "| State       | none (`rests_at_zero`)". |
| `offset.h` | one unit | none | (b) not met: `include/catenae/offset.h:17` "| State      | none (`rests_at_zero`)"; its saturating sum, `include/catenae/offset.h:8` "the sum saturates at the format's limits", feeds nothing back. |
| `one_to_one.h` | one unit | none | a base for frame-by-frame stages. |
| `oscillator.h` | one unit | none | (a) not met: its design is an aggregate, with no designer. (b) not met: `include/catenae/oscillator.h:34` "| Formats   | float and double; a fixed format is reached through `convert`". (e) not met: it is not in `NOTICE.md`, and its edges are the literature's, `include/catenae/oscillator.h:12` "a harmonic at f drooping by sinc^2(f / fs): Välimäki and Huovilainen's". |
| `overlay.h` | one unit | none | a generator's signal added to the audio passing through (`inject.h` until D64). |
| `oversample.h` | one unit | none | a composition: `include/catenae/oversample.h:7` "a `delay` of the fewest frames", around `resample`'s `up2` and `down2`, whose designs and their search are `rational`'s. |
| `pack.h` | one unit | none | samples to a wire format, through `wire`. |
| `parallel.h` | one unit | none | composition: arms run side by side. |
| `peak_meter.h` | one unit | none | `include/catenae/peak_meter.h:5` "It keeps each hop's largest per": a maximum, no rounding. |
| `phasor.h` | one unit | none | (b) not met: `include/catenae/phasor.h:24` "| Formats    | float and double"; its 32-bit word wraps and is bounded by its width. |
| `pink_noise.h` | `pink_noise` | a | (a) `src/pink_noise_design.cpp:13` "is found by bisection". (b) not met: float and double only. |
| `planar_section.h` | one unit | none | composition: mono stages over each channel. |
| `port.h` | one unit | none | a vocabulary type. |
| `ppm_design.h` | `ppm` | a | (a) `src/ppm_design.cpp:110` "then the Illinois form of false position on the reading". (e) not met: not in `NOTICE.md`. |
| `ppm_meter.h` | `ppm` | a, b | (a) through its design, `ppm_design`. (b) `include/catenae/ppm_meter.h:9` "else y = floor(y release / 2^31)", y the next frame's. |
| `profile.h` | `rational` | a, e | (a) its pins are the generator's search's, run at every generation: `tools/tablegen/nyquist_tables.cpp:478` "if (!pins_are_the_search()) {". (e) `include/catenae/profile.h:12` "The profiles and their numbers are carried"; no literature states the rule of `include/catenae/profile.h:11` "the shortest whose Kaiser window, its beta chosen for A + 4 dB,". |
| `ramped_biquad.h` | `biquad` | a, b | (a) through its design, `include/catenae/ramped_biquad.h:5` "holds a filter, a `biquad_design`, and a ramp of R frames". (b) `include/catenae/ramped_biquad.h:19` "It is in every format `biquad` is", on `detail/iir_fixed.h`'s truncating sections. (e) not met: that recursion is carried through a helper whose owner explains it; the header is catenae's own. |
| `ratio.h` | one unit | none | a vocabulary type. |
| `rational_chain.h` | `rational` | e | (e) `include/catenae/rational_chain.h:17` "the chain's rates and the named chains are SampleRateTap's rational/chain.h at 4496888"; no literature cited. (a) not its own: `include/catenae/rational_chain.h:77` "constexpr std::uint32_t design_divisor(chain_rate q) noexcept {" picks a 2^a 3^b, not a design. |
| `resample.h` | `rational` | a, e | (a) through its design, `include/catenae/resample.h:2` "its filter a generated design". (e) `include/catenae/resample.h:17` "are SampleRateTap's rational/stage.h at 4496888 (NOTICE.md)"; no literature cited for the schedule or the machines. Its `spread_residual`, `include/catenae/resample.h:149` "while (residual != 0) {", is a greedy correction loop, not (a). |
| `rms_meter.h` | `windowed_sums` | b | (b) `include/catenae/rms_meter.h:8` "each rounded half up to s = floor(log2 Window) fewer bits, so a window of full-scale squares", into sums the state keeps across calls. |
| `sample_format.h` | one unit | none | the format tags over raw integers. |
| `sample_traits.h` | `fir` | e | (e) `include/catenae/sample_traits.h:11` "The arithmetic is carried from DspTap's `sample_traits.h` (NOTICE.md)."; no literature cited for the Q15 and Q31 ladders. (b) not met: one rounding per sum, no state. |
| `sanitize.h` | one unit | none | a sample at a time, no state. |
| `span.h` | one unit | none | a vocabulary type. |
| `stage.h` | one unit | none | what a stage's header includes. |
| `stage_traits.h` | one unit | none | traits and detection only. |
| `steady.h` | one unit | none | composition: a FIFO around a bursting stage. |
| `stft.h` | one unit | none | (b): see "For the maintainer", `include/catenae/stft.h:133` "each channel's overlap-add, in Q(g).(31 - g)". (e) not met: it is not in `NOTICE.md`, Griffin and Lim state its method, `include/catenae/stft.h:9` "the input itself of an unmodified one (Griffin", and the FFT it runs is `fft`'s. |
| `svf.h` | `svf` | a, b | (a) through its design, `svf_design`. (b) `include/catenae/svf.h:26` "runs on 64-bit states, 24 bits below the sample's last, saturating at 180 full scales"; `include/catenae/detail/svf_kernel.h:192` "and rounds half up". (e) not met: `NOTICE.md:122` "carried as ideas, not as code". |
| `svf_controlled_design.h` | `svf` | a | (a) through `svf_design`, `include/catenae/svf_controlled_design.h:6` "The spec's design is made as `svf_design` makes", and its own count over the range, `include/catenae/svf_controlled_design.h:17` "`from_spec()` counts the sums of magnitudes of the states and joints, as `svf_design` counts them at". (b) not met: a design holds no state. |
| `svf_design.h` | `svf` | a | (a) `src/svf_design.cpp:110` "The passes the tail's recurrence may take."; `src/svf_design.cpp:107` "The bisections that find an edge of the band."; `include/catenae/svf_design.h:54` "their sums counted". (b) not met: a design holds no state. |
| `table_view.h` | one unit | none | a view of a caller's table. |
| `tap.h` | one unit | none | composition: an analyzer in a chain. |
| `tone.h` | one unit | none | (a) not met: `include/catenae/tone.h:8` "the sine is its Taylor series", a numeric function; float and double. |
| `true_peak_meter.h` | one unit | none | (b) not met: headroom without feedback, `include/catenae/true_peak_meter.h:12` "with no rounding point and no"; the kept peak is a maximum. |
| `unit.h` | one unit | none | `include/catenae/unit.h:16` "tags, never made": no code of its own. |
| `unpack.h` | one unit | none | samples from a wire format, through `wire`. |
| `version.h` | one unit | none | the version's numbers. |
| `window.h` | one unit | none | (a) not met: closed forms, `include/catenae/window.h:12` "FFT's own, from integer arithmetic". (e) not met: its cosines and its I0 come through helpers (`src/fft_trig.h`, `src/bessel_i0.h`) whose owners explain them, and Harris 1978 and Kaiser 1974 state the windows. |
| `wire.h` | one unit | none | the wire formats and the compiled loops that move them. |
| `with.h` | one unit | none | a copy of an aggregate with one member replaced: `include/catenae/with.h:2` "a copy of an aggregate with one member replaced". |

## Open

The plan leaves two judgements open. Neither changes a notebook, and each is settled when its
notebook is written.

- **Whether `async_bank`'s fit is (a).** `src/async_bank_design.cpp:233` "fit, build, probe the
  passband, correct the" reads as a fit iterated on what it measured. It is two fixed passes, each a
  direct solve (`src/async_bank_design.cpp:97` "Gaussian elimination with partial pivoting"), and no
  count runs until a value reaches a stated level. `async` has its notebook by (d) and (e) either
  way.
- **The letters of `iir_cascade` and `iir_phase` inside `iir_rate`.** A cascade is a chain of its
  stages and nothing of its own, so its (a) and (b) are theirs; its half-bands' order and divisors
  are SampleRateTap's `iir_chain.h`, cited to no literature, which reads as (e). `iir_phase` holds
  an enum, a format index and a residue bound, moved out of the carried half-band unchanged: whether
  that is a carried method or a helper's decides its (e). `iir_rate` has its notebook by its other
  headers either way.

## For the maintainer

What the re-check found that the plan's words or table do not say. The verdicts above are the
plan's; none is changed here.

1. **`stft`'s (b).** In q31 `istft` rounds each windowed term once into the overlap-add and adds
   it to a sum the state keeps for the next hop, with g = log2(N / Hop) guard bits
   (`include/catenae/stft.h:499` "overlap-add's Q(g).(31 - g) in one rounding";
   `include/catenae/stft.h:502` "add_term(a[2 * n], f[n].re, w[2 * n], s)").
   That is the pattern the plan counts as (b) for the windowed sums, a rounded term added into a
   running sum with stated headroom. The plan keeps `stft` one unit. The two agree if (b) is read
   for the windowed sums by its second clause alone: their sums are 64 bits, wider than the
   sample, and the overlap-add is the sample's 32 bits.
2. **`compiler`'s (e).** `compiler.h` carries DspTap's `subnormals.h` (`NOTICE.md:45`
   "`include/tap/dsp/subnormals.h`") and cites no literature, which the words of (e) meet. The plan
   keeps it in the contract layer, one unit, and this page keeps that: reading the flush-to-zero
   control register is taken as no method that literature would state. No settlement says so.
3. **`biquad`'s gloss for (a).** The plan's table says "the latency scans and their golden-section
   refinement". In the code the golden section refines the L-infinity rule's peak scans, which run
   in fixed point (`src/biquad_design.cpp:183` "the golden-section steps that refine a scan's
   largest point"). The latency is read over a grid alone (`src/biquad_design.cpp:36` "The grid
   both latency scans use: 1,024 intervals."), and the tails are found by binary lifting
   (`include/catenae/detail/recursive_tail.h:8` "found by binary lifting"). The notebooks table
   above states it that way. The verdict (a) stands either way.
4. **Two files no family owns.** `src/fft_mixed.h` and `src/fft_mixed.cpp` came with the milestone
   CM after `77d0171`. `python3 docs/sketches/models-and-design/families.py` prints them as unowned,
   and 144 files where the plan's section 3 counts 142. This page gives them to `fft`.
