/// @file agc_probe.cpp
/// @brief The link-stage gate's probe image for the leveler (D36, PLAN.md 7.3): the two strips of
/// examples/leveling.h, a microphone's and a K-weighted stereo programme's, each ahead of a
/// look-ahead limiter, from tables in ROM, in float.
//
// Copyright 2026 Timothy Place
//
// The gate (scripts/link_gate.py) refuses an image of the float profile that links a
// software-double or double-libm routine. This image's designs are tables, so no designer is
// reachable: the audio path is the stages' headers and float's logf and expf. The designer's
// cost is the designers probe's (designers_probe.cpp).

#include <array>
#include <cstddef>

#include "call_marker.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "leveling.h"

#if CATENAE_PROBE_STACK
#include <cstdio>

#include "stack_meter.h"
#endif

namespace catenae_probe {

    /// A callback's buffers, fixed extents: 64 mono frames, and 64 stereo.
    using mono   = std::array<float, 64>;
    using stereo = std::array<float, 64 * 2>;

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept;
    CATENAE_PROBE_NOINLINE void probe_microphone(mono& block) noexcept;
    CATENAE_PROBE_NOINLINE void probe_programme(const stereo& in, stereo& out) noexcept;

    namespace {

        CATENAE_CONSTINIT catenae::memory_of<example::microphone_strip_t> s_microphone{};
        CATENAE_CONSTINIT catenae::memory_of<example::programme_strip_t> s_programme{};

    } // namespace

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept {
        example::microphone_strip.reset(s_microphone.state);
        example::programme_strip.reset(s_programme.state);
    }

    CATENAE_PROBE_NOINLINE void probe_microphone(mono& block) noexcept {
        example::microphone_strip.process(s_microphone, block, block);
    }

    CATENAE_PROBE_NOINLINE void probe_programme(const stereo& in, stereo& out) noexcept {
        example::programme_strip.process(s_programme, in, out);
    }

} // namespace catenae_probe


int main() {
    catenae_probe::mono   block{};
    catenae_probe::stereo in{};
    catenae_probe::stereo out{};
    block.fill(0.25f);
    in.fill(0.25f);
#if CATENAE_PROBE_STACK
    const std::size_t reset      = catenae_probe::high_water([] { catenae_probe::probe_reset(); });
    const std::size_t microphone = catenae_probe::high_water([&block] { catenae_probe::probe_microphone(block); });
    const std::size_t programme  = catenae_probe::high_water([&in, &out] { catenae_probe::probe_programme(in, out); });
    std::printf("CATENAE_STACK reset %lu\n", static_cast<unsigned long>(reset));
    std::printf("CATENAE_STACK microphone %lu\n", static_cast<unsigned long>(microphone));
    std::printf("CATENAE_STACK programme %lu\n", static_cast<unsigned long>(programme));
    const std::size_t mic_state = sizeof(catenae::state_of<example::microphone_strip_t>);
    const std::size_t mic_work  = sizeof(catenae::workspace_of<example::microphone_strip_t>);
    const std::size_t pro_state = sizeof(catenae::state_of<example::programme_strip_t>);
    const std::size_t pro_work  = sizeof(catenae::workspace_of<example::programme_strip_t>);
    std::printf("CATENAE_SIZEOF microphone_state %lu\n", static_cast<unsigned long>(mic_state));
    std::printf("CATENAE_SIZEOF microphone_workspace %lu\n", static_cast<unsigned long>(mic_work));
    std::printf("CATENAE_SIZEOF programme_state %lu\n", static_cast<unsigned long>(pro_state));
    std::printf("CATENAE_SIZEOF programme_workspace %lu\n", static_cast<unsigned long>(pro_work));
    const bool ok = reset < catenae_probe::paint_bytes && microphone < catenae_probe::paint_bytes
                    && programme < catenae_probe::paint_bytes;
    std::printf("CATENAE_PROBE_DONE ok=%d\n", ok ? 1 : 0);
#else
    catenae_probe::probe_reset();
    catenae_probe::probe_microphone(block);
    catenae_probe::probe_programme(in, out);
#endif
    return 0;
}
