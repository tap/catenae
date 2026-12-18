/* @file outside_manifest.h
 * @brief The outside library's C ABI manifest: its own entries, in catenae's eleven kinds of row
 * (catenae's capi/catenae_manifest.h says what each column is).
 *
 * Copyright 2026 Timothy Place
 */
#ifndef CATENAE_TESTS_CONSUMER_CAPI_OUTSIDE_MANIFEST_H
#define CATENAE_TESTS_CONSUMER_CAPI_OUTSIDE_MANIFEST_H

/* clang-format off */

/* A stereo trim, shipped at a half and made from its sixty-fourths; and the same trim with a line of
 * one frame behind it, which an event clears. */
#define OUTSIDE_C_MANIFEST(X, J, M, D, P, R, K, Y, B, BK, E)                                             \
    X(halved, float, 2, float, 2, 16, 16, 16, 16, 576, 16, halved)                                     \
    M(halved, make, (int64_t sixty_fourths), (sixty_fourths))                                          \
    X(delayed, float, 2, float, 2, 16, 16, 64, 16, 576, 16, delayed)                                   \
    E(delayed, clear)

/* clang-format on */

#endif // CATENAE_TESTS_CONSUMER_CAPI_OUTSIDE_MANIFEST_H
