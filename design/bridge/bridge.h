/// @file bridge.h
/// @brief What every file of the design bridge shares: how a function leaves the library, the
/// formats by number, and the calling thread's flush-to-zero setting for one call.
///
/// The bridge is the design notebooks' (design/catenae_design_py.py loads it by ctypes). It
/// promises no ABI: a function is whatever a notebook calls, and changes with it.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_DESIGN_BRIDGE_BRIDGE_H
#define CATENAE_DESIGN_BRIDGE_BRIDGE_H

#include <cstdint>

#include "catenae/compiler.h"

#if defined(_WIN32)
#define CATENAE_DESIGN_EXPORT extern "C" __declspec(dllexport)
#else
#define CATENAE_DESIGN_EXPORT extern "C" __attribute__((visibility("default")))
#endif

#if defined(CATENAE_FP_CONTROL_X86_64)
#include <immintrin.h>
#endif

namespace catenae_design {

    /// A format by number, as design/catenae_design_py.py names them.
    enum class format : int {
        f32   = 0, ///< float
        f64   = 1, ///< double
        q15   = 2, ///< Q0.15, its raw int16 words
        q31   = 3, ///< Q0.31, its raw int32 words
        q4_27 = 4, ///< Q4.27, its raw int32 words
    };

    /// A call's result: 0 for success, or `catenae::status`'s number.
    constexpr int status_ok               = 0;
    constexpr int status_invalid_argument = 1;
    constexpr int status_size_mismatch    = 4;

    /// The calling thread's flush-to-zero setting for one call: set where it is made and put
    /// back where it ends, so that a call leaves the process's floating point as it found it
    /// (numpy's double model runs on the same thread).
    class flush_to_zero {
      public:
        explicit flush_to_zero(bool on) noexcept
        : m_was(catenae::detail::floating_point_control()) {
            const std::uint64_t bits = catenae::detail::k_flush_to_zero_bits;
            write(on ? (m_was | bits) : (m_was & ~bits));
        }

        ~flush_to_zero() {
            write(m_was);
        }

        flush_to_zero(const flush_to_zero&)            = delete;
        flush_to_zero& operator=(const flush_to_zero&) = delete;

      private:
        static void write(std::uint64_t bits) noexcept {
#if defined(CATENAE_FP_CONTROL_X86_64)
            _mm_setcsr(static_cast<unsigned int>(bits));
#elif defined(CATENAE_FP_CONTROL_AARCH64) && !defined(_MSC_VER)
            __asm__ volatile("msr fpcr, %0" : : "r"(bits));
#else
            static_cast<void>(bits);
#endif
        }

        std::uint64_t m_was;
    };

} // namespace catenae_design

#endif // CATENAE_DESIGN_BRIDGE_BRIDGE_H
