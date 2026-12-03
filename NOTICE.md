# Notices

catenae has no license yet (D33): it is chosen after the coding is complete, and until then
there is no license file and no SPDX line. This file records every file carried into catenae
from another project, the commit it came from, what changed, and the license it had there
(D3, D33). A carried file is a port, not a copy: each one carries catenae's banner, and this
record is where its origin lives.

## Sources

| Source | Commit | License there |
|---|---|---|
| DspTap (`tap/DspTap`) | `b26a7db24137ba4c61896a39a831509a275f5bd4` (origin/main, 2026-11-23) | MIT, below |
| SampleRateTap (`tap/SampleRateTap`) | `4496888e187dfe094e3e02537bc4a8dcb5ecb028` (origin/main, 2026-11-24) | MIT, below |
| DspTap (`tap/DspTap`), SampleRateTap's submodule pin | `4b30a02a15c25568b9931ab6385012fa147dc835` (2026-11-23) | MIT, below |
| DspTap's spike branch (`tap/DspTap`, `ccr-ef01ff18-nxz8n4`) | `ec9b248072b5381aec2d724533186de6b50e7d2f` (2026-11-21), `include/tap/dsp/fft_fir.h` alone (PLAN.md section 12) | MIT, below |
| TapTools (`tap/TapTools`) | `a2b22609cc8e4787c00c34d06cf6423d6c12e0a0` (origin/main, 2026-11-25), for the trial alone (`trial/`, PLAN.md section 10, CG) | MIT, below |

Some of DspTap's files came to it from MuTap and SampleRateTap under the same license; their
own records (DspTap's `platform/README.md` and file headers) give that chain.

## Carried from DspTap at `b26a7db`

| Here | There | What changed |
|---|---|---|
| `.clang-format` | `.clang-format` | `Standard: c++17` (D2); the Max/Min macro shapes removed; owned here with no drift check (D20); a function with a body never on one line, constructor initializers at the constructor's indent and two blank lines kept (the maintainer's layout of 2026-12-03, `STYLE.md` section 2) |
| `.clang-tidy` | `.clang-tidy` | No `k_` prefix required on constants (D30's script replaces it); a per-function complexity ceiling (`readability-function-cognitive-complexity`, threshold 25, macro expansions not counted); every finding an error; the header filter covers catenae's directories |
| `.pre-commit-config.yaml` | `.pre-commit-config.yaml` | The sketch excluded instead of `third_party/` |
| `STYLE.md` | `STYLE.md` | Restated for catenae's decisions: constants by access (D30), include guards (D40), the banner without a license line (D14, D33), the safety idioms of D2, D21, D22 and D27 |
| `cmake/arm-cortex-m4-mps2.cmake`, `cmake/arm-cortex-m33-mps2.cmake`, `cmake/arm-cortex-m55-mps3.cmake` | the same paths | Names (`CATENAE_M4_FPU`, `CATENAE_BARE_METAL`); `-Wno-psabi` removed (a suppression is a recorded deviation, D31, and nothing here needs it); DspTap's FFT test-size setting removed |
| `cmake/hexagon-linux-musl.cmake` | `cmake/hexagon-linux-musl.cmake` | Names; `-ffunction-sections -fdata-sections` and `--gc-sections` added (PLAN.md section 7.1) |
| `platform/cortexm_startup.c` | `platform/cortexm_startup.c` | The fault marker is `CATENAE_TESTS_FAULT`; a weak `SysTick_Handler` in the vector table, which the battery's timer-interrupt test defines |
| `platform/mps2_an386.ld`, `platform/mps2_an505.ld`, `platform/mps3_an547.ld` | the same paths | `.rodata` in its own output section, so the size probes read `.text` and `.rodata` apart |
| `tools/qemu_insn_plugin/insn_count.c` | `tools/qemu_insn_plugin/insn_count.c` | The marker symbols and output lines renamed (`catenae_call_begin`, `CATENAE_INSN_COUNT`, `CATENAE_CALL_MAX`) |
| `tests/bare_metal_main.cpp` | `tests/bare_metal_main.cpp` | Names (`CATENAE_BARE_METAL_FILTER`, `CATENAE_TESTS_COMPLETE`) |
| `tests/CMakeLists.txt` (the registration helper) | `tests/CMakeLists.txt` | `catenae_add_gtest_executable`; GoogleTest fetched as a system dependency; the battery's own sources are catenae's |
| `bench/icount/smoke.cmake` | `bench/icount/smoke.cmake` | Runs a cross binary under its emulator; the marker is `CATENAE_ICOUNT_DONE` |
| `.github/workflows/ci.yml` (the Cortex-M legs), `.github/workflows/bench.yml` | `.github/workflows/ci.yml`, `.github/workflows/bench.yml` | Restructured for catenae's legs and keys: the cached Arm toolchain, the one-shot QEMU legs, the plugin build and the Hexagon key's pins are theirs |
| `include/catenae/sample_traits.h` | `include/tap/dsp/sample_traits.h` | In catenae's inline namespace (section 3.4); its constants named without `k_` (D30); the float profile accumulates in `float`, not `double` (D36); every signed shift through `catenae/detail/shift.h` and every narrowing through `catenae/narrow.h`; the detection trait `is_kernel_sample<T>` in place of the C++20 concept (D2) |
| `bench/layout/layout_main.cpp`, `bench/layout/CMakeLists.txt` | the same paths | Rewritten on catenae's stages: `gain`, `delay`, `map` and the strip in place of the Butterworth and the bench-local gain; planar as Ch mono configurations, each with its own state; the input made a block at a time, so nothing is allocated; each step counted inside `catenae_host_counted()` on the host; the checksum folds whole words; a pair's agreement through `bench/icount/agree.cmake` in place of `pair.cmake` |
| `fit/bridge/design.h` (the fit milestone's skeleton, throwaway) | `include/tap/dsp/kaiser.h` | `bessel_i0`, `kaiser_beta`, `sinc` and `design_prototype`, and `estimate_taps`'s formula inverted to the attenuation a tap count reaches |
| `fit/bridge/bridge.h` (throwaway) | `include/tap/dsp/fir_kernels.h` | The loop shape of `dot_row` and `dot_row_reversed`, accumulating in `float` (D36) where DspTap accumulates in `double` |
| `fit/rational/design.h` (throwaway) | `include/tap/dsp/nyquist.h` | Table values only: printed from `design_nyquist` with `kaiser_beta(74)` |
| `tests/test_sample_traits.cpp` | `tests/test_sample_traits.cpp` | The same battery over the renamed constants, at C++17; `FloatMacAccumulatesInFloat` in place of the test of a `double` accumulator (D36); each test cites its requirement |
| `include/catenae/detail/biquad_kernel.h` | `include/tap/dsp/iir_kernels.h` | The floating `biquad_cascade` and `biquad_cascade_block` (with `biquad_cascade_group` and the channel grouping): C++17, in catenae's inline namespace, over a `std::array` of rows with the denominator's sign written in the subtraction (the same bits); floating point only, the fixed-point cascade arriving at C6 |
| `include/catenae/detail/recursive_tail.h` | `include/tap/dsp/butterworth.h` | `scaled_matrix`, `cascade_transition` and `cascade_flush_window`, the last as `decay_frames` with its start and goal made arguments, so one search gives the exact and the practical tail of any cascade |
| `include/catenae/biquad_design.h`, `src/biquad_design.cpp` (the Butterworth and the group delay) | `include/tap/dsp/butterworth.h`, `include/tap/dsp/iir_design.h` | `design_butterworth_lowpass` and `butterworth_latency_deviation` as compiled functions over spans; `sections_group_delay` and `sections_response` likewise; the cutoff bounds kept as `min_frequency<S>`; rejection by `make()`'s status instead of `raise` |
| `include/catenae/compiler.h` (the control register) | `include/tap/dsp/subnormals.h` | `k_subnormal_control`, `k_flush_to_zero_bits`, `floating_point_control` and `subnormals_flushed`, with `flush_to_zero_as_stated` beside them for the build's statement (AOU-008); no debug-build assertion, the check being the audit level's |
| `src/fir_design.cpp` (the window, its beta and the sinc) and `src/bessel_i0.h` (its I0, which `src/window.cpp`'s Kaiser window also uses) | `include/tap/dsp/kaiser.h` | `bessel_i0`, `kaiser_beta` and `sinc` as functions of the compiled designer; `design_prototype`'s window argument and its normalisation to unity gain at DC, for one filter where DspTap's is a polyphase prototype; the four responses written new |
| `include/catenae/fir_design.h` (`fir_taps_estimate`, the quantization) | `include/tap/dsp/kaiser.h` (`estimate_taps`), `include/tap/dsp/quantize.h` | `estimate_taps` made `constexpr`, its ceiling by hand; `quantize_row_preserving_sum` over the first half in the caller's workspace, its correction loop as `fir_spread`, and `quantize_symmetric_row_preserving_sum`'s mirror, extended to an odd count by a centre that takes the row's residual (new here) |
| `include/catenae/detail/fir_kernel.h` (the fixed-point dot) | `include/tap/dsp/fir_kernels.h` (`dot_row`) | The scalar mac chain alone, the SMLALD and Helium paths waiting for C6; the history a mirrored line per channel; the floating sum in four partial sums (D36), where DspTap's ascends in `double` |
| `tests/test_fir_design.cpp` (the reference quantizer) | `include/tap/dsp/quantize.h` | `quantize_row_preserving_sum` written out over a vector, the battery's independent reference |
| `tools/tablegen/nyquist_tables.cpp` (the designer) | `include/tap/dsp/nyquist.h` (`design_nyquist`), `include/tap/dsp/kaiser.h` | `design_nyquist` over `bessel_i0`, `kaiser_beta` and `sinc` at C++17 in a host tool, which writes each design's prototype as hexadecimal constants (`include/catenae/nyquist_tables.h`) so that no image designs at run time; at every key it writes, the prototype is DspTap's bit for bit |
| `include/catenae/resample.h` (`quantize_row`, `spread_residual`) | `include/tap/dsp/quantize.h` (`quantize_row_preserving_sum`) | `constexpr` over a row of fixed size, its correction loop as `spread_residual`, so a fixed-point row is a constant of the type |
| `src/fft_srdif.h` | `include/tap/dsp/fft/srdif.h` (`detail::srdif_rdft`) | A private header of the compiled core, explicitly instantiated for float and double (PLAN.md 7.1); C++17 (index sequences for the template lambdas, `if constexpr`); the buffer is D25's frame of N/2 + 1 `complex<T>` with the Nyquist bin at N/2, and the sign exp(-i), the conjugation folded into the post-pass as exchanged subtractions (bit-equal to DspTap's output conjugated, but for the sign of a zero); the tables are a caller's constant, never allocated; the kernel, permutation and post-pass arithmetic unchanged |
| `src/fft_fixed.h`, `src/fft_fixed.cpp` | `include/tap/dsp/fft/fixed_point.h` (`detail::fixed_point_rdft`), `fft_arith.h` (`fft_arith<std::int32_t>`, `fft_arith<std::int16_t>`), `tables.h` | C++17; over D25's frame of N/2 + 1 `complex<int32_t>`, the Nyquist bin at N/2, and the sign exp(-i): the forward's conjugation folded into the post-pass as exchanged subtractions and the inverse's input negated before DspTap's statements read it, so q31's forward and block-floating inverse and q15's forward are DspTap's output conjugated, bit for bit (checked against DspTap at this commit at every length to 65536); q15's widened block in the caller's scratch, not the engine's; the table-free permutation of `fft_srdif.h`; the tables constants of the core from `fft_trig.h`'s integer arithmetic, not libm, the kernel's twiddles only to 3M/4 and q15's held as int16 halves; the arithmetic unchanged |
| `src/fft_vdsp.cpp` | `include/tap/dsp/fft/backends/accelerate.h` (`detail::accelerate_real_fft_f32`) | vDSP's constants (the forward halved; the inverse of the doubled spectrum quartered) and the halves' placement 32 bytes past a 64-byte boundary, kept; no conjugation, the contract being exp(-i); double added at the same constants; one setup per format made at load and shared, where DspTap's engine makes its own; the halves in the caller's scratch, not the engine's |
| `tests/test_fft_backend.cpp` (the scratch's place and an on-bin tone's empty bins) | `tests/test_fft_backend.cpp` (`fft_alignment_stability`, `fft_tonal_accuracy`) | The gates over catenae's plans and every back end: the scratch moved within one buffer in place of the heap shifted between engines; the tone's median distance against the double engine at DspTap's 1e-5 |
| `include/catenae/detail/iir_fixed.h` | `include/tap/dsp/iir_kernels.h` (`iir_traits<std::int16_t>`, `iir_traits<std::int32_t>`, `detail::wide_accumulator`, `detail::shift_toward_zero`, `detail::wrap_add`, `biquad_cascade`'s fixed-point branch) | C++17, in catenae's inline namespace, the biquad alone (the allpass sections wait for C7): its arithmetic bit for bit, every conversion and shift written so C++17 defines it (`twos_complement`, `shift_right`), the denominator's sign written in the subtraction, and the Q31 output's rounding taken as two shifts, so a joint within 2^28 of the int64 maximum saturates where DspTap's sum overflows; a block kernel with the joints in locals, and the output times a design's gain shift 2^k |
| `src/biquad_design.cpp` (`linf_scale`) | `include/tap/dsp/iir_design.h` (`apply_section_gains`, `cheby2_linf_gains`) | The L-infinity distribution (Jackson 1970) of any cascade, its peaks found by a search of catenae's own: real squares in place of complex division, a uniform scan and one about each pole pair's angle, the contending scans refined by golden section |
| `src/fft_trig.h` | `include/tap/dsp/fft/srdif.h` (`detail::srdif_trig`) | constexpr at C++17: a leading-zero count of its own, and an exact power-of-two scaling in place of `std::bit_cast`, so a table is a constant of the compiled core |
| `tests/test_fft.cpp` (the fingerprints), `tests/support/fft_fingerprints.h` | `tests/test_fft_srdif_fingerprint.cpp`, `tests/support/srdif_fingerprints.h` | The method kept (FNV-1a-64 over a forward then an inverse of a fixed 24-bit input, one row for every leg at contraction off); new pins over D25's frame, since DspTap's are of its exp(+i) packing (PLAN.md section 12) |
| `bench/icount/fft_main.cpp` | `bench/bench_fft.cpp` (the `rfft_*` scenarios) | The scenario (a forward and an inverse over 2^20 samples at N = 512 and 2048) on catenae's plan and frame, with catenae's markers and checksum |

## Carried from DspTap at `4b30a02`

| Here | There | What changed |
|---|---|---|
| `tools/tablegen/cx_math.h` | `include/tap/dsp/detail/cx_math.h` | The libm-free double math for the table generator, unchanged but for C++17: `std::bit_cast` a `memcpy`, `std::bit_width` a loop, the functions `inline` rather than `constexpr`; two tests for infinity written `!(x < infinity)` for `-Wfloat-equal`. The generator's designs are DspTap's constant evaluation's bits (`tools/reference/dsptap_iir_tables_check.cpp`, CAT-IIR-TABLES-001) |
| `tools/tablegen/iir_design.h` | `include/tap/dsp/iir_design.h` | The nonlinear half-band (Gazsi's explicit formulas as DspTap rewrites them, its order rule and margin) and the odd-order Chebyshev II (`design_cheby2_lowpass`, `apply_section_gains`), for the host |
| `tools/tablegen/iir_carried.h` | `include/tap/dsp/detail/iir_tables_data.h` | The committed near-linear half-bands at the four profiles and divisors 1, 2, 4 and 8, and the guard band FIRs in double and for Q15 at the orders the settings take, as data |
| `tools/tablegen/iir_numbers.h` | `include/tap/dsp/iir_design.h`, `include/tap/dsp/iir_kernels.h` | The group delays, `floating_flush_frames` and the Q15 and Q31 one-multiplier recursions the windows are counted with, run by the generator, which writes their numbers beside each design |
| `include/catenae/detail/iir_allpass.h` | `include/tap/dsp/iir_kernels.h` (`iir_traits`, `allpass1_path`, `allpass2_path`, `detail::mul_q31_floor`, `wide_accumulator::add_shifted30`) | The allpass sections in every format and the paths that chain them, their arithmetic bit for bit, every sum and shift defined in C++17; the coefficient tables built at compile time by the stage |
| `tools/reference/make_iir_vectors.py` (`halfband_order`, `halfband_mp`, `cheby2_mp`, `sections_mag_mp`) | `tools/iir/iir_design.py` | The mpmath designs the scipy legs import, carried into the script (D3) |

## Carried from DspTap's spike branch at `ec9b248`

| Here | There | What changed |
|---|---|---|
| `include/catenae/fft_fir.h`, `include/catenae/fft_fir_design.h`, `src/fft_fir.cpp` | `include/tap/dsp/fft_fir.h` | Overlap-save kept: per channel the window of the block before and this one, 2 Block samples, through the forward, times the taps' spectrum, through the inverse, its last Block samples kept; the spectrum of the taps zero-padded to 2 Block computed in double, the inverse's 2/N folded in; the product (ac - bd) + i(ad + bc); the default block, the smallest power of two at least max(L - 1, 16). Now a stage that works in blocks (input group Block, a block written whole when its last frame arrives), where DspTap's is frame-synchronous with the block's delay built in; the spectrum a design made by `make()` into the caller's table or a checked table in ROM, viewed (D54); D25's frame; the product in the compiled core |

## Carried from SampleRateTap at `4496888`

| Here | There | What changed |
|---|---|---|
| `include/catenae/handoff.h` (the ring) | `async/include/tap/sr/async/spsc_ring.h` | The mechanism kept: two indices that run free and wrap by a power-of-two mask, the producer's stored with release after it writes and loaded with acquire by the consumer before it reads, and the reverse for the consumer's. Now frames of a compile-time port in a plain-storage state (D50), the indices plain 32-bit words under `detail::atomic_*` (D19, DEV-004), no cached copy of the other side's index, the capacity a template argument and no allocation; the fill policy, `serves`, `restart` and `report` written new (PLAN.md section 12) |
| `fit/rational/stage.h`, `ratio.h`, `chain.h` (the fit milestone's skeletons, throwaway) | `rational/include/tap/sr/rational/stage.h`, `ratio.h`, `chain.h` | The schedule; `stage_base`'s `outputs_for`, `frames_needed`, `reset`, latency and `window_frames`; `build_table` and `trim_row` (the `float` path, made `constexpr`); `basic_stage`'s `process` as `run`, its cursor, `append_frame`, `compact` and `emit`; the ratio's charter checks and `ratio_traits`; `design_divisor`, `chain_rates` and two chain names |
| `fit/bridge/schedule.h`, `design.h`, `bridge.h` (throwaway) | `bridge/include/tap/sr/bridge/schedule.h`, `design.h`, `phase_table.h`, `converter.h` | `schedule_entry`, `make_schedule` and the `frames_needed` arithmetic; `validate_profile`'s checks, the cutoff formula, the per-branch DC normalisation and the 160/147 numbers; the stored half of tap-reversed rows, `is_mirrored` and `stored_index`; `restart`'s values, `outputs_for`, and `process_walk`'s order, compaction and slack, as a catenae stage over a table design made into the caller's storage |
| `include/catenae/resample.h` | `rational/include/tap/sr/rational/stage.h` | The schedule (phase n M mod L, its advances and the pre-advance), the L-phase machine and the M-branch commutator, `build_table` and `trim_row` at compile time for every format, the Q15 decimator's branches at unity with the 1 / M in the one rounding and the mixed ratio's power-of-two gain, `append_frame`, `compact` and `emit` with the 64-frame slack, now the default of the stage's `Slack` argument (F14); now a stage with a plain state (D50) over a design that is a type (D54); the float sum in four partial sums (D36), where SampleRateTap's ascends; the double and fixed-point sums in its order |
| `include/catenae/detail/rational_pins.h`, `include/catenae/profile.h`, `tools/tablegen/nyquist_tables.cpp` (`design_beta`, the search, the keys) | `rational/include/tap/sr/rational/design.h`; DspTap's `include/tap/dsp/nyquist.h` at `4b30a02` | The four profiles' numbers (A and the passband over the lowest rate) and their relaxation tables, `k_super_economy_relaxations` to `k_transparent_relaxations`, at the design divisors within a family (1, 2, 3, 4, 6, 8, 12) and at 147/160, the stage at `bridge`'s rate; `design_beta`, Kaiser's beta for the attenuation plus 4 dB; the pin search (the smallest m meeting A with 1 dB to spare on 16384 points), which the generator runs to check every pin. Now the profiles are types and the pins constants a design is chosen by at compile time; no search runs in the library |
| `include/catenae/rational_chain.h` | `rational/include/tap/sr/rational/chain.h` | `design_divisor` and `chain_rates` (each stage's lower rate over the chain's lowest, rounded down to 2^a 3^b), the 25 named chains and the eight chains by intent with their tiers. Now a type alias over `chain<>` whose stages carry their divisor at compile time, where SampleRateTap's constructor relaxes a run-time profile; each name a family over the formats; `macs_per_output_exact` is the matrix battery's, not the chain's |
| `tests/support/rational_matrix_rows.h` (by `tools/reference/carry_matrix_rows.py`) | `rational/tests/coverage/matrix_rows.h` | The 92 rows within a family as data: each tier's chain as L, M and divisor, the MACs and latency at each profile; the flag dropped, false on every one of them |
| `tests/support/bridge_matrix_rows.h` (by `tools/reference/carry_matrix_rows.py`) | `rational/tests/coverage/matrix_rows.h` | The 90 rows through `bridge` as data: each tier's chain as L, M, a divisor that may be a fraction, and `bridge`'s rate scale, the MACs and latency at each profile, and the flag |
| `include/catenae/bridge.h`, `include/catenae/detail/bridge_pins.h` | `bridge/include/tap/sr/bridge/design.h`, `schedule.h`, `phase_table.h`, `converter.h` | The four profiles' numbers (the passband edge, the stopband and the taps per phase in each direction); the schedule, the phase table's stored half of tap-reversed rows quantized row by row, an upper phase read from its partner's row backward, `restart`'s values, `outputs_for` and `frames_needed`, and `process_walk`'s order, compaction and 64-frame slack, now the default of the stage's `Slack` argument (F14). Now a stage with a plain state (D50) over a design that is a type (D54), its rows built at compile time for every format; the float sum in four partial sums (D36), where SampleRateTap's ascends in `double`; the double and fixed-point sums in its order (DspTap's `dot_row` and `dot_row_reversed`); no rate scale in the type, no custom profile, no run-time design |
| `tools/tablegen/bridge_tables.cpp` | `bridge/include/tap/sr/bridge/design.h` (`design_prototype`); DspTap's `include/tap/dsp/kaiser.h` at `4b30a02` (`bessel_i0`, `kaiser_beta`, `sinc`, `design_prototype`) | The design at C++17 in a host tool, which writes each design's stored half as hexadecimal constants (`include/catenae/bridge_tables.h`) so that no image designs at run time; every value is SampleRateTap's phase table's in double, bit for bit (`tools/reference/srt_bridge_tables_check.cpp`) |
| `include/catenae/bridge_chain.h` | `rational/tools/coverage/matrix.py` (`divisor`); `rational/tests/test_matrix.cpp` | The coverage rule's design divisor across the families: a stage's lower rate over the lower of the chain's ends, rounded down to 2^a 3^b at or above 1, 147/160 below; how SampleRateTap's matrix test builds a chain through `bridge` |
| `tests/test_bridge_cross_validation.cpp` | `bridge/tests/test_cross_validation.cpp` | The cross-validation against the asynchronous converter's resampler at the pinned rate: the alignment by T - 1 zeros, the centres' skew in the first step and the one-output offset, every phase seen, the tolerances; over catenae's own bank (`async_bank_design::make`) and resampler, its steps exact Q0.64 fractions where SampleRateTap's are rounded doubles |
| `tools/reference/make_bridge_vectors.py` | `bridge/tools/reference/make_reference_vectors.py` | The input, the design from the published math and scipy's upfirdn, for each direction at each profile; the profiles' numbers read from `bridge_pins.h`; the output a header in catenae's form, with a `--check` |
| `include/catenae/iir_halfband.h` | `rational/include/tap/sr/rational/iir_stage.h`, `iir_chain.h` | The machines (the latch, the near-linear ring, the commutator's phase), `window_from` and its fixed-point decays, the latency members and the cascades' divisors. Now stages with plain state over designs that are types, their numbers the table generator's; the cascade a `chain<>`, which flushes by zeros at its input where DspTap's chain feeds each stage its window (the same frames but for a cycling stage's residue, CAT-IIR-HALFBAND-005); no custom profile and no run-time design |
| `include/catenae/guard_band.h` | `rational/include/tap/sr/rational/guard_band.h` | The settings' orders by the half-band they serve, both forms, the windows, the Q15 rows at 70 dB and the symmetric quantization. Now a stage over catenae's biquad kernels (DspTap's arithmetic bit for bit) and resample's sums, float's in four partial sums (D36); no custom setting |
| `tools/reference/make_iir_vectors.py` | `rational/tools/reference/make_iir_reference_vectors.py`, `make_guard_band_reference_vectors.py` | The two scipy legs in one script: the inputs, the direct form at 60 digits, scipy's own Chebyshev II and its checks, the committed rows read from catenae's `iir_tables.h`; the output a header in catenae's form, with a `--check` |
| `tools/reference/make_rational_vectors.py` | `rational/tools/reference/make_reference_vectors.py` | The input, the design from the published math, the stage's gain rule and scipy's upfirdn, for the single stages at divisor 1 and the eight chain legs at economy; the pins read from `profile.h`'s numbers; the output a header in catenae's form, with a `--check` |
| `scripts/icount.py` | `scripts/icount.py` | catenae's keys (DspTap's set and `host`), markers and binary prefix; DspTap's `--record`, and its `--prefix` with `--report-only` for the layout benchmark; one engine |
| `scripts/ceilings.py` | `scripts/ceilings.py` | The map and call-graph readers, the disassembly bound and the ceiling rule kept; the figures are C0a's (`.text`, `.rodata`, `.data`, `.bss` apart, the start-up functions and stack, each call's static and painted stack) on every Arm key; call graphs merged across the probe and the compiled core; the pretend-argument area each prologue reserves added to GCC's frames (`pretend_args`) |
| `scripts/apt_install.sh` | `scripts/apt_install.sh` | The banner only |
| `scripts/fetch_hexagon_toolchain.sh` | `scripts/fetch_hexagon_toolchain.sh` | The destination is an argument; prints the root the toolchain file reads |
| `scripts/tidy.sh` | `scripts/tidy.sh` | The compile database is configured with Clang and the bench targets |
| `tools/probe/call_marker.h`, `tools/probe/stack_meter.h` | the same paths | Names and include guards (D40) |
| `.claude/hooks/session-start.sh`, `.claude/settings.json` | the same paths | No submodule step (catenae has none) |
| `.github/workflows/ci.yml` (the hosted, sanitizer and Hexagon legs), `.github/workflows/style.yml`, `.github/workflows/docs.yml` | `.github/workflows/ci.yml`, `ci-arm64.yml`, `style.yml`, `book-pages.yml` | Restructured for catenae: C++17, 20 and 23 on every hosted leg with waf beside CMake; the arm64 leg on every pull request; no drift check; no print edition (D46) |
| `include/catenae/async_bank.h`, `src/async_bank_design.cpp`, `tools/tablegen/async_bank_tables.cpp` and the banks it writes (`src/async_bank_fast.cpp`, `_balanced`, `_program`, `_transparent`) | `async/include/tap/sr/async/polyphase_filter.h` (`filter_spec`'s four profiles, `polyphase_filter_bank`), `converter.h` (`config_rejection`'s filter checks); DspTap's `include/tap/dsp/kaiser.h` (`kaiser_beta`, `sinc`, `design_prototype`, `solve_dense`, `design_prototype_compensated`) and `quantize.h` (`quantize_row_preserving_sum`) at `4b30a02` | The designs' arithmetic in the same order, so every table is SampleRateTap's bit for bit; the band edges exact fractions of the rate in place of Hz at a sample rate; the profiles' tables generated into ROM, one source a bank, and any other geometry a design made by `make()` into the caller's storage, viewed (D37, D54), its vectors the caller's workspace; failure a `status` (D21) |
| `include/catenae/detail/async_resampler.h` | `async/include/tap/sr/async/polyphase_filter.h` (`fractional_resampler`, `blend_row_phase`, `interpolate_phase`), `sample_traits.h` (the blend stratum) | The Q0.64 phase and its slips, the blend's fractions and the chunked pop with its compaction kept; now a plain-storage state with the blended row in it and kernels over it, the deviation a Q0.64 step the caller converts, one frame-major history at every channel count, the float sum in four partial sums (D36) where SampleRateTap accumulates in double, a double blend added |
| `include/catenae/async_servo.h`, `src/async_servo.cpp` | `async/include/tap/sr/async/pi_servo.h` | The type-2 PI loop, its three stages with their smoothers, holds, hand-offs and clamp, and `servo_config`'s defaults, kept; now a configuration of per-frame gains made by a `constexpr` `make(spec, rate, push)` (the poles by a series, no libm) and a plain float state, the update compiled once in float; the promotions judged on the quiet cascade's error, the hold's plain mean handed on, and the demotions widened by half a push (CF finding F1) |
| `include/catenae/async.h` | `async/include/tap/sr/async/converter.h` | `basic_converter`'s push and pull (the fill to the target and a window, the prime, the resync at the high water, the servo's update, the 64-frame fade-in, the underrun) and `publish_status` as `report`, `reset_from_consumer` as `restart`; now a junction (D19) whose target is a template argument with no raise, whose start discards the oldest frames above it as a handoff's does (D51), and whose step is made from the float estimate's bits |
| `tests/support/async_sine_fit.h` | DspTap's `include/tap/dsp/analysis/sine_analysis.h` at `4b30a02` (`fit_sine`, `fit_sine_tracked`, `snr_db`) | The least-squares sine and its tracked frequency, over a vector, the normal equations solved by Cramer's rule |
| `tests/support/catenae_test/analysis.h`, `tests/test_analysis.cpp` | DspTap's `include/tap/dsp/analysis/sine_analysis.h`, `multitone_analysis.h` and `kaiser.h` (`solve_dense`) at `4b30a02`; its `tests/test_analysis.cpp` and `test_analysis_typed.cpp` | The sine fit, fixed and tracked, the tone comb, the joint fit and the program-weighted SNR, their arithmetic in the same order: C++17, a view of `data()` and `size()` where DspTap took a `std::span` or a range concept, the unused first rate argument of `program_weighted_snr_db` dropped. Equal to DspTap's instruments bit for bit on the same samples in float, double, Q15 and Q31 (checked out of tree, 2026-12-03). Of the tests, the floors on exact signals and the fixed-point reads; the comparisons with DspTap's instrument before it was a template are not carried |

## Carried from TapTools at `a2b2260`

Throwaway, as `fit/`'s skeletons were: nothing under `include/` or `src/` includes them.

| Here | There | What changed |
|---|---|---|
| `trial/taptools/ramp.h` | `include/taptools/svf.h` (`ramp`, `ramp_to`, `tick_ramps`), `delay.h` (`ramp`) | The ramp as a plain state and three functions over it; the target is the design's, so a stage's `run` starts a ramp where the two differ; `==` written as two comparisons for `-Wfloat-equal` |
| `trial/taptools/svf.h` | `include/taptools/svf.h` (`svf_filter`: `update_shape`, `update_cutoff`, `morph_mix`, `core`, `butterworth_q`, `clamp_param`) | The clean circuit as a catenae stage over `Ch` channels, its targets a design made by `make(params, rate)`, its ramps and coefficients a plain state, a signal-rate cutoff as one more input channel; the arithmetic unchanged (TapTools' output bit for bit in `double`); the driven circuit and its oversampling left out |
| `trial/taptools/delay_line.h` | `include/taptools/delay.h` (`delay_buffer`, `line`) | The line as a catenae stage, its longest delay a template argument and its buffer in the state; the arithmetic unchanged (bit for bit in `double`); `multitap` left out |
| `trial/taptools/vco.h` | `include/taptools/vco.h` (`vco_osc`: `step`, the waveforms, drift, jitter and vibrato, `compute_tolerances`, `clamp_param`) | The oscillator as a generator and as a stage whose input carries FM and sync, over one kernel; the arithmetic unchanged, the frequency read before the ramps move as TapTools reads it (bit for bit in `double`); the presets and `process_at` left out |

## Fetched at build time, never kept here

- GoogleTest v1.14.0 (commit `f8d7d77c06936315286eb55f8de22cd23c188571`, BSD-3-Clause), the
  battery's framework, fetched by CMake and cloned for waf.
- waf 2.1.9 (BSD), downloaded and digest-verified by CI to build the `wscript`.
- QEMU's `qemu-plugin.h` (v8.2.2, GPL-2.0-or-later) and QEMU 8.2.2's source, digest-verified,
  only to build the counting plugin and a plugin-enabled `qemu-hexagon` for the ratchet: CI
  tools, never shipped and never linked into catenae.
- The CodeLinaro Hexagon toolchain 19.1.5 (BSD-3-Clause), digest-verified.
- mdBook v0.4.40 (MPL-2.0), digest-verified, to build the guide.

## The license of the carried files, as they had it there

DspTap:

```
MIT License

Copyright (c) 2025-2026 Timothy Place and the DspTap contributors

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

SampleRateTap: the same text, with `Copyright (c) 2026 Timothy Place and the SampleRateTap
contributors`.

TapTools: the same text, with `Copyright (c) 2002-2026 Timothy Place and the TapTools
contributors`.
