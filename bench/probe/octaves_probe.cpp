/// @file octaves_probe.cpp
/// @brief The link-stage gate's probe image for the units' stages (D36, PLAN.md 7.3): a tone made
/// a control of octaves by `gain` and `offset` and taken to a frequency by
/// `octaves_to_frequency`, in float.
//
// Copyright 2026 Timothy Place
//
// The gate (scripts/link_gate.py) refuses an image of the float profile that links a
// software-double or double-libm routine. This image's power of two is the log domain's quotient
// in float, a scale built from the exponent's bits and no exp2f, and the tone's sine is a
// polynomial in float, so the path calls no maths library at all.

#include <array>
#include <cstddef>

#include "call_marker.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/emit.h"
#include "catenae/gain.h"
#include "catenae/octaves_to_frequency.h"
#include "catenae/offset.h"
#include "catenae/tone.h"

#if CATENAE_PROBE_STACK
#include <cstdio>

#include "stack_meter.h"
#endif

namespace catenae_probe {

    /// A callback's buffer, a fixed extent: 64 frames of a mono control.
    using block = std::array<float, 64>;

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept;
    CATENAE_PROBE_NOINLINE void probe_process(const block& clock, block& frequency) noexcept;

    namespace {

        /// A tone swung by 2 octaves about 5 octaves below Nyquist, as a frequency.
        constexpr auto s_lfo = catenae::emit{catenae::tone<float, 1>{1.0 / 64.0, 1.0f}}
                               | catenae::gain<float, 1>{2.0f, 0} | catenae::offset<float, 1>{-5.0f}
                               | catenae::octaves_to_frequency<float>{};

        CATENAE_CONSTINIT catenae::memory_of<decltype(s_lfo)> s_memory{};

    } // namespace

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept {
        s_lfo.reset(s_memory.state);
    }

    CATENAE_PROBE_NOINLINE void probe_process(const block& clock, block& frequency) noexcept {
        s_lfo.process(s_memory, clock, frequency);
    }

} // namespace catenae_probe


int main() {
    catenae_probe::block clock{};
    catenae_probe::block frequency{};
#if CATENAE_PROBE_STACK
    const std::size_t reset = catenae_probe::high_water([] { catenae_probe::probe_reset(); });
    const std::size_t process =
        catenae_probe::high_water([&clock, &frequency] { catenae_probe::probe_process(clock, frequency); });
    std::printf("CATENAE_STACK reset %lu\n", static_cast<unsigned long>(reset));
    std::printf("CATENAE_STACK process %lu\n", static_cast<unsigned long>(process));
    const std::size_t state = sizeof(catenae::state_of<decltype(catenae_probe::s_lfo)>);
    std::printf("CATENAE_SIZEOF state %lu\n", static_cast<unsigned long>(state));
    const bool ok = reset < catenae_probe::paint_bytes && process < catenae_probe::paint_bytes;
    std::printf("CATENAE_PROBE_DONE ok=%d\n", ok ? 1 : 0);
#else
    catenae_probe::probe_reset();
    catenae_probe::probe_process(clock, frequency);
#endif
    return 0;
}
