/// @file fft_fixed_probe.cpp
/// @brief The fixed-point FFT's size and stack probe, and its image for the link-stage gate.
//
// Copyright 2026 Timothy Place
//
// Transforms of 512 from the constant tables in q15 and q31, and a q31 plan made at run time
// into static storage (bench/CMakeLists.txt builds it twice; scripts/ceilings.py measures both).
// The calls:
//
//   forward_q31  fft_plan<q31>::of<512>().forward over a static frame: fixed scaling
//   inverse_q31  the same plan's block-floating inverse
//   forward_q15  fft_plan<q15>::of<512>().forward over a static frame and a static scratch
//   make_q31     fft_plan<q31>::from_spec(fft_spec{512}, workspace): the tables built at run time
//
// The image is the fixed-point FFT's for the link-stage gate (D36): integer arithmetic and
// tables only, so no software-double or libm routine may link
// (link_gate.FftFixedImageHasNoSoftwareDouble).

#include <array>
#include <cstddef>
#include <cstdint>

#include "call_marker.h"
#include "catenae/compiler.h"
#include "catenae/fft.h"
#include "catenae/sample_format.h"
#include "catenae/span.h"

#if CATENAE_PROBE_STACK
#include <cstdio>

#include "stack_meter.h"
#endif

namespace catenae_probe {

    constexpr std::size_t fft_n = 512;

    CATENAE_PROBE_NOINLINE void probe_forward_q31() noexcept;
    CATENAE_PROBE_NOINLINE void probe_inverse_q31() noexcept;
    CATENAE_PROBE_NOINLINE void probe_forward_q15() noexcept;
    CATENAE_PROBE_NOINLINE void probe_make_q31() noexcept;

    namespace {

        CATENAE_CONSTINIT catenae::complex<std::int32_t> s_frame31[fft_n / 2u + 1u]{};
        CATENAE_CONSTINIT catenae::complex<std::int16_t> s_frame15[fft_n / 2u + 1u]{};
        CATENAE_CONSTINIT std::array<catenae::complex<std::int32_t>, fft_n / 2u> s_scratch{};
        CATENAE_CONSTINIT std::int32_t s_workspace[catenae::fft_workspace_size<catenae::q31>(fft_n)]{};
        volatile int                   g_sink = 0;

    } // namespace

    CATENAE_PROBE_NOINLINE void probe_forward_q31() noexcept {
        catenae::fft_plan<catenae::q31>::of<fft_n>().forward(s_frame31);
    }

    CATENAE_PROBE_NOINLINE void probe_inverse_q31() noexcept {
        g_sink = catenae::fft_plan<catenae::q31>::of<fft_n>().inverse(s_frame31);
    }

    CATENAE_PROBE_NOINLINE void probe_forward_q15() noexcept {
        catenae::fft_plan<catenae::q15>::of<fft_n>().forward(
            catenae::span<catenae::complex<std::int16_t>, fft_n / 2u + 1u>(s_frame15),
            catenae::span<catenae::complex<std::int32_t>, fft_n / 2u>(s_scratch));
    }

    CATENAE_PROBE_NOINLINE void probe_make_q31() noexcept {
        const auto made = catenae::fft_plan<catenae::q31>::from_spec(catenae::fft_spec{fft_n},
                                                                     catenae::span<std::int32_t>(s_workspace));
        g_sink          = made.has_value() ? static_cast<int>(made->size()) : 0;
    }

} // namespace catenae_probe


int main() {
    for (std::size_t i = 0; i < catenae_probe::fft_n / 2u; ++i) {
        catenae_probe::s_frame31[i] = {536870912, -268435456};
        catenae_probe::s_frame15[i] = {8192, -4096};
    }
#if CATENAE_PROBE_STACK
    const std::size_t forward_q31 = catenae_probe::high_water([] { catenae_probe::probe_forward_q31(); });
    const std::size_t inverse_q31 = catenae_probe::high_water([] { catenae_probe::probe_inverse_q31(); });
    const std::size_t forward_q15 = catenae_probe::high_water([] { catenae_probe::probe_forward_q15(); });
    const std::size_t make_q31    = catenae_probe::high_water([] { catenae_probe::probe_make_q31(); });
    std::printf("CATENAE_STACK forward_q31 %lu\n", static_cast<unsigned long>(forward_q31));
    std::printf("CATENAE_STACK inverse_q31 %lu\n", static_cast<unsigned long>(inverse_q31));
    std::printf("CATENAE_STACK forward_q15 %lu\n", static_cast<unsigned long>(forward_q15));
    std::printf("CATENAE_STACK make_q31 %lu\n", static_cast<unsigned long>(make_q31));
    const bool ok = forward_q31 < catenae_probe::paint_bytes && inverse_q31 < catenae_probe::paint_bytes
                    && forward_q15 < catenae_probe::paint_bytes && make_q31 < catenae_probe::paint_bytes;
    std::printf("CATENAE_PROBE_DONE ok=%d\n", ok ? 1 : 0);
#else
    catenae_probe::probe_forward_q31();
    catenae_probe::probe_inverse_q31();
    catenae_probe::probe_forward_q15();
    catenae_probe::probe_make_q31();
#endif
    return 0;
}
