/// @file svf_probe.cpp
/// @brief The link-stage gate's probe image for the state-variable filter (D36, PLAN.md 7.3): the
/// filter of examples/filter_sweep.h from its table, a design posted through a mailbox and ramped
/// to, in float.
//
// Copyright 2026 Timothy Place
//
// The gate (scripts/link_gate.py) refuses an image of the float profile that links a
// software-double or double-libm routine. This image's designs are the example's tables, so no
// designer is reachable: the audio path is the stage's header, a ramp frame's division a section
// included, and the mailbox's. The designer's own image is svf_float_designer_probe.cpp.

#include <array>
#include <cstddef>

#include "call_marker.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/mailbox.h"
#include "filter_sweep.h"

#if CATENAE_PROBE_STACK
#include <cstdio>

#include "stack_meter.h"
#endif

namespace catenae_probe {

    /// A callback's buffer, a fixed extent: 64 stereo frames.
    using block = std::array<float, 64 * 2>;

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept;
    CATENAE_PROBE_NOINLINE void probe_post() noexcept;
    CATENAE_PROBE_NOINLINE void probe_process(const block& in, block& out) noexcept;

    namespace {

        CATENAE_CONSTINIT auto s_strip = catenae::chain(example::sweep_filter);
        CATENAE_CONSTINIT catenae::memory_of<decltype(s_strip)> s_memory{};
        CATENAE_CONSTINIT catenae::mailbox<example::sweep_design_t> s_next_design;

    } // namespace

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept {
        s_strip.reset(s_memory.state);
    }

    /// The control thread's side: the sweep's other end, posted.
    CATENAE_PROBE_NOINLINE void probe_post() noexcept {
        s_next_design.post(example::sweep_high);
    }

    /// The audio thread's callback: the newest design taken and set, then a buffer, which ramps to it.
    CATENAE_PROBE_NOINLINE void probe_process(const block& in, block& out) noexcept {
        s_next_design.take([](const example::sweep_design_t& posted) noexcept {
            s_strip.stage<example::sweep_filter_t>().set_design(posted);
        });
        s_strip.process(s_memory, in, out);
    }

} // namespace catenae_probe


int main() {
    catenae_probe::block in{};
    catenae_probe::block out{};
    in.fill(0.25f);
#if CATENAE_PROBE_STACK
    const std::size_t reset   = catenae_probe::high_water([] { catenae_probe::probe_reset(); });
    const std::size_t post    = catenae_probe::high_water([] { catenae_probe::probe_post(); });
    const std::size_t process = catenae_probe::high_water([&in, &out] { catenae_probe::probe_process(in, out); });
    std::printf("CATENAE_STACK reset %lu\n", static_cast<unsigned long>(reset));
    std::printf("CATENAE_STACK post %lu\n", static_cast<unsigned long>(post));
    std::printf("CATENAE_STACK process %lu\n", static_cast<unsigned long>(process));
    const std::size_t state  = sizeof(catenae::state_of<decltype(catenae_probe::s_strip)>);
    const std::size_t design = sizeof(example::sweep_design_t);
    std::printf("CATENAE_SIZEOF state %lu\n", static_cast<unsigned long>(state));
    std::printf("CATENAE_SIZEOF design %lu\n", static_cast<unsigned long>(design));
    const bool ok =
        reset < catenae_probe::paint_bytes && post < catenae_probe::paint_bytes && process < catenae_probe::paint_bytes;
    std::printf("CATENAE_PROBE_DONE ok=%d\n", ok ? 1 : 0);
#else
    catenae_probe::probe_reset();
    catenae_probe::probe_post();
    catenae_probe::probe_process(in, out);
#endif
    return 0;
}
