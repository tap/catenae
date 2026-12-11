/// @file fft.cpp
/// @brief The floating FFT: the constant tables of every length and the float and double plans.
//
// Copyright 2026 Timothy Place
//
// Each table is computed by the engine's own constexpr statements (src/fft_srdif.h, through
// src/fft_plan.h, which holds the plans' members for every format) while this file compiles,
// and is constant-initialized: in .rodata, one section per length and format, so an image keeps
// only the lengths it uses. The build raises the compiler's constant-evaluation limits for the
// core (cmake/catenae_flags.cmake, the wscript): the longest table is 65536 / 8 angles. The
// lengths with a factor 3 or 5 are src/fft_mixed.cpp's.

#include "catenae/fft.h"

#include <cstddef>

#include "fft_plan.h"

CATENAE_BEGIN_NAMESPACE


CATENAE_BEGIN_FFT_NAMESPACE

#if CATENAE_FFT_F32 == CATENAE_FFT_OWN
#define CATENAE_FFT_DEFINE_F32(n) template struct fft_tables<float, n>;
CATENAE_FFT_LENGTHS(CATENAE_FFT_DEFINE_F32)
#undef CATENAE_FFT_DEFINE_F32
template void fft_plan<float>::run_forward(complex<float>*) const noexcept;
template int  fft_plan<float>::run_inverse(complex<float>*) const noexcept;
#elif CATENAE_FFT_F32 != CATENAE_FFT_NONE
template void fft_plan<float>::run_forward(complex<float>*, complex<float>*) const noexcept;
template int  fft_plan<float>::run_inverse(complex<float>*, complex<float>*) const noexcept;
#endif
#if CATENAE_FFT_F32 != CATENAE_FFT_NONE
template expected<fft_plan<float>, status> fft_plan<float>::from_spec(const fft_spec&, span<float>) noexcept;
#endif
#if CATENAE_FFT_F64 == CATENAE_FFT_OWN
#define CATENAE_FFT_DEFINE_F64(n) template struct fft_tables<double, n>;
CATENAE_FFT_LENGTHS(CATENAE_FFT_DEFINE_F64)
#undef CATENAE_FFT_DEFINE_F64
template void fft_plan<double>::run_forward(complex<double>*) const noexcept;
template int  fft_plan<double>::run_inverse(complex<double>*) const noexcept;
#elif CATENAE_FFT_F64 != CATENAE_FFT_NONE
template void fft_plan<double>::run_forward(complex<double>*, complex<double>*) const noexcept;
template int  fft_plan<double>::run_inverse(complex<double>*, complex<double>*) const noexcept;
#endif
#if CATENAE_FFT_F64 != CATENAE_FFT_NONE
template expected<fft_plan<double>, status> fft_plan<double>::from_spec(const fft_spec&, span<double>) noexcept;
#endif

CATENAE_END_FFT_NAMESPACE


CATENAE_END_NAMESPACE
