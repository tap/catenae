/// @file crossover_probe.cpp
/// @brief The link-stage gate's probe image for the crossover (D36, PLAN.md 7.3): a static one of
/// four bands of order 4 from a table with the band sum behind it, and a moving one whose design is
/// made on the target and ramped to, stereo, in float.
//
// Copyright 2026 Timothy Place
//
// The gate (scripts/link_gate.py) refuses an image of the float profile that links a
// software-double or double-libm routine. The crossover's designer works in the stage's own type,
// its tails and its residue with it, so a design made at run time, set between calls and ramped to
// links no operation in double. Four calls: `reset` of both chains; `process`, the static one, whose
// configuration and words are constants in ROM; `make`, the designer from a rate read at run time;
// and `process_moving`, the ramp to what it made.

#include <array>
#include <cstddef>
#include <cstdint>

#include "call_marker.h"
#include "catenae/band_sum.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/crossover.h"

#if CATENAE_PROBE_STACK
#include <cstdio>

#include "stack_meter.h"
#endif

namespace catenae_probe {

    using fixed  = catenae::crossover<float, 2, 4, 4, catenae::redesign::steps>;
    using moving = catenae::crossover<float, 2, 4, 4, catenae::redesign::ramps>;

    /// A callback's buffer, a fixed extent: 64 stereo frames.
    using buffer = std::array<float, 64 * 2>;

    /// The moving one's four bands: 64 frames of eight channels.
    using bands_buffer = std::array<float, 64 * 2 * 4>;

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept;
    CATENAE_PROBE_NOINLINE void probe_process(const buffer& in, buffer& out) noexcept;
    CATENAE_PROBE_NOINLINE bool probe_make(float rate) noexcept;
    CATENAE_PROBE_NOINLINE void probe_process_moving(const buffer& in, bands_buffer& out) noexcept;

    namespace {

        constexpr std::uint32_t k_ramp = 64;

        /// from_spec()'s words and numbers for 200 Hz, 800 Hz and 3.2 kHz at 48 kHz.
        constexpr fixed::design_type k_filter = fixed::design_type::from_table(
            {0.0130907185f, 0.0524077863f, 0.212556586f}, {141.669922f, 141.276688f, 10311, 1577, 2.22563288e-33f});

        constexpr auto         k_path   = fixed{k_filter} | catenae::band_sum<float, 2, 4>{};
        CATENAE_CONSTINIT auto s_moving = catenae::chain(moving{k_filter, k_ramp});

        CATENAE_CONSTINIT catenae::memory_of<decltype(k_path)> s_memory{};
        CATENAE_CONSTINIT catenae::memory_of<decltype(s_moving)> s_moving_memory{};

    } // namespace


    CATENAE_PROBE_NOINLINE void probe_reset() noexcept {
        k_path.reset(s_memory);
        s_moving.reset(s_moving_memory);
    }

    CATENAE_PROBE_NOINLINE void probe_process(const buffer& in, buffer& out) noexcept {
        k_path.process(s_memory, in, out);
    }

    /// A design made at run time, in float, and set: the next buffer ramps to it.
    CATENAE_PROBE_NOINLINE bool probe_make(float rate) noexcept {
        const moving::spec_type spec{{250.0f / rate, 1000.0f / rate, 4000.0f / rate}};
        const auto              design = moving::design_type::from_spec(spec, k_ramp);
        if (!design) {
            return false;
        }
        catenae::apply_design<moving>(s_moving, *design);
        return true;
    }

    CATENAE_PROBE_NOINLINE void probe_process_moving(const buffer& in, bands_buffer& out) noexcept {
        s_moving.process(s_moving_memory, in, out);
    }

} // namespace catenae_probe


int main() {
    const volatile float        rate = 48000.0f; // read at run time: the design is made there
    catenae_probe::buffer       in{};
    catenae_probe::buffer       out{};
    catenae_probe::bands_buffer bands{};
    in.fill(0.25f);
#if CATENAE_PROBE_STACK
    bool              made    = false;
    const std::size_t reset   = catenae_probe::high_water([] { catenae_probe::probe_reset(); });
    const std::size_t process = catenae_probe::high_water([&in, &out] { catenae_probe::probe_process(in, out); });
    const std::size_t make    = catenae_probe::high_water([&made, &rate] { made = catenae_probe::probe_make(rate); });
    const std::size_t ramp =
        catenae_probe::high_water([&in, &bands] { catenae_probe::probe_process_moving(in, bands); });
    std::printf("CATENAE_STACK reset %lu\n", static_cast<unsigned long>(reset));
    std::printf("CATENAE_STACK process %lu\n", static_cast<unsigned long>(process));
    std::printf("CATENAE_STACK make %lu\n", static_cast<unsigned long>(make));
    std::printf("CATENAE_STACK process_moving %lu\n", static_cast<unsigned long>(ramp));
    const std::size_t state  = sizeof(catenae_probe::moving::state);
    const std::size_t design = sizeof(catenae_probe::moving::design_type);
    std::printf("CATENAE_SIZEOF state %lu\n", static_cast<unsigned long>(state));
    std::printf("CATENAE_SIZEOF design %lu\n", static_cast<unsigned long>(design));
    const bool ok = made && reset < catenae_probe::paint_bytes && process < catenae_probe::paint_bytes
                    && make < catenae_probe::paint_bytes && ramp < catenae_probe::paint_bytes;
    std::printf("CATENAE_PROBE_DONE ok=%d\n", ok ? 1 : 0);
#else
    catenae_probe::probe_reset();
    catenae_probe::probe_process(in, out);
    const bool made = catenae_probe::probe_make(rate);
    catenae_probe::probe_process_moving(in, bands);
    static_cast<void>(made);
#endif
    return 0;
}
