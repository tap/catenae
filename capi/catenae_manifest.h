/* @file catenae_manifest.h
 * @brief The C ABI's manifest (PLAN.md section 7.5, D45): one list, expanded twice, written per
 * notebook.
 *
 * Copyright 2026 Timothy Place and the catenae contributors
 *
 * Plain C, macros only, so both the C header (catenae_c.h) and the C++ definitions
 * (capi/<notebook>.cpp) expand it, with no generator and no step that reads a built object. Each
 * notebook has one section, CATENAE_C_<NOTEBOOK>(X, J, M, D, P, R), whose rows are of six kinds:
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
 *         a configuration of entry `name` made from numbers (D37's make()).
 *   D(name, maker, table capacity, alignment, scratch capacity, alignment,
 *     (parameter declarations), (parameter names))
 *         a table design made into the caller's storage (PLAN.md 3.3), the configuration over it.
 *   P(name, parameter, value type)
 *         a parameter set between calls.
 *   R(name, reader, value type, count)
 *         `count` values read from the entry's state: an analyzer's result.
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
#define CATENAE_C_AUDIO_CALLBACK(X, J, M, D, P, R)                                                  \
    X(lowpass, float, 2, float, 2, 128, 16, 64, 16, 576, 16, lowpass)                               \
    M(lowpass, make, (double cutoff), (cutoff))

/* clang-format on */

/* Every section. */
#define CATENAE_C_MANIFEST(X, J, M, D, P, R) CATENAE_C_AUDIO_CALLBACK(X, J, M, D, P, R)

#endif /* CATENAE_CAPI_CATENAE_MANIFEST_H */
