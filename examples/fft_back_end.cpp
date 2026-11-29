/// @file fft_back_end.cpp
/// @brief One transform, written once, on whichever engine the build chose for float: the own
/// engine, CMSIS-DSP or vDSP (guide: FFT back ends).
// Copyright 2026 Timothy Place and the catenae contributors
#include <array>
#include <cinttypes>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "catenae/compiler.h"
#include "catenae/config.h"
#include "catenae/fft.h"
#include "catenae/sample_format.h"

namespace {

    constexpr std::size_t k_n = 512;

    // ANCHOR: transform
    // A plan of 512 points, a constant on every engine. The scratch is the engine's, its size a
    // constant of the build: none on the own engine, the transform's buffers on a back end.
    constexpr auto k_plan = catenae::fft_plan<float>::of<k_n>();
    using scratch_type    = catenae::fft_plan<float>::scratch_type;

    CATENAE_CONSTINIT std::array<catenae::complex<float>, k_n / 2 + 1> s_frame{};
    CATENAE_CONSTINIT std::array<scratch_type, catenae::fft_scratch_size<float>(k_n)> s_scratch{};

    void analyse() noexcept {
        k_plan.forward(s_frame, s_scratch); // the same call on every engine
    }
    // ANCHOR_END: transform

    // ANCHOR: engine
    // The build's choice, from catenae/config.h: CMake's -DCATENAE_FFT_F32=own, cmsis or vdsp.
    constexpr const char* k_engine = CATENAE_FFT_F32 == CATENAE_FFT_CMSIS  ? "CMSIS-DSP"
                                     : CATENAE_FFT_F32 == CATENAE_FFT_VDSP ? "vDSP"
                                                                           : "the own engine";
    // ANCHOR_END: engine

    constexpr double k_two_pi = 6.283185307179586;

} // namespace

int main() {
    // A tone at bin 37 of half full scale, beside a quieter one at bin 101.
    std::array<double, k_n> x{};
    for (std::size_t n = 0; n < k_n; ++n) {
        const double t = static_cast<double>(n) / static_cast<double>(k_n);
        x[n]           = 0.5 * std::cos(k_two_pi * 37.0 * t) + 0.01 * std::sin(k_two_pi * 101.0 * t);
    }
    for (std::size_t n = 0; n < k_n / 2; ++n) {
        s_frame[n] = {static_cast<float>(x[2 * n]), static_cast<float>(x[2 * n + 1])};
    }
    analyse();

    // The same spectrum in double, directly from the definition (a table of the N roots).
    std::array<double, k_n> c{};
    std::array<double, k_n> s{};
    for (std::size_t n = 0; n < k_n; ++n) {
        c[n] = std::cos(k_two_pi * static_cast<double>(n) / static_cast<double>(k_n));
        s[n] = std::sin(k_two_pi * static_cast<double>(n) / static_cast<double>(k_n));
    }
    double worst = 0.0;
    double peak  = 0.0;
    for (std::size_t k = 0; k <= k_n / 2; ++k) {
        double re = 0.0;
        double im = 0.0;
        for (std::size_t n = 0; n < k_n; ++n) {
            re += x[n] * c[(k * n) % k_n];
            im -= x[n] * s[(k * n) % k_n];
        }
        const double dr = static_cast<double>(s_frame[k].re) - re;
        const double di = static_cast<double>(s_frame[k].im) - im;
        worst           = std::fmax(worst, std::sqrt(dr * dr + di * di));
        peak            = std::fmax(peak, std::sqrt(re * re + im * im));
    }
    const double at_37 = std::hypot(static_cast<double>(s_frame[37].re), static_cast<double>(s_frame[37].im));
    std::printf("float FFT: %s, scratch of %" PRIu32 " entries\n", k_engine,
                static_cast<std::uint32_t>(catenae::fft_scratch_size<float>(k_n)));
    std::printf("512 points, a tone at bin 37: |X| %.1f there; at most %.1e of the peak from the double DFT\n", at_37,
                worst / peak);

    // Within the parity battery's widest float tolerance, vDSP's 5e-6 of the peak.
    const bool ok = std::fabs(at_37 - 128.0) < 1e-3 && worst / peak < 5e-6;
    std::printf("CATENAE_EXAMPLE_DONE ok=%d\n", ok ? 1 : 0);
    return ok ? 0 : 1;
}
