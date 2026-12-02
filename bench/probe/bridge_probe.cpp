/// @file bridge_probe.cpp
/// @brief bridge's memory, start-up and stack: 44.1 kHz to 48 kHz and back, stereo, in float, as
/// examples/between_44k1_and_48k.h writes them; bridge's image for the link-stage gate (D36).
// Copyright 2026 Timothy Place and the catenae contributors
//
// Built twice (bench/CMakeLists.txt; scripts/ceilings.py measures both): the size probe, whose
// .rodata holds the two designs' tables and whose .bss the states and workspaces, and the stack
// probe, the painted high-water of reset (both) and of one superblock each way: 147 frames up
// into 160, 160 down into 147. The tables are generated constants, so the gate finds no software
// double.
#include <array>

#include "between_44k1_and_48k.h"
#include "call_marker.h"
#include "catenae/compiler.h"

#if CATENAE_PROBE_STACK
#include <cstdio>

#include "stack_meter.h"
#endif

namespace catenae_probe {

    using example::to_44k1_t;
    using example::to_48k_t;

    /// A superblock at each rate: 147 stereo frames at 44.1 kHz, 160 at 48 kHz.
    using block_44k1 = std::array<float, 147 * 2>;
    using block_48k  = std::array<float, 160 * 2>;

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept;
    CATENAE_PROBE_NOINLINE void probe_up(const block_44k1& in, block_48k& out) noexcept;
    CATENAE_PROBE_NOINLINE void probe_down(const block_48k& in, block_44k1& out) noexcept;

    namespace {
        // Each direction's state and workspace: plain storage, in .bss.
        CATENAE_CONSTINIT catenae::memory_of<to_48k_t> s_up{};
        CATENAE_CONSTINIT catenae::memory_of<to_44k1_t> s_down{};
    } // namespace

    // Once, before the first call.
    CATENAE_PROBE_NOINLINE void probe_reset() noexcept {
        example::to_48k.reset(s_up.state);
        example::to_44k1.reset(s_down.state);
    }

    // 147 frames at 44.1 kHz into 160 at 48 kHz.
    CATENAE_PROBE_NOINLINE void probe_up(const block_44k1& in, block_48k& out) noexcept {
        static_cast<void>(example::to_48k.process(s_up, in, out));
    }

    // 160 frames at 48 kHz into 147 at 44.1 kHz.
    CATENAE_PROBE_NOINLINE void probe_down(const block_48k& in, block_44k1& out) noexcept {
        static_cast<void>(example::to_44k1.process(s_down, in, out));
    }

} // namespace catenae_probe

int main() {
    static catenae_probe::block_44k1 low{};
    static catenae_probe::block_48k  high{};
    low.fill(0.25f);
#if CATENAE_PROBE_STACK
    const std::size_t reset = catenae_probe::high_water([] { catenae_probe::probe_reset(); });
    const std::size_t up    = catenae_probe::high_water([] { catenae_probe::probe_up(low, high); });
    const std::size_t down  = catenae_probe::high_water([] { catenae_probe::probe_down(high, low); });
    std::printf("CATENAE_STACK reset %lu\n", static_cast<unsigned long>(reset));
    std::printf("CATENAE_STACK up %lu\n", static_cast<unsigned long>(up));
    std::printf("CATENAE_STACK down %lu\n", static_cast<unsigned long>(down));
    const std::size_t state = sizeof(catenae::state_of<catenae_probe::to_48k_t>);
    std::printf("CATENAE_SIZEOF state %lu\n", static_cast<unsigned long>(state));
    const bool ok =
        reset < catenae_probe::paint_bytes && up < catenae_probe::paint_bytes && down < catenae_probe::paint_bytes;
    std::printf("CATENAE_PROBE_DONE ok=%d\n", ok ? 1 : 0);
#else
    catenae_probe::probe_reset();
    catenae_probe::probe_up(low, high);
    catenae_probe::probe_down(high, low);
#endif
    return 0;
}
