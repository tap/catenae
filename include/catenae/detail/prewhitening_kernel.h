/// @file prewhitening_kernel.h
/// @brief The canceller's prewhitening: linear prediction of a window of its residual, plain or
/// warped, the pitch search's arithmetic, and the filters that whiten a stream by them.
///
/// The kernel is compiled in the core (`src/prewhitening.cpp`) at contraction off, in float and
/// double, and not in the header, as the canceller's per-bin loops are, so that no caller's flags
/// fuse a multiply-add. Each function is MuTap's expression as `lpc.h` writes it at c6ce7a7
/// (NOTICE.md), associated as it is, but that a test MuTap makes in double is made in the
/// function's own type, which gives the same answer, and but the pitch search's: MuTap sums each
/// lag's products over the window, and here the cross term is the residual's autocorrelation by a
/// transform `detail/pitch_search.h` makes, the two powers prefix and suffix sums. A model is an order m and the m + 1
/// coefficients of the prediction-error filter A(z) = 1 + a[1] z^-1 + ... + a[m] z^-m. The warped
/// analysis is Harma and others' (J. AES 48(11), 2000), the pitch search's long-term predictor
/// Spriet, Proudler, Moonen and Wouters' (IEEE Trans. Signal Process. 53(10), 2005).
///
/// | Contract   |                                                                                             |
/// |------------|---------------------------------------------------------------------------------------------|
/// | Model      | the biased autocorrelation, r[0] raised by the ridge, then Levinson and Durbin's recursion  |
/// | Stop       | at a reflection coefficient not finite or of magnitude 1, or no power left: later ones 0    |
/// | Degenerate | a silent or non-finite window gives the identity, which passes the stream through           |
/// | Pitch      | the residual's lag of largest normalized correlation past the voicing, by transform         |
/// | Warped     | the autocorrelation through allpass sections of one coefficient; at 0 the plain model's     |
/// | History    | the last m inputs, oldest first; a state per section; the long-term ring, the longest lag   |
/// | Split      | each filter carries its history: a stream split into calls is the stream at once            |
/// | Formats    | float and double                                                                            |
/// | Limits     | an autoregression's model, the pitch search's whitening and the warped analysis as measured |
///
/// Its requirements, @reqref{CAT-PREWHITENING-KERNEL-001} to @reqref{CAT-PREWHITENING-KERNEL-006},
/// are in `requirements/prewhitening_kernel.sdoc`, its limits @reqref{CAT-PREWHITENING-KERNEL-001},
/// @reqref{CAT-PREWHITENING-KERNEL-004} to @reqref{CAT-PREWHITENING-KERNEL-006}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_DETAIL_PREWHITENING_KERNEL_H
#define CATENAE_DETAIL_PREWHITENING_KERNEL_H

#include <cstddef>
#include <cstdint>

#include "catenae/namespace.h"
#include "catenae/sample_format.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// The long-term predictor a pitch search found: its lag, 0 where the residual is not voiced,
    /// and its gain.
    template <typename T>
    struct prewhitening_pitch {
        std::uint32_t lag;  ///< frames, 0 off
        T             gain; ///< beta, within the design's largest gain
    };

    /// r[k] = the sum over i of x[i] x[i - k], for k = 0 to `lags`: the biased autocorrelation of n
    /// values.
    template <typename T>
    void prewhitening_autocorrelation(const T* x, std::size_t n, T* r, std::size_t lags) noexcept;

    /// Levinson and Durbin's recursion from r[0] to r[order], r[0] raised by `ridge` first: the
    /// prediction-error filter into a[0] to a[order]. It stops where a reflection coefficient is
    /// not finite or reaches 1 in magnitude, or where the error's power stops being positive, its
    /// later coefficients 0; on a silent or non-finite r[0] it gives the identity. `scratch` holds
    /// `order` + 1 values. @return the order it reached.
    template <typename T>
    std::size_t prewhitening_levinson(const T* r, std::size_t order, T* a, T* scratch, T ridge) noexcept;

    /// The warped autocorrelation of n values: r[k] the sum of x and x through k first-order
    /// allpass sections of coefficient `warping`, each pass from rest, for k = 0 to `order`.
    /// `first` and `second` each hold n values.
    template <typename T>
    void prewhitening_warped_autocorrelation(const T* x, std::size_t n, T* r, std::size_t order, T warping, T* first,
                                             T* second) noexcept;

    /// The plain model of n values: their autocorrelation and Levinson's recursion, the
    /// coefficients past the order it reached 0. `r` and `scratch` hold `order` + 1 values.
    template <typename T>
    void prewhitening_fit(const T* x, std::size_t n, std::size_t order, T ridge, T* a, T* r, T* scratch) noexcept;

    /// The warped model of n values: their warped autocorrelation and Levinson's recursion.
    template <typename T>
    void prewhitening_warped_fit(const T* x, std::size_t n, std::size_t order, T ridge, T warping, T* a, T* r,
                                 T* scratch, T* first, T* second) noexcept;

    /// The pitch search's input: the short-term residual of n values whose plain model is `a` of
    /// `order`, from rest, into `residual` and into the `bins` entries of `frame` as a real
    /// transform reads them, entry j holding values 2j and 2j + 1, zero past n.
    template <typename T>
    void prewhitening_correlation_frame(const T* x, std::size_t n, const T* a, std::size_t order, T* residual,
                                        complex<T>* frame, std::size_t bins) noexcept;

    /// Each of the `bins` bins of a spectrum its squared magnitude, real.
    template <typename T>
    void prewhitening_power(complex<T>* frame, std::size_t bins) noexcept;

    /// The pitch search's choice over n residual values: the lag from `shortest` to the lesser of
    /// `longest` and n / 2 whose normalized correlation is the largest, the shorter of a tie, kept
    /// where it passes `voicing`, its gain the correlation over the lagged power, within `largest`
    /// either way. The correlation at lag k is `scale` times value k of `correlation`, entry j
    /// holding values 2j and 2j + 1. No search where n is less than twice the shortest lag.
    template <typename T>
    prewhitening_pitch<T> prewhitening_select(const T* residual, std::size_t n, const complex<T>* correlation, T scale,
                                              std::size_t shortest, std::size_t longest, T voicing, T largest) noexcept;

    /// The plain whitening filter over n inputs `stride` apart: out[i] = in[i] + the sum of a[j]
    /// in[i - j], the inputs before the call from `history`, which then holds the call's last
    /// `order`.
    template <typename T>
    void prewhitening_filter(const T* a, std::size_t order, T* history, const T* in, std::size_t stride, T* out,
                             std::size_t n) noexcept;

    /// The long-term predictor over n short-term residuals in place: each less `gain` times the one
    /// `lag` before it (none where the lag is 0), the residuals kept in `ring` of `size` at `at`.
    template <typename T>
    void prewhitening_long_term(T* out, std::size_t n, std::size_t lag, T gain, T* ring, std::size_t size,
                                std::uint32_t& at) noexcept;

    /// The warped whitening filter over n inputs `stride` apart: the tapped chain of `order`
    /// allpass sections of coefficient `warping`, out[i] = in[i] + the sum of a[j + 1] times
    /// section j's output, the sections' states in `sections`.
    template <typename T>
    void prewhitening_warped_filter(const T* a, std::size_t order, T warping, T* sections, const T* in,
                                    std::size_t stride, T* out, std::size_t n) noexcept;

// The two formats compiled in src/prewhitening.cpp, declared so that no image instantiates one of
// its own; nothing else is compiled.
/// Each function above in T, declared (undefined after use).
#define CATENAE_PREWHITENING_EXTERN(T)                                                                                 \
    extern template void        prewhitening_autocorrelation<T>(const T*, std::size_t, T*, std::size_t) noexcept;      \
    extern template std::size_t prewhitening_levinson<T>(const T*, std::size_t, T*, T*, T) noexcept;                   \
    extern template void        prewhitening_warped_autocorrelation<T>(const T*, std::size_t, T*, std::size_t, T, T*,  \
                                                                       T*) noexcept;                                   \
    extern template void        prewhitening_fit<T>(const T*, std::size_t, std::size_t, T, T*, T*, T*) noexcept;       \
    extern template void        prewhitening_warped_fit<T>(const T*, std::size_t, std::size_t, T, T, T*, T*, T*, T*,   \
                                                           T*) noexcept;                                               \
    extern template void        prewhitening_correlation_frame<T>(const T*, std::size_t, const T*, std::size_t, T*,    \
                                                                  complex<T>*, std::size_t) noexcept;                  \
    extern template void        prewhitening_power<T>(complex<T>*, std::size_t) noexcept;                              \
    extern template prewhitening_pitch<T> prewhitening_select<T>(const T*, std::size_t, const complex<T>*, T,          \
                                                                 std::size_t, std::size_t, T, T) noexcept;             \
    extern template void                  prewhitening_filter<T>(const T*, std::size_t, T*, const T*, std::size_t, T*, \
                                                                 std::size_t) noexcept;                                \
    extern template void                  prewhitening_long_term<T>(T*, std::size_t, std::size_t, T, T*, std::size_t,  \
                                                                    std::uint32_t&) noexcept;                          \
    extern template void prewhitening_warped_filter<T>(const T*, std::size_t, T, T*, const T*, std::size_t, T*,        \
                                                       std::size_t) noexcept;

    CATENAE_PREWHITENING_EXTERN(float)
    CATENAE_PREWHITENING_EXTERN(double)

#undef CATENAE_PREWHITENING_EXTERN

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_DETAIL_PREWHITENING_KERNEL_H
