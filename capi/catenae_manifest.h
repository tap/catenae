/* @file catenae_manifest.h
 * @brief The C ABI's manifest (PLAN.md section 7.5, D45): one list, expanded twice, written per
 * notebook.
 *
 * Copyright 2026 Timothy Place
 *
 * Plain C, macros only, so both the C header (catenae_c.h) and the C++ definitions
 * (capi/<notebook>.cpp) expand it, with no generator and no step that reads a built object. Each
 * notebook has one section, CATENAE_C_<NOTEBOOK>(X, J, M, D, P, R, K, Y, B, BK, Q, E), whose rows are of twelve kinds:
 *
 *   X(name, in type, in values a frame, out type, out values a frame,
 *     configuration capacity, alignment, state capacity, alignment, workspace capacity,
 *     alignment, shares workspace with)
 *         a chain, run by process; its values are its ports' storage types (float, double,
 *         int16_t for q15, int32_t for q31 and Q4.27, uint8_t for a wire format's bytes),
 *         interleaved. An entry whose workspace type is another's names that entry in the last
 *         column (itself when it shares with none): entries of one chain type that run on one
 *         thread may share one workspace.
 *   J(name, value type, values a frame, configuration capacity, alignment, state capacity,
 *     alignment, report capacity, alignment)
 *         a junction, pushed on one thread and pulled on another.
 *   M(name, maker, (parameter declarations), (parameter names))
 *         a configuration of entry `name` made from numbers (D37's from_spec()).
 *   D(name, maker, table capacity, alignment, scratch capacity, alignment,
 *     (parameter declarations), (parameter names))
 *         a table design made into the caller's storage (PLAN.md 3.3), the configuration over it.
 *   P(name, parameter, value type)
 *         a parameter set between calls.
 *   R(name, reader, value type, count)
 *         `count` values read from the entry's state: an analyzer's result.
 *   K(name, in type, in values a frame, out type, out values a frame, <the X row's six capacities>,
 *     shares workspace with, (control declarations), (control names))
 *         a chain with controls, run by process: an X row whose process takes, after its own
 *         arguments, each control as a pointer to one value a frame and its count, which must be
 *         the call's frames. The stage each drives and its unit are the definitions file's.
 *   Y(name, in type, in values a frame, out type, out values a frame, <the X row's six capacities>,
 *     shares workspace with, key type, key values a frame, (key and control declarations),
 *     (key and control names))
 *         a chain whose stage takes a key, run by process: an X row whose process takes, after its
 *         own arguments, the key as a pointer to its values, interleaved, and their count, which
 *         must be the call's frames times the key's values a frame; then each control as a K row
 *         has them. The stage the key enters is the definitions file's.
 *   B(name, in type, in values a frame, out type, out values a frame, <the X row's six capacities>,
 *     shares workspace with, (backing declarations), (backing names))
 *         a chain that holds a backing, storage the caller supplies: an X row whose init takes,
 *         after the state, each backing as a pointer to its values and their count, in the order
 *         of the chain's backings, each at least what _backing_sizes writes for it; the stage
 *         each backs is the definitions file's.
 *   BK(name, in type, in values a frame, out type, out values a frame, <the X row's six capacities>,
 *      shares workspace with, (backing declarations), (backing names), (control declarations),
 *      (control names))
 *         a chain that holds a backing and whose stage takes a control: a B row's init and
 *         _backing_sizes, and a K row's process.
 *   Q(name, in type, in values a frame, out type, out values a frame, <the X row's six capacities>,
 *     shares workspace with, queue capacity, (control declarations), (control names))
 *         a chain played from a MIDI queue (D69): an X row whose state holds, beside the chain's,
 *         the frame clock, a MIDI queue of `queue capacity` packets, the parser's and the
 *         translation's states and the late count; whose init takes the frame clock's spec after
 *         the state; whose process is `play`, taking after `written` the counter's reading, a
 *         handler and its user pointer, then each control as a K row has them; with _feed and
 *         _push, the producer's, and _dropped and _late. Which stage each control drives is the
 *         definitions file's.
 *   E(name, event)
 *         an event of entry `name`, sent between calls: the entry's `event` acts on its state, as a
 *         stage's event does, from the next frame its stage runs.
 *
 * An entry fixes type-level choices only: the stage or junction type, the formats, the channel
 * counts, the design types, the capacities. The capacities are what a C caller reserves on every
 * * target the library is built for: the largest size there, rounded up to a multiple of 64 bytes,
 * at an alignment of 16.
 * The definitions static_assert that this target's sizes fit, and export the exact sizes.
 */
#ifndef CATENAE_CAPI_CATENAE_MANIFEST_H
#define CATENAE_CAPI_CATENAE_MANIFEST_H

/* clang-format off */

/* notebooks/audio_callback.ipynb: the Butterworth strip of guide/src/audio_callback.md. */
#define CATENAE_C_AUDIO_CALLBACK(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                            \
    X(lowpass, float, 2, float, 2, 128, 16, 64, 16, 576, 16, lowpass)                               \
    M(lowpass, make, (double cutoff), (cutoff))

/* notebooks/what_arithmetic_costs.ipynb: the 63-tap low-pass of examples/arithmetic_costs.cpp. */
#define CATENAE_C_WHAT_ARITHMETIC_COSTS(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                     \
    X(fir_double, double, 1, double, 1, 512, 16, 1024, 16, 576, 16, fir_double)                \
    X(fir_float, float, 1, float, 1, 256, 16, 576, 16, 320, 16, fir_float)                    \
    X(fir_q15, float, 1, float, 1, 192, 16, 320, 16, 448, 16, fir_q15)                        \
    X(fir_q31, float, 1, float, 1, 320, 16, 576, 16, 576, 16, fir_q31)                        \
    X(fir_q4_27, float, 1, float, 1, 320, 16, 576, 16, 576, 16, fir_q4_27)

/* notebooks/stages_and_chains.ipynb: the strip of examples/channel_strip.h. */
#define CATENAE_C_STAGES_AND_CHAINS(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                         \
    X(strip, float, 2, float, 2, 64, 16, 320, 16, 576, 16, strip)                            \
    P(strip, level, float)

/* notebooks/rate_and_latency.ipynb: the overdrive of examples/overdrive.cpp and its half-bands. */
#define CATENAE_C_RATE_AND_LATENCY(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                          \
    X(overdrive, float, 2, float, 2, 64, 16, 3904, 16, 4672, 16, overdrive)                    \
    X(soft_clip, float, 2, float, 2, 64, 16, 64, 16, 576, 16, soft_clip)                    \
    X(overdrive_bare, float, 2, float, 2, 64, 16, 3904, 16, 4672, 16, overdrive_bare)          \
    X(half_bands, float, 2, float, 2, 64, 16, 3904, 16, 4672, 16, half_bands)                  \
    X(oversampled_pass, float, 2, float, 2, 64, 16, 3904, 16, 4672, 16, oversampled_pass)      \
    X(wet_and_dry, float, 4, float, 2, 64, 16, 4224, 16, 8768, 16, wet_and_dry)                \
    X(up2_outer, float, 1, float, 1, 64, 16, 384, 16, 320, 16, up2_outer)                    \
    X(up2_inner, float, 1, float, 1, 64, 16, 320, 16, 320, 16, up2_inner)

/* notebooks/bursts_and_buffering.ipynb: the block region of examples/bursts_and_buffering.cpp. */
#define CATENAE_C_BURSTS_AND_BUFFERING(X, J, M, D, P, R, K, Y, B, BK, Q, E) \
    X(region, float, 1, float, 1, 64, 16, 576, 16, 320, 16, region) \
    X(smooth, float, 1, float, 1, 64, 16, 1600, 16, 832, 16, smooth) \
    J(region_feed, float, 1, 64, 16, 6464, 16, 64, 16) \
    R(smooth, held, uint64_t, 1) \
    R(region_feed, fill, uint32_t, 1)

/* notebooks/edges.ipynb: the byte paths of examples/edges.cpp. */
#define CATENAE_C_EDGES(X, J, M, D, P, R, K, Y, B, BK, Q, E) \
    X(edge_path, uint8_t, 8, uint8_t, 6, 64, 16, 64, 16, 2112, 16, edge_path) \
    X(to_sixteen, float, 2, uint8_t, 2, 64, 16, 64, 16, 1472, 16, to_sixteen) \
    X(undithered, float, 2, uint8_t, 2, 64, 16, 64, 16, 1472, 16, undithered) \
    X(swap24, uint8_t, 3, uint8_t, 3, 64, 16, 64, 16, 512, 16, swap24)

/* notebooks/test_signals.ipynb: the four chains of examples/test_signals.h, the source's design
   made from its RMS and crest factor and its clip read back; a tone in float and in double and a
   white noise, each alone and made from numbers. */
#define CATENAE_C_TEST_SIGNALS(X, J, M, D, P, R, K, Y, B, BK, Q, E) \
    X(pink_source, float, 2, float, 2, 64, 16, 128, 16, 576, 16, pink_source) \
    X(pilot, float, 2, float, 2, 64, 16, 64, 16, 1088, 16, pilot) \
    X(click, float, 2, float, 2, 64, 16, 320, 16, 576, 16, click) \
    X(tone_to_sixteen, float, 1, int16_t, 1, 64, 16, 64, 16, 576, 16, tone_to_sixteen) \
    X(tone, float, 1, float, 1, 64, 16, 64, 16, 320, 16, tone) \
    X(tone_f64, double, 1, double, 1, 64, 16, 64, 16, 576, 16, tone_f64) \
    X(white, float, 1, float, 1, 64, 16, 64, 16, 320, 16, white) \
    M(pink_source, make, (double rms, double crest_db), (rms, crest_db)) \
    M(tone, make, (double frequency, double amplitude), (frequency, amplitude)) \
    M(tone_f64, make, (double frequency, double amplitude), (frequency, amplitude)) \
    M(white, make, (double amplitude, uint32_t seed), (amplitude, seed)) \
    R(pink_source, peak, float, 1)

/* notebooks/filter_sweep.ipynb: the filter of examples/filter_sweep.h, one section of the state-variable
   filter in float and double made from any response and reading the row it is going to, four
   sections in float, and biquad's order-2 Butterworth beside them. */
#define CATENAE_C_FILTER_SWEEP(X, J, M, D, P, R, K, Y, B, BK, Q, E) \
    X(sweep, float, 2, float, 2, 128, 16, 128, 16, 576, 16, sweep) \
    X(svf_float, float, 1, float, 1, 128, 16, 128, 16, 320, 16, svf_float) \
    X(svf_double, double, 1, double, 1, 128, 16, 192, 16, 576, 16, svf_double) \
    X(svf_four_float, float, 1, float, 1, 192, 16, 320, 16, 320, 16, svf_four_float) \
    X(butterworth_float, float, 1, float, 1, 64, 16, 64, 16, 320, 16, butterworth_float) \
    M(sweep, make, (double frequency, unsigned ramp_frames), (frequency, ramp_frames)) \
    M(svf_float, make, (int response, double frequency, double q, double gain_db, double position, \
      unsigned ramp_frames), (response, frequency, q, gain_db, position, ramp_frames)) \
    M(svf_double, make, (int response, double frequency, double q, double gain_db, double position, \
      unsigned ramp_frames), (response, frequency, q, gain_db, position, ramp_frames)) \
    M(svf_four_float, make, (int response, double frequency, double resonance), (response, frequency, resonance)) \
    M(butterworth_float, make, (double frequency), (frequency)) \
    R(svf_float, row, float, 5) \
    R(svf_double, row, double, 5)

/* notebooks/long_filters.ipynb: the 255-tap low-pass of examples/long_filter.h. */
#define CATENAE_C_LONG_FILTERS(X, J, M, D, P, R, K, Y, B, BK, Q, E) \
    X(long_direct, float, 2, float, 2, 64, 16, 4096, 16, 576, 16, long_direct) \
    X(long_blocks, float, 2, float, 2, 64, 16, 4160, 16, 2624, 16, long_blocks) \
    X(long_filter, float, 2, float, 2, 64, 16, 8256, 16, 4672, 16, long_filter) \
    X(long_blocks_f64, double, 2, double, 2, 64, 16, 8256, 16, 5184, 16, long_blocks_f64) \
    X(long_blocks_q31, int32_t, 1, int32_t, 1, 64, 16, 2112, 16, 2368, 16, long_blocks_q31) \
    R(long_blocks_f64, taps, double, 255) \
    R(long_blocks_q31, taps, int32_t, 255)

/* notebooks/one_channel_many.ipynb: the planar strip of examples/planar.cpp. */
#define CATENAE_C_ONE_CHANNEL_MANY(X, J, M, D, P, R, K, Y, B, BK, Q, E) \
    X(six_from_mono, float, 6, float, 6, 64, 16, 960, 16, 4928, 16, six_from_mono) \
    X(six_interleaved, float, 6, float, 6, 64, 16, 832, 16, 1600, 16, six_interleaved)

/* notebooks/writing_a_stage.ipynb: the difference stage of examples/difference.h. */
#define CATENAE_C_WRITING_A_STAGE(X, J, M, D, P, R, K, Y, B, BK, Q, E) \
    X(difference_chain, float, 2, float, 2, 64, 16, 64, 16, 576, 16, difference_chain)

/* notebooks/writing_a_controlled_stage.ipynb: the amplifier of examples/amplifier.h, whose level is a
   control, in examples/tremolo.h's chain behind a gain of 1/2, and the chain that makes its level. */
#define CATENAE_C_WRITING_A_CONTROLLED_STAGE(X, J, M, D, P, R, K, Y, B, BK, Q, E) \
    X(depth, float, 1, float, 1, 64, 16, 64, 16, 320, 16, depth) \
    K(tremolo, float, 2, float, 2, 64, 16, 64, 16, 576, 16, tremolo, \
      (const float* level, size_t level_values), (level, level_values))

/* notebooks/meters.ipynb: the bus meters of examples/meters.h, and the EBU PPM read every frame. */
#define CATENAE_C_METERS(X, J, M, D, P, R, K, Y, B, BK, Q, E) \
    X(bus_meters, float, 2, float, 2, 64, 16, 2240, 16, 576, 16, bus_meters) \
    X(ppm_meter, float, 2, float, 2, 64, 16, 64, 16, 576, 16, ppm_meter) \
    X(ppm_meter_q31, int32_t, 2, int32_t, 2, 64, 16, 64, 16, 576, 16, ppm_meter_q31) \
    R(bus_meters, left, float, 4) \
    R(ppm_meter, level, float, 2) \
    R(ppm_meter_q31, level, float, 2)

/* notebooks/loudness.ipynb: the programme meters of examples/loudness.h and the K-weighting. */
#define CATENAE_C_LOUDNESS(X, J, M, D, P, R, K, Y, B, BK, Q, E) \
    X(programme_meters, float, 2, float, 2, 128, 16, 5312, 16, 576, 16, programme_meters) \
    X(k_weighting, double, 1, double, 1, 128, 16, 64, 16, 576, 16, k_weighting) \
    M(k_weighting, make, (double rate), (rate)) \
    R(programme_meters, loudness, float, 3) \
    R(programme_meters, true_peak, float, 1)

/* notebooks/transform_domain.ipynb: the spectral gate's region of examples/spectral_gate.h, and the STFT pair
   at 512 by three hops and at 960 by two in float and double, under a named window or Kaiser's. */
#define CATENAE_C_TRANSFORM_DOMAIN(X, J, M, D, P, R, K, Y, B, BK, Q, E) \
    X(gate, float, 1, float, 1, 64, 16, 5696, 16, 4416, 16, gate) \
    X(denoise, float, 1, float, 1, 64, 16, 6720, 16, 5184, 16, denoise) \
    X(pair_256, float, 1, float, 1, 64, 16, 5184, 16, 4416, 16, pair_256) \
    X(pair_256_f64, double, 1, double, 1, 64, 16, 10304, 16, 8768, 16, pair_256_f64) \
    X(pair_128, float, 1, float, 1, 64, 16, 4672, 16, 4416, 16, pair_128) \
    X(pair_128_f64, double, 1, double, 1, 64, 16, 9280, 16, 8768, 16, pair_128_f64) \
    X(pair_64, float, 1, float, 1, 64, 16, 4416, 16, 4416, 16, pair_64) \
    X(pair_64_f64, double, 1, double, 1, 64, 16, 8768, 16, 8768, 16, pair_64_f64) \
    X(pair_960_480, float, 1, float, 1, 64, 16, 9664, 16, 8000, 16, pair_960_480) \
    X(pair_960_480_f64, double, 1, double, 1, 64, 16, 19264, 16, 15936, 16, pair_960_480_f64) \
    X(pair_960_320, float, 1, float, 1, 64, 16, 9024, 16, 8000, 16, pair_960_320) \
    X(pair_960_320_f64, double, 1, double, 1, 64, 16, 17984, 16, 15936, 16, pair_960_320_f64) \
    M(pair_256, window, (uint8_t shape), (shape)) \
    M(pair_256_f64, window, (uint8_t shape), (shape)) \
    M(pair_128, window, (uint8_t shape), (shape)) \
    M(pair_128_f64, window, (uint8_t shape), (shape)) \
    M(pair_64, window, (uint8_t shape), (shape)) \
    M(pair_64_f64, window, (uint8_t shape), (shape)) \
    M(pair_960_480, window, (uint8_t shape), (shape)) \
    M(pair_960_480_f64, window, (uint8_t shape), (shape)) \
    M(pair_960_320, window, (uint8_t shape), (shape)) \
    M(pair_960_320_f64, window, (uint8_t shape), (shape)) \
    D(pair_256, kaiser, 1088, 16, 0, 16, (double beta), (beta)) \
    D(pair_256_f64, kaiser, 2112, 16, 0, 16, (double beta), (beta)) \
    D(pair_128, kaiser, 1088, 16, 0, 16, (double beta), (beta)) \
    D(pair_128_f64, kaiser, 2112, 16, 0, 16, (double beta), (beta)) \
    D(pair_64, kaiser, 1088, 16, 0, 16, (double beta), (beta)) \
    D(pair_64_f64, kaiser, 2112, 16, 0, 16, (double beta), (beta)) \
    D(pair_960_480, kaiser, 1984, 16, 0, 16, (double beta), (beta)) \
    D(pair_960_480_f64, kaiser, 3904, 16, 0, 16, (double beta), (beta)) \
    D(pair_960_320, kaiser, 1984, 16, 0, 16, (double beta), (beta)) \
    D(pair_960_320_f64, kaiser, 3904, 16, 0, 16, (double beta), (beta))

/* notebooks/fixed_point.ipynb: the codec path of examples/fixed_point.h in q31 and in float, its
   octaves taken to a frequency in q31, and one high-pass section in float, q15 and q31 made at any frequency, beside its double model. */
#define CATENAE_C_FIXED_POINT(X, J, M, D, P, R, K, Y, B, BK, Q, E) \
    X(codec_path_q31, uint8_t, 8, uint8_t, 8, 128, 16, 128, 16, 1088, 16, codec_path_q31) \
    X(codec_path, uint8_t, 8, uint8_t, 8, 128, 16, 64, 16, 2112, 16, codec_path) \
    X(octaves_q31, int32_t, 1, int32_t, 1, 64, 16, 64, 16, 320, 16, octaves_q31) \
    X(highpass, float, 1, float, 1, 64, 16, 64, 16, 320, 16, highpass) \
    X(highpass_q15, int16_t, 1, int16_t, 1, 64, 16, 64, 16, 192, 16, highpass_q15) \
    X(highpass_q31, int32_t, 1, int32_t, 1, 64, 16, 64, 16, 320, 16, highpass_q31) \
    X(highpass_f64, double, 1, double, 1, 128, 16, 64, 16, 576, 16, highpass_f64) \
    M(highpass, make, (double frequency), (frequency)) \
    M(highpass_q15, make, (double frequency), (frequency)) \
    M(highpass_q31, make, (double frequency), (frequency)) \
    M(highpass_f64, rows_of, (double b0, double b1, double b2, double a1, double a2), (b0, b1, b2, a1, a2)) \
    R(highpass, rows, double, 5) \
    R(highpass_q15, rows, double, 5) \
    R(highpass_q31, rows, double, 5)

/* notebooks/rate_within_a_family.ipynb: rational's half-band up and the recursive one at the four profiles,
   each at economy in double, Q15 and Q31, the 2/3 stage, the chain by 4, the guard band filter, the
   monitor paths of examples/rate_within_a_family.h; and the recursive stage up by 3 the same way, with the
   example's codec paths to 16 kHz and to 8 kHz. */
#define CATENAE_C_RATE_WITHIN_A_FAMILY(X, J, M, D, P, R, K, Y, B, BK, Q, E) \
    X(up2_super_economy, float, 1, float, 1, 64, 16, 384, 16, 320, 16, up2_super_economy) \
    X(up2_economy, float, 1, float, 1, 64, 16, 384, 16, 320, 16, up2_economy) \
    X(up2_balanced, float, 1, float, 1, 64, 16, 384, 16, 320, 16, up2_balanced) \
    X(up2_transparent, float, 1, float, 1, 64, 16, 512, 16, 320, 16, up2_transparent) \
    X(up2_f64, double, 1, double, 1, 64, 16, 704, 16, 576, 16, up2_f64) \
    X(up2_q15, int16_t, 1, int16_t, 1, 64, 16, 192, 16, 192, 16, up2_q15) \
    X(up2_q31, int32_t, 1, int32_t, 1, 64, 16, 384, 16, 320, 16, up2_q31) \
    X(two_thirds, float, 1, float, 1, 64, 16, 448, 16, 320, 16, two_thirds) \
    X(up_by4, float, 1, float, 1, 64, 16, 704, 16, 832, 16, up_by4) \
    X(iir_up2_super_economy, float, 1, float, 1, 64, 16, 64, 16, 320, 16, iir_up2_super_economy) \
    X(iir_up2_economy, float, 1, float, 1, 64, 16, 64, 16, 320, 16, iir_up2_economy) \
    X(iir_up2_balanced, float, 1, float, 1, 64, 16, 64, 16, 320, 16, iir_up2_balanced) \
    X(iir_up2_transparent, float, 1, float, 1, 64, 16, 64, 16, 320, 16, iir_up2_transparent) \
    X(iir_near_up2, float, 1, float, 1, 64, 16, 128, 16, 320, 16, iir_near_up2) \
    X(iir_up2_f64, double, 1, double, 1, 64, 16, 128, 16, 576, 16, iir_up2_f64) \
    X(iir_up2_q15, int16_t, 1, int16_t, 1, 64, 16, 64, 16, 192, 16, iir_up2_q15) \
    X(iir_up2_q31, int32_t, 1, int32_t, 1, 64, 16, 128, 16, 320, 16, iir_up2_q31) \
    X(guard_band, float, 1, float, 1, 64, 16, 64, 16, 320, 16, guard_band) \
    X(monitor, float, 2, float, 2, 64, 16, 192, 16, 576, 16, monitor) \
    X(fir_monitor, float, 2, float, 2, 64, 16, 1408, 16, 576, 16, fir_monitor) \
    X(iir_up3_super_economy, float, 1, float, 1, 64, 16, 128, 16, 320, 16, iir_up3_super_economy) \
    X(iir_up3_economy, float, 1, float, 1, 64, 16, 128, 16, 320, 16, iir_up3_economy) \
    X(iir_up3_balanced, float, 1, float, 1, 64, 16, 128, 16, 320, 16, iir_up3_balanced) \
    X(iir_up3_transparent, float, 1, float, 1, 64, 16, 128, 16, 320, 16, iir_up3_transparent) \
    X(iir_near_up3, float, 1, float, 1, 64, 16, 128, 16, 320, 16, iir_near_up3) \
    X(iir_up3_f64, double, 1, double, 1, 64, 16, 128, 16, 576, 16, iir_up3_f64) \
    X(iir_up3_q15, int16_t, 1, int16_t, 1, 64, 16, 128, 16, 192, 16, iir_up3_q15) \
    X(iir_up3_q31, int32_t, 1, int32_t, 1, 64, 16, 128, 16, 320, 16, iir_up3_q31) \
    X(to_16k, float, 2, float, 2, 64, 16, 256, 16, 576, 16, to_16k) \
    X(to_8k, float, 2, float, 2, 64, 16, 256, 16, 704, 16, to_8k) \
    X(fir_to_16k, float, 2, float, 2, 64, 16, 2048, 16, 576, 16, fir_to_16k)

/* notebooks/between_44k1_and_48k.ipynb: bridge to 48 kHz at the four profiles and at economy in double, Q15
   and Q31, to 44.1 kHz at economy, and the chain to 96 kHz of examples/between_44k1_and_48k.h. */
#define CATENAE_C_BETWEEN_44K1_AND_48K(X, J, M, D, P, R, K, Y, B, BK, Q, E) \
    X(to_48k_super_economy, float, 1, float, 1, 64, 16, 448, 16, 320, 16, to_48k_super_economy) \
    X(to_48k_economy, float, 1, float, 1, 64, 16, 448, 16, 320, 16, to_48k_economy) \
    X(to_48k_balanced, float, 1, float, 1, 64, 16, 512, 16, 320, 16, to_48k_balanced) \
    X(to_48k_transparent, float, 1, float, 1, 64, 16, 704, 16, 320, 16, to_48k_transparent) \
    X(to_44k1_economy, float, 1, float, 1, 64, 16, 512, 16, 320, 16, to_44k1_economy) \
    X(to_48k_f64, double, 1, double, 1, 64, 16, 896, 16, 576, 16, to_48k_f64) \
    X(to_48k_q15, int16_t, 1, int16_t, 1, 64, 16, 256, 16, 192, 16, to_48k_q15) \
    X(to_48k_q31, int32_t, 1, int32_t, 1, 64, 16, 448, 16, 320, 16, to_48k_q31) \
    X(across_to_96k, float, 2, float, 2, 64, 16, 1536, 16, 1088, 16, across_to_96k)

/* notebooks/two_clocks.ipynb: the ring and the asynchronous converter of examples/two_clocks.cpp, the
   converter in float and q15, their reports read as words and numbers. */
#define CATENAE_C_TWO_CLOCKS(X, J, M, D, P, R, K, Y, B, BK, Q, E) \
    J(ring, float, 2, 64, 16, 8256, 16, 64, 16) \
    J(converter, float, 2, 64, 16, 9152, 16, 64, 16) \
    J(converter_q15, int16_t, 2, 64, 16, 4672, 16, 64, 16) \
    R(ring, events, uint32_t, 5) \
    R(converter, events, uint32_t, 4) \
    R(converter, estimate, float, 2) \
    R(converter_q15, events, uint32_t, 4) \
    R(converter_q15, estimate, float, 2)

/* notebooks/lfo_sweep.ipynb: the filter of examples/lfo_sweep.h, whose cutoff is a control, in float and
   in q31, each made over any range from numbers, and the LFO that makes its control in float. */
#define CATENAE_C_LFO_SWEEP(X, J, M, D, P, R, K, Y, B, BK, Q, E) \
    X(lfo, float, 1, float, 1, 64, 16, 64, 16, 576, 16, lfo) \
    K(lfo_sweep, float, 2, float, 2, 128, 16, 128, 16, 576, 16, lfo_sweep, \
      (const float* cutoff, size_t cutoff_values), (cutoff, cutoff_values)) \
    K(lfo_sweep_q31, int32_t, 2, int32_t, 2, 128, 16, 192, 16, 576, 16, lfo_sweep_q31, \
      (const int32_t* cutoff, size_t cutoff_values), (cutoff, cutoff_values)) \
    M(lfo, make, (double rate, double depth, double centre), (rate, depth, centre)) \
    M(lfo_sweep, make, (int response, double frequency, double q, double lowest, double highest, \
      unsigned ramp_frames), (response, frequency, q, lowest, highest, ramp_frames)) \
    M(lfo_sweep_q31, make, (int response, double frequency, double q, double lowest, double highest, \
      unsigned ramp_frames), (response, frequency, q, lowest, highest, ramp_frames))

/* notebooks/voice.ipynb: the chains of examples/voice.h, each made from numbers too (any shape, frequency,
   amplitude, phase and width, the shape numbered as oscillator_shape lists them): the modulator and the carrier
   under its frequency control, the sync source and the synced oscillator under its phase, the saw at twice the
   rate into down2 and into iir_down2; and a free oscillator at the base rate. */
#define CATENAE_C_VOICE(X, J, M, D, P, R, K, Y, B, BK, Q, E) \
    X(modulator, float, 1, float, 1, 64, 16, 64, 16, 320, 16, modulator) \
    K(fm_voice, float, 2, float, 2, 64, 16, 64, 16, 576, 16, fm_voice, \
      (const float* frequency, size_t frequency_values), (frequency, frequency_values)) \
    X(sync_source, float, 1, float, 1, 64, 16, 64, 16, 320, 16, sync_source) \
    K(synced_voice, float, 2, float, 2, 64, 16, 64, 16, 576, 16, synced_voice, \
      (const float* sync, size_t sync_values), (sync, sync_values)) \
    X(twice, float, 2, float, 2, 128, 16, 1408, 16, 1088, 16, twice) \
    X(twice_iir, float, 2, float, 2, 128, 16, 128, 16, 1088, 16, twice_iir) \
    X(free_voice, float, 2, float, 2, 64, 16, 64, 16, 576, 16, free_voice) \
    M(modulator, make, (double rate, double deviation, double centre), (rate, deviation, centre)) \
    M(fm_voice, make, (int shape, double frequency, double amplitude, double phase, double width), \
      (shape, frequency, amplitude, phase, width)) \
    M(sync_source, make, (double frequency, double phase), (frequency, phase)) \
    M(synced_voice, make, (int shape, double frequency, double amplitude, double phase, double width), \
      (shape, frequency, amplitude, phase, width)) \
    M(twice, make, (int shape, double frequency, double amplitude, double phase, double width), \
      (shape, frequency, amplitude, phase, width)) \
    M(twice_iir, make, (int shape, double frequency, double amplitude, double phase, double width), \
      (shape, frequency, amplitude, phase, width)) \
    M(free_voice, make, (int shape, double frequency, double amplitude, double phase, double width), \
      (shape, frequency, amplitude, phase, width))

/* notebooks/key.ipynb: the chains of examples/ring_modulator.h, the input's behind its low-pass keyed by the
   key, the ring modulator alone, and the key's delay. */
#define CATENAE_C_KEY(X, J, M, D, P, R, K, Y, B, BK, Q, E) \
    Y(modulated, float, 2, float, 2, 256, 16, 1024, 16, 576, 16, modulated, float, 1, \
      (const float* key, size_t key_values), (key, key_values)) \
    Y(modulator_alone, float, 2, float, 2, 64, 16, 64, 16, 576, 16, modulator_alone, float, 1, \
      (const float* key, size_t key_values), (key, key_values)) \
    X(key_delayed, float, 1, float, 1, 64, 16, 192, 16, 320, 16, key_delayed)

/* notebooks/slapback.ipynb: the slapback of examples/slapback.h, its line the caller's, and the
 * delay line alone in each of its reads, mono. */
#define CATENAE_C_SLAPBACK(X, J, M, D, P, R, K, Y, B, BK, Q, E) \
    B(slapback, float, 2, float, 2, 128, 16, 384, 16, 3648, 16, slapback, \
      (float* line, size_t line_values), (line, line_values)) \
    M(slapback, make, (double rate, double time_ms, double wet), (rate, time_ms, wet)) \
    P(slapback, time_frames, double) \
    P(slapback, wet, float) \
    B(line_truncated, float, 1, float, 1, 64, 16, 192, 16, 320, 16, line_truncated, \
      (float* line, size_t line_values), (line, line_values)) \
    M(line_truncated, make, (double frames, double longest_frames, double fade_frames), \
      (frames, longest_frames, fade_frames)) \
    P(line_truncated, time_frames, double) \
    B(line_linear, float, 1, float, 1, 64, 16, 192, 16, 320, 16, line_linear, \
      (float* line, size_t line_values), (line, line_values)) \
    M(line_linear, make, (double frames, double longest_frames, double fade_frames), \
      (frames, longest_frames, fade_frames)) \
    P(line_linear, time_frames, double) \
    B(line_hermite, float, 1, float, 1, 64, 16, 192, 16, 320, 16, line_hermite, \
      (float* line, size_t line_values), (line, line_values)) \
    M(line_hermite, make, (double frames, double longest_frames, double fade_frames), \
      (frames, longest_frames, fade_frames)) \
    P(line_hermite, time_frames, double)

/* notebooks/tape_echo.ipynb: the echo of examples/tape_echo.h, its knob in milliseconds, its line the
 * caller's; the chorus and the flanger, each a feedback delay whose time is a control, and the LFO that makes
 * each one's time; and the feedback delay alone, mono, read by Hermite's cubic and made from frames, and its time a
 * control in each read. */
#define CATENAE_C_TAPE_ECHO(X, J, M, D, P, R, K, Y, B, BK, Q, E) \
    B(tape_echo, float, 2, float, 2, 192, 16, 256, 16, 1088, 16, tape_echo, \
      (float* line, size_t line_values), (line, line_values)) \
    M(tape_echo, make, (double time_ms, double feedback, double mix), (time_ms, feedback, mix)) \
    P(tape_echo, time_ms, double) \
    BK(chorus, float, 2, float, 2, 128, 16, 192, 16, 1088, 16, chorus, \
       (float* line, size_t line_values), (line, line_values), (const float* time, size_t time_values), \
       (time, time_values)) \
    X(chorus_lfo, float, 1, float, 1, 64, 16, 64, 16, 320, 16, chorus_lfo) \
    BK(flanger, float, 2, float, 2, 128, 16, 192, 16, 704, 16, flanger, \
       (float* line, size_t line_values), (line, line_values), (const float* time, size_t time_values), \
       (time, time_values)) \
    X(flanger_lfo, float, 1, float, 1, 64, 16, 64, 16, 320, 16, flanger_lfo) \
    B(feedback_delay, float, 1, float, 1, 128, 16, 192, 16, 576, 16, feedback_delay, \
      (float* line, size_t line_values), (line, line_values)) \
    M(feedback_delay, make, (double frames, double longest_frames, double glide_frames, double feedback, \
      double mix, double ramp_frames), (frames, longest_frames, glide_frames, feedback, mix, ramp_frames)) \
    P(feedback_delay, time_frames, double) \
    BK(controlled_truncated, float, 1, float, 1, 128, 16, 192, 16, 576, 16, controlled_truncated, \
       (float* line, size_t line_values), (line, line_values), (const float* time, size_t time_values), \
       (time, time_values)) \
    M(controlled_truncated, make, (double longest_frames, double feedback, double mix), (longest_frames, feedback, mix)) \
    BK(controlled_linear, float, 1, float, 1, 128, 16, 192, 16, 576, 16, controlled_linear, \
       (float* line, size_t line_values), (line, line_values), (const float* time, size_t time_values), \
       (time, time_values)) \
    M(controlled_linear, make, (double longest_frames, double feedback, double mix), (longest_frames, feedback, mix)) \
    BK(controlled_hermite, float, 1, float, 1, 128, 16, 192, 16, 576, 16, controlled_hermite, \
       (float* line, size_t line_values), (line, line_values), (const float* time, size_t time_values), \
       (time, time_values)) \
    M(controlled_hermite, make, (double longest_frames, double feedback, double mix), (longest_frames, feedback, mix))

/* notebooks/midi_voice.ipynb: the voice of examples/midi_voice.h played from a MIDI queue, its
 * level set by a handler, and the two chains that make its controls, the note's octaves set by one. */
#define CATENAE_C_MIDI_VOICE(X, J, M, D, P, R, K, Y, B, BK, Q, E) \
    Q(midi_voice, float, 2, float, 2, 192, 16, 1728, 16, 576, 16, midi_voice, 64, \
      (const float* frequency, size_t frequency_values, const float* cutoff, size_t cutoff_values), \
      (frequency, frequency_values, cutoff, cutoff_values)) \
    P(midi_voice, level, float) \
    X(midi_pitch, float, 1, float, 1, 64, 16, 64, 16, 576, 16, midi_pitch) \
    P(midi_pitch, note_octaves, float) \
    X(midi_brightness, float, 1, float, 1, 64, 16, 64, 16, 576, 16, midi_pitch)

/* notebooks/freeze.ipynb: the freeze of examples/freeze.h, a stage of the reader's own over the
 * library's line, stereo and mono, made from frames, its line the caller's; frozen, its loop and its
 * speed set between calls. */
#define CATENAE_C_FREEZE(X, J, M, D, P, R, K, Y, B, BK, Q, E) \
    B(freeze, float, 2, float, 2, 64, 16, 64, 16, 576, 16, freeze, \
      (float* line, size_t line_values), (line, line_values)) \
    M(freeze, make, (double longest_frames, double loop_frames, double speed), (longest_frames, loop_frames, speed)) \
    P(freeze, frozen, uint32_t) \
    P(freeze, loop_frames, double) \
    P(freeze, speed, double) \
    B(freeze_mono, float, 1, float, 1, 64, 16, 64, 16, 320, 16, freeze_mono, \
      (float* line, size_t line_values), (line, line_values)) \
    M(freeze_mono, make, (double longest_frames, double loop_frames, double speed), \
      (longest_frames, loop_frames, speed)) \
    P(freeze_mono, frozen, uint32_t) \
    P(freeze_mono, loop_frames, double) \
    P(freeze_mono, speed, double)

/* notebooks/multitap.ipynb: the pattern of examples/multitap_pattern.h, made at a rate and a tempo,
 * its line the caller's and its tempo set between calls; four taps of one mono line alone, made from
 * frames, their spacing set between calls; and a mix of one channel to two, its place set on the
 * equal-power path and ramped. */
#define CATENAE_C_MULTITAP(X, J, M, D, P, R, K, Y, B, BK, Q, E) \
    B(pattern, float, 1, float, 2, 128, 16, 384, 16, 1344, 16, pattern, \
      (float* line, size_t line_values), (line, line_values)) \
    M(pattern, make, (double rate, double bpm), (rate, bpm)) \
    P(pattern, bpm, double) \
    B(taps, float, 1, float, 4, 64, 16, 320, 16, 320, 16, taps, \
      (float* line, size_t line_values), (line, line_values)) \
    M(taps, make, (double spacing_frames, double longest_frames, double glide_frames), \
      (spacing_frames, longest_frames, glide_frames)) \
    P(taps, spacing_frames, double) \
    X(pan, float, 1, float, 2, 64, 16, 64, 16, 320, 16, pan) \
    P(pan, position, double) \
    P(pan, ramp_frames, double)

/* notebooks/three_bands.ipynb: the bus of examples/three_bands.h, made from its two crossovers in cycles per
   sample, its three levels, the dry share inside each band and the crossovers' ramp; and the crossover alone,
   one channel in and three bands out, at orders 2, 3, 4, 8 and 16 and in double at order 4 in the form that
   ramps, and at order 4 in the form that steps; and in fixed point the bus of a q31 programme, made from its
   crossovers, its levels and the ramp, and the crossover alone in Q4.27, at order 4 in both forms. */
#define CATENAE_C_THREE_BANDS(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                          \
    X(three_bands, float, 2, float, 2, 384, 16, 960, 16, 14080, 16, three_bands)                            \
    M(three_bands, make, (double lower, double upper, double low, double mid, double high, double dry,      \
      unsigned ramp_frames), (lower, upper, low, mid, high, dry, ramp_frames))                              \
    X(split_lr2, float, 1, float, 3, 128, 16, 64, 16, 320, 16, split_lr2)                                   \
    M(split_lr2, make, (double lower, double upper, unsigned ramp_frames), (lower, upper, ramp_frames))     \
    X(split_bw3, float, 1, float, 3, 128, 16, 128, 16, 320, 16, split_bw3)                                  \
    M(split_bw3, make, (double lower, double upper, unsigned ramp_frames), (lower, upper, ramp_frames))     \
    X(split_lr4, float, 1, float, 3, 128, 16, 128, 16, 320, 16, split_lr4)                                  \
    M(split_lr4, make, (double lower, double upper, unsigned ramp_frames), (lower, upper, ramp_frames))     \
    X(split_lr8, float, 1, float, 3, 128, 16, 192, 16, 320, 16, split_lr8)                                  \
    M(split_lr8, make, (double lower, double upper, unsigned ramp_frames), (lower, upper, ramp_frames))     \
    X(split_lr16, float, 1, float, 3, 128, 16, 320, 16, 320, 16, split_lr16)                                \
    M(split_lr16, make, (double lower, double upper, unsigned ramp_frames), (lower, upper, ramp_frames))    \
    X(split_lr4_f64, double, 1, double, 3, 128, 16, 192, 16, 576, 16, split_lr4_f64)                        \
    M(split_lr4_f64, make, (double lower, double upper, unsigned ramp_frames), (lower, upper, ramp_frames)) \
    X(split_steps, float, 1, float, 3, 64, 16, 128, 16, 320, 16, split_steps)                               \
    M(split_steps, make, (double lower, double upper), (lower, upper))                                      \
    X(three_bands_q31, int32_t, 2, int32_t, 2, 128, 16, 448, 16, 3712, 16, three_bands_q31)                 \
    M(three_bands_q31, make, (double lower, double upper, double low, double mid, double high,              \
      unsigned ramp_frames), (lower, upper, low, mid, high, ramp_frames))                                   \
    X(split_lr4_q4_27, int32_t, 1, int32_t, 3, 128, 16, 192, 16, 320, 16, split_lr4_q4_27)                  \
    M(split_lr4_q4_27, make, (double lower, double upper, unsigned ramp_frames),                            \
      (lower, upper, ramp_frames))                                                                          \
    X(split_steps_q4_27, int32_t, 1, int32_t, 3, 64, 16, 128, 16, 320, 16, split_steps_q4_27)               \
    M(split_steps_q4_27, make, (double lower, double upper), (lower, upper))

/* notebooks/third_octaves.ipynb: the analyzer of examples/third_octaves.h, a stereo band meter in a tap, made
   at a rate and a time constant in frames, its time constant set between calls, and its 31 bands read, band b's
   channel c at 2 b + c, as mean squares and in dB; the same with one section a band; and the bank each runs,
   one channel in and 31 bands out, made at a rate. */
#define CATENAE_C_THIRD_OCTAVES(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                        \
    X(third_octaves, float, 2, float, 2, 64, 16, 2048, 16, 576, 16, third_octaves)                          \
    D(third_octaves, make, 1920, 16, 0, 16, (double rate, double time_constant_frames),                     \
      (rate, time_constant_frames))                                                                         \
    P(third_octaves, time_constant_frames, double)                                                          \
    R(third_octaves, mean_squares, float, 62)                                                               \
    R(third_octaves, levels_db, float, 62)                                                                  \
    X(third_octaves_one_section, float, 2, float, 2, 64, 16, 1024, 16, 576, 16, third_octaves_one_section)  \
    D(third_octaves_one_section, make, 640, 16, 0, 16, (double rate, double time_constant_frames),          \
      (rate, time_constant_frames))                                                                         \
    R(third_octaves_one_section, mean_squares, float, 62)                                                   \
    X(third_octave_bank, float, 1, float, 31, 64, 16, 768, 16, 320, 16, third_octave_bank)                  \
    D(third_octave_bank, make, 1920, 16, 0, 16, (double rate), (rate))                                      \
    X(third_octave_bank_one_section, float, 1, float, 31, 64, 16, 256, 16, 320, 16,                         \
      third_octave_bank_one_section)                                                                        \
    D(third_octave_bank_one_section, make, 640, 16, 0, 16, (double rate), (rate))

/* notebooks/cuts.ipynb: the channel of examples/cuts.h in each of its families, made from two corners in hertz at
   48 kHz and two orders; one cut alone, a low-pass 0 or a high-pass 1 of an order, its corner in cycles per sample,
   in the direct form to order 16 and in the state-variable filter to order 8, in float, double, q31 and q15, the
   ramp's length beside it; the two fixed formats again in types of two sections, orders to 4; and the direct form
   stepped in float. A `reading` is a design's: at each of 225
   frequencies, 16 to the octave down from Nyquist, the frequency, the response's two parts and the group delay. */
#define CATENAE_C_CUTS(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                                 \
    X(cuts_in_biquad, float, 1, float, 1, 256, 16, 448, 16, 320, 16, cuts_in_biquad)                        \
    M(cuts_in_biquad, make, (double low_hz, unsigned low_order, double high_hz, unsigned high_order),       \
      (low_hz, low_order, high_hz, high_order))                                                             \
    R(cuts_in_biquad, reading, double, 900)                                                                 \
    X(cuts_in_svf, float, 1, float, 1, 320, 16, 576, 16, 320, 16, cuts_in_svf)                              \
    M(cuts_in_svf, make, (double low_hz, unsigned low_order, double high_hz, unsigned high_order),          \
      (low_hz, low_order, high_hz, high_order))                                                             \
    R(cuts_in_svf, reading, double, 900)                                                                    \
    X(cut_biquad, float, 1, float, 1, 256, 16, 448, 16, 320, 16, cut_biquad)                                \
    M(cut_biquad, make, (int response, unsigned order, double cutoff, unsigned ramp_frames),                \
      (response, order, cutoff, ramp_frames))                                                               \
    R(cut_biquad, reading, double, 900)                                                                     \
    X(cut_biquad_f64, double, 1, double, 1, 384, 16, 896, 16, 576, 16, cut_biquad_f64)                      \
    M(cut_biquad_f64, make, (int response, unsigned order, double cutoff, unsigned ramp_frames),            \
      (response, order, cutoff, ramp_frames))                                                               \
    R(cut_biquad_f64, reading, double, 900)                                                                 \
    X(cut_biquad_q31, int32_t, 1, int32_t, 1, 256, 16, 832, 16, 320, 16, cut_biquad_q31)                    \
    M(cut_biquad_q31, make, (int response, unsigned order, double cutoff, unsigned ramp_frames),            \
      (response, order, cutoff, ramp_frames))                                                               \
    R(cut_biquad_q31, reading, double, 900)                                                                 \
    X(cut_biquad_q15, int16_t, 1, int16_t, 1, 256, 16, 768, 16, 192, 16, cut_biquad_q15)                    \
    M(cut_biquad_q15, make, (int response, unsigned order, double cutoff, unsigned ramp_frames),            \
      (response, order, cutoff, ramp_frames))                                                               \
    R(cut_biquad_q15, reading, double, 900)                                                                 \
    X(cut_svf, float, 1, float, 1, 192, 16, 320, 16, 320, 16, cut_svf)                                      \
    M(cut_svf, make, (int response, unsigned order, double frequency, unsigned ramp_frames),                \
      (response, order, frequency, ramp_frames))                                                            \
    R(cut_svf, reading, double, 900)                                                                        \
    X(cut_svf_f64, double, 1, double, 1, 320, 16, 576, 16, 576, 16, cut_svf_f64)                            \
    M(cut_svf_f64, make, (int response, unsigned order, double frequency, unsigned ramp_frames),            \
      (response, order, frequency, ramp_frames))                                                            \
    R(cut_svf_f64, reading, double, 900)                                                                    \
    X(cut_svf_q31, int32_t, 1, int32_t, 1, 192, 16, 384, 16, 320, 16, cut_svf_q31)                          \
    M(cut_svf_q31, make, (int response, unsigned order, double frequency, unsigned ramp_frames),            \
      (response, order, frequency, ramp_frames))                                                            \
    R(cut_svf_q31, reading, double, 900)                                                                    \
    X(cut_svf_q15, int16_t, 1, int16_t, 1, 192, 16, 384, 16, 192, 16, cut_svf_q15)                          \
    M(cut_svf_q15, make, (int response, unsigned order, double frequency, unsigned ramp_frames),            \
      (response, order, frequency, ramp_frames))                                                            \
    R(cut_svf_q15, reading, double, 900)                                                                    \
    X(cut_biquad_two_q31, int32_t, 1, int32_t, 1, 128, 16, 256, 16, 320, 16, cut_biquad_two_q31)            \
    M(cut_biquad_two_q31, make, (int response, unsigned order, double cutoff, unsigned ramp_frames),        \
      (response, order, cutoff, ramp_frames))                                                               \
    X(cut_biquad_two_q15, int16_t, 1, int16_t, 1, 128, 16, 256, 16, 192, 16, cut_biquad_two_q15)            \
    M(cut_biquad_two_q15, make, (int response, unsigned order, double cutoff, unsigned ramp_frames),        \
      (response, order, cutoff, ramp_frames))                                                               \
    X(cut_svf_two_q31, int32_t, 1, int32_t, 1, 128, 16, 256, 16, 320, 16, cut_svf_two_q31)                  \
    M(cut_svf_two_q31, make, (int response, unsigned order, double frequency, unsigned ramp_frames),        \
      (response, order, frequency, ramp_frames))                                                            \
    X(cut_svf_two_q15, int16_t, 1, int16_t, 1, 128, 16, 192, 16, 192, 16, cut_svf_two_q15)                  \
    M(cut_svf_two_q15, make, (int response, unsigned order, double frequency, unsigned ramp_frames),        \
      (response, order, frequency, ramp_frames))                                                            \
    X(cut_biquad_steps, float, 1, float, 1, 192, 16, 128, 16, 320, 16, cut_biquad_steps)                    \
    M(cut_biquad_steps, make, (int response, unsigned order, double cutoff), (response, order, cutoff))

/* clang-format on */

/* Every section. */
#define CATENAE_C_MANIFEST(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                                        \
    CATENAE_C_AUDIO_CALLBACK(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                                      \
    CATENAE_C_WHAT_ARITHMETIC_COSTS(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                               \
    CATENAE_C_STAGES_AND_CHAINS(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                                   \
    CATENAE_C_RATE_AND_LATENCY(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                                    \
    CATENAE_C_BURSTS_AND_BUFFERING(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                                \
    CATENAE_C_EDGES(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                                               \
    CATENAE_C_TEST_SIGNALS(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                                        \
    CATENAE_C_FILTER_SWEEP(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                                        \
    CATENAE_C_LONG_FILTERS(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                                        \
    CATENAE_C_ONE_CHANNEL_MANY(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                                    \
    CATENAE_C_WRITING_A_STAGE(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                                     \
    CATENAE_C_WRITING_A_CONTROLLED_STAGE(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                          \
    CATENAE_C_METERS(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                                              \
    CATENAE_C_LOUDNESS(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                                            \
    CATENAE_C_TRANSFORM_DOMAIN(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                                    \
    CATENAE_C_FIXED_POINT(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                                         \
    CATENAE_C_RATE_WITHIN_A_FAMILY(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                                \
    CATENAE_C_BETWEEN_44K1_AND_48K(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                                \
    CATENAE_C_TWO_CLOCKS(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                                          \
    CATENAE_C_LFO_SWEEP(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                                           \
    CATENAE_C_VOICE(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                                               \
    CATENAE_C_KEY(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                                                 \
    CATENAE_C_SLAPBACK(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                                            \
    CATENAE_C_TAPE_ECHO(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                                           \
    CATENAE_C_MIDI_VOICE(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                                          \
    CATENAE_C_FREEZE(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                                              \
    CATENAE_C_MULTITAP(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                                            \
    CATENAE_C_THREE_BANDS(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                                         \
    CATENAE_C_THIRD_OCTAVES(X, J, M, D, P, R, K, Y, B, BK, Q, E)                                                       \
    CATENAE_C_CUTS(X, J, M, D, P, R, K, Y, B, BK, Q, E)

#endif /* CATENAE_CAPI_CATENAE_MANIFEST_H */
