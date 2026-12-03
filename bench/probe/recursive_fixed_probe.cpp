/// @file recursive_fixed_probe.cpp
/// @brief The link-stage gate's probe image for the fixed-point recursion (C6, D47): the
/// order-4 Butterworth in q31 and in q15 from their tables, and the EBU PPM and the loudness
/// meter in q31 from theirs.
// Copyright 2026 Timothy Place and the catenae contributors
//
// Every design is a table (examples/lowpass_table.h, meters.h, loudness.h), so no designer is
// reachable: the audio path is the integer kernel alone, and the gate (scripts/link_gate.py)
// finds no software-double or double-libm routine in it. What the designers cost is the
// designers_fixed probe's.
#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "call_marker.h"
#include "catenae/biquad.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/loudness_meter.h"
#include "catenae/ppm_meter.h"
#include "loudness.h"
#include "lowpass_table.h"
#include "meters.h"

#if CATENAE_PROBE_STACK
#include <cstdio>

#include "stack_meter.h"
#endif

namespace catenae_probe {

    using cascade_q31_t  = catenae::butterworth<catenae::q31, 2, 4>;
    using cascade_q15_t  = catenae::butterworth<catenae::q15, 2, 4>;
    using ppm_q31_t      = catenae::ppm_meter<catenae::q31, 2, 480>;
    using loudness_q31_t = catenae::loudness_meter<catenae::q31, 2, 960, 5>;

    constexpr cascade_q31_t  cascade_q31{example::lowpass_at_0_1_q31};
    constexpr cascade_q15_t  cascade_q15{example::lowpass_at_0_1_q15};
    constexpr ppm_q31_t      ppm_q31{example::ebu_ppm_48k_q31};
    constexpr loudness_q31_t loudness_q31 = loudness_q31_t::from_table(example::k_weighting_48k_q31, {1.0f, 1.0f});

    /// A callback's block: 64 stereo frames.
    using block_q31 = std::array<std::int32_t, 64 * 2>;
    using block_q15 = std::array<std::int16_t, 64 * 2>;

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept;
    CATENAE_PROBE_NOINLINE void probe_process_q31(const block_q31& in, block_q31& out) noexcept;
    CATENAE_PROBE_NOINLINE void probe_process_q15(const block_q15& in, block_q15& out) noexcept;
    CATENAE_PROBE_NOINLINE void probe_ppm_q31(const block_q31& in) noexcept;
    CATENAE_PROBE_NOINLINE void probe_loudness_q31(const block_q31& in) noexcept;

    namespace {
        CATENAE_CONSTINIT cascade_q31_t::state s_cascade_q31{};
        CATENAE_CONSTINIT cascade_q15_t::state s_cascade_q15{};
        CATENAE_CONSTINIT ppm_q31_t::state s_ppm_q31{};
        CATENAE_CONSTINIT loudness_q31_t::state s_loudness_q31{};
    } // namespace

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept {
        catenae::stage_traits<cascade_q31_t>::reset(cascade_q31, s_cascade_q31);
        catenae::stage_traits<cascade_q15_t>::reset(cascade_q15, s_cascade_q15);
        s_ppm_q31      = ppm_q31_t::state{};
        s_loudness_q31 = loudness_q31_t::state{};
    }
    CATENAE_PROBE_NOINLINE void probe_process_q31(const block_q31& in, block_q31& out) noexcept {
        catenae::no_workspace ws;
        static_cast<void>(cascade_q31.run(s_cascade_q31, ws, catenae::span<const std::int32_t>(in),
                                          catenae::span<std::int32_t>(out)));
    }
    CATENAE_PROBE_NOINLINE void probe_process_q15(const block_q15& in, block_q15& out) noexcept {
        catenae::no_workspace ws;
        static_cast<void>(cascade_q15.run(s_cascade_q15, ws, catenae::span<const std::int16_t>(in),
                                          catenae::span<std::int16_t>(out)));
    }
    CATENAE_PROBE_NOINLINE void probe_ppm_q31(const block_q31& in) noexcept {
        ppm_q31.analyze(s_ppm_q31, catenae::span<const std::int32_t>(in));
    }
    CATENAE_PROBE_NOINLINE void probe_loudness_q31(const block_q31& in) noexcept {
        loudness_q31.analyze(s_loudness_q31, catenae::span<const std::int32_t>(in));
    }

} // namespace catenae_probe

int main() {
    catenae_probe::block_q31 in{};
    catenae_probe::block_q31 out{};
    catenae_probe::block_q15 in15{};
    catenae_probe::block_q15 out15{};
    in.fill(536870912); // a quarter of full scale
    in15.fill(8192);
#if CATENAE_PROBE_STACK
    const std::size_t reset = catenae_probe::high_water([] { catenae_probe::probe_reset(); });
    const std::size_t q31   = catenae_probe::high_water([&in, &out] { catenae_probe::probe_process_q31(in, out); });
    const std::size_t q15 =
        catenae_probe::high_water([&in15, &out15] { catenae_probe::probe_process_q15(in15, out15); });
    const std::size_t ppm  = catenae_probe::high_water([&in] { catenae_probe::probe_ppm_q31(in); });
    const std::size_t lufs = catenae_probe::high_water([&in] { catenae_probe::probe_loudness_q31(in); });
    std::printf("CATENAE_STACK reset %lu\n", static_cast<unsigned long>(reset));
    std::printf("CATENAE_STACK process_q31 %lu\n", static_cast<unsigned long>(q31));
    std::printf("CATENAE_STACK process_q15 %lu\n", static_cast<unsigned long>(q15));
    std::printf("CATENAE_STACK ppm_q31 %lu\n", static_cast<unsigned long>(ppm));
    std::printf("CATENAE_STACK loudness_q31 %lu\n", static_cast<unsigned long>(lufs));
    const std::size_t state = sizeof(catenae_probe::cascade_q31_t::state) + sizeof(catenae_probe::cascade_q15_t::state)
                              + sizeof(catenae_probe::ppm_q31_t::state) + sizeof(catenae_probe::loudness_q31_t::state);
    std::printf("CATENAE_SIZEOF state %lu\n", static_cast<unsigned long>(state));
    std::printf("CATENAE_SIZEOF workspace 0\n");
    const bool ok = reset < catenae_probe::paint_bytes && q31 < catenae_probe::paint_bytes
                    && q15 < catenae_probe::paint_bytes && ppm < catenae_probe::paint_bytes
                    && lufs < catenae_probe::paint_bytes;
    std::printf("CATENAE_PROBE_DONE ok=%d\n", ok ? 1 : 0);
#else
    catenae_probe::probe_reset();
    catenae_probe::probe_process_q31(in, out);
    catenae_probe::probe_process_q15(in15, out15);
    catenae_probe::probe_ppm_q31(in);
    catenae_probe::probe_loudness_q31(in);
#endif
    return 0;
}
