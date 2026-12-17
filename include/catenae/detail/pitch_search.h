/// @file pitch_search.h
/// @brief The speech prewhitening's pitch search by transform: the short-term residual's
/// autocorrelation at every lag at once, its two powers prefix and suffix sums.
///
/// MuTap's speech predictor sums three products over the window at each lag, some 894,000
/// multiply-adds a hop at a window of 1,024 and lags to 400. The cross term at lag k is the
/// residual's autocorrelation r[k], the residual starting from rest, so one forward transform of
/// the residual padded with zeros past the longest lag searched, its squared magnitude and one
/// inverse give every lag's; the powers of the residual and of its lagged copy are a suffix and a
/// prefix sum of its squares (the design's 10.1, and MuTap's production-readiness plan, its M3b).
/// The arithmetic is the kernel's, compiled (`detail/prewhitening_kernel.h`); the transforms, of
/// a length in the caller's type, are here. In `float` the transform's error is relative to r[0],
/// the window's power, so a lag's normalized correlation moves by about the format's epsilon, and
/// a decision at the voicing threshold can change where the direct sums' would not.
///
/// | Contract  |                                                                                  |
/// |-----------|----------------------------------------------------------------------------------|
/// | Length    | the least power of two, 32 at least, at or past the window and its longest lag  |
/// | Frame     | that length's N/2 + 1 bins, and its scratch, `fft_scratch_size<T>(N)` entries   |
/// | Choice    | the kernel's: the largest normalized correlation, the shorter lag of a tie       |
/// | Formats   | float and double                                                                 |
/// | Limits    | the direct search's lag within one, its voicing on 99 % of frames, as measured   |
///
/// Its requirement is @reqref{CAT-PREWHITENING-KERNEL-006}, in `requirements/prewhitening_kernel.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_DETAIL_PITCH_SEARCH_H
#define CATENAE_DETAIL_PITCH_SEARCH_H

#include <cstddef>

#include "catenae/check.h"
#include "catenae/detail/prewhitening_kernel.h"
#include "catenae/fft.h"
#include "catenae/namespace.h"
#include "catenae/sample_format.h"
#include "catenae/span.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// The length of the pitch search's transforms over a window of up to `window` frames and lags
    /// to `max_lag`: the least power of two, 32 at least, at or past the window and the longest lag
    /// it searches, the lesser of `max_lag` and half the window, so that no lag wraps.
    constexpr std::size_t pitch_transform_length(std::size_t window, std::size_t max_lag) noexcept {
        const std::size_t lag = max_lag < window / 2 ? max_lag : window / 2;
        std::size_t       n   = 32;
        while (n < window + lag) {
            n *= 2;
        }
        return n;
    }

    CATENAE_BEGIN_FFT_NAMESPACE

    /// The pitch search over n values whose plain model is `a` of `order`: their short-term
    /// residual from rest into `residual`, its autocorrelation by transforms of length N over
    /// `frame`, N / 2 + 1 bins, and `scratch`, `fft_scratch_size<T>(N)` entries, then the kernel's
    /// choice of lag from `shortest` to the lesser of `longest` and n / 2. N holds the n values and
    /// the longest lag (`pitch_transform_length`).
    template <typename T, std::size_t N>
    prewhitening_pitch<T> prewhitening_search(const T* x, std::size_t n, const T* a, std::size_t order, T* residual,
                                              complex<T>* frame, typename fft_plan<T>::scratch_type* scratch,
                                              std::size_t shortest, std::size_t longest, T voicing,
                                              T largest) noexcept {
        constexpr auto        plan    = fft_plan<T>::template of<N>();
        constexpr std::size_t bins    = fft_fixed_plan<T, N>::bins;
        constexpr std::size_t entries = fft_fixed_plan<T, N>::scratch_size;
        const std::size_t     lag     = longest < n / 2 ? longest : n / 2;
        check_audit(n + lag <= N, check::invariant);
        prewhitening_correlation_frame(x, n, a, order, residual, frame, bins);
        const span<complex<T>, bins> spectrum(frame, bins);
        int                          e = 0;
        if constexpr (entries > 0) {
            const span<typename fft_plan<T>::scratch_type, entries> held(scratch, entries);
            plan.forward(spectrum, held);
            prewhitening_power(frame, bins);
            e = plan.inverse(spectrum, held);
        }
        else {
            static_cast<void>(scratch);
            plan.forward(spectrum);
            prewhitening_power(frame, bins);
            e = plan.inverse(spectrum);
        }
        // The inverse's frame times 2^e is N times the autocorrelation: an exact power of two.
        T scale = T(1) / T(N);
        for (int i = 0; i < e; ++i) {
            scale *= T(2);
        }
        for (int i = e; i < 0; ++i) {
            scale /= T(2);
        }
        return prewhitening_select(residual, n, frame, scale, shortest, longest, voicing, largest);
    }

    CATENAE_END_FFT_NAMESPACE

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_DETAIL_PITCH_SEARCH_H
