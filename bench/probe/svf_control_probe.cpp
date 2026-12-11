/// @file svf_control_probe.cpp
/// @brief The link-stage gate's probe image for the state-variable filter whose cutoff is a
/// control (D36, PLAN.md 7.3): examples/lfo_sweep.h's LFO making a frequency and its filter swept
/// by it, in float.
//
// Copyright 2026 Timothy Place
//
// The gate (scripts/link_gate.py) refuses an image of the float profile that links a
// software-double or double-libm routine. This image's design is the example's table, so no
// designer is reachable: the audio path is the LFO's chain, whose power of two calls no maths
// library, and the filter's, whose `g` is the fit of the control and a frame's division a section.

#include <array>
#include <cstddef>

#include "call_marker.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "lfo_sweep.h"

#if CATENAE_PROBE_STACK
#include <cstdio>

#include "stack_meter.h"
#endif

namespace catenae_probe {

    /// A callback's buffer, a fixed extent: 64 stereo frames.
    using block = std::array<float, 64 * 2>;

    /// The control for a buffer: a frequency a frame.
    using control = std::array<float, 64>;

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept;
    CATENAE_PROBE_NOINLINE void probe_process(const block& in, block& out) noexcept;

    namespace {

        CATENAE_CONSTINIT auto s_lfo    = example::lfo;
        CATENAE_CONSTINIT auto s_filter = catenae::chain(example::lfo_filter);
        CATENAE_CONSTINIT catenae::memory_of<decltype(s_lfo)> s_lfo_memory{};
        CATENAE_CONSTINIT catenae::memory_of<decltype(s_filter)> s_filter_memory{};

    } // namespace

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept {
        s_lfo.reset(s_lfo_memory.state);
        s_filter.reset(s_filter_memory.state);
    }

    /// The audio thread's callback: the buffer's control made by the LFO, then the buffer filtered
    /// under it.
    CATENAE_PROBE_NOINLINE void probe_process(const block& in, block& out) noexcept {
        control clock{};
        control frequency{};
        s_lfo.process(s_lfo_memory, clock, frequency);
        s_filter.process(s_filter_memory, in, out,
                         catenae::control<example::lfo_filter_t, catenae::unit::frequency>(frequency));
    }

} // namespace catenae_probe


int main() {
    catenae_probe::block in{};
    catenae_probe::block out{};
    in.fill(0.25f);
#if CATENAE_PROBE_STACK
    const std::size_t reset   = catenae_probe::high_water([] { catenae_probe::probe_reset(); });
    const std::size_t process = catenae_probe::high_water([&in, &out] { catenae_probe::probe_process(in, out); });
    std::printf("CATENAE_STACK reset %lu\n", static_cast<unsigned long>(reset));
    std::printf("CATENAE_STACK process %lu\n", static_cast<unsigned long>(process));
    const std::size_t state  = sizeof(catenae::state_of<decltype(catenae_probe::s_filter)>);
    const std::size_t design = sizeof(example::lfo_design_t);
    std::printf("CATENAE_SIZEOF state %lu\n", static_cast<unsigned long>(state));
    std::printf("CATENAE_SIZEOF design %lu\n", static_cast<unsigned long>(design));
    const bool ok = reset < catenae_probe::paint_bytes && process < catenae_probe::paint_bytes;
    std::printf("CATENAE_PROBE_DONE ok=%d\n", ok ? 1 : 0);
#else
    catenae_probe::probe_reset();
    catenae_probe::probe_process(in, out);
#endif
    return 0;
}
