/// @file fft_fir_kernel.h
/// @brief The FFT FIR's one piece of arithmetic between its transforms: each bin times its
/// filter's, compiled in the core (src/fft_fir.cpp) at contraction off.
// Copyright 2026 Timothy Place and the catenae contributors
//
// In the compiled core and not the header, so that no caller's flags can fuse its multiply-adds:
// with the transforms, which are compiled too, an FFT FIR's output bits are then a function of
// its input and its design alone, on every target (fft_fir.h's card).
#ifndef CATENAE_DETAIL_FFT_FIR_KERNEL_H
#define CATENAE_DETAIL_FFT_FIR_KERNEL_H

#include <cstddef>
#include <cstdint>

#include "catenae/detail/abi.h"
#include "catenae/detail/shift.h"
#include "catenae/sample_format.h"
#include "catenae/sample_traits.h"

namespace catenae {
    inline namespace CATENAE_ABI {
        namespace detail {

            /// frame[k] = frame[k] h[k] for k below `bins`: (a + ib)(c + id) is (ac - bd) + i(ad + bc),
            /// each product rounded, then each sum. Precondition: both hold `bins` values.
            void fft_fir_product(complex<float>* frame, const complex<float>* h, std::size_t bins) noexcept;
            /// The same in double.
            void fft_fir_product(complex<double>* frame, const complex<double>* h, std::size_t bins) noexcept;
            /// q31 and Q4.27: frame[k] = frame[k] h[k] 2^-s for k below `bins`, the frame's bins in
            /// Q0.31 and the spectrum's in Q2.29, each exact product in int64, s the least shift
            /// that puts every part of the block below 2^30, each part rounded once, half up.
            /// @return s, from 0 to 33.
            int fft_fir_product(complex<std::int32_t>* frame, const complex<std::int32_t>* h,
                                std::size_t bins) noexcept;

            /// An output of a fixed-point FFT FIR: the inverse's value v times 2^k, rounded once
            /// half up when k is below 0, saturated to int32.
            inline std::int32_t fft_fir_out(std::int32_t v, int k) noexcept {
                const auto x = static_cast<std::int64_t>(v);
                if (k >= 0) {
                    return clamp_sat<std::int32_t>(shift_left(x, k));
                }
                return clamp_sat<std::int32_t>(shift_right(x + shift_left(std::int64_t{1}, -k - 1), -k));
            }

        } // namespace detail
    } // namespace CATENAE_ABI
} // namespace catenae

#endif // CATENAE_DETAIL_FFT_FIR_KERNEL_H
