/// @file fft_fixed.cpp
/// @brief The fixed-point FFT: the constant tables of every length and the q15 and q31 plans.
// Copyright 2026 Timothy Place and the catenae contributors
//
// Each table is computed by the engine's own constexpr statements (src/fft_fixed.h, through
// src/fft_plan.h) while this file compiles, and is constant-initialized: in .rodata, one section
// per length and format, so an image keeps only the lengths it uses. A q31 table holds each
// Q1.30 value as one int32; a q15 table holds the same values as two int16 halves, low first,
// since its values are int16. The build raises this file's constant-evaluation limits as it
// does fft.cpp's.
#include <cstddef>
#include <cstdint>

#include "catenae/fft.h"
#include "fft_plan.h"

namespace catenae {
    inline namespace CATENAE_ABI {

        static_assert(detail::fixed_fft::table_size(4) == detail::fft_fixed_table_size(4), "");
        static_assert(detail::fixed_fft::table_size(16) == detail::fft_fixed_table_size(16), "");
        static_assert(detail::fixed_fft::table_size(65536) == detail::fft_fixed_table_size(65536), "");

#if CATENAE_FFT_Q15 == CATENAE_FFT_OWN
#define CATENAE_FFT_DEFINE_Q15(n) template struct fft_tables<q15, n>;
        CATENAE_FFT_LENGTHS(CATENAE_FFT_DEFINE_Q15)
#undef CATENAE_FFT_DEFINE_Q15
        template void fft_plan<q15>::run_forward(complex<std::int16_t>*, complex<std::int32_t>*) const noexcept;
#elif CATENAE_FFT_Q15 != CATENAE_FFT_NONE
        template void fft_plan<q15>::run_forward(complex<std::int16_t>*, complex<std::int16_t>*) const noexcept;
#endif
#if CATENAE_FFT_Q15 != CATENAE_FFT_NONE
        template expected<fft_plan<q15>, status> fft_plan<q15>::make(std::size_t, span<std::int16_t>) noexcept;
#endif
#if CATENAE_FFT_Q31 == CATENAE_FFT_OWN
#define CATENAE_FFT_DEFINE_Q31(n) template struct fft_tables<q31, n>;
        CATENAE_FFT_LENGTHS(CATENAE_FFT_DEFINE_Q31)
#undef CATENAE_FFT_DEFINE_Q31
        template void fft_plan<q31>::run_forward(complex<std::int32_t>*) const noexcept;
        template int  fft_plan<q31>::run_inverse(complex<std::int32_t>*) const noexcept;
#elif CATENAE_FFT_Q31 != CATENAE_FFT_NONE
        template void fft_plan<q31>::run_forward(complex<std::int32_t>*, complex<std::int32_t>*) const noexcept;
        template int  fft_plan<q31>::run_inverse(complex<std::int32_t>*, complex<std::int32_t>*) const noexcept;
#endif
#if CATENAE_FFT_Q31 != CATENAE_FFT_NONE
        template expected<fft_plan<q31>, status> fft_plan<q31>::make(std::size_t, span<std::int32_t>) noexcept;
#endif

    } // namespace CATENAE_ABI
} // namespace catenae
