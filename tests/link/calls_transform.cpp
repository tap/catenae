/// @file calls_transform.cpp
/// @brief A link-test probe that calls one of the compiled core's transforms
/// (tests/link/CMakeLists.txt).
// Copyright 2026 Timothy Place and the catenae contributors
// Verifies CAT-ABI-002.
#include <array>
#include <cstddef>

#include "catenae/fft.h"
#include "catenae/sample_format.h"

namespace {

    constexpr std::size_t k_n    = 64;
    constexpr auto        k_plan = catenae::fft_plan<float>::of<k_n>();
    using scratch_type           = catenae::fft_plan<float>::scratch_type;

    std::array<catenae::complex<float>, k_n / 2 + 1>                s_frame{};
    std::array<scratch_type, catenae::fft_scratch_size<float>(k_n)> s_scratch{};

} // namespace

int main() {
    k_plan.forward(s_frame, s_scratch);
    return 0;
}
