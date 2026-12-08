<!-- Copyright 2026 Timothy Place -->

# Design-notebook verdicts for catenae's 91 public headers

Throwaway evidence for the plan's section 6.2, as the plan is: an agent's reading of the cards and
the code at `77d0171` under the depth rule as the maintainer's choice F of 2026-12-08 words it,
made for the plan's revision. The lead checked four of its verdicts against the code:
`src/dynamics_design.cpp` has no loop, so neither the dynamics family's designer nor `agc`'s
searches; `src/ppm_design.cpp` finds the attack by the Illinois form of false position (lines 110
to 130); `rms_meter`'s card states s = floor(log2 Window) (line 8); and `src/biquad_design.cpp`
scans and refines by golden section. PR 1 redoes the table with this as its draft, and the
judgements of section 5 are the maintainer's.

Every path below is relative to the repository's root. Criteria (a), (b), (d) and (e) are applied as the task words them; (c) is not used. "judgement" means the wording reads two ways, and both readings are given, one line each. "via X" means the criterion is met by a detail header, `src/` file or generator the component uses, or by the design header its `make()` calls.

## 1. The 91 headers

| Header | Criteria met | Evidence | Judgement notes |
|---|---|---|---|
| agc | b | `include/catenae/agc.h:325` "y + floor((a (x - y) + r) / 2^32)"; `agc.h:15` "each mean and the gain carry what a step's floor took" | (a) none: `agc_design.h:9` "-expm1(-1 / tau)", closed forms |
| agc_design | none | `agc_design.h:9` "-expm1(-1 / tau)"; `src/dynamics_design.cpp:266` `agc_scalars_of`, a file with no search or iteration | `agc_ceil_log2` (`agc_design.h:169-175`) is a loop computing ceil(log2 Ch), a closed value, not a search |
| analyzer_traits | none | traits and detection only | |
| async | d, e; a judgement; b judgement | d: `async.h:4` "joins a producer thread at the input clock to a consumer thread at the output clock"; e: `async.h:18` "SampleRateTap's `basic_converter` at 4496888"; the card cites no literature, so its fill, prime, resync at the high water, 64-frame fade-in and underrun policy (`NOTICE.md:111`) are not stated by any | a, reading 1: its bank is reached by fit, probe, correct and fit again (`src/async_bank_design.cpp:233`). a, reading 2: `async.h`'s own `make(rate, spec)` is "a constant expression" (`async.h:10`) of closed forms; the bank is another component. b, reading 1: the step is made from the float estimate's bits (`NOTICE.md:111`) and moves the backlog the servo reads at the next pull, a loop through a rounding. b, reading 2: the phase accumulates exactly, "never a rounding" (`detail/async_resampler.h:7`), and the servo is float in every format, so no fixed-point rounding sits in a recursion |
| async_bank | e; a judgement | e: `async_bank.h:15-16` "DspTap's `design_prototype`, `design_prototype_compensated` (`kaiser.h`) and `quantize_row_preserving_sum`"; the card cites Kaiser 1974 alone (`async_bank.h:7`), which does not state the passband compensation or the row-sum-preserving quantization | a, reading 1: `src/async_bank_design.cpp:233-235` "fit, build, probe the passband, correct the target ..., fit and build again", an iterated least squares (`async_fit` at 277 and 316). a, reading 2: a fixed two passes, each fit a direct solve (`async_solve`, Gaussian elimination), not a run to a stated level; `async_spread` (`async_bank.h:122-125`) is the greedy correction discussed under fir_design. b none: a bank is a constant table |
| async_servo | e; d judgement | e: `async_servo.h:18` "SampleRateTap's `pi_servo` at 4496888 (`NOTICE.md`): its loop, three stages, smoothers, holds and hand-offs"; no literature cited for the type-2 PI loop or its stages | a none: the poles' exp by halvings and a series, "raised to a pull's n by squaring" (`async_servo.h:16`, 153-166), are numeric functions, excluded. d, reading 1: it is the two-clock junction's servo, its plant "eps the deviation f_in / f_out - 1" (`async_servo.h:4-5`). d, reading 2: it runs on the consumer's thread alone, one call site. b none: float in every format (`async_servo.h:2`) |
| autocorrelation | b | `autocorrelation.h:8-10` "Q15's products exactly and a 32-bit format's each rounded half up by s = floor(log2 Window)"; the state keeps the window's sums across calls (`autocorrelation.h:82`) | via `detail/meter.h` (`meter_shift`, `meter_sum_t`, `meter_product`) |
| biquad | a, b, e | a via `biquad_design` (`detail/made.h` `make()`): `src/biquad_design.cpp:183-186` golden section, `k_golden = 32`; `detail/recursive_tail.h:8` "found by binary lifting". b: `detail/iir_fixed.h:7` "y = trunc((b0 v + b1 v1 + b2 v2 - a1 y1 - a2 y2) / 2^30), toward zero", y the next frame's y1. e: `NOTICE.md:56` (iir_fixed from DspTap's `iir_kernels.h`); the card cites Jackson 1969, 1970 (`biquad.h:11`), which do not state the Q2.29 / Q2.60 joints, the gain shift 2^k or the Q31 output's two-shift rounding | |
| biquad_design | a, e; b judgement | a: `src/biquad_design.cpp:186` `k_golden = 32` in `linf_scale`, called in fixed point (`biquad_design.h:458`); `detail/recursive_tail.h:7-8` "smallest n with start + ln \|\|A^n\|\|_inf < goal, found by binary lifting" (the tails, every format). e: `NOTICE.md:43-44` (`decay_frames`, the Butterworth and group delay from DspTap); the cookbook and Oppenheim and Schafer (`biquad_design.h:6,11`) do not state the tail search | b, reading 1: the component includes `detail/iir_fixed.h` and scales sections for that recursion. b, reading 2: a design holds no state. The L-infinity peak search itself is "a search of catenae's own" (`NOTICE.md:57`), so (e) rests on the tail search and the Butterworth |
| bridge | e; a judgement | e: `bridge.h:18` "SampleRateTap's bridge at 4496888 (`NOTICE.md`): its design, its symmetry-halved phase table, its schedule and walk"; `bridge.h` cites no literature, `bridge_tables.h:5` Kaiser 1974 alone, which states neither the schedule, the halved table, the taps-per-phase pins nor the row-sum-preserving quantization (`bridge.h:11`) | a, reading 1: `detail/bridge_pins.h:11` "the taps per phase the smallest even counts whose Kaiser designs meet the stopband" is a search's result. a, reading 2: that search ran in SampleRateTap; `tools/tablegen/bridge_tables.cpp` designs at the pinned T with no search, and `quantize_row` (`bridge.h:135`) is the greedy correction. b none: an FIR over a history of samples |
| bridge_chain | e; a judgement | e: `bridge_chain.h:7` "Each rational stage is designed at its own rate by SampleRateTap's ..." (`NOTICE.md:91`, the coverage rule's divisor; no literature) | a, reading 1: its rational stages' pins at the divisor 147/160 are re-searched by the generator (`tools/tablegen/nyquist_tables.cpp:438-446`). a, reading 2: it composes stages at constant divisors and designs nothing |
| bridge_tables | e; a judgement | e: `bridge_tables.h:5` "a Kaiser-windowed sinc (Kaiser 1974) of L T taps"; not stated: T per phase (searched in SampleRateTap, `detail/bridge_pins.h:11`), "the cutoff midway" (`bridge_tables.cpp:9`), each branch unity at DC | a: as bridge |
| catenae | none | the umbrella header | |
| chain | none | composition; residues compared by bits (`detail/residue.h`) | |
| check | none | the checks and the handler's declaration | |
| compiler | d judgement; e judgement | d: `compiler.h:22` "`detail::atomic_*` on a `std::uint32_t`: the words a junction's two sides share"; e: `compiler.h:13` "DspTap's `subnormals.h`, NOTICE.md" (`NOTICE.md:45`), no literature cited | d, reading 1: it supplies the words two threads share. d, reading 2: a portability header that runs on no thread of its own. e, reading 1: carried with no literature cited. e, reading 2: reading a control register is not a method literature would state |
| compressor | b | `compressor.h:20` "one-pole is y += (2^31 - alpha)(x - y) / 2^31 floored"; `detail/dynamics_kernel.h:168` `one_pole_step` | (a) none: `src/dynamics_design.cpp:11` "coefficient exp(-1 / tau)", closed forms |
| convert | none | rounds once per sample, no state | |
| cross_correlation | b | `cross_correlation.h:10-11` "each rounded half up by s = floor(log2 Window) bits. It keeps `MaxLag` past frames" | via `detail/meter.h` |
| delay | none | a ring of samples | |
| dither | none | `dither.h:5` TPDF added ahead of the quantizing stage; no error feedback; xorshift state | |
| dynamics_design | none | `dynamics_design.h:21` "a few `exp` and `expm1` in double"; `src/dynamics_design.cpp:11` closed forms; `tools/tablegen/log_domain_tables.cpp:9-14` Chebyshev-point interpolation solved directly (Gaussian elimination) | holds no state; `detail/log_domain.h` is log2 / exp2 by polynomial, no recursion |
| emit | none | puts a generator in a chain | |
| expander | b | `expander.h:19` "one-poles floored toward less reduction" | (a) none, as compressor |
| expected | none | | |
| fed_by | d judgement | `fed_by.h:5` "on the junction's consumer thread" | reading 1: one half of a two-thread junction. reading 2: it runs on one thread only |
| feeding | d judgement | `feeding.h:2` "on the junction's producer thread" | as fed_by |
| fft | e; b judgement | e: `NOTICE.md:52-53, 58` (srdif, fixed engine, integer trig from DspTap); the card cites Duhamel and Hollmann 1984, Sorensen et al. 1987, Welch 1969, Oppenheim and Schafer (`fft.h:10-14`); not stated: `src/fft_trig.h`'s integer trigonometry (Knuth, in the source only), the fixed policy's per-stage schedule and its threshold (`src/fft_fixed.h:53-57` "exceeds sqrt(2) of full scale plus half an LSB"), q31's pre-shift, the block-floating clamp, the table-free permutation | b, reading 1: each stage's output is rounded and fed to the next, with stated headroom (`src/fft_fixed.h:57` "2^29.5 for Q15, 2^30.5 for Q31"). b, reading 2: a transform keeps no state across calls or frames; its stages are a loop inside one call |
| fft_fir | e judgement; a judgement | e: `NOTICE.md:77` (from DspTap's spike); `fft_fir.h:4-5` cites Oppenheim and Schafer 8.7.3 and Stockham 1966 | e, reading 1: the default block, "the smallest power of two at least" max(L - 1, 16) (`fft_fir_design.h:67`), and the q31 product's one block shift (`src/fft_fir.cpp:8`) are not in that literature. e, reading 2: overlap-save is fully stated there; the block is a parameter's default. a, reading 1: its taps come from `fir_design` (see fir_design). a, reading 2: its own `make()` is "one double transform of N" (`fft_fir_design.h:27`). b none: the kept state is the previous block's samples |
| fft_fir_design | e judgement | `fft_fir_design.h:27` "`make()`: one double transform of N" | (a) none: one transform, excluded. e: as fft_fir |
| fir | e; a judgement | e: `NOTICE.md:47-48` (the estimate, the quantization and the fixed-point dot from DspTap); `fir_design.h:9-10` cites Kaiser 1974 and Oppenheim and Schafer 7.5-7.6, which state neither the row-sum-preserving quantization nor its odd-count centre | a via fir_design (judgement). b none: `detail/fir_kernel.h` sums in int64 within one output; the history holds samples |
| fir_design | e; a judgement | e: as fir. a: `fir_design.h:252-255` `fir_spread`, "while (residual != 0)" | a, reading 1: a count run until a value (the residual) falls to a stated level (zero). a, reading 2: a greedy assignment of \|residual\| unit steps to the largest remainders, a finite correction rather than an iterative method; `src/fir_design.cpp` otherwise loops only over the window and the sinc (I0 by series, excluded) |
| fwd | none | | |
| gain | none; b judgement | `gain.h:209-213` "in fixed point in 64 bits, truncated toward zero"; `gain.h:220-224` "the goal less that many steps" | b, reading 1: an int64 step, wider than the sample, is kept across calls, the level bounded "Between the start and the goal" (`gain.h:222`). b, reading 2: the level is recomputed from the goal each frame and never accumulated, so nothing rounded is fed back and nothing grows |
| generator_traits | none | | |
| guard_band | a, b, e | a: `tools/tablegen/iir_numbers.h:362` `cheby2_practical_frames`, "by recursive_tail.h's decay search" (lines 359-380). b: `guard_band.h:11-12` "direct form I on Q2.29 or Q2.60 joints" (`iir_fixed.h`'s truncating recursion). e: `guard_band.h:17-18` "SampleRateTap's rational/guard_band.h at 4496888, over DspTap's designs and rows at 4b30a02"; the card cites no literature; not stated: the order table (`guard_band.h:6-7`), the FIR rows' Parks-McClellan run (`tools/tablegen/iir_carried.h:8`), the Q15 rows at 70 dB | |
| handoff | d, e | d: `handoff.h:4` "A producer thread pushes ... and a consumer thread pulls them". e: `NOTICE.md:83` "`async/include/tap/sr/async/spsc_ring.h`"; no literature cited, so the release / acquire protocol of the two free-running indices is stated only in `NOTICE.md`'s words | |
| iir_cascade | e; a, b judgement | e: `iir_cascade.h:10` "SampleRateTap's rational/iir_chain.h at 4496888"; no literature; the divisor rule (`iir_cascade.h:7`) not stated | a, b, reading 1: a chain of `iir_halfband` and `iir_thirdband`, which meet both. a, b, reading 2: "a `chain<>` ... and nothing of its own" (`iir_cascade.h:4`): no detail header, `src/` file or generator of its own |
| iir_halfband | a, b, e | a via `iir_tables` / the generator: `tools/tablegen/iir_numbers.h:190` "while (u != 0 && n < 100000)", a fixed-point window counted until it falls to zero (`first_order_decay`, line 182), and the practical tails (line 338). b: `detail/iir_allpass.h:12` "In Q15 the states are int32 in Q2.29 or Q3.28", g guard bits, floored inside the allpass recursion. e: `iir_halfband.h:13` "SampleRateTap's rational/iir_stage.h at 4496888, over DspTap's designs and kernels"; Valenzuela and Constantinides 1983 and Renfors and Saramaki 1987 do not state the near-linear rows' "LP and SLSQP minimax" (`iir_carried.h:8`) or the windows' counts | |
| iir_phase | e judgement | `NOTICE.md:96` lists it with iir_thirdband: moved out of `iir_halfband.h` "unchanged" | reading 1: part of the carried half-band (the phase variant, the format index, the residue bound), and Renfors and Saramaki 1987 (`iir_phase.h:7`) does not state the residue bound. reading 2: an enum and constants, no method. (a), (b) none: no designer and no arithmetic |
| iir_tables | a, e | a: `tools/tablegen/iir_thirdband_design.h:13-15` "Lawson's reweighted least squares ... Levenberg's (1944) and Marquardt's (1963)", `k_thirdband_reweightings = 120` (line 53); `iir_numbers.h:190` window counts. e: `iir_tables.h:28` "DspTap's committed rows"; the card cites Gazsi and Lawson, not the LP and SLSQP minimax or Parks-McClellan that wrote the carried rows in DspTap's Python (`iir_carried.h:7-11`), whose settings are not here | b none of its own: tables |
| iir_thirdband | a, b; e judgement | a: `iir_thirdband_design.h:13` Lawson's reweighted least squares. b: `iir_thirdband.h:13` "Q3.28 states in Q15 and Q3.59 in Q31 and Q4.27", three guard bits (`detail/iir_allpass.h:130`) | e, reading 1: "Its machines follow the half-band's ported from there" over `detail/iir_allpass.h`, carried from DspTap (`NOTICE.md:70, 96`). e, reading 2: "The stage by 3 is catenae's own (D57): SampleRateTap has none" (`NOTICE.md:96`) |
| impulse_train | none | float and double; no designer | |
| inject | none | | |
| interleave | none | | |
| junction_traits | d judgement | `junction_traits.h:4` "one thread pushes, one other thread pulls" | reading 1: the contract every two-thread component meets. reading 2: traits only; it runs on no thread |
| limiter | b | `limiter.h:239` "`one_pole_step(st.released, mean, n.release)`", the floored one-pole of `detail/dynamics_kernel.h:168` | (a) none: closed forms; the sliding maximum (`limiter.h:11`, Nordic J. Computing 2006) is a streaming algorithm, not a design search |
| loudness_design | a; e judgement | a: `loudness_design.h:103` "return design_type::from_double(" runs biquad_design's tails by `decay_frames` (`recursive_tail.h:8`) and, in fixed point, the golden-section L-infinity search (`biquad_design.h:458`); its own latency is a closed inversion (`src/loudness_design.cpp:95-120`) | e, reading 1: it runs carried code (`recursive_tail.h`, the Butterworth / group delay, `NOTICE.md:43-44`) whose tail search BS.1770-4 does not state. e, reading 2: it is not in `NOTICE.md`, and its K-weighting is BS.1770-4's, made again at the rate (`loudness_design.h:2,12`). b none of its own |
| loudness_meter | a, b; e judgement | a via loudness_design. b: `loudness_meter.h:8` "rounds the square by floor(log2 Hop) bits and sums in 64 bits"; its K-weighting on `iir_fixed.h`'s Q2.60 joints | e: as loudness_design |
| mailbox | d | `mailbox.h:4` "from a poster thread to a taker thread" | (e) none: not in `NOTICE.md` |
| map | none | | |
| mix | none; b judgement | `mix.h:9-12` "frame k of R applies goal - step x (R - k) ... in fixed point the step is in 64 bits, truncated toward zero" | as gain |
| named | none | | |
| namespace | none | | |
| narrow | none | | |
| noise | none | xorshift (`noise.h:7`, Marsaglia 2003), float and double | |
| nyquist_tables | e; a judgement | e: `nyquist_tables.h:7` "beta for the attenuation plus 4 dB (DspTap's design_nyquist)"; `nyquist_tables.cpp:16` "SampleRateTap's design_beta"; Kaiser 1974 states neither the A + 4 dB beta nor the pin search | a, reading 1: `tools/tablegen/nyquist_tables.cpp:331-334` `search_m`, "the smallest m whose design ... has its worst stopband at or below -(A + 1) dB on 16384 points", runs at every generation and the generator writes nothing when a pin differs (line 478 `if (!pins_are_the_search())`). a, reading 2: the generator designs at the carried pins (`detail/rational_pins.h`) in closed form; the search only checks them |
| one_to_one | none | | |
| oversample | none (judgement) | `oversample.h:51` `whole_by`, a constexpr loop for "a `delay` of the fewest frames" (`oversample.h:7`) | reading 1: a search. reading 2: (a) asks of a designer (`make()`, `src/`, a generator); `whole_by` is neither and picks a delay's length, not a design. Its stages are `resample`'s (`oversample.h` includes `resample.h`) |
| pack | none | | |
| parallel | none | | |
| peak_meter | none | state holds the hop's largest magnitude at the sample's width (`peak_meter.h:67-73`); a maximum, no rounding, no growth | |
| pink_noise | a | `src/pink_noise_design.cpp:13` "is found by bisection" (64 passes, lines 55-64) | b none: float and double. The two top sections are "fitted" (`pink_noise.h:81-84`), committed; the fit's procedure is not here. The Newton square root (`pink_noise.h:91-98`) is excluded |
| planar_section | none | | |
| port | none | | |
| ppm_design | a | `src/ppm_design.cpp:9` "The attack is found by simulation", bracketed then the "Illinois form of false position" (lines 108-130) | (e) none: Zolzer and IEC 60268-10 cited, own code |
| ppm_meter | a, b | a via ppm_design. b: `ppm_meter.h:9` "floor(attack (\|x\| - y) / 2^31), else y = floor(y release / 2^31)"; `ppm_meter.h:185` | |
| profile | e; a judgement | e: `profile.h:11-12` "the shortest whose Kaiser window, its beta chosen for A + 4 dB, meets A with 1 dB to spare on a 16384-point grid. The profiles and their numbers are carried" (`NOTICE.md:85`); no literature states that rule | a: as nyquist_tables (its pins are the search's, re-run by the generator) |
| ramped_biquad | a, b; e judgement | a via `biquad_design` (its design holds one). b: `ramped_biquad.h:19-25` "in every format `biquad` is ... rows are integers computed from the goal", over `iir_fixed.h`'s truncating recursion | e, reading 1: its recursion is `detail/iir_fixed.h`, carried (`NOTICE.md:56`). e, reading 2: the header is catenae's own (D56) and absent from `NOTICE.md` |
| ratio | none | | |
| rational_chain | e; a judgement | e: `rational_chain.h:17` "SampleRateTap's rational/chain.h at 4496888"; `design_divisor` (`NOTICE.md:86`) cites no literature | a, reading 1: its stages' designs are nyquist_tables' searched pins, and its divisor loop (`rational_chain.h:79`) searches 2^a 3^b. a, reading 2: it composes stages; the loop is not a designer |
| resample | e; a judgement | e: `resample.h:17` "SampleRateTap's rational/stage.h at 4496888"; `resample.h:10` "DspTap's row-sum-preserving rule"; no literature cited on the card for the schedule, both machines, the rows' gains or the quantization | a: as nyquist_tables (its design), and `spread_residual` (`resample.h:147`) is the greedy correction (fir_design's readings). b none: FIR |
| rms_meter | b | `rms_meter.h:8` "each rounded half up to s = floor(log2 Window) fewer bits, so a window of full-scale squares" fits; state carries the hops' sums (`rms_meter.h:72-73`) | via `detail/meter.h` |
| sample_format | none | | |
| sample_traits | e | `sample_traits.h:11` "The arithmetic is carried from DspTap's `sample_traits.h` (NOTICE.md)" (`NOTICE.md:39`); no literature cited, so the Q15 and Q31 multiply-accumulate ladders and their single rounding point are not stated | (a), (b) none: one rounding per sum, no state |
| sanitize | none | | |
| span | none | | |
| stage | none | | |
| stage_traits | none | | |
| steady | none | | |
| stft | b judgement; e judgement | b: `stft.h:130` istft state "each channel's overlap-add, in Q(g).(31 - g)"; `stft.h:365` `guard_bits = detail::stft_log2(N / Hop)`; `stft.h:489-492` "shifted to the overlap-add's Q(g).(31 - g) in one rounding" | b, reading 1: a rounded term enters the overlap-add that later frames read, with a stated bound (g guard bits). b, reading 2: the overlap-add feeds no output back (not a recursion), and its word is the sample's 32 bits, not wider. e, reading 1: it runs the carried FFT (see fft). e, reading 2: it is not in `NOTICE.md`, and Griffin and Lim 1984 states its method. (a) none: closed windows, divisors computed in `reset` (`stft.h:389-402`) |
| svf | a, b; e judgement | a via `svf_design`. b: `svf.h:26` "runs on 64-bit states, 24 bits below the sample's last, saturating at 180 full scales"; `detail/svf_kernel.h:189` "The two states saturate at 180/256 of the word" | e, reading 1: `NOTICE.md:128-129` carry two TapTools choices (the Butterworth Qs with the resonance's `k (1 - resonance)` floored at 1/100; the five-stop morph), which Simper, the cookbook and Oppenheim and Schafer (`svf_design.h:8-16`) do not state. e, reading 2: `NOTICE.md:123-124` "carried as ideas, not as code: nothing of TapTools' `svf.h` is in the library" |
| svf_design | a; b judgement; e judgement | a: `src/svf_design.cpp:105` `k_edge_bisections = 24` (`edge_of`, lines 428-441); line 582 the tail's passes until settled; line 944 `within_limits` | b, reading 1: it includes `detail/svf_kernel.h`, and `within_limits` checks a fixed design against the states' 180 full-scale bound. b, reading 2: a design holds no state. e: as svf |
| table_view | none | | |
| tap | none | | |
| tone | none | `tone.h:8` the sine "its Taylor series ... 7 terms" (excluded); float and double | |
| true_peak_meter | b judgement | `true_peak_meter.h:13` "the largest sum, 2.023 x full scale, is below 2^30 from Q15 and 2^46 from 32 bits" | reading 1: it keeps a state wider than the sample (the hop's peak, int64 for 32-bit formats, `true_peak_meter.h:86, 126`) with a stated bound. reading 2: the bound is on one frame's interpolator sum, not on a state's growth; the kept peak is a maximum and does not grow. (a), (e) none |
| unpack | none | | |
| version | none | | |
| window | e judgement | `window.h:6-12` Harris 1978 and Kaiser 1974 forms, "The cosines are the FFT's own, from integer" arithmetic; I0 by series | (a) none: closed forms. e, reading 1: its cosines (`src/fft_trig.h`, `NOTICE.md:58`) and I0 (`src/bessel_i0.h`, `NOTICE.md:46`) are carried, and Harris and Kaiser do not state those methods. e, reading 2: the window's own method is fully stated by Harris 1978 and Kaiser 1974 |
| wire | none | | |

Counts without the judgements. (a) is met by 14 headers: biquad, biquad_design, guard_band, iir_halfband, iir_tables,
iir_thirdband, loudness_design, loudness_meter, pink_noise, ppm_design, ppm_meter, ramped_biquad, svf, svf_design.
(b) is met by 15: agc, autocorrelation, biquad, compressor, cross_correlation, expander, guard_band, iir_halfband,
iir_thirdband, limiter, loudness_meter, ppm_meter, ramped_biquad, rms_meter, svf. No design header is among them.
(d) is met by 3: async, handoff, mailbox. (e) is met by 21: async, async_bank, async_servo, biquad, biquad_design,
bridge, bridge_chain, bridge_tables, fft, fir, fir_design, guard_band, handoff, iir_cascade, iir_halfband, iir_tables,
nyquist_tables, profile, rational_chain, resample, sample_traits.

43 headers meet none; gain, mix and oversample are among them, each with a judgement note. Ten more meet a criterion
only as a judgement: compiler, fed_by, feeding, fft_fir, fft_fir_design, iir_phase, junction_traits, stft,
true_peak_meter, window.

## 2. Groups

| Notebook | Headers | Criteria (union) | Differs from the draft how |
|---|---|---|---|
| svf | svf, svf_design | a, b; e judgement | Draft a, b holds. (e) added as a judgement: TapTools' two choices, "carried as ideas, not as code" |
| dynamics | compressor, limiter, expander, dynamics_design, agc, agc_design | b | Draft had dynamics (a, b) and agc (a, b) apart. (a) fails for both: `src/dynamics_design.cpp` holds every designer, including agc's (`agc_scalars_of`, line 266), and has no search or iteration; the log-domain generator solves directly. By the shared-kernel rule they are one group: agc includes `detail/dynamics_kernel.h` as the three stages do. Kept apart, each is (b) alone |
| biquad | biquad, biquad_design, ramped_biquad | a, b, e | Draft a, b; (e) added (DspTap's `iir_fixed.h`, `recursive_tail.h`, the Butterworth). By the literal shared-kernel rule, loudness_design and loudness_meter (`biquad_kernel.h`, `iir_fixed.h`, `biquad_design::from_double`) and guard_band (`biquad_kernel.h`, `iir_fixed.h`) share this kernel and could fold in (judgement) |
| loudness | loudness_meter, loudness_design | a, b; e judgement | Split from the draft's loudness group. Its (a) comes only through `biquad_design`'s searches; (b) from the 64-bit hop sum and the fixed K-weighting |
| ppm | ppm_meter, ppm_design | a, b | New, split out of the draft's loudness group. It shares no design with the loudness meter: only `detail/meter.h`'s reading helpers (`amplitude_db`, `meter_magnitude`, `over_full_scale`, `reading_t`) |
| true peak | true_peak_meter | b judgement | Split out of the draft's loudness group; a notebook only if (b) is read as met. It shares only `meter.h`'s reading helpers with the others |
| windowed sums | rms_meter, autocorrelation, cross_correlation | b | New. All three sum through `meter.h`'s `meter_shift`, `meter_sum_t` and `meter_product`, with the stated s = floor(log2 Window) |
| rational | resample, rational_chain, nyquist_tables, profile; fir, fir_design; oversample and sample_traits possible | e; a judgement | Draft a, b, e. (b) fails: FIR stages keep samples and sum within one output. (a) becomes a judgement: the Nyquist search runs in the generator but checks carried pins, and the quantizers' correction loops are greedy. profile added (`detail/rational_pins.h`, the same generator; it is also included by iir_halfband, iir_thirdband, guard_band, bridge_chain). fir and fir_design share no kernel or generator with resample (`fir_kernel.h` and `fir_spread` are separate copies of DspTap's code); by the literal rule they are a group of their own (e; a judgement). oversample is built on resample (none of its own). sample_traits (e) is in no draft group; it is the arithmetic under every fixed-point FIR here |
| bridge | bridge, bridge_chain, bridge_tables | e; a judgement | Draft a, e: (a) becomes a judgement; the taps-per-phase search ran in SampleRateTap and `bridge_tables.cpp` runs none. bridge_chain shares the Nyquist generator (`search_m` at 147/160) and `resample.h`'s `quantize_row` with rational |
| iir_rate | iir_halfband, iir_thirdband, iir_cascade, iir_phase, iir_tables, guard_band | a, b, e | As the draft. iir_cascade's (a), (b) and iir_phase's (e) are judgements; the group's union does not depend on them |
| async | async, async_bank, async_servo | d, e; a judgement; b judgement | Draft a, d, e: (a) becomes a judgement (a fixed two-pass fit of direct solves); (b) is a new judgement (the step rounded from the float estimate inside the servo's loop) |
| fft | fft | e; b judgement | Draft b, e: (b) becomes a judgement (stage scaling inside one call; no state across frames). By the literal rule stft, window (`src/fft_trig.h` in `src/window.cpp`) and fft_fir run its engine |
| fft_fir | fft_fir, fft_fir_design | e judgement; a judgement | Draft a, b: (a) fails on its own `make()` (one double transform), met only if fir_design's correction loop counts; (b) fails (the previous block's samples, one block shift). (e) is new and a judgement |
| stft | stft, window | b judgement; e judgement | Draft a, b: (a) fails (the windows are closed forms); (b) becomes a judgement (the q31 overlap-add with g guard bits) |
| threads | handoff, mailbox, feeding, fed_by | d; e (handoff) | Draft d holds for handoff and mailbox; feeding and fed_by meet it only as a judgement. (e) added for handoff (SampleRateTap's SPSC ring, no literature). Candidates: junction_traits and compiler (d judgement); async is the other junction |
| pink_noise | pink_noise | a | As the draft |

## 3. Detail headers, `src/` files and generators, with what includes or calls them

### Detail headers (`include/catenae/detail/`)

| Detail header | Public headers that include it | Also included by |
|---|---|---|
| arrival.h | chain, fed_by | |
| async_resampler.h | async | |
| biquad_kernel.h | biquad, biquad_design, guard_band, loudness_design, loudness_meter | detail/iir_fixed.h, detail/recursive_tail.h, tools/tablegen/iir_numbers.h |
| bits.h | gain, svf | |
| bridge_pins.h | bridge | tools/tablegen/bridge_tables.cpp |
| detect.h | analyzer_traits, generator_traits, junction_traits, stage_traits | |
| dynamics_kernel.h | agc, compressor, expander, limiter | |
| fft_fir_kernel.h | fft_fir | src/fft_fir.cpp |
| fir_kernel.h | fir | |
| iir_allpass.h | iir_halfband, iir_thirdband | |
| iir_fixed.h | biquad, biquad_design, guard_band, loudness_meter | detail/iir_allpass.h, detail/svf_kernel.h (for `twos_complement` and `low_word` only), tools/tablegen/iir_numbers.h |
| log_domain.h | dynamics_design, gain (for `apply_q4_27` only) | detail/dynamics_kernel.h |
| log_domain_tables.h | none directly | detail/log_domain.h; written by tools/tablegen/log_domain_tables.cpp |
| made.h | agc, biquad, compressor, expander, fft_fir, fir, limiter, pink_noise, ppm_meter, svf | |
| meter.h | autocorrelation, cross_correlation, loudness_meter, peak_meter, ppm_meter, rms_meter, true_peak_meter | src/meter.cpp (defines `amplitude_db`, `power_db`) |
| rational_pins.h | bridge_chain, profile | tools/tablegen/nyquist_tables.cpp |
| recursive_tail.h | biquad_design, loudness_design | tools/tablegen/iir_numbers.h |
| residue.h | chain, parallel | |
| shift.h | async, biquad_design, convert, dither, loudness_meter, ppm_meter, sample_traits, stft | detail/async_resampler.h, dynamics_kernel.h, fft_fir_kernel.h, iir_allpass.h, iir_fixed.h, log_domain.h, meter.h, svf_kernel.h; src/fft_cmsis.cpp, src/fft_fir.cpp, src/wire.cpp, src/fft_fixed.h; tools/tablegen/iir_numbers.h |
| svf_kernel.h | svf, svf_design | src/svf_design.cpp |
| views.h | chain, fed_by, feeding, parallel, steady | |
| with.h | agc_design, async_bank, async_servo, biquad_design, dynamics_design, fir_design, gain, impulse_train, mix, noise, pink_noise, ppm_design, ramped_biquad, svf_design, tone | |
| xorshift.h | noise, pink_noise | |

### `src/` files

| File | Public header it serves | Includes |
|---|---|---|
| async_bank_design.cpp | async_bank | "bessel_i0.h", catenae/async_bank.h |
| async_bank_fast.cpp, _balanced, _program, _transparent | async_bank (tables written by tools/tablegen/async_bank_tables.cpp) | catenae/async_bank.h |
| async_servo.cpp | async_servo | catenae/async_servo.h |
| bessel_i0.h (private) | used by fir_design.cpp, async_bank_design.cpp, window.cpp | catenae/namespace.h |
| biquad_design.cpp | biquad_design (so biquad, ramped_biquad, loudness_design, loudness_meter) | catenae/biquad_design.h |
| dynamics_design.cpp | dynamics_design and agc_design | both headers |
| fft.cpp, fft_fixed.cpp | fft (so stft, window, fft_fir, fft_fir_design) | catenae/fft.h, "fft_plan.h" |
| fft_plan.h, fft_backends.h, fft_fixed.h, fft_srdif.h, fft_trig.h (private) | fft; fft_trig.h also window.cpp | "fft_backends.h", "fft_fixed.h", "fft_srdif.h", "fft_trig.h" among themselves |
| fft_cmsis.cpp | fft (the CMSIS-DSP back end) | `<arm_math.h>` (line 44), "fft_backends.h" |
| fft_vdsp.cpp | fft (the vDSP back end) | `<Accelerate/Accelerate.h>` (line 34), "fft_backends.h" |
| fft_fir.cpp | fft_fir | catenae/detail/fft_fir_kernel.h, catenae/detail/shift.h |
| fir_design.cpp | fir_design (so fir, fft_fir) | "bessel_i0.h" |
| loudness_design.cpp | loudness_design | catenae/loudness_design.h, catenae/biquad_design.h |
| meter.cpp | the seven analyzers through detail/meter.h | catenae/detail/meter.h |
| pink_noise_design.cpp | pink_noise | catenae/pink_noise.h |
| ppm_design.cpp | ppm_design | catenae/ppm_design.h |
| svf_design.cpp | svf_design | catenae/svf_design.h, catenae/compiler.h, catenae/detail/svf_kernel.h |
| version.cpp | version | |
| window.cpp | window | "bessel_i0.h", "fft_trig.h" |
| wire.cpp | wire, pack, unpack | catenae/detail/shift.h |
| handler/trap.cpp | check (built apart as `catenae::trap_handler`) | catenae/check.h |

### Generators (`tools/tablegen/`)

| Generator | Writes | Uses |
|---|---|---|
| nyquist_tables.cpp | include/catenae/nyquist_tables.h (resample and the chains) | catenae/detail/rational_pins.h |
| bridge_tables.cpp | include/catenae/bridge_tables.h | catenae/detail/bridge_pins.h |
| iir_tables.cpp | include/catenae/iir_tables.h | "cx_math.h", "iir_carried.h", "iir_design.h", "iir_numbers.h", "iir_thirdband_design.h", "iir_thirdband_rows.h" (iir_numbers.h includes catenae/detail/biquad_kernel.h, iir_fixed.h, recursive_tail.h, shift.h and catenae/sample_traits.h) |
| async_bank_tables.cpp | src/async_bank_{fast,balanced,program,transparent}.cpp | catenae/async_bank.h |
| log_domain_tables.cpp | include/catenae/detail/log_domain_tables.h | |
| fft_fir_tables.cpp | examples/fft_fir_tables.h (an example's table, made by the library's own `make()`) | catenae/fft_fir_design.h, catenae/fir_design.h |
| check*.cmake | CTest comparisons of each output | |

### Includes not of the form `"catenae/..."`

- `src/`-private, quoted: "bessel_i0.h", "fft_plan.h", "fft_backends.h", "fft_fixed.h", "fft_srdif.h", "fft_trig.h".
- Generator-local, quoted: "cx_math.h", "iir_carried.h", "iir_design.h", "iir_numbers.h", "iir_thirdband_design.h",
  "iir_thirdband_rows.h".
- System or vendor, angled: `<arm_math.h>` (`src/fft_cmsis.cpp:44`), `<Accelerate/Accelerate.h>`
  (`src/fft_vdsp.cpp:34`), `<intrin.h>` and `<xmmintrin.h>` (`include/catenae/compiler.h:44, 49`).
- `catenae/config.h` has the form but is generated at configure time from `tools/config/config.h.in` into the build
  tree; compiler.h and namespace.h include it.
- `#include` lines inside generators' string literals are output text, not includes: `nyquist_tables.cpp:240, 284`,
  `bridge_tables.cpp:288`, `iir_tables.cpp:481`, `async_bank_tables.cpp:113`, `log_domain_tables.cpp:129`,
  `fft_fir_tables.cpp:81-83`.

## 4. The earlier review's five claims, checked against the code

1. window's forms are closed forms, so not (a): **correct.** `window.h:6-12`; the cosines are integer arithmetic and I0 a
   series, both excluded.
2. svf and biquad meet (e) per NOTICE.md: **biquad correct** (`NOTICE.md:42-44, 56-57`). **svf is a judgement**: NOTICE.md
   lists two TapTools choices, "carried as ideas, not as code".
3. ppm shares no design with the loudness meter: **correct.** Its attack comes from its own Illinois search
   (`src/ppm_design.cpp`), loudness from `biquad_design`. They share only `detail/meter.h`'s reading helpers.
4. gain and mix truncate a ramp step and round a product once in fixed point: **correct** (`gain.h:209-213`,
   `mix.h:8-12`). That alone does not meet (b), since the level is recomputed from the goal each frame, never
   accumulated. The int64 step is the judgement.
5. rms_meter and the correlations sum with stated headroom: **correct.** All three state s = floor(log2 Window) and keep
   64-bit sums across calls, so (b) is met.

## 5. The verdicts I am least sure of, and why

- **Greedy correction loops as (a)** (`fir_spread`, `spread_residual` / `quantize_row`, `async_spread`). Each is "while
  (residual != 0)", literally run until a value reaches a stated level, but it is a finite assignment of unit steps. This
  one reading decides (a) for fir, fir_design and fft_fir, and in part for resample, bridge and async_bank.
- **The rational pins as (a).** The generator runs `search_m` every time and refuses to write when a pin differs, but it
  designs at the carried pin. If that counts, the rational group's (a) is firm. The bridge pins differ: their search
  ran only in SampleRateTap.
- **async_bank's two-pass compensated fit as (a).** It is iterated least squares in shape (fit, probe, correct, refit),
  but with a fixed two passes of direct solves.
- **(b) where a state has headroom but is not a feedback loop**: true_peak's stored peak, the istft overlap-add, the
  FFT's per-stage scaling, gain and mix's int64 step. Under the wording, async's step rounded from the float estimate
  could also count.
- **(e) through carried helpers rather than the header's own method**: window, stft, loudness_*, ramped_biquad,
  iir_thirdband, iir_phase, compiler and fft_fir. Also svf's "ideas, not code".
- **(d) for one-sided participants**: feeding, fed_by, junction_traits, async_servo, compiler.
- **Group boundaries under the shared-kernel rule.** Applied literally, it joins agc to dynamics (taken), and folds
  loudness and guard_band toward biquad (`biquad_kernel.h`, `iir_fixed.h`). It also folds stft, window and fft_fir
  toward fft. I proposed the first only.
- **The design headers' (b)** (biquad_design, svf_design). The component definition counts the kernels they include,
  but a design holds no state. The group verdicts do not depend on this.
