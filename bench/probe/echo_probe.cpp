/// @file echo_probe.cpp
/// @brief The link-stage gate's probe image for the echo side: the canceller and the residual
/// suppressor behind it, a chain of examples/echo_tables.h's designs at 16 kHz, in float.
//
// Copyright 2026 Timothy Place
//
// The gate (scripts/link_gate.py) refuses an image of the float profile that links a
// software-double or double-libm routine. This image's designs are the example's tables, so no
// designer is reachable: the audio path is the canceller's hop and the suppressor's, their
// transforms and the comfort fill's draw. The designer's own image is canceller_probe.cpp.

#include <array>
#include <cstddef>

#include "call_marker.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "echo_tables.h"

#if CATENAE_PROBE_STACK
#include <cstdio>

#include "stack_meter.h"
#endif

namespace catenae_probe {

    /// A callback's buffer, a hop: 256 frames of the far end and the microphone in, the residual out.
    using buffer_in  = std::array<float, example::echo_hop * 2>;
    using buffer_out = std::array<float, example::echo_hop>;

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept;
    CATENAE_PROBE_NOINLINE void probe_process(const buffer_in& in, buffer_out& out) noexcept;

    namespace {

        CATENAE_CONSTINIT auto s_chain =
            example::echo_canceller_16k{example::canceller_16k} | example::echo_suppressor{example::suppressor_16k};
        CATENAE_CONSTINIT catenae::memory_of<decltype(s_chain)> s_memory{};

    } // namespace

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept {
        s_chain.reset(s_memory.state);
    }

    CATENAE_PROBE_NOINLINE void probe_process(const buffer_in& in, buffer_out& out) noexcept {
        static_cast<void>(s_chain.process(s_memory, in, out));
    }

} // namespace catenae_probe


int main() {
    catenae_probe::buffer_in  in{};
    catenae_probe::buffer_out out{};
    for (std::size_t i = 0; i < example::echo_hop; ++i) {
        in[2 * i]     = (i % 7 < 3) ? 0.25f : -0.25f;
        in[2 * i + 1] = 0.5f * in[2 * i];
    }
#if CATENAE_PROBE_STACK
    const std::size_t reset   = catenae_probe::high_water([] { catenae_probe::probe_reset(); });
    const std::size_t process = catenae_probe::high_water([&] { catenae_probe::probe_process(in, out); });
    std::printf("CATENAE_STACK reset %lu\n", static_cast<unsigned long>(reset));
    std::printf("CATENAE_STACK process %lu\n", static_cast<unsigned long>(process));
    const bool ok = reset < catenae_probe::paint_bytes && process < catenae_probe::paint_bytes;
    std::printf("CATENAE_PROBE_DONE ok=%d\n", ok ? 1 : 0);
#else
    catenae_probe::probe_reset();
    catenae_probe::probe_process(in, out);
#endif
    return 0;
}
