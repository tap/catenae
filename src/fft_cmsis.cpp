/// @file fft_cmsis.cpp
/// @brief The CMSIS-DSP back end (D28, PLAN.md 7.2): its real FFTs, re-presenting the own engines'
/// contract (include/catenae/fft.h) in float, q15 and q31.
// Copyright 2026 Timothy Place and the catenae contributors
//
// Compiled where a format's build option is cmsis, against the consumer's CMSIS-DSP: a CMake target
// that carries its include directories and its configuration macros, so the instance structures
// here are laid out as the consumer's library lays them out (its headers arrive as system headers:
// CMakeLists.txt). No instance is stored: each transform makes its own on the stack by the
// library's init, which only points it at the library's constant tables, so a plan stays a
// constant view and a transform re-entrant. Tested with CMSIS-DSP v1.18.0, whose instance sizes
// are asserted below; it declares no version macro.
//
// What each produces, and so what its adapter does (PLAN.md 7.2's table):
//   float  arm_rfft_fast_f32 is out of place and overwrites its input. Its forward writes N values,
//          the Nyquist bin's real part in bin 0's imaginary slot, exp(-i) and unscaled as the own
//          engine's; its inverse is normalized by 1/N, so the frame is scaled by N/2 to the own
//          engine's (N/2) x, e = 1.
//   q15    arm_rfft_q15 downscales by 2 at every stage: its forward's spectrum is x 2^-log2 N, the
//          own engine's format. It writes the N/2 + 1 bins in its first N + 2 values, and on a
//          scalar core the mirrored half after them, 2N in all.
//   q31    arm_rfft_q31 likewise, x 2^-log2 N: one bit more than the own engine's x 2^-(log2 N + 1),
//          taken off each part here (floor). Its inverse is fixed scaling; its exponent is the
//          length's constant below, measured (tests/test_fft_backend.cpp).
#include <cstddef>
#include <cstdint>

#include "catenae/check.h"
#include "catenae/detail/abi.h"
#include "catenae/detail/shift.h"
#include "catenae/fft.h"
#include "catenae/sample_format.h"
#include "fft_backends.h"

#if CATENAE_FFT_F32 == CATENAE_FFT_CMSIS || CATENAE_FFT_Q15 == CATENAE_FFT_CMSIS || CATENAE_FFT_Q31 == CATENAE_FFT_CMSIS
#include <arm_math.h>

namespace catenae {
    inline namespace CATENAE_ABI {
        namespace detail {
            namespace {
                // The instance structures of the tested window, v1.18.0 (PLAN.md 7.2): they change
                // layout with the library's configuration, Helium's carrying its reordered twiddles,
                // and with its version, so a library outside the window fails here rather than at a
                // transform. The library declares no version macro to assert beside them.
                static_assert(sizeof(void*) == 4u, "catenae: the CMSIS-DSP adapters are for 32-bit Arm");
#if defined(ARM_MATH_MVEF) && !defined(ARM_MATH_AUTOVECTORIZE)
                static_assert(sizeof(arm_rfft_fast_instance_f32) == 48u,
                              "catenae: CMSIS-DSP's float instance is not v1.18.0's (Helium)");
#else
                static_assert(sizeof(arm_rfft_fast_instance_f32) == 24u,
                              "catenae: CMSIS-DSP's float instance is not v1.18.0's");
#endif
#if defined(ARM_MATH_MVEI) && !defined(ARM_MATH_AUTOVECTORIZE)
                static_assert(sizeof(arm_rfft_instance_q15) == 60u && sizeof(arm_rfft_instance_q31) == 60u,
                              "catenae: CMSIS-DSP's q15 and q31 instances are not v1.18.0's (Helium)");
#else
                static_assert(sizeof(arm_rfft_instance_q15) == 24u && sizeof(arm_rfft_instance_q31) == 24u,
                              "catenae: CMSIS-DSP's q15 and q31 instances are not v1.18.0's");
#endif

                // The library's buffers are its scalar types; a frame's and a scratch's bins are pairs
                // of them, laid out as two of the type with nothing between (DEV-016).
                static_assert(sizeof(complex<float>) == 2u * sizeof(float32_t), "");
                static_assert(sizeof(complex<std::int16_t>) == 2u * sizeof(q15_t), "");
                static_assert(sizeof(complex<std::int32_t>) == 2u * sizeof(q31_t), "");

                template <typename To, typename From>
                To* values_of(complex<From>* bins) noexcept {
                    return reinterpret_cast<To*>(bins); // DEV-016: a frame's bins as the library's values
                }

                /// The exponent of the q31 inverse's fixed scaling, log2 N: its output times 2^log2 N
                /// is the unnormalized inverse of its input, so a forward then an inverse gives
                /// x 2^-(log2 N + 1) (CAT-FFT-002), measured at every length (tests/test_fft_backend.cpp).
                constexpr int cmsis_q31_inverse_exponent(std::size_t n) noexcept {
                    return fft_log2(n);
                }

                /// The library's init reports a length outside its table, which `fft_accepts` excludes.
                void initialized(arm_status s) noexcept {
                    check_always(s == ARM_MATH_SUCCESS, check::fft_backend_setup);
                }
            } // namespace

#if CATENAE_FFT_F32 == CATENAE_FFT_CMSIS
            void cmsis_forward(std::size_t n, complex<float>* frame, complex<float>* scratch) noexcept {
                arm_rfft_fast_instance_f32 instance;
                initialized(arm_rfft_fast_init_f32(&instance, static_cast<std::uint16_t>(n)));
                float32_t* const out = values_of<float32_t>(scratch);
                arm_rfft_fast_f32(&instance, values_of<float32_t>(frame), out, 0u);
                const std::size_t h = n / 2u;
                frame[0]            = complex<float>{out[0], 0.0f};
                frame[h]            = complex<float>{out[1], 0.0f};
                for (std::size_t k = 1u; k < h; ++k) {
                    frame[k] = scratch[k];
                }
            }

            int cmsis_inverse(std::size_t n, complex<float>* frame, complex<float>* scratch) noexcept {
                arm_rfft_fast_instance_f32 instance;
                initialized(arm_rfft_fast_init_f32(&instance, static_cast<std::uint16_t>(n)));
                const std::size_t h = n / 2u;
                scratch[0]          = complex<float>{frame[0].re, frame[h].re}; // the library's packing
                for (std::size_t k = 1u; k < h; ++k) {
                    scratch[k] = frame[k];
                }
                arm_rfft_fast_f32(&instance, values_of<float32_t>(scratch), values_of<float32_t>(frame), 1u);
                const float scale = static_cast<float>(h); // N/2, a power of two: exact
                for (std::size_t k = 0u; k < h; ++k) {
                    frame[k] = complex<float>{frame[k].re * scale, frame[k].im * scale};
                }
                frame[h] = complex<float>{0.0f, 0.0f};
                return 1;
            }
#endif

#if CATENAE_FFT_Q15 == CATENAE_FFT_CMSIS
            void cmsis_forward(std::size_t n, complex<std::int16_t>* frame, complex<std::int16_t>* scratch) noexcept {
                arm_rfft_instance_q15 instance;
                initialized(arm_rfft_init_q15(&instance, static_cast<std::uint32_t>(n), 0u, 1u));
                arm_rfft_q15(&instance, values_of<q15_t>(frame), values_of<q15_t>(scratch));
                for (std::size_t k = 0u; k <= n / 2u; ++k) {
                    frame[k] = scratch[k];
                }
            }
#endif

#if CATENAE_FFT_Q31 == CATENAE_FFT_CMSIS
            void cmsis_forward(std::size_t n, complex<std::int32_t>* frame, complex<std::int32_t>* scratch) noexcept {
                arm_rfft_instance_q31 instance;
                initialized(arm_rfft_init_q31(&instance, static_cast<std::uint32_t>(n), 0u, 1u));
                arm_rfft_q31(&instance, values_of<q31_t>(frame), values_of<q31_t>(scratch));
                for (std::size_t k = 0u; k <= n / 2u; ++k) { // the own engine's format, a bit below
                    frame[k] = complex<std::int32_t>{shift_right(scratch[k].re, 1), shift_right(scratch[k].im, 1)};
                }
            }

            int cmsis_inverse(std::size_t n, complex<std::int32_t>* frame, complex<std::int32_t>* scratch) noexcept {
                arm_rfft_instance_q31 instance;
                initialized(arm_rfft_init_q31(&instance, static_cast<std::uint32_t>(n), 1u, 1u));
                const std::size_t h = n / 2u;
                for (std::size_t k = 0u; k <= h; ++k) { // its input is overwritten: the bins in the scratch
                    scratch[k] = frame[k];
                }
                arm_rfft_q31(&instance, values_of<q31_t>(scratch), values_of<q31_t>(frame));
                frame[h] = complex<std::int32_t>{0, 0};
                return cmsis_q31_inverse_exponent(n);
            }
#endif

        } // namespace detail
    } // namespace CATENAE_ABI
} // namespace catenae

#endif
