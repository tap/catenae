/// @file fft_set_probe.cpp
/// @brief The size and stack probe of the FFT at a length with a factor 3 or 5.
//
// Copyright 2026 Timothy Place
//
// A float transform of 960 = 2^6 x 15, 20 ms at 48 kHz, from the constant tables, both ways
// (bench/CMakeLists.txt builds it twice; scripts/ceilings.py measures both). The calls:
//
//   forward  fft_plan<float>::of<960>().forward over a static frame
//   inverse  the same plan's inverse
//
// A constant plan has its length in its type and calls that length's transform alone: this image
// holds the radix-3 and radix-5 pass, the transpose and the split-radix kernel and post-pass they
// run on, and not the power of two's transform (CAT-FFT-012). Float arithmetic and integer tables
// only, as the fft probe's.

#include <cstddef>

#include "call_marker.h"
#include "catenae/compiler.h"
#include "catenae/fft.h"

#if CATENAE_PROBE_STACK
#include <cstdio>

#include "stack_meter.h"
#endif

namespace catenae_probe {

    constexpr std::size_t fft_n = 960;

    CATENAE_PROBE_NOINLINE void probe_forward() noexcept;
    CATENAE_PROBE_NOINLINE void probe_inverse() noexcept;

    namespace {

        CATENAE_CONSTINIT catenae::complex<float> s_frame[fft_n / 2u + 1u]{};
        volatile int                              g_sink = 0;

    } // namespace

    CATENAE_PROBE_NOINLINE void probe_forward() noexcept {
        catenae::fft_plan<float>::of<fft_n>().forward(s_frame);
    }

    CATENAE_PROBE_NOINLINE void probe_inverse() noexcept {
        g_sink = catenae::fft_plan<float>::of<fft_n>().inverse(s_frame);
    }

} // namespace catenae_probe


int main() {
    for (std::size_t i = 0; i < catenae_probe::fft_n / 2u; ++i) {
        catenae_probe::s_frame[i] = {0.25f, -0.125f};
    }
#if CATENAE_PROBE_STACK
    const std::size_t forward = catenae_probe::high_water([] { catenae_probe::probe_forward(); });
    const std::size_t inverse = catenae_probe::high_water([] { catenae_probe::probe_inverse(); });
    std::printf("CATENAE_STACK forward %lu\n", static_cast<unsigned long>(forward));
    std::printf("CATENAE_STACK inverse %lu\n", static_cast<unsigned long>(inverse));
    const bool ok = forward < catenae_probe::paint_bytes && inverse < catenae_probe::paint_bytes;
    std::printf("CATENAE_PROBE_DONE ok=%d\n", ok ? 1 : 0);
#else
    catenae_probe::probe_forward();
    catenae_probe::probe_inverse();
#endif
    return 0;
}
