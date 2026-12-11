/// @file dynamics_fixed_probe.cpp
/// @brief The link-stage gate's probe image for gain, mix and the dynamics in fixed point (C6,
/// D47): the strip of examples/dynamics_tables.h in q31 from its tables, and a q31 gain and a
/// q31 mid/side matrix, stereo.
//
// Copyright 2026 Timothy Place
//
// Every design is a table, so no designer is reachable: the audio path is the integer log
// domain (catenae/detail/log_domain.h) and the stages' headers, and the gate
// (scripts/link_gate.py) finds no software-double or double-libm routine in it. What the
// dynamics' from_spec() costs is the designers_fixed probe's.

#include <array>
#include <cstddef>
#include <cstdint>

#include "call_marker.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/gain.h"
#include "catenae/mix.h"
#include "dynamics_tables.h"

#if CATENAE_PROBE_STACK
#include <cstdio>

#include "stack_meter.h"
#endif

namespace catenae_probe {

    using gain_t = catenae::gain<catenae::q31, 2>;
    using mix_t  = catenae::mix<catenae::q31, 2, 2>;

    constexpr gain_t gain{100663296, 64}; // 0.75 in Q4.27
    constexpr mix_t  mid_side{{536870912, 536870912, 536870912, -536870912}, 64};

    /// A callback's buffer, a fixed extent: 64 stereo frames.
    using block = std::array<std::int32_t, 64 * 2>;

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept;
    CATENAE_PROBE_NOINLINE void probe_process_q31(const block& in, block& out) noexcept;
    CATENAE_PROBE_NOINLINE void probe_gain_q31(const block& in, block& out) noexcept;
    CATENAE_PROBE_NOINLINE void probe_mix_q31(const block& in, block& out) noexcept;

    namespace {

        CATENAE_CONSTINIT catenae::memory_of<example::dynamics_strip_q31_t> s_strip{};
        CATENAE_CONSTINIT gain_t::state s_gain{};
        CATENAE_CONSTINIT mix_t::state s_mix{};

    } // namespace

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept {
        example::dynamics_strip_q31.reset(s_strip.state);
        gain.reset(s_gain);
        mid_side.reset(s_mix);
    }

    CATENAE_PROBE_NOINLINE void probe_process_q31(const block& in, block& out) noexcept {
        example::dynamics_strip_q31.process(s_strip, in, out);
    }

    CATENAE_PROBE_NOINLINE void probe_gain_q31(const block& in, block& out) noexcept {
        catenae::no_workspace ws;
        static_cast<void>(
            gain.run(s_gain, ws, catenae::span<const std::int32_t>(in), catenae::span<std::int32_t>(out)));
    }

    CATENAE_PROBE_NOINLINE void probe_mix_q31(const block& in, block& out) noexcept {
        catenae::no_workspace ws;
        static_cast<void>(
            mid_side.run(s_mix, ws, catenae::span<const std::int32_t>(in), catenae::span<std::int32_t>(out)));
    }

} // namespace catenae_probe


int main() {
    catenae_probe::block in{};
    catenae_probe::block out{};
    in.fill(536870912); // a quarter of full scale
#if CATENAE_PROBE_STACK
    const std::size_t reset = catenae_probe::high_water([] { catenae_probe::probe_reset(); });
    const std::size_t strip = catenae_probe::high_water([&in, &out] { catenae_probe::probe_process_q31(in, out); });
    const std::size_t gain  = catenae_probe::high_water([&in, &out] { catenae_probe::probe_gain_q31(in, out); });
    const std::size_t mix   = catenae_probe::high_water([&in, &out] { catenae_probe::probe_mix_q31(in, out); });
    std::printf("CATENAE_STACK reset %lu\n", static_cast<unsigned long>(reset));
    std::printf("CATENAE_STACK process_q31 %lu\n", static_cast<unsigned long>(strip));
    std::printf("CATENAE_STACK gain_q31 %lu\n", static_cast<unsigned long>(gain));
    std::printf("CATENAE_STACK mix_q31 %lu\n", static_cast<unsigned long>(mix));
    const std::size_t state = sizeof(catenae::state_of<example::dynamics_strip_q31_t>)
                              + sizeof(catenae_probe::gain_t::state) + sizeof(catenae_probe::mix_t::state);
    const std::size_t workspace = sizeof(catenae::workspace_of<example::dynamics_strip_q31_t>);
    std::printf("CATENAE_SIZEOF state %lu\n", static_cast<unsigned long>(state));
    std::printf("CATENAE_SIZEOF workspace %lu\n", static_cast<unsigned long>(workspace));
    const bool ok = reset < catenae_probe::paint_bytes && strip < catenae_probe::paint_bytes
                    && gain < catenae_probe::paint_bytes && mix < catenae_probe::paint_bytes;
    std::printf("CATENAE_PROBE_DONE ok=%d\n", ok ? 1 : 0);
#else
    catenae_probe::probe_reset();
    catenae_probe::probe_process_q31(in, out);
    catenae_probe::probe_gain_q31(in, out);
    catenae_probe::probe_mix_q31(in, out);
#endif
    return 0;
}
