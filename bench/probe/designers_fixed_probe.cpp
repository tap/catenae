/// @file designers_fixed_probe.cpp
/// @brief What the fixed-point designers' from_spec() costs in stack (PLAN.md 3.3: on each design's
/// card): one cookbook section, the order-16 Butterworth and the K-weighting in q31, their
/// L-infinity scaling and Q2.30 rounding included, the EBU PPM's Q0.31 numbers, the dynamics'
/// three designs in q31, and a stereo leveler's.
//
// Copyright 2026 Timothy Place
//
// Each call is one from_spec() through the compiled designers (src/biquad_design.cpp), the peak
// search and the header tail search (catenae/detail/recursive_tail.h), its matrices on the
// stack: its static worst path and its painted high-water are each a figure of this probe set
// (scripts/ceilings.py). Painted over 32 KiB, as the designers probe is. This image links the
// designers' software double and libm; the recursive_fixed probe is the one the link-stage gate
// reads.

#include <cstddef>

#include "call_marker.h"
#include "catenae/agc_design.h"
#include "catenae/biquad_design.h"
#include "catenae/dynamics_design.h"
#include "catenae/loudness_design.h"
#include "catenae/ppm_design.h"
#include "leveling_tables.h"

#if CATENAE_PROBE_STACK
#include <cstdio>

#define CATENAE_PROBE_PAINT_BYTES 32768
#include "stack_meter.h"
#endif

namespace catenae_probe {

    CATENAE_PROBE_NOINLINE bool probe_cookbook_q31() noexcept;
    CATENAE_PROBE_NOINLINE bool probe_butterworth_16_q31() noexcept;
    CATENAE_PROBE_NOINLINE bool probe_k_weighting_q31() noexcept;
    CATENAE_PROBE_NOINLINE bool probe_ppm_q31() noexcept;
    CATENAE_PROBE_NOINLINE bool probe_compressor_q31() noexcept;
    CATENAE_PROBE_NOINLINE bool probe_limiter_q31() noexcept;
    CATENAE_PROBE_NOINLINE bool probe_expander_q31() noexcept;
    CATENAE_PROBE_NOINLINE bool probe_agc_q31() noexcept;

    CATENAE_PROBE_NOINLINE bool probe_cookbook_q31() noexcept {
        return catenae::biquad_design<catenae::q31>::from_spec(
                   {catenae::biquad_response::high_shelf, 0.05, 0.7071, 6.0})
            .has_value();
    }

    CATENAE_PROBE_NOINLINE bool probe_butterworth_16_q31() noexcept {
        return catenae::butterworth_design<catenae::q31, 16>::from_spec(catenae::butterworth_spec{0.1}).has_value();
    }

    CATENAE_PROBE_NOINLINE bool probe_k_weighting_q31() noexcept {
        return catenae::k_weighting_design<catenae::q31>::from_spec(catenae::loudness_spec{48000.0}).has_value();
    }

    CATENAE_PROBE_NOINLINE bool probe_ppm_q31() noexcept {
        return catenae::ppm_design<catenae::q31>::from_spec(catenae::ebu_ppm(48000.0)).has_value();
    }

    CATENAE_PROBE_NOINLINE bool probe_compressor_q31() noexcept {
        return catenae::compressor_design<catenae::q31>::from_spec({-18.0, 4.0, 6.0, 240.0, 4800.0, 6.0}).has_value();
    }

    CATENAE_PROBE_NOINLINE bool probe_limiter_q31() noexcept {
        return catenae::limiter_design<catenae::q31>::from_spec({-1.0, 2400.0}).has_value();
    }

    CATENAE_PROBE_NOINLINE bool probe_expander_q31() noexcept {
        return catenae::expander_design<catenae::q31>::from_spec({-50.0, 4.0, 6.0, 40.0, 48.0, 2400, 4800.0})
            .has_value();
    }

    CATENAE_PROBE_NOINLINE bool probe_agc_q31() noexcept {
        return catenae::agc_design<catenae::q31, 2>::from_spec(example::programme_spec).has_value();
    }

} // namespace catenae_probe


int main() {
#if CATENAE_PROBE_STACK
    bool              made = true;
    const std::size_t cookbook =
        catenae_probe::high_water([&made] { made = catenae_probe::probe_cookbook_q31() && made; });
    const std::size_t b16 =
        catenae_probe::high_water([&made] { made = catenae_probe::probe_butterworth_16_q31() && made; });
    const std::size_t kw =
        catenae_probe::high_water([&made] { made = catenae_probe::probe_k_weighting_q31() && made; });
    const std::size_t ppm = catenae_probe::high_water([&made] { made = catenae_probe::probe_ppm_q31() && made; });
    const std::size_t comp =
        catenae_probe::high_water([&made] { made = catenae_probe::probe_compressor_q31() && made; });
    const std::size_t lim  = catenae_probe::high_water([&made] { made = catenae_probe::probe_limiter_q31() && made; });
    const std::size_t expd = catenae_probe::high_water([&made] { made = catenae_probe::probe_expander_q31() && made; });
    const std::size_t agc  = catenae_probe::high_water([&made] { made = catenae_probe::probe_agc_q31() && made; });
    std::printf("CATENAE_STACK cookbook_q31 %lu\n", static_cast<unsigned long>(cookbook));
    std::printf("CATENAE_STACK butterworth_16_q31 %lu\n", static_cast<unsigned long>(b16));
    std::printf("CATENAE_STACK k_weighting_q31 %lu\n", static_cast<unsigned long>(kw));
    std::printf("CATENAE_STACK ppm_q31 %lu\n", static_cast<unsigned long>(ppm));
    std::printf("CATENAE_STACK compressor_q31 %lu\n", static_cast<unsigned long>(comp));
    std::printf("CATENAE_STACK limiter_q31 %lu\n", static_cast<unsigned long>(lim));
    std::printf("CATENAE_STACK expander_q31 %lu\n", static_cast<unsigned long>(expd));
    std::printf("CATENAE_STACK agc_q31 %lu\n", static_cast<unsigned long>(agc));
    const bool ok = made && b16 < catenae_probe::paint_bytes;
    std::printf("CATENAE_PROBE_DONE ok=%d\n", ok ? 1 : 0);
    return ok ? 0 : 1;
#else
    const bool made = catenae_probe::probe_cookbook_q31() && catenae_probe::probe_butterworth_16_q31()
                      && catenae_probe::probe_k_weighting_q31() && catenae_probe::probe_ppm_q31()
                      && catenae_probe::probe_compressor_q31() && catenae_probe::probe_limiter_q31()
                      && catenae_probe::probe_expander_q31() && catenae_probe::probe_agc_q31();
    return made ? 0 : 1;
#endif
}
