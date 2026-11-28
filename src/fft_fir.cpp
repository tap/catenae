/// @file fft_fir.cpp
/// @brief The FFT FIR's product of a frame's bins by its filter's (detail/fft_fir_kernel.h).
// Copyright 2026 Timothy Place and the catenae contributors
//
// Compiled at contraction off, as the whole core is: each of the four products is rounded, then
// each sum, so the bits are the same on every target. The fixed-point product is integer
// arithmetic: each bin's exact product in int64, then the whole block shifted once so that every
// part fits (block floating point, as the inverse after it is).
#include <cstddef>
#include <cstdint>

#include "catenae/detail/convert.h"
#include "catenae/detail/fft_fir_kernel.h"
#include "catenae/detail/shift.h"

// Under GCC the loop is kept scalar. At -O2 and above GCC 13 vectorizes it for the Cortex-M55
// into MVE's VCMUL and VCMLA, whose accumulation is fused, though the core is built with
// contraction off: the product then rounds once where every other target rounds twice, and the
// FFT FIR's float output differed on that key alone (Bench run 46021806011). Clang does not
// vectorize it so on the targets CI builds; it is left to its own choices.
#if defined(__GNUC__) && !defined(__clang__)
#define CATENAE_FFT_FIR_SCALAR __attribute__((optimize("no-tree-vectorize")))
#else
#define CATENAE_FFT_FIR_SCALAR
#endif

namespace catenae {
    inline namespace CATENAE_ABI {
        namespace detail {
            namespace {

                /// (a + ib)(c + id), bin by bin, in place.
                template <typename T>
                CATENAE_FFT_FIR_SCALAR void fft_fir_times(complex<T>* frame, const complex<T>* h,
                                                          std::size_t bins) noexcept {
                    for (std::size_t k = 0; k < bins; ++k) {
                        const T a = frame[k].re;
                        const T b = frame[k].im;
                        const T c = h[k].re;
                        const T d = h[k].im;
                        frame[k]  = complex<T>{a * c - b * d, a * d + b * c};
                    }
                }

            } // namespace

            void fft_fir_product(complex<float>* frame, const complex<float>* h, std::size_t bins) noexcept {
                fft_fir_times(frame, h, bins);
            }

            void fft_fir_product(complex<double>* frame, const complex<double>* h, std::size_t bins) noexcept {
                fft_fir_times(frame, h, bins);
            }

            namespace {
                /// The exact product of one bin, Q0.31 by Q2.29: Q2.60, each part below 2^62.5 (the
                /// forward's parts are within 2^30.5, the spectrum's within 2^31).
                struct wide_bin {
                    std::int64_t re;
                    std::int64_t im;
                };
                inline wide_bin fft_fir_wide(complex<std::int32_t> x, complex<std::int32_t> h) noexcept {
                    const auto a = static_cast<std::int64_t>(x.re);
                    const auto b = static_cast<std::int64_t>(x.im);
                    const auto c = static_cast<std::int64_t>(h.re);
                    const auto d = static_cast<std::int64_t>(h.im);
                    return {a * c - b * d, a * d + b * c};
                }
                /// The one's-complement magnitude: |v| for v >= 0, |v| - 1 below, with no overflow.
                inline std::uint64_t magnitude(std::int64_t v) noexcept {
                    return v < 0 ? static_cast<std::uint64_t>(-(v + 1)) : static_cast<std::uint64_t>(v);
                }
                /// v 2^-s rounded half up.
                inline std::int64_t shr_round(std::int64_t v, int s) noexcept {
                    if (s == 0) {
                        return v;
                    }
                    return shift_right(v + shift_left(std::int64_t{1}, s - 1), s);
                }
            } // namespace

            int fft_fir_product(complex<std::int32_t>* frame, const complex<std::int32_t>* h,
                                std::size_t bins) noexcept {
                // The least shift that puts every part below 2^30: the products computed twice,
                // so that the block needs no storage of its own.
                std::uint64_t most = 0u;
                for (std::size_t k = 0; k < bins; ++k) {
                    const wide_bin p = fft_fir_wide(frame[k], h[k]);
                    most |= magnitude(p.re) | magnitude(p.im);
                }
                int s = 0;
                while ((most >> static_cast<unsigned>(s)) >= (std::uint64_t{1} << 30u)) {
                    ++s;
                }
                for (std::size_t k = 0; k < bins; ++k) {
                    const wide_bin p = fft_fir_wide(frame[k], h[k]);
                    frame[k] = {narrow<std::int32_t>(shr_round(p.re, s)), narrow<std::int32_t>(shr_round(p.im, s))};
                }
                return s;
            }

        } // namespace detail
    } // namespace CATENAE_ABI
} // namespace catenae
