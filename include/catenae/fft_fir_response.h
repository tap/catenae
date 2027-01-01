/// @file fft_fir_response.h
/// @brief An FFT FIR's response at any frequency, read from the bins its design holds.
///
/// Including this header lets `response_at(design, f)` (`catenae/response.h`) read an
/// `fft_fir_design`. It is a header of its own because the design holds a transform's bins: whatever
/// includes it is built for one choice of FFT back ends, and a file that reads only the other
/// designs is not.
///
/// The Hop + 1 bins are the spectrum of at most N = 2 Hop taps, so they determine the response at
/// every frequency and not at the bins alone. With u_k = e^(-j 2 pi (f - k/N)), the response is
/// (1/N) sum over k of X_k (1 - u_k^N) / (1 - u_k), the sum of the taps written over its own
/// samples (Oppenheim and Schafer, "Discrete-Time Signal Processing", 3rd ed., 8.4). Each 1 - u_k
/// is read at its own point by the tangent's fit, so nothing is subtracted from 1 and a bin a hair
/// from the frequency keeps its digits; on a bin the quotient is N there and 0 at every other, and the
/// reading is that bin's word alone. The N terms are added with what their additions round away: in
/// `float` a plain sum of 8,192 is out by 5e-5 of the taps' magnitudes.
///
/// The cost is in proportion to N, a division and a tangent a bin: on a Cortex-M4F at -O3 one point
/// of a `float` design costs 9,518 instructions at a hop of 64, where N is 128. The design of the
/// taps it was made from, read by `response.h`, costs a Horner step in two words a tap. No group delay is
/// read: the taps' design has it, and this one states its latency.
///
/// | Contract   |                                                                                         |
/// |------------|-----------------------------------------------------------------------------------------|
/// | Reads      | `fft_fir_design<S, Taps, Hop, Phase>`, in every format it has                           |
/// | Frequency  | cycles per sample, in `float` or `double`; any finite one, folded; else not a number    |
/// | Delay      | none: `group_delay_at()` does not compile                                               |
/// | Cost       | in proportion to the transform's 2 Hop                                                  |
/// | Namespace  | the FFT back ends' (@reqref{CAT-ABI-002})                                               |
///
/// Its requirement, @reqref{CAT-RESPONSE-015}, is in `requirements/response.sdoc`, with those of every
/// reading.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_FFT_FIR_RESPONSE_H
#define CATENAE_FFT_FIR_RESPONSE_H

#include <cstddef>

#include "catenae/detail/fir_response.h"
#include "catenae/detail/response_kernel.h"
#include "catenae/fft_fir_design.h"
#include "catenae/namespace.h"
#include "catenae/response.h"
#include "catenae/sample_format.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    CATENAE_BEGIN_FFT_NAMESPACE

    /// The response at a finite f of the real taps whose spectrum over n = 2 (count - 1) frames is
    /// `bins`, DC to Nyquist, times n and in the bins' own units.
    template <typename R, typename Bin>
    constexpr complex<R> fft_fir_interpolated(const Bin* bins, std::size_t count, R frequency) noexcept {
        const std::size_t hop = count - 1;
        const std::size_t n   = 2 * hop;
        // The response at -f is that at f conjugated, the taps being real.
        const R near = detail::response_folded(frequency);
        const R f    = detail::response_magnitude(near);
        const R bin  = R{1} / static_cast<R>(n); // exact, n being a power of two
        // 1 - z^-1 at a point is 2 p (p + j q) / (p^2 + q^2) and its reciprocal 1/2 - j q / (2 p).
        const response_point<R> whole = detail::response_point_of(f * static_cast<R>(n)); // exact
        const R                 twice = R{2} * whole.p / (whole.p * whole.p + whole.q * whole.q);
        const complex<R>        rest  = {twice * whole.p, twice * whole.q}; // 1 - u_k^n, one for every k
        complex<R>              sum   = {R{0}, R{0}};
        complex<R>              left  = {R{0}, R{0}}; // what the additions rounded away
        for (std::size_t k = 0; k < n; ++k) {
            const Bin&       held  = bins[k <= hop ? k : n - k];
            const R          im    = static_cast<R>(held.im);
            const complex<R> value = {static_cast<R>(held.re), k <= hop ? im : -im};
            // f - k / n, or a cycle more where that is under -1/2: the shorter way keeps its digits.
            const R                 ahead = static_cast<R>(k) * bin - f;
            const R                 away  = ahead > static_cast<R>(0.5) ? f + static_cast<R>(n - k) * bin : -ahead;
            complex<R>              part  = {static_cast<R>(n), R{0}}; // (1 - u_k^n) / (1 - u_k), n at the bin
            const response_point<R> at    = detail::response_point_of(away);
            if (!detail::response_is_zero(at.p)) {
                part = catenae::in_series(rest, complex<R>{static_cast<R>(0.5), -at.q / (at.p + at.p)});
            }
            const complex<R>       term = catenae::in_series(value, part);
            const response_pair<R> real = detail::pair_sum(sum.re, term.re);
            const response_pair<R> imag = detail::pair_sum(sum.im, term.im);
            sum                         = {real.high, imag.high};
            left                        = {left.re + real.low, left.im + imag.low};
        }
        sum = {sum.re + left.re, sum.im + left.im};
        return {sum.re, near < R{0} ? -sum.im : sum.im};
    }

    CATENAE_END_FFT_NAMESPACE

    /// An FFT FIR's reader: its bins are the spectrum times 2 / N in a floating format, and Q2.29 in
    /// a fixed one.
    template <typename S, std::size_t Taps, std::size_t Hop, fir_phase Phase>
    struct response_reader<fft_fir_design<S, Taps, Hop, Phase>> {
        static constexpr bool k_reads   = true;
        static constexpr bool k_delays  = false;
        static constexpr bool k_control = false;

        template <typename R>
        static constexpr complex<R> response(const fft_fir_design<S, Taps, Hop, Phase>& design, R f) noexcept {
            constexpr R q29    = static_cast<R>(1.862645149230957031e-9); // 2^-29
            constexpr R unit   = format_traits<S>::is_fixed_point ? q29 / static_cast<R>(2 * Hop) : static_cast<R>(0.5);
            const complex<R> h = detail::fft_fir_interpolated(design.data(), Hop + 1, f);
            return {h.re * unit, h.im * unit};
        }
    };

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_FFT_FIR_RESPONSE_H
