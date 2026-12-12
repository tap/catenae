/// @file suppressor_window.h
/// @brief The residual suppressor's estimation windows, MuTap's symmetric Hann in float and
/// double at every power of two from 64 to 8192, from the compiled core (src/suppressor_windows.cpp,
/// which tools/tablegen writes).
//
// Copyright 2026 Timothy Place
//
// MuTap's window is 1/2 - 1/2 cos(2 pi i / (N - 1)), symmetric over N - 1, computed in the format
// with its cosine (include/mutap/postfilter.h at c6ce7a7, NOTICE.md): not the periodic Hann of
// catenae/window.h, which would move its bits. Its values are glibc's on x86-64 Linux, where MuTap's
// fingerprint lines were recorded, so that the suppressor's line can match them.

#ifndef CATENAE_DETAIL_SUPPRESSOR_WINDOW_H
#define CATENAE_DETAIL_SUPPRESSOR_WINDOW_H

#include <cstddef>

#include "catenae/namespace.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// The window of N frames in T, where the core has one.
    template <typename T, std::size_t N>
    struct suppressor_window;

/// The tables of length N, declared, and the window that names them.
#define CATENAE_SUPPRESSOR_WINDOW(N)                                                                                   \
    extern const float  k_suppressor_window_f32_##N[N];                                                                \
    extern const double k_suppressor_window_f64_##N[N];                                                                \
    template <>                                                                                                        \
    struct suppressor_window<float, N> {                                                                               \
        static const float* values() noexcept {                                                                        \
            return k_suppressor_window_f32_##N;                                                                        \
        }                                                                                                              \
    };                                                                                                                 \
    template <>                                                                                                        \
    struct suppressor_window<double, N> {                                                                              \
        static const double* values() noexcept {                                                                       \
            return k_suppressor_window_f64_##N;                                                                        \
        }                                                                                                              \
    };

    CATENAE_SUPPRESSOR_WINDOW(64)
    CATENAE_SUPPRESSOR_WINDOW(128)
    CATENAE_SUPPRESSOR_WINDOW(256)
    CATENAE_SUPPRESSOR_WINDOW(512)
    CATENAE_SUPPRESSOR_WINDOW(1024)
    CATENAE_SUPPRESSOR_WINDOW(2048)
    CATENAE_SUPPRESSOR_WINDOW(4096)
    CATENAE_SUPPRESSOR_WINDOW(8192)

#undef CATENAE_SUPPRESSOR_WINDOW

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_DETAIL_SUPPRESSOR_WINDOW_H
