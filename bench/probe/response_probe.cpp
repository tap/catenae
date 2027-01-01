/// @file response_probe.cpp
/// @brief The link-stage gate's probe image for the reading of a design (catenae/response.h, PLAN.md
/// 7.3): one point of each kind of design a float product reads, in float.
//
// Copyright 2026 Timothy Place
//
// The gate (scripts/link_gate.py) refuses an image of the float profile that links a software-double
// or double-libm routine. Every design is a constant in ROM and no designer is linked. Five calls, each
// the response at one frequency and, where the design has one, the group delay: `biquad`, one section
// in float and the same in q31; `svf`, one section in float and one in q31; `controlled`, the example's
// low-pass at a control (examples/lfo_sweep.h); `fir`, 63 taps that do not mirror; and `spectrum`, an
// FFT FIR's 65 bins (catenae/fft_fir_response.h).

#include <array>
#include <cstddef>
#include <cstdint>

#include "call_marker.h"
#include "catenae/compiler.h"
#include "catenae/fft_fir_response.h"
#include "catenae/response.h"
#include "lfo_sweep.h"

#if CATENAE_PROBE_STACK
#include <cstdio>

#include "stack_meter.h"
#endif

namespace catenae_probe {

    /// One point of a curve: where it is, and what was read there, a second design's beside the first's.
    struct point {
        float                                  frequency;
        float                                  control;
        std::array<catenae::complex<float>, 2> response;
        std::array<float, 2>                   delay;
    };

    CATENAE_PROBE_NOINLINE void probe_biquad(point& at) noexcept;
    CATENAE_PROBE_NOINLINE void probe_svf(point& at) noexcept;
    CATENAE_PROBE_NOINLINE void probe_controlled(point& at) noexcept;
    CATENAE_PROBE_NOINLINE void probe_fir(point& at) noexcept;
    CATENAE_PROBE_NOINLINE void probe_spectrum(point& at) noexcept;

    namespace {

        using biquad_f32 = catenae::biquad_design<float, 1>;
        using biquad_q31 = catenae::biquad_design<catenae::q31, 1>;
        using svf_f32    = catenae::svf_design<float, 1>;
        using svf_q31    = catenae::svf_design<catenae::q31, 1>;
        using taps_f32   = catenae::fir_design<float, 63, catenae::fir_phase::any>;
        using bins_f32   = catenae::fft_fir_design<float, 65, 64, catenae::fir_phase::any>;

        /// 2^30 and 2^26, a Q2.30 and a Q5.26 word's one.
        constexpr std::int32_t k_q30 = std::int32_t{1} << 30;
        constexpr std::int32_t k_q26 = std::int32_t{1} << 26;

        constexpr auto k_biquad =
            biquad_f32::from_table({{{0.2f, 0.3f, 0.1f, -0.96f, 0.64f}}}, catenae::biquad_numbers{});
        constexpr auto k_biquad_q31 = biquad_q31::from_table(
            {{{k_q30 / 4, k_q30 / 2, k_q30 / 4, -k_q30 / 2, k_q30 / 4}}}, catenae::biquad_numbers{});
        constexpr auto k_svf = svf_f32::from_table({{{0.1f, 1.4f, 0.0f, 0.0f, 1.0f}}}, catenae::svf_numbers{}, 0);
        constexpr auto k_svf_q31 =
            svf_q31::from_table({{{k_q26 / 8, k_q26, k_q26, -k_q26, 0}}}, catenae::svf_numbers{}, 0);

        /// Taps that fall away, of no symmetry.
        constexpr taps_f32 falling() noexcept {
            std::array<float, 63> taps{};
            float                 tap = 1.0f;
            for (float& t : taps) {
                t   = tap;
                tap = tap * 0.7f;
            }
            return taps_f32::from_table(taps, {0.0f, 31.0f});
        }

        constexpr taps_f32 k_taps = falling();

        /// A table of bins: real at DC and Nyquist, and any others between them.
        constexpr bins_f32::table_type sloping() noexcept {
            bins_f32::table_type out{};
            for (std::size_t k = 0; k < out.size(); ++k) {
                const float at = 1e-4f * static_cast<float>(k);
                out[k]         = {0.01f - at, k == 0 || k + 1 == out.size() ? 0.0f : at};
            }
            return out;
        }

        constexpr bins_f32::table_type k_bins = sloping();
        constexpr bins_f32             k_spectrum =
            bins_f32::from_table(catenae::table_view<catenae::complex<float>, 65>(k_bins), {0.0f, 64.0f});

    } // namespace


    CATENAE_PROBE_NOINLINE void probe_biquad(point& at) noexcept {
        at.response = {catenae::response_at(k_biquad, at.frequency), catenae::response_at(k_biquad_q31, at.frequency)};
        at.delay    = {catenae::group_delay_at(k_biquad, at.frequency),
                       catenae::group_delay_at(k_biquad_q31, at.frequency)};
    }

    CATENAE_PROBE_NOINLINE void probe_svf(point& at) noexcept {
        at.response = {catenae::response_at(k_svf, at.frequency), catenae::response_at(k_svf_q31, at.frequency)};
        at.delay    = {catenae::group_delay_at(k_svf, at.frequency), catenae::group_delay_at(k_svf_q31, at.frequency)};
    }

    CATENAE_PROBE_NOINLINE void probe_controlled(point& at) noexcept {
        const auto c   = catenae::at_control(at.control);
        at.response[0] = catenae::response_at(example::lfo_design, c, at.frequency);
        at.delay[0]    = catenae::group_delay_at(example::lfo_design, c, at.frequency);
    }

    CATENAE_PROBE_NOINLINE void probe_fir(point& at) noexcept {
        at.response[0] = catenae::response_at(k_taps, at.frequency);
        at.delay[0]    = catenae::group_delay_at(k_taps, at.frequency);
    }

    CATENAE_PROBE_NOINLINE void probe_spectrum(point& at) noexcept {
        at.response[0] = catenae::response_at(k_spectrum, at.frequency);
    }

} // namespace catenae_probe


int main() {
    static catenae_probe::point s_at{0.1f, 0.2f, {}, {}};
#if CATENAE_PROBE_STACK
    const std::size_t biquad     = catenae_probe::high_water([] { catenae_probe::probe_biquad(s_at); });
    const std::size_t svf        = catenae_probe::high_water([] { catenae_probe::probe_svf(s_at); });
    const std::size_t controlled = catenae_probe::high_water([] { catenae_probe::probe_controlled(s_at); });
    const std::size_t fir        = catenae_probe::high_water([] { catenae_probe::probe_fir(s_at); });
    const std::size_t spectrum   = catenae_probe::high_water([] { catenae_probe::probe_spectrum(s_at); });
    const std::size_t design     = sizeof(catenae_probe::taps_f32);
    std::printf("CATENAE_STACK biquad %lu\n", static_cast<unsigned long>(biquad));
    std::printf("CATENAE_STACK svf %lu\n", static_cast<unsigned long>(svf));
    std::printf("CATENAE_STACK controlled %lu\n", static_cast<unsigned long>(controlled));
    std::printf("CATENAE_STACK fir %lu\n", static_cast<unsigned long>(fir));
    std::printf("CATENAE_STACK spectrum %lu\n", static_cast<unsigned long>(spectrum));
    std::printf("CATENAE_SIZEOF design %lu\n", static_cast<unsigned long>(design));
    const bool ok = biquad < catenae_probe::paint_bytes && svf < catenae_probe::paint_bytes
                    && controlled < catenae_probe::paint_bytes && fir < catenae_probe::paint_bytes
                    && spectrum < catenae_probe::paint_bytes;
    std::printf("CATENAE_PROBE_DONE ok=%d\n", ok ? 1 : 0);
#else
    catenae_probe::probe_biquad(s_at);
    catenae_probe::probe_svf(s_at);
    catenae_probe::probe_controlled(s_at);
    catenae_probe::probe_fir(s_at);
    catenae_probe::probe_spectrum(s_at);
#endif
    return 0;
}
