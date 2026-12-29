/// @file filter_bank_probe.cpp
/// @brief The link-stage gate's probe image for the filter bank (D36, PLAN.md 7.3): the 31 third-octave
/// bands of the example's table, three sections each, as an analyzer's static bank and as one that
/// ramps, one channel, in float.
//
// Copyright 2026 Timothy Place
//
// The gate (scripts/link_gate.py) refuses an image of the float profile that links a software-double
// or double-libm routine. Both banks' words and numbers are constants in ROM and no designer is linked
// (bench/link_gate/filter_bank_designer.cpp links one). Three calls: `reset` of both chains; `process`,
// the static one; and `process_moving`, the moving one's ramp to a table in RAM, whose words are the
// ROM's but for one band's.

#include <array>
#include <cstddef>
#include <cstdint>

#include "call_marker.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/filter_bank.h"
#include "third_octaves_tables.h"

#if CATENAE_PROBE_STACK
#include <cstdio>

#include "stack_meter.h"
#endif

namespace catenae_probe {

    using fixed  = catenae::filter_bank<float, 1, 31, 3, catenae::redesign::steps>;
    using moving = catenae::filter_bank<float, 1, 31, 3, catenae::redesign::ramps>;

    /// A callback's buffer, a fixed extent: 64 frames of one channel.
    using buffer = std::array<float, 64>;

    /// The banks' bands: 64 frames of 31 channels.
    using bands_buffer = std::array<float, 64 * 31>;

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept;
    CATENAE_PROBE_NOINLINE void probe_process(const buffer& in, bands_buffer& out) noexcept;
    CATENAE_PROBE_NOINLINE void probe_process_moving(const buffer& in, bands_buffer& out) noexcept;

    namespace {

        constexpr auto k_path = catenae::chain(fixed{example::third_octaves_design});

        /// Where the moving bank goes: the example's words, its lowest band's at the next one's, the
        /// ones a mailbox would have brought.
        CATENAE_CONSTINIT moving::filter_type::rows_type s_words = example::third_octaves_sections;
        CATENAE_CONSTINIT auto s_moving = catenae::chain(moving{example::third_octaves_ramped});

        CATENAE_CONSTINIT catenae::memory_of<decltype(k_path)> s_memory{};
        CATENAE_CONSTINIT catenae::memory_of<decltype(s_moving)> s_moving_memory{};

    } // namespace


    CATENAE_PROBE_NOINLINE void probe_reset() noexcept {
        k_path.reset(s_memory);
        s_moving.reset(s_moving_memory);
    }

    CATENAE_PROBE_NOINLINE void probe_process(const buffer& in, bands_buffer& out) noexcept {
        k_path.process(s_memory, in, out);
    }

    /// The new words' design taken from their table, and the ramp to it.
    CATENAE_PROBE_NOINLINE void probe_process_moving(const buffer& in, bands_buffer& out) noexcept {
        s_words[0] = s_words[3];
        s_words[1] = s_words[4];
        s_words[2] = s_words[5];
        catenae::apply_design<moving>(s_moving,
                                      moving::design_type::from_table(s_words, example::third_octaves_numbers, 480));
        s_moving.process(s_moving_memory, in, out);
    }

} // namespace catenae_probe


int main() {
    catenae_probe::buffer              in{};
    static catenae_probe::bands_buffer s_bands{};
    in.fill(0.25f);
#if CATENAE_PROBE_STACK
    const std::size_t reset   = catenae_probe::high_water([] { catenae_probe::probe_reset(); });
    const std::size_t process = catenae_probe::high_water([&in] { catenae_probe::probe_process(in, s_bands); });
    const std::size_t ramp    = catenae_probe::high_water([&in] { catenae_probe::probe_process_moving(in, s_bands); });
    std::printf("CATENAE_STACK reset %lu\n", static_cast<unsigned long>(reset));
    std::printf("CATENAE_STACK process %lu\n", static_cast<unsigned long>(process));
    std::printf("CATENAE_STACK process_moving %lu\n", static_cast<unsigned long>(ramp));
    const std::size_t state  = sizeof(catenae_probe::moving::state);
    const std::size_t design = sizeof(catenae_probe::moving::design_type);
    std::printf("CATENAE_SIZEOF state %lu\n", static_cast<unsigned long>(state));
    std::printf("CATENAE_SIZEOF design %lu\n", static_cast<unsigned long>(design));
    const bool ok =
        reset < catenae_probe::paint_bytes && process < catenae_probe::paint_bytes && ramp < catenae_probe::paint_bytes;
    std::printf("CATENAE_PROBE_DONE ok=%d\n", ok ? 1 : 0);
#else
    catenae_probe::probe_reset();
    catenae_probe::probe_process(in, s_bands);
    catenae_probe::probe_process_moving(in, s_bands);
#endif
    return 0;
}
