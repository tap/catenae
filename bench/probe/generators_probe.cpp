/// @file generators_probe.cpp
/// @brief The link-stage gate's probe image for the generators (D36, PLAN.md 7.3): two chains of
/// examples/test_signals.h, the stereo source (pink noise at its default design, then a gain)
/// and the pilot tone added under a programme, in float.
//
// Copyright 2026 Timothy Place
//
// The gate (scripts/link_gate.py) refuses an image of the float profile that links a
// software-double or double-libm routine. This image makes no design: the pink noise is at its
// default, a constant, and the tone's sine is a polynomial in float, so the audio path calls
// no maths library at all. The pink noise designer's cost is the designers probe's
// (designers_probe.cpp).

#include <array>
#include <cstddef>

#include "call_marker.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "test_signals.h"

#if CATENAE_PROBE_STACK
#include <cstdio>

#include "stack_meter.h"
#endif

namespace catenae_probe {

    /// A callback's buffer, a fixed extent: 64 stereo frames.
    using stereo = std::array<float, 64 * 2>;

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept;
    CATENAE_PROBE_NOINLINE void probe_source(stereo& block) noexcept;
    CATENAE_PROBE_NOINLINE void probe_pilot(stereo& block) noexcept;

    namespace {

        CATENAE_CONSTINIT catenae::memory_of<example::noise_source_t> s_source{};
        CATENAE_CONSTINIT catenae::memory_of<example::with_pilot_t> s_pilot{};

    } // namespace

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept {
        example::noise_source.reset(s_source.state);
        example::with_pilot.reset(s_pilot.state);
    }

    CATENAE_PROBE_NOINLINE void probe_source(stereo& block) noexcept {
        example::noise_source.process(s_source, block, block);
    }

    CATENAE_PROBE_NOINLINE void probe_pilot(stereo& block) noexcept {
        example::with_pilot.process(s_pilot, block, block);
    }

} // namespace catenae_probe


int main() {
    catenae_probe::stereo source{};
    catenae_probe::stereo programme{};
    programme.fill(0.25f);
#if CATENAE_PROBE_STACK
    const std::size_t reset = catenae_probe::high_water([] { catenae_probe::probe_reset(); });
    const std::size_t noise = catenae_probe::high_water([&source] { catenae_probe::probe_source(source); });
    const std::size_t pilot = catenae_probe::high_water([&programme] { catenae_probe::probe_pilot(programme); });
    std::printf("CATENAE_STACK reset %lu\n", static_cast<unsigned long>(reset));
    std::printf("CATENAE_STACK source %lu\n", static_cast<unsigned long>(noise));
    std::printf("CATENAE_STACK pilot %lu\n", static_cast<unsigned long>(pilot));
    const std::size_t source_state = sizeof(catenae::state_of<example::noise_source_t>);
    const std::size_t source_work  = sizeof(catenae::workspace_of<example::noise_source_t>);
    const std::size_t pilot_state  = sizeof(catenae::state_of<example::with_pilot_t>);
    const std::size_t pilot_work   = sizeof(catenae::workspace_of<example::with_pilot_t>);
    std::printf("CATENAE_SIZEOF source_state %lu\n", static_cast<unsigned long>(source_state));
    std::printf("CATENAE_SIZEOF source_workspace %lu\n", static_cast<unsigned long>(source_work));
    std::printf("CATENAE_SIZEOF pilot_state %lu\n", static_cast<unsigned long>(pilot_state));
    std::printf("CATENAE_SIZEOF pilot_workspace %lu\n", static_cast<unsigned long>(pilot_work));
    const bool ok =
        reset < catenae_probe::paint_bytes && noise < catenae_probe::paint_bytes && pilot < catenae_probe::paint_bytes;
    std::printf("CATENAE_PROBE_DONE ok=%d\n", ok ? 1 : 0);
#else
    catenae_probe::probe_reset();
    catenae_probe::probe_source(source);
    catenae_probe::probe_pilot(programme);
#endif
    return 0;
}
