/// @file iir_thirdband_probe.cpp
/// @brief The recursive stage by 3's memory, start-up and stack: the codec path of
/// examples/rate_within_a_family.h, 48 kHz to 16 kHz by the stage and its guard band filter,
/// stereo, in float; the stage's own image for the link-stage gate (D36), beside the half-band's.
//
// Copyright 2026 Timothy Place
//
// Built twice (bench/CMakeLists.txt; scripts/ceilings.py measures both): the size probe, whose
// .rodata holds the coefficients and whose .bss the state and workspace, and the stack probe, the
// painted high-water of reset and of one call of 192 frames in. The coefficients are constants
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

    using example::to_16k_t;

    /// 192 stereo frames at 48 kHz, and the 64 they become at 16 kHz.
    using block_in  = std::array<float, 192 * 2>;
    using block_out = std::array<float, 64 * 2>;

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept;
    CATENAE_PROBE_NOINLINE void probe_process(const block_in& in, block_out& out) noexcept;

    namespace {

        // The path's state and workspace: plain storage, in .bss.
        CATENAE_CONSTINIT catenae::memory_of<to_16k_t> s_codec{};

    } // namespace

    // Once, before the first callback.
    CATENAE_PROBE_NOINLINE void probe_reset() noexcept {
        example::to_16k.reset(s_codec.state);
    }

    // One call: 192 frames at 48 kHz in, 64 at 16 kHz out.
    CATENAE_PROBE_NOINLINE void probe_process(const block_in& in, block_out& out) noexcept {
        static_cast<void>(example::to_16k.process(s_codec, in, out));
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
    const std::size_t state = sizeof(catenae::state_of<catenae_probe::to_16k_t>);
    std::printf("CATENAE_SIZEOF state %lu\n", static_cast<unsigned long>(state));
    const bool ok = reset < catenae_probe::paint_bytes && process < catenae_probe::paint_bytes;
    std::printf("CATENAE_PROBE_DONE ok=%d\n", ok ? 1 : 0);
#else
    catenae_probe::probe_reset();
    catenae_probe::probe_process(in, out);
#endif
    return 0;
}
