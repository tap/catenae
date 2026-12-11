/// @file agc_fixed_probe.cpp
/// @brief The link-stage gate's probe image for the leveler in fixed point (D59, D47): the
/// microphone's strip of examples/leveling.h in q31, its arithmetic Q4.27's, from tables in ROM.
//
// Copyright 2026 Timothy Place
//
// Every design is a table, so no designer is reachable: the audio path is the integer log domain
// (catenae/detail/log_domain.h) and the stages' headers, and the gate (scripts/link_gate.py)
// finds no software-double or double-libm routine in it. What the leveler's from_spec() costs in q31
// is the designers_fixed probe's.

#include <array>
#include <cstddef>
#include <cstdint>

#include "call_marker.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "leveling.h"

#if CATENAE_PROBE_STACK
#include <cstdio>

#include "stack_meter.h"
#endif

namespace catenae_probe {

    /// A callback's buffer, a fixed extent: 64 mono frames of Q31's words.
    using block = std::array<std::int32_t, 64>;

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept;
    CATENAE_PROBE_NOINLINE void probe_microphone_q31(block& in_out) noexcept;

    namespace {

        CATENAE_CONSTINIT catenae::memory_of<example::microphone_strip_q31_t> s_microphone{};

    } // namespace

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept {
        example::microphone_strip_q31.reset(s_microphone.state);
    }

    CATENAE_PROBE_NOINLINE void probe_microphone_q31(block& in_out) noexcept {
        example::microphone_strip_q31.process(s_microphone, in_out, in_out);
    }

} // namespace catenae_probe


int main() {
    catenae_probe::block block{};
    block.fill(536870912); // a quarter of full scale
#if CATENAE_PROBE_STACK
    const std::size_t reset      = catenae_probe::high_water([] { catenae_probe::probe_reset(); });
    const std::size_t microphone = catenae_probe::high_water([&block] { catenae_probe::probe_microphone_q31(block); });
    std::printf("CATENAE_STACK reset %lu\n", static_cast<unsigned long>(reset));
    std::printf("CATENAE_STACK microphone_q31 %lu\n", static_cast<unsigned long>(microphone));
    const std::size_t state = sizeof(catenae::state_of<example::microphone_strip_q31_t>);
    const std::size_t work  = sizeof(catenae::workspace_of<example::microphone_strip_q31_t>);
    std::printf("CATENAE_SIZEOF microphone_q31_state %lu\n", static_cast<unsigned long>(state));
    std::printf("CATENAE_SIZEOF microphone_q31_workspace %lu\n", static_cast<unsigned long>(work));
    const bool ok = reset < catenae_probe::paint_bytes && microphone < catenae_probe::paint_bytes;
    std::printf("CATENAE_PROBE_DONE ok=%d\n", ok ? 1 : 0);
#else
    catenae_probe::probe_reset();
    catenae_probe::probe_microphone_q31(block);
#endif
    return 0;
}
