/// @file iir_probe.cpp
/// @brief The recursive half-band's memory, start-up and stack: the monitor path of
/// examples/rate_within_a_family.h, 96 kHz to 48 kHz by the half-band and its guard band filter,
/// stereo, in float; the recursive converters' image for the link-stage gate (D36).
// Copyright 2026 Timothy Place and the catenae contributors
//
// Built twice (bench/CMakeLists.txt; scripts/ceilings.py measures both): the size probe, whose
// .rodata holds the coefficients and whose .bss the state and workspace, and the stack probe, the
// painted high-water of reset and of one call of 128 frames in. The coefficients are constants
// made at compile time, so the gate finds no software double.
#include <array>

#include "call_marker.h"
#include "catenae/compiler.h"
#include "rate_within_a_family.h"

#if CATENAE_PROBE_STACK
#include <cstdio>

#include "stack_meter.h"
#endif

namespace catenae_probe {

    using example::monitor_t;

    /// 128 stereo frames at 96 kHz, and the 64 they become at 48 kHz.
    using block_in  = std::array<float, 128 * 2>;
    using block_out = std::array<float, 64 * 2>;

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept;
    CATENAE_PROBE_NOINLINE void probe_process(const block_in& in, block_out& out) noexcept;

    namespace {
        // The path's state and workspace: plain storage, in .bss.
        CATENAE_CONSTINIT catenae::memory_of<monitor_t> s_monitor{};
    } // namespace

    // Once, before the first callback.
    CATENAE_PROBE_NOINLINE void probe_reset() noexcept {
        example::monitor.reset(s_monitor.state);
    }

    // One call: 128 frames at 96 kHz in, 64 at 48 kHz out.
    CATENAE_PROBE_NOINLINE void probe_process(const block_in& in, block_out& out) noexcept {
        static_cast<void>(example::monitor.process(s_monitor, in, out));
    }

} // namespace catenae_probe

int main() {
    catenae_probe::block_in  in{};
    catenae_probe::block_out out{};
    in.fill(0.25f);
#if CATENAE_PROBE_STACK
    const std::size_t reset   = catenae_probe::high_water([] { catenae_probe::probe_reset(); });
    const std::size_t process = catenae_probe::high_water([&in, &out] { catenae_probe::probe_process(in, out); });
    std::printf("CATENAE_STACK reset %lu\n", static_cast<unsigned long>(reset));
    std::printf("CATENAE_STACK process %lu\n", static_cast<unsigned long>(process));
    const std::size_t state = sizeof(catenae::state_of<catenae_probe::monitor_t>);
    std::printf("CATENAE_SIZEOF state %lu\n", static_cast<unsigned long>(state));
    const bool ok = reset < catenae_probe::paint_bytes && process < catenae_probe::paint_bytes;
    std::printf("CATENAE_PROBE_DONE ok=%d\n", ok ? 1 : 0);
#else
    catenae_probe::probe_reset();
    catenae_probe::probe_process(in, out);
#endif
    return 0;
}
