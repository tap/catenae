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
//          scalar core the mirrored half after them, 2N in all. Built for Helium it overflows an
//          input past half scale where N/2 is a power of 4, so there the input is halved first and
//          the output doubled, saturating: full scale holds, at one bit of the floor (the
//          maintainer's choice at C6; the scalar build holds full scale as it is).
//   q31    arm_rfft_q31 likewise, x 2^-log2 N: one bit more than the own engine's x 2^-(log2 N + 1),
//          taken off the input here (floor), since it forms DC and Nyquist as (re + im) >> 1 in 32
//          bits and a full-scale input wraps them. Its inverse is fixed scaling (PLAN.md 5.2), and
//          built for Helium it ends in a saturating shift left that clips a spectrum past half
//          scale, so there the spectrum is halved first: its exponent is log2 N + 1 on Helium and
//          log2 N on a scalar core, the same for every spectrum (tests/test_fft_backend.cpp).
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

                /// Whether the library is built for Helium's integer kernels, whose q15 forward and q31
                /// inverse need the input halved to hold full scale.
#if defined(ARM_MATH_MVEI) && !defined(ARM_MATH_AUTOVECTORIZE)
                constexpr bool k_cmsis_helium = true;
#else
                constexpr bool k_cmsis_helium = false;
#endif

                /// The bits the q31 inverse's input is shifted down before the library's transform:
                /// one on Helium, none on a scalar core.
                [[maybe_unused]] constexpr int k_cmsis_q31_inverse_shift = k_cmsis_helium ? 1 : 0;

                /// The exponent of the q31 inverse's fixed scaling: the library's output times 2^log2 N
                /// is the unnormalized inverse of its input, so with the input's shift the frame times
                /// 2^e is the exp(+i) sum of the bins it was given (CAT-FFT-002), measured at every
                /// length (tests/test_fft_backend.cpp).
                constexpr int cmsis_q31_inverse_exponent(std::size_t n) noexcept {
                    return fft_log2(n) + k_cmsis_q31_inverse_shift;
                }

                /// 2v, saturated to q15's range.
                [[maybe_unused]] std::int16_t doubled(std::int16_t v) noexcept {
                    const std::int32_t twice = 2 * static_cast<std::int32_t>(v);
                    return static_cast<std::int16_t>(twice > 32767 ? 32767 : (twice < -32768 ? -32768 : twice));
                }

                /// The library's init reports a length outside its table, which `fft_accepts` has
                /// excluded already: the library's own promise, checked at audit (D27).
                void initialized(arm_status s) noexcept {
                    check_audit(s == ARM_MATH_SUCCESS, check::invariant);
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
                const std::size_t h = n / 2u;
                if constexpr (k_cmsis_helium) { // half scale in, so no stage overflows
                    for (std::size_t k = 0u; k < h; ++k) {
                        frame[k] = complex<std::int16_t>{shift_right(frame[k].re, 1), shift_right(frame[k].im, 1)};
                    }
                }
                arm_rfft_q15(&instance, values_of<q15_t>(frame), values_of<q15_t>(scratch));
                for (std::size_t k = 0u; k <= h; ++k) {
                    if constexpr (k_cmsis_helium) { // and doubled out, to the own engine's format
                        frame[k] = complex<std::int16_t>{doubled(scratch[k].re), doubled(scratch[k].im)};
                    }
                    else {
                        frame[k] = scratch[k];
                    }
                }
            }
#endif

#if CATENAE_FFT_Q31 == CATENAE_FFT_CMSIS
            void cmsis_forward(std::size_t n, complex<std::int32_t>* frame, complex<std::int32_t>* scratch) noexcept {
                arm_rfft_instance_q31 instance;
                initialized(arm_rfft_init_q31(&instance, static_cast<std::uint32_t>(n), 0u, 1u));
                const std::size_t h = n / 2u;
                for (std::size_t k = 0u; k < h; ++k) { // the own engine's format, a bit below, taken first
                    frame[k] = complex<std::int32_t>{shift_right(frame[k].re, 1), shift_right(frame[k].im, 1)};
                }
                arm_rfft_q31(&instance, values_of<q31_t>(frame), values_of<q31_t>(scratch));
                for (std::size_t k = 0u; k <= h; ++k) {
                    frame[k] = scratch[k];
                }
            }

            int cmsis_inverse(std::size_t n, complex<std::int32_t>* frame, complex<std::int32_t>* scratch) noexcept {
                arm_rfft_instance_q31 instance;
                initialized(arm_rfft_init_q31(&instance, static_cast<std::uint32_t>(n), 1u, 1u));
                const std::size_t h = n / 2u;
                for (std::size_t k = 0u; k <= h; ++k) { // its input is overwritten: the bins in the scratch
                    scratch[k] = complex<std::int32_t>{shift_right(frame[k].re, k_cmsis_q31_inverse_shift),
                                                       shift_right(frame[k].im, k_cmsis_q31_inverse_shift)};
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
