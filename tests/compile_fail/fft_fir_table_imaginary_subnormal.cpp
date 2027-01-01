// Copyright 2026 Timothy Place
//
// A constant FFT FIR design from a spectrum whose Nyquist bin has a subnormal imaginary part,
// float's smallest: the part is read by its bits, in a constant as on any thread, so it is not zero,
// from_table's check fails while the constant is evaluated, and check_failed is not constexpr. The
// control's is -0, which is zero.
// @relation(CAT-FFT-FIR-DESIGN-005, scope=line)
// Expect: check_failed

#include <array>
#include <limits>

#include "catenae/fft_fir_design.h"
#include "catenae/sample_format.h"

namespace cf {

    using design = catenae::fft_fir_design<float, 3, 2>;
#ifdef CATENAE_CF_CONTROL
    constexpr float k_imaginary = -0.0f;
#else
    constexpr float k_imaginary = std::numeric_limits<float>::denorm_min();
#endif
    constexpr std::array<catenae::complex<float>, 3> k_bins   = {{{0.5f, 0.0f}, {0.25f, -0.25f}, {0.0f, k_imaginary}}};
    constexpr design                                 k_design = design::from_table(k_bins);

} // namespace cf


static_assert(cf::k_design.table()[1].re > 0.0f, "a real filter's spectrum");
