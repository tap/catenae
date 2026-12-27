// Copyright 2026 Timothy Place

/// @file design_workload.cpp
/// @brief What making a crossover's design costs, one scenario a binary (../README.md).
///
/// Throwaway (docs/sketches/multiband). 32 designs in `float`, their crossovers evenly in the
/// logarithm from 100 Hz to 8 kHz at 48 kHz and a sixteenth of a semitone higher each time, as a knob's
/// are:
///
///   SKETCH_D_BANDS    how many bands (4)
///   SKETCH_D_ORDER    each split's order (4)
///   SKETCH_D_FORM     0 `from_spec()`, whole; 1 the numbers it reports alone, the latency, the two
///                     tails and the residue; 2 `from_table()` of the same `g` and numbers made once,
///                     what a caller that keeps a range's worst numbers pays; 3 the latency alone;
///                     4 `catenae::svf_design<float, 1>::from_spec()`, a low-pass, for scale
///
/// The specs are made before the counted region, which is bracketed, so a board counts it alone as the
/// host does and not the whole run. crossover/design_cost.py prints the counts a design.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/svf_design.h"
#include "sketch/crossover.h"

#ifndef SKETCH_D_BANDS
#define SKETCH_D_BANDS 4
#endif
#ifndef SKETCH_D_ORDER
#define SKETCH_D_ORDER 4
#endif
#ifndef SKETCH_D_FORM
#define SKETCH_D_FORM 0
#endif

#if SKETCH_D_FORM == 3
#include "crossover_design.cpp"

namespace sketch {
    namespace detail {
        /// `numbers_for`'s first part, as it is written there.
        CATENAE_PROBE_NOINLINE float latency_alone(const float* g, std::size_t splits, std::size_t order) noexcept {
            const float nominal = sum_delay(g, splits, 0.0F, false, order);
            float       worst   = magnitude(sum_delay(g, splits, 0.0F, true, order) - nominal);
            for (std::size_t s = 0; s < splits; ++s) {
                float scale = 0.25F;
                for (int j = -8; j <= 8; ++j) {
                    worst = larger(worst, magnitude(sum_delay(g, splits, g[s] * scale, false, order) - nominal));
                    scale *= 1.189207115002721F;
                }
            }
            return nominal + worst;
        }
    } // namespace detail
} // namespace sketch
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr std::size_t   k_designs   = 32;
    constexpr std::size_t   k_bands     = SKETCH_D_BANDS;
    constexpr std::size_t   k_order     = SKETCH_D_ORDER;
    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;

    using design = sketch::crossover_design<float, k_bands, k_order>;
    using spec   = sketch::crossover_spec<float, k_bands>;

    std::array<spec, k_designs>                     s_specs{};
    std::array<typename design::gs_type, k_designs> s_gs{};
    std::array<catenae::svf_numbers, k_designs>     s_numbers{};
    std::array<catenae::svf_spec<float>, k_designs> s_svf{};

    std::uint64_t mixed(std::uint64_t hash, float value) noexcept {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &value, sizeof(float));
        hash ^= bits;
        return hash * k_fnv_prime;
    }

    bool prepare() {
        // 2^(1 / 192), a sixteenth of a semitone; the crossovers by ratios of the default spec's.
        bool  ok = true;
        float up = 1.0F;
        for (std::size_t i = 0; i < k_designs; ++i) {
            for (std::size_t s = 0; s + 1 < k_bands; ++s) {
                const float hertz = 100.0F
                                    * sketch::detail::band_power(
                                        sketch::detail::band_nth_root(80.0F, k_bands > 2 ? k_bands - 2 : 1), s);
                s_specs[i].frequency[s] = (k_bands > 2 ? hertz : 1000.0F) * up / 48000.0F;
            }
            const auto made = design::from_spec(s_specs[i]);
            ok              = ok && made.has_value();
            if (made) {
                s_gs[i]      = made->g();
                s_numbers[i] = {static_cast<float>(made->latency().nominal),
                                static_cast<float>(made->latency().deviation), made->tail_frames(),
                                made->practical_tail_frames(), made->flush_residue()};
            }
            s_svf[i].frequency = 1000.0F * up / 48000.0F;
            up *= 1.0036167F;
        }
        return ok;
    }

} // namespace


extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::uint64_t hash = k_fnv_basis;
    for (std::size_t i = 0; i < k_designs; ++i) {
#if SKETCH_D_FORM == 0
        const auto made = design::from_spec(s_specs[i]);
        hash            = mixed(hash, made ? made->flush_residue() + made->g()[0] : 0.0F);
#elif SKETCH_D_FORM == 1
        std::array<sketch::detail::section_numbers<float>, sketch::crossover_path_sections(k_bands, k_order)> path{};
        const catenae::svf_numbers got = sketch::detail::crossover_numbers(
            s_gs[i].data(), k_bands - 1, k_order, sketch::crossover_pairs_real_poles, path.data());
        hash = mixed(hash, got.nominal_latency);
#elif SKETCH_D_FORM == 2
        hash = mixed(hash, design::from_table(s_gs[i], s_numbers[0]).words()[k_bands - 2][0]);
#elif SKETCH_D_FORM == 3
        hash = mixed(hash, sketch::detail::latency_alone(s_gs[i].data(), k_bands - 1, k_order));
#else
        const auto made = catenae::svf_design<float, 1>::from_spec(s_svf[i]);
        hash            = mixed(hash, made ? made->flush_residue() : 0.0F);
#endif
    }
    return hash;
}


int main() {
    const bool ok = prepare();
    catenae_call_begin();
    const std::uint64_t hash = ok ? catenae_host_counted() : 0;
    catenae_call_end();
    const auto high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=%d checksum=%08" PRIx32 "%08" PRIx32 " brackets=1\n", ok ? 1 : 0, high, low);
    return 0;
}
