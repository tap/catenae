/// @file fft_mixed.cpp
/// @brief The floating FFT at the lengths with a factor 3 or 5: their constant tables, their
/// plans' transforms and their tables made at run time.
//
// Copyright 2026 Timothy Place
//
// The mixed engine (src/fft_mixed.h) is compiled here, apart from src/fft.cpp: beside the
// power-of-two kernel, its code spent the unit's growth budget for inlining (GCC's --param
// inline-unit-growth), the kernel's butterflies were no longer inlined, and the power-of-two
// transform on the Cortex-M55 took a third more instructions (Bench run 47961073548). Its
// tables are written as the fixed-point tables are: each length's angles an inline constexpr
// array computed once for float and double, each table an inline constexpr variable built
// from them, and the member a copy, so each is evaluated while this file compiles or the
// compile fails.

#include <cstddef>

#include "fft_plan.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    CATENAE_BEGIN_FFT_NAMESPACE

    void fill_mixed_tables(float* t, std::size_t n) noexcept {
        mixed<float>::fill_tables(t, n);
    }

    void fill_mixed_tables(double* t, std::size_t n) noexcept {
        mixed<double>::fill_tables(t, n);
    }

    CATENAE_END_FFT_NAMESPACE

} // namespace detail


CATENAE_BEGIN_FFT_NAMESPACE

#if CATENAE_FFT_F32 == CATENAE_FFT_OWN
#define CATENAE_FFT_DEFINE_F32(n) template struct fft_tables<float, n>;
CATENAE_FFT_MIXED_LENGTHS(CATENAE_FFT_DEFINE_F32)
#undef CATENAE_FFT_DEFINE_F32
template void fft_plan<float>::run_forward_mixed(complex<float>*) const noexcept;
template int  fft_plan<float>::run_inverse_mixed(complex<float>*) const noexcept;
#endif
#if CATENAE_FFT_F64 == CATENAE_FFT_OWN
#define CATENAE_FFT_DEFINE_F64(n) template struct fft_tables<double, n>;
CATENAE_FFT_MIXED_LENGTHS(CATENAE_FFT_DEFINE_F64)
#undef CATENAE_FFT_DEFINE_F64
template void fft_plan<double>::run_forward_mixed(complex<double>*) const noexcept;
template int  fft_plan<double>::run_inverse_mixed(complex<double>*) const noexcept;
#endif

CATENAE_END_FFT_NAMESPACE


CATENAE_END_NAMESPACE
