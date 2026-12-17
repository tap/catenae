/// @file feedback_probe.cpp
/// @brief The link-stage gate's probe image for the feedback side: the canceller on the speech
/// cascade under its howl guard, examples/feedback_tables.h's design, in a loop whose forward chain
/// is a gain on the residual, with the guard's soundcheck, in float.
//
// Copyright 2026 Timothy Place
//
// The gate (scripts/link_gate.py) refuses an image of the float profile that links a
// software-double or double-libm routine. This image's designs are the example's tables and the
// loop's is a constant, so no designer is reachable: the audio path is the loop, the canceller's
// hop, the prewhitening's fit and pitch search, the guard's detector and policy, its gains through
// the log domain, and its two soundcheck events. The frequency shifter of the example's forward
// chain is not here: its design is made by from_spec() alone, a step in double.

#include <array>
#include <cstddef>
#include <cstdint>

#include "call_marker.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/feedback_loop.h"
#include "catenae/mix.h"
#include "feedback_tables.h"

#if CATENAE_PROBE_STACK
#include <cstdio>

#include "stack_meter.h"
#endif

namespace catenae_probe {

    /// The loop: the example's canceller, a gain of 0.5 on the residual, a delay of 95 frames.
    using forward_t = catenae::mix<float, 3, 1>;
    using loop_t    = catenae::feedback_loop<example::feedback_canceller, forward_t, 512>;

    /// A callback's buffer, a fixed extent: 64 frames of the microphone in, of the feed out.
    using block = std::array<float, 64>;

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept;
    CATENAE_PROBE_NOINLINE void probe_process(const block& in, block& out) noexcept;
    CATENAE_PROBE_NOINLINE void probe_soundcheck(bool begin) noexcept;

    namespace {

        constexpr std::uint32_t k_delay = 95;

        CATENAE_CONSTINIT auto s_loop =
            catenae::chain(loop_t{loop_t::design_type{k_delay, true},
                                  example::feedback_canceller{example::feedback_design.with_loop_period(64 + k_delay)},
                                  forward_t{catenae::mix_design<float, 3, 1>{{0.0f, 0.5f, 0.0f}, 0u}}});
        CATENAE_CONSTINIT catenae::memory_of<decltype(s_loop)> s_memory{};

    } // namespace

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept {
        s_loop.reset(s_memory.state);
    }

    CATENAE_PROBE_NOINLINE void probe_process(const block& in, block& out) noexcept {
        s_loop.process(s_memory, in, out);
    }

    /// The guard's soundcheck, begun or ended between calls.
    CATENAE_PROBE_NOINLINE void probe_soundcheck(bool begin) noexcept {
        const loop_t& loop  = s_loop.stage<loop_t>();
        auto&         state = s_loop.stage_state<loop_t>(s_memory.state);
        if (begin) {
            loop.canceller().begin_soundcheck(loop.canceller_state(state));
        }
        else {
            loop.canceller().end_soundcheck(loop.canceller_state(state));
        }
    }

} // namespace catenae_probe


int main() {
    catenae_probe::block in{};
    catenae_probe::block out{};
    for (std::size_t i = 0; i < in.size(); ++i) {
        in[i] = (i % 7 < 3) ? 0.25f : -0.25f;
    }
#if CATENAE_PROBE_STACK
    const std::size_t reset      = catenae_probe::high_water([] { catenae_probe::probe_reset(); });
    const std::size_t process    = catenae_probe::high_water([&] { catenae_probe::probe_process(in, out); });
    const std::size_t soundcheck = catenae_probe::high_water([] {
        catenae_probe::probe_soundcheck(true);
        catenae_probe::probe_soundcheck(false);
    });
    std::printf("CATENAE_STACK reset %lu\n", static_cast<unsigned long>(reset));
    std::printf("CATENAE_STACK process %lu\n", static_cast<unsigned long>(process));
    std::printf("CATENAE_STACK soundcheck %lu\n", static_cast<unsigned long>(soundcheck));
    const bool ok = reset < catenae_probe::paint_bytes && process < catenae_probe::paint_bytes
                    && soundcheck < catenae_probe::paint_bytes;
    std::printf("CATENAE_PROBE_DONE ok=%d\n", ok ? 1 : 0);
#else
    catenae_probe::probe_reset();
    catenae_probe::probe_soundcheck(true);
    catenae_probe::probe_process(in, out);
    catenae_probe::probe_soundcheck(false);
#endif
    return 0;
}
