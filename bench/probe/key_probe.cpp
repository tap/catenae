/// @file key_probe.cpp
/// @brief The link-stage gate's probe image for the key (D36, PLAN.md 7.3): examples/ring_modulator.h's
/// chains, the key delayed as the input is and the input band-limited and multiplied by it, a stage of
/// the reader's own keyed by a mono key across a stereo input, in float.
//
// Copyright 2026 Timothy Place
//
// The gate (scripts/link_gate.py) refuses an image of the float profile that links a
// software-double or double-libm routine. This image's low-pass is the example's table, so no
// designer is reachable: the audio path is the key's chain, a delay, and the input's, an FIR and
// the ring modulator that reads the key.

#include <array>
#include <cstddef>

#include "call_marker.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "ring_modulator.h"

#if CATENAE_PROBE_STACK
#include <cstdio>

#include "stack_meter.h"
#endif

namespace catenae_probe {

    /// A callback's buffers, fixed extents: 64 frames of the mono key and of the stereo input.
    using key_block   = std::array<float, 64>;
    using input_block = std::array<float, 64 * 2>;

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept;
    CATENAE_PROBE_NOINLINE void probe_process(const key_block& key_in, const input_block& in,
                                              input_block& out) noexcept;

    namespace {

        CATENAE_CONSTINIT auto s_key       = example::key_path;
        CATENAE_CONSTINIT auto s_modulated = example::modulated;
        CATENAE_CONSTINIT catenae::memory_of<decltype(s_key)> s_key_memory{};
        CATENAE_CONSTINIT catenae::memory_of<decltype(s_modulated)> s_modulated_memory{};

    } // namespace

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept {
        s_key.reset(s_key_memory.state);
        s_modulated.reset(s_modulated_memory.state);
    }

    /// The audio thread's callback: the key through its delay, then the input times it.
    CATENAE_PROBE_NOINLINE void probe_process(const key_block& key_in, const input_block& in,
                                              input_block& out) noexcept {
        key_block key{};
        s_key.process(s_key_memory, key_in, key);
        s_modulated.process(s_modulated_memory, in, out, catenae::key<example::ring_t>(key));
    }

} // namespace catenae_probe


int main() {
    catenae_probe::key_block   key{};
    catenae_probe::input_block in{};
    catenae_probe::input_block out{};
    key.fill(0.25f);
    in.fill(0.25f);
#if CATENAE_PROBE_STACK
    const std::size_t reset = catenae_probe::high_water([] { catenae_probe::probe_reset(); });
    const std::size_t process =
        catenae_probe::high_water([&key, &in, &out] { catenae_probe::probe_process(key, in, out); });
    std::printf("CATENAE_STACK reset %lu\n", static_cast<unsigned long>(reset));
    std::printf("CATENAE_STACK process %lu\n", static_cast<unsigned long>(process));
    const std::size_t state         = sizeof(catenae::state_of<decltype(catenae_probe::s_modulated)>);
    const std::size_t configuration = sizeof(catenae_probe::s_modulated);
    std::printf("CATENAE_SIZEOF state %lu\n", static_cast<unsigned long>(state));
    std::printf("CATENAE_SIZEOF configuration %lu\n", static_cast<unsigned long>(configuration));
    const bool ok = reset < catenae_probe::paint_bytes && process < catenae_probe::paint_bytes;
    std::printf("CATENAE_PROBE_DONE ok=%d\n", ok ? 1 : 0);
#else
    catenae_probe::probe_reset();
    catenae_probe::probe_process(key, in, out);
#endif
    return 0;
}
