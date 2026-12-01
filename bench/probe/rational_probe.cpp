/// @file rational_probe.cpp
/// @brief rational's memory, start-up and stack: the three rate changes from 48 kHz of
/// examples/rate_within_a_family.h, stereo, in float; the FIR converters' image for the
/// link-stage gate (D36).
// Copyright 2026 Timothy Place and the catenae contributors
//
// Built twice (bench/CMakeLists.txt; scripts/ceilings.py measures both): the size probe, whose
// .rodata holds the designs' tables and whose .bss the three states and their workspaces, and the
// stack probe, the painted high-water of reset (all three) and of one call of each: 64 frames up
// by 2, 96 frames by 2/3, 64 frames up by 4. The designs are generated constants, so the gate
// finds no software double.
#include <array>

#include "call_marker.h"
#include "catenae/compiler.h"
#include "rate_within_a_family.h"

#if CATENAE_PROBE_STACK
#include <cstdio>

#include "stack_meter.h"
#endif

namespace catenae_probe {

    using example::to_192k_t;
    using example::to_32k_t;
    using example::to_96k_t;

    /// A 48 kHz callback's block: 64 stereo frames; and 96, a whole number of 2/3's groups.
    using block    = std::array<float, 64 * 2>;
    using block_96 = std::array<float, 96 * 2>;

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept;
    CATENAE_PROBE_NOINLINE void probe_up2(const block& in, std::array<float, 128 * 2>& out) noexcept;
    CATENAE_PROBE_NOINLINE void probe_two_thirds(const block_96& in, block& out) noexcept;
    CATENAE_PROBE_NOINLINE void probe_up_by4(const block& in, std::array<float, 256 * 2>& out) noexcept;

    namespace {
        // Each path's state and workspace: plain storage, in .bss.
        CATENAE_CONSTINIT catenae::memory_of<to_96k_t> s_up2{};
        CATENAE_CONSTINIT catenae::memory_of<to_32k_t> s_two_thirds{};
        CATENAE_CONSTINIT catenae::memory_of<to_192k_t> s_up_by4{};
    } // namespace

    // Once, before the first callback.
    CATENAE_PROBE_NOINLINE void probe_reset() noexcept {
        example::to_96k.reset(s_up2.state);
        example::to_32k.reset(s_two_thirds.state);
        example::to_192k.reset(s_up_by4.state);
    }

    // 48 kHz to 96 kHz, one callback.
    CATENAE_PROBE_NOINLINE void probe_up2(const block& in, std::array<float, 128 * 2>& out) noexcept {
        static_cast<void>(example::to_96k.process(s_up2, in, out));
    }

    // 48 kHz to 32 kHz, 96 frames in.
    CATENAE_PROBE_NOINLINE void probe_two_thirds(const block_96& in, block& out) noexcept {
        static_cast<void>(example::to_32k.process(s_two_thirds, in, out));
    }

    // 48 kHz to 192 kHz, one callback.
    CATENAE_PROBE_NOINLINE void probe_up_by4(const block& in, std::array<float, 256 * 2>& out) noexcept {
        static_cast<void>(example::to_192k.process(s_up_by4, in, out));
    }

} // namespace catenae_probe

int main() {
    catenae_probe::block              in{};
    catenae_probe::block_96           in_96{};
    std::array<float, 128 * 2>        out_96k{};
    catenae_probe::block              out_32k{};
    static std::array<float, 256 * 2> out_192k{};
    in.fill(0.25f);
    in_96.fill(0.25f);
#if CATENAE_PROBE_STACK
    const std::size_t reset = catenae_probe::high_water([] { catenae_probe::probe_reset(); });
    const std::size_t up2   = catenae_probe::high_water([&in, &out_96k] { catenae_probe::probe_up2(in, out_96k); });
    const std::size_t two_thirds =
        catenae_probe::high_water([&in_96, &out_32k] { catenae_probe::probe_two_thirds(in_96, out_32k); });
    const std::size_t up_by4 = catenae_probe::high_water([&in] { catenae_probe::probe_up_by4(in, out_192k); });
    std::printf("CATENAE_STACK reset %lu\n", static_cast<unsigned long>(reset));
    std::printf("CATENAE_STACK up2 %lu\n", static_cast<unsigned long>(up2));
    std::printf("CATENAE_STACK two_thirds %lu\n", static_cast<unsigned long>(two_thirds));
    std::printf("CATENAE_STACK up_by4 %lu\n", static_cast<unsigned long>(up_by4));
    const std::size_t state = sizeof(catenae::state_of<catenae_probe::to_192k_t>);
    std::printf("CATENAE_SIZEOF state %lu\n", static_cast<unsigned long>(state));
    const bool ok = reset < catenae_probe::paint_bytes && up2 < catenae_probe::paint_bytes
                    && two_thirds < catenae_probe::paint_bytes && up_by4 < catenae_probe::paint_bytes;
    std::printf("CATENAE_PROBE_DONE ok=%d\n", ok ? 1 : 0);
#else
    catenae_probe::probe_reset();
    catenae_probe::probe_up2(in, out_96k);
    catenae_probe::probe_two_thirds(in_96, out_32k);
    catenae_probe::probe_up_by4(in, out_192k);
#endif
    return 0;
}
