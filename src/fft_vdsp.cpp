/// @file fft_vdsp.cpp
/// @brief The vDSP back end (D28, PLAN.md 7.2): Apple's real FFT in float and double, re-presenting
/// the own engines' contract (include/catenae/fft.h).
// Copyright 2026 Timothy Place and the catenae contributors
//
// Compiled where CATENAE_FFT_F32 or CATENAE_FFT_F64 is vdsp, on Apple hosts. Carried from DspTap's
// include/tap/dsp/fft/backends/accelerate.h (NOTICE.md), whose constants it keeps: vDSP's forward
// is exp(-i), as catenae's, and twice the spectrum, in split complex with the DC and Nyquist bins'
// real parts in the first pair; its inverse of twice a spectrum, times 1/4, is (N/2) x, e = 1.
//
// The setup. vDSP's FFT setup allocates its tables (DEV-010), so one per format, of the longest
// length, 65536, which serves every shorter one, is made at load, before main, by the initializer
// of s_made_at_load below, and is shared read-only by every plan and transform from then on
// (AOU-015). A transform that finds no setup, because the system could not allocate one, fails
// check::fft_backend_setup.
//
// The scratch. vDSP dispatches on the alignment of the split halves, and its two paths neither
// agree bit for bit nor are equally accurate: halves on a 64-byte boundary put the median bin of
// an on-bin tone 65% from the truth (DspTap, tap/MuTap#31). Each half is placed 32 bytes past a
// 64-byte boundary within the caller's scratch, which is why it holds 256 bytes beyond the two
// halves (fft_scratch_size), so a transform is a function of its input wherever the scratch is.
#include <cstddef>
#include <cstdint>

#include "catenae/check.h"
#include "catenae/detail/abi.h"
#include "catenae/fft.h"
#include "catenae/sample_format.h"
#include "fft_backends.h"

#if CATENAE_FFT_F32 == CATENAE_FFT_VDSP || CATENAE_FFT_F64 == CATENAE_FFT_VDSP
#include <Accelerate/Accelerate.h>

namespace catenae {
    inline namespace CATENAE_ABI {
        namespace detail {
            namespace {
                /// The longest length, whose setup serves every length to it.
                constexpr vDSP_Length k_vdsp_log2_max = 16u;
                static_assert(fft_engine_traits<float>::k_max == (std::size_t{1} << k_vdsp_log2_max)
                                  || fft_engine_traits<float>::k_engine != fft_engine::vdsp,
                              "");

                /// The two setups, made once. Trivially destructible: they live to the process's end.
                struct vdsp_setups {
                    FFTSetup  single;
                    FFTSetupD twice;
                };

                const vdsp_setups& setups() noexcept {
                    static const vdsp_setups made{
#if CATENAE_FFT_F32 == CATENAE_FFT_VDSP
                        vDSP_create_fftsetup(k_vdsp_log2_max, kFFTRadix2),
#else
                        nullptr,
#endif
#if CATENAE_FFT_F64 == CATENAE_FFT_VDSP
                        vDSP_create_fftsetupD(k_vdsp_log2_max, kFFTRadix2),
#else
                        nullptr,
#endif
                    };
                    return made;
                }

                // The setups are made here, at load, so no transform's first call allocates. The
                // initializer is a global constructor, which the warning sets refuse elsewhere
                // (DEV-017); AppleClang 21 reports a constructor function the same way.
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wglobal-constructors" // DEV-017
#endif
                [[maybe_unused]] const bool s_made_at_load = (static_cast<void>(setups()), true);
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

                constexpr std::uintptr_t k_vdsp_boundary = 64u; ///< the alignment vDSP dispatches on
                constexpr std::uintptr_t k_vdsp_skew     = 32u; ///< past it: 32-byte aligned, not 64

                /// The first place at or after p that is 32 bytes past a 64-byte boundary.
                template <typename T>
                T* placed(T* p) noexcept {
                    const auto at = reinterpret_cast<std::uintptr_t>(p); // DEV-016: an address's alignment
                    const auto up = (at + (k_vdsp_boundary - 1u)) & ~(k_vdsp_boundary - 1u);
                    return reinterpret_cast<T*>(up + k_vdsp_skew); // DEV-016
                }

                /// The two halves of n/2 values each, placed within the scratch.
                template <typename T>
                struct halves {
                    T* re;
                    T* im;
                };

                template <typename T>
                halves<T> halves_in(std::size_t n, complex<T>* scratch) noexcept {
                    T* const re = placed(reinterpret_cast<T*>(scratch)); // DEV-016: the scratch as values
                    return {re, placed(re + n / 2u)};
                }

                // The library's interleaved type is a pair of its scalars, as a bin is.
                static_assert(sizeof(complex<float>) == sizeof(DSPComplex), "");
                static_assert(sizeof(complex<double>) == sizeof(DSPDoubleComplex), "");

#if CATENAE_FFT_F32 == CATENAE_FFT_VDSP
                void forward_with(FFTSetup setup, std::size_t n, complex<float>* frame,
                                  complex<float>* scratch) noexcept {
                    check_always(setup != nullptr, check::fft_backend_setup);
                    const std::size_t     h     = n / 2u;
                    const halves<float>   split = halves_in(n, scratch);
                    const DSPSplitComplex z{split.re, split.im};
                    vDSP_ctoz(reinterpret_cast<const DSPComplex*>(frame), 2, &z, 1, h); // DEV-016
                    vDSP_fft_zrip(setup, &z, 1, static_cast<vDSP_Length>(fft_log2(n)), kFFTDirection_Forward);
                    frame[0] = complex<float>{split.re[0] * 0.5f, 0.0f};
                    frame[h] = complex<float>{split.im[0] * 0.5f, 0.0f};
                    for (std::size_t k = 1u; k < h; ++k) {
                        frame[k] = complex<float>{split.re[k] * 0.5f, split.im[k] * 0.5f};
                    }
                }

                int inverse_with(FFTSetup setup, std::size_t n, complex<float>* frame,
                                 complex<float>* scratch) noexcept {
                    check_always(setup != nullptr, check::fft_backend_setup);
                    const std::size_t     h     = n / 2u;
                    const halves<float>   split = halves_in(n, scratch);
                    const DSPSplitComplex z{split.re, split.im};
                    split.re[0] = 2.0f * frame[0].re;
                    split.im[0] = 2.0f * frame[h].re;
                    for (std::size_t k = 1u; k < h; ++k) {
                        split.re[k] = 2.0f * frame[k].re;
                        split.im[k] = 2.0f * frame[k].im;
                    }
                    vDSP_fft_zrip(setup, &z, 1, static_cast<vDSP_Length>(fft_log2(n)), kFFTDirection_Inverse);
                    vDSP_ztoc(&z, 1, reinterpret_cast<DSPComplex*>(frame), 2, h); // DEV-016
                    for (std::size_t k = 0u; k < h; ++k) {
                        frame[k] = complex<float>{frame[k].re * 0.25f, frame[k].im * 0.25f};
                    }
                    frame[h] = complex<float>{0.0f, 0.0f};
                    return 1;
                }

#endif

#if CATENAE_FFT_F64 == CATENAE_FFT_VDSP
                void forward_with(FFTSetupD setup, std::size_t n, complex<double>* frame,
                                  complex<double>* scratch) noexcept {
                    check_always(setup != nullptr, check::fft_backend_setup);
                    const std::size_t           h     = n / 2u;
                    const halves<double>        split = halves_in(n, scratch);
                    const DSPDoubleSplitComplex z{split.re, split.im};
                    vDSP_ctozD(reinterpret_cast<const DSPDoubleComplex*>(frame), 2, &z, 1, h); // DEV-016
                    vDSP_fft_zripD(setup, &z, 1, static_cast<vDSP_Length>(fft_log2(n)), kFFTDirection_Forward);
                    frame[0] = complex<double>{split.re[0] * 0.5, 0.0};
                    frame[h] = complex<double>{split.im[0] * 0.5, 0.0};
                    for (std::size_t k = 1u; k < h; ++k) {
                        frame[k] = complex<double>{split.re[k] * 0.5, split.im[k] * 0.5};
                    }
                }

                int inverse_with(FFTSetupD setup, std::size_t n, complex<double>* frame,
                                 complex<double>* scratch) noexcept {
                    check_always(setup != nullptr, check::fft_backend_setup);
                    const std::size_t           h     = n / 2u;
                    const halves<double>        split = halves_in(n, scratch);
                    const DSPDoubleSplitComplex z{split.re, split.im};
                    split.re[0] = 2.0 * frame[0].re;
                    split.im[0] = 2.0 * frame[h].re;
                    for (std::size_t k = 1u; k < h; ++k) {
                        split.re[k] = 2.0 * frame[k].re;
                        split.im[k] = 2.0 * frame[k].im;
                    }
                    vDSP_fft_zripD(setup, &z, 1, static_cast<vDSP_Length>(fft_log2(n)), kFFTDirection_Inverse);
                    vDSP_ztocD(&z, 1, reinterpret_cast<DSPDoubleComplex*>(frame), 2, h); // DEV-016
                    for (std::size_t k = 0u; k < h; ++k) {
                        frame[k] = complex<double>{frame[k].re * 0.25, frame[k].im * 0.25};
                    }
                    frame[h] = complex<double>{0.0, 0.0};
                    return 1;
                }
#endif
            } // namespace

#if CATENAE_FFT_F32 == CATENAE_FFT_VDSP
            void vdsp_forward(std::size_t n, complex<float>* frame, complex<float>* scratch) noexcept {
                forward_with(setups().single, n, frame, scratch);
            }

            int vdsp_inverse(std::size_t n, complex<float>* frame, complex<float>* scratch) noexcept {
                return inverse_with(setups().single, n, frame, scratch);
            }
#endif

#if CATENAE_FFT_F64 == CATENAE_FFT_VDSP
            void vdsp_forward(std::size_t n, complex<double>* frame, complex<double>* scratch) noexcept {
                forward_with(setups().twice, n, frame, scratch);
            }

            int vdsp_inverse(std::size_t n, complex<double>* frame, complex<double>* scratch) noexcept {
                return inverse_with(setups().twice, n, frame, scratch);
            }
#endif

        } // namespace detail
    } // namespace CATENAE_ABI
} // namespace catenae

#endif
