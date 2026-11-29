/// @file fft_backends.h
/// @brief The FFT back ends' adapters (D28, PLAN.md 7.2): each re-presents the own engine's contract
/// (include/catenae/fft.h) over CMSIS-DSP or vDSP.
// Copyright 2026 Timothy Place and the catenae contributors
//
// A private header of the compiled core. The definitions are in src/fft_cmsis.cpp and
// src/fft_vdsp.cpp, compiled only where a format's build option chose that back end; src/fft_plan.h
// calls them from the plans' transforms with scratch, which a back end's format alone instantiates.
// Each takes the length n, a power of two in the back end's range (`fft_accepts`), the frame of
// N/2 + 1 bins and the scratch of `fft_scratch_size<S>(n)` entries.
#ifndef CATENAE_SRC_FFT_BACKENDS_H
#define CATENAE_SRC_FFT_BACKENDS_H

#include <cstddef>
#include <cstdint>

#include "catenae/detail/abi.h"
#include "catenae/sample_format.h"

namespace catenae {
    inline namespace CATENAE_ABI {
        namespace detail {

            /// CMSIS-DSP's float forward: its output, N values with the Nyquist bin's real part in
            /// bin 0's imaginary slot, written into the scratch and unpacked into the frame.
            void cmsis_forward(std::size_t n, complex<float>* frame, complex<float>* scratch) noexcept;
            /// CMSIS-DSP's float inverse: the bins packed into the scratch, its 1/N-normalized
            /// inverse into the frame, times N/2. @return 1, as the own engine's.
            int cmsis_inverse(std::size_t n, complex<float>* frame, complex<float>* scratch) noexcept;
            /// CMSIS-DSP's q15 forward: its output, 2N values on a scalar core and N + 2 on Helium,
            /// into the scratch; the first N/2 + 1 bins into the frame, in the own engine's format.
            void cmsis_forward(std::size_t n, complex<std::int16_t>* frame, complex<std::int16_t>* scratch) noexcept;
            /// CMSIS-DSP's q31 forward, as q15's, each bin shifted right by one bit to the own
            /// engine's format.
            void cmsis_forward(std::size_t n, complex<std::int32_t>* frame, complex<std::int32_t>* scratch) noexcept;
            /// CMSIS-DSP's q31 inverse, fixed scaling: the bins into the scratch, its inverse into
            /// the frame. @return the exponent of its scaling, a constant of the length.
            int cmsis_inverse(std::size_t n, complex<std::int32_t>* frame, complex<std::int32_t>* scratch) noexcept;

            /// vDSP's float forward through its split halves, placed in the scratch.
            void vdsp_forward(std::size_t n, complex<float>* frame, complex<float>* scratch) noexcept;
            /// vDSP's float inverse. @return 1, as the own engine's.
            int vdsp_inverse(std::size_t n, complex<float>* frame, complex<float>* scratch) noexcept;
            /// vDSP's double forward.
            void vdsp_forward(std::size_t n, complex<double>* frame, complex<double>* scratch) noexcept;
            /// vDSP's double inverse. @return 1, as the own engine's.
            int vdsp_inverse(std::size_t n, complex<double>* frame, complex<double>* scratch) noexcept;

        } // namespace detail
    } // namespace CATENAE_ABI
} // namespace catenae

#endif // CATENAE_SRC_FFT_BACKENDS_H
