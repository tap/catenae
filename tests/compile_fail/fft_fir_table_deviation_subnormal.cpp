// Copyright 2026 Timothy Place
//
// A constant FFT FIR design of any phase whose table states a subnormal deviation below 0, float's
// smallest: a constant expression reads it as it is, whatever a thread would, so from_table's check
// fails while the constant is evaluated, and check_failed is not constexpr. The control states the
// same value above 0, which is a deviation.
// @relation(CAT-FFT-FIR-DESIGN-005, scope=line)
// Expect: check_failed

#include <array>
#include <limits>

#include "catenae/fft_fir_design.h"
#include "catenae/sample_format.h"

namespace cf {

    using design = catenae::fft_fir_any_design<float, 3, 2>;
#ifdef CATENAE_CF_CONTROL
    constexpr catenae::stage_latency k_latency = {-0.25f, std::numeric_limits<float>::denorm_min()};
#else
    constexpr catenae::stage_latency k_latency = {-0.25f, -std::numeric_limits<float>::denorm_min()};
#endif
    constexpr std::array<catenae::complex<float>, 3> k_bins   = {{{0.5f, 0.0f}, {0.25f, -0.25f}, {0.0f, 0.0f}}};
    constexpr design                                 k_design = design::from_table(k_bins, k_latency);

} // namespace cf


static_assert(cf::k_design.latency().deviation > 0.0f, "the deviation stated");
