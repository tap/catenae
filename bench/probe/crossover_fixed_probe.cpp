/// @file crossover_fixed_probe.cpp
/// @brief The link-stage gate's probe image for the crossover in fixed point (D36, PLAN.md 7.3): a
/// static one of three bands of order 4 from the example's table with the band sum behind it, and a
/// moving one whose design is made on the target and ramped to, stereo, in Q4.27.
//
// Copyright 2026 Timothy Place
//
// The gate (scripts/link_gate.py) refuses an image that links a software-double or double-libm
// routine. In Q4.27 the crossover runs in integers, a ramping frame's quotients among them, and its
// designer works in float and derives a1 and a2 from each g's word in integers, so a design made at
// run time, set between calls and ramped to links no operation in double. Four calls, those of the
// float crossover's probe (crossover_probe.cpp): `reset` of both chains; `process`, the static one,
// whose configuration and words are constants in ROM; `make`, the designer from a rate read at run
// time; and `process_moving`, the ramp to what it made.

#include <array>
#include <cstddef>
#include <cstdint>

#include "call_marker.h"
#include "catenae/band_sum.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/crossover.h"
#include "catenae/sample_format.h"
#include "three_bands_tables.h"

#if CATENAE_PROBE_STACK
#include <cstdio>

#include "stack_meter.h"
#endif

namespace catenae_probe {

    using fixed  = catenae::crossover<catenae::q4_27, 2, 3, 4, catenae::redesign::steps>;
    using moving = catenae::crossover<catenae::q4_27, 2, 3, 4, catenae::redesign::ramps>;

    /// A callback's buffer, a fixed extent: 64 stereo frames.
    using buffer = std::array<std::int32_t, 64 * 2>;

    /// The moving one's three bands: 64 frames of six channels.
    using bands_buffer = std::array<std::int32_t, 64 * 2 * 3>;

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept;
    CATENAE_PROBE_NOINLINE void probe_process(const buffer& in, buffer& out) noexcept;
    CATENAE_PROBE_NOINLINE bool probe_make(float rate) noexcept;
    CATENAE_PROBE_NOINLINE void probe_process_moving(const buffer& in, bands_buffer& out) noexcept;

    namespace {

        constexpr std::uint32_t k_ramp = 64;

        constexpr auto k_path = fixed{example::three_bands_design_q4_27} | catenae::band_sum<catenae::q4_27, 2, 3>{};
        CATENAE_CONSTINIT auto s_moving = catenae::chain(moving{example::three_bands_design_q4_27, k_ramp});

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

    /// A design made at run time, by the float designer, and set: the next buffer ramps to it.
    CATENAE_PROBE_NOINLINE bool probe_make(float rate) noexcept {
        const moving::spec_type spec{{200.0f / rate, 3200.0f / rate}};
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
    in.fill(1 << 25); // a quarter of 1.0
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
