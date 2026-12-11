/// @file fir_kernel.h
/// @brief The direct-form FIR, a frame and a buffer at a time: the kernel under `fir`.
///
/// The kernel is a header template, sized by its tap and channel counts. Each channel keeps a
/// line of 2 Taps values: each input is written at w and at w + Taps, so the Taps most recent are
/// contiguous from w + 1, oldest first, with one write index w for every channel. In float and
/// double `fir_dot` keeps four partial sums in S, s_m over the k = m mod 4 in ascending order, and
/// combines them as (s0 + s1) + (s2 + s3), 11 dB quieter than one ascending sum in float at 773
/// taps. In Q15 and Q31 it is `sample_traits`' mac over k ascending, exact in Q15 and each product
/// pre-shifted to Q45 in Q31, with its one rounding and saturation in `finalize`. `fir_block`
/// runs channel after channel, each over the buffer, with the frame's expressions. The fixed-point
/// dot is DspTap's `dot_row` (`fir_kernels.h`) at b26a7db (NOTICE.md), without its SMLALD and
/// Helium paths; the four sums are new. It assumes that `in` and `out` are one buffer or do not
/// overlap, and that neither overlaps the lines.
///
/// | Contract |                                                                                                   |
/// |----------|---------------------------------------------------------------------------------------------------|
/// | Response | y[n] = the sum over k from 0 to Taps - 1 of h[k] x[n - k]                                         |
/// | History  | per channel a line of 2 Taps values, each input written at w and w + Taps; all zero is at rest    |
/// | Floating | four partial sums in S, s_m over the k = m mod 4 ascending, then (s0 + s1) + (s2 + s3)            |
/// | Fixed    | `sample_traits`' mac over k ascending, its one rounding and saturation in `finalize`              |
/// | Buffer   | channel after channel, each over the buffer, the frame's expressions: the same bits for any split |
///
/// Its requirements, @reqref{CAT-FIR-KERNEL-001} and @reqref{CAT-FIR-KERNEL-002}, are in
/// `requirements/fir_kernel.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_DETAIL_FIR_KERNEL_H
#define CATENAE_DETAIL_FIR_KERNEL_H

#include <cstddef>
#include <cstdint>

#include "catenae/namespace.h"
#include "catenae/sample_traits.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// The output for the window `x` of Taps samples, x[Taps - 1] the newest, through the
    /// taps `h`: four partial sums in a floating format, the traits' mac chain in a fixed one.
    template <typename S, std::size_t Taps>
    inline S fir_dot(const typename sample_traits<S>::coeff* h, const S* x) noexcept {
        using traits = sample_traits<S>;
        static_assert(Taps >= 1, "catenae: an FIR has at least one tap");
        if constexpr (traits::is_fixed_point) {
            typename traits::accum acc{};
            for (std::size_t k = 0; k < Taps; ++k) {
                acc = traits::mac(acc, x[Taps - 1 - k], h[k]);
            }
            return traits::finalize(acc);
        }
        else {
            S           s0{};
            S           s1{};
            S           s2{};
            S           s3{};
            std::size_t k = 0;
            for (; k + 4 <= Taps; k += 4) {
                s0 += h[k] * x[Taps - 1 - k];
                s1 += h[k + 1] * x[Taps - 2 - k];
                s2 += h[k + 2] * x[Taps - 3 - k];
                s3 += h[k + 3] * x[Taps - 4 - k];
            }
            if constexpr (Taps % 4 >= 1) {
                s0 += h[k] * x[Taps - 1 - k];
            }
            if constexpr (Taps % 4 >= 2) {
                s1 += h[k + 1] * x[Taps - 2 - k];
            }
            if constexpr (Taps % 4 >= 3) {
                s2 += h[k + 2] * x[Taps - 3 - k];
            }
            return (s0 + s1) + (s2 + s3);
        }
    }

    /// n frames of Ch interleaved channels through the taps `h`. `lines` holds Ch lines
    /// of 2 Taps values, one after another; `write` is the slot the next frame takes.
    template <typename S, std::size_t Taps, std::size_t Ch>
    inline void fir_block(const typename sample_traits<S>::coeff* h, S* lines, std::uint32_t& write, const S* in,
                          std::size_t n, S* out) noexcept {
        static_assert(Taps >= 1 && Ch >= 1, "catenae: an FIR has a tap and a channel");
        if (n == 0) {
            return; // nothing to filter, and an empty buffer's pointer may be null
        }
        const std::size_t w0 = write;
        for (std::size_t c = 0; c < Ch; ++c) {
            S*          line = lines + c * 2 * Taps;
            std::size_t w    = w0;
            for (std::size_t f = 0; f < n; ++f) {
                const S x       = in[f * Ch + c];
                line[w]         = x;
                line[w + Taps]  = x;
                out[f * Ch + c] = fir_dot<S, Taps>(h, line + w + 1);
                w               = w + 1 == Taps ? 0 : w + 1;
            }
        }
        write = static_cast<std::uint32_t>((w0 + n % Taps) % Taps);
    }

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_DETAIL_FIR_KERNEL_H
