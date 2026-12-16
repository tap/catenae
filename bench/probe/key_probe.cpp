/// @file key_probe.cpp
/// @brief The link-stage gate's probe image for the key (D36, PLAN.md 7.3): examples/ducking.h's
/// voice, its rumble cut, de-essed through a high-pass and held under a ceiling, and the music
/// ducked by it, a compressor keyed by the voice, in float.
//
// Copyright 2026 Timothy Place
//
// The gate (scripts/link_gate.py) refuses an image of the float profile that links a
// software-double or double-libm routine. This image's designs are the example's tables, so no
// designer is reachable: the audio path is the voice's chain, whose de-esser detects a copy of
// its input through a biquad, and the music's, whose ducker reads the voice as its key.

#include <array>
#include <cstddef>

#include "call_marker.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "ducking.h"

#if CATENAE_PROBE_STACK
#include <cstdio>

#include "stack_meter.h"
#endif

namespace catenae_probe {

    /// A callback's buffers, fixed extents: 64 frames of the mono voice and of the stereo music.
    using voice_block = std::array<float, 64>;
    using music_block = std::array<float, 64 * 2>;

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept;
    CATENAE_PROBE_NOINLINE void probe_process(const voice_block& voice_in, const music_block& in,
                                              music_block& out) noexcept;

    namespace {

        CATENAE_CONSTINIT auto s_voice = example::voice_path;
        CATENAE_CONSTINIT auto s_music = example::music_bus;
        CATENAE_CONSTINIT catenae::memory_of<decltype(s_voice)> s_voice_memory{};
        CATENAE_CONSTINIT catenae::memory_of<decltype(s_music)> s_music_memory{};

    } // namespace

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept {
        s_voice.reset(s_voice_memory.state);
        s_music.reset(s_music_memory.state);
    }

    /// The audio thread's callback: the voice, then the music keyed by it.
    CATENAE_PROBE_NOINLINE void probe_process(const voice_block& voice_in, const music_block& in,
                                              music_block& out) noexcept {
        voice_block voice{};
        s_voice.process(s_voice_memory, voice_in, voice);
        s_music.process(s_music_memory, in, out, catenae::key<example::ducker_t>(voice));
    }

} // namespace catenae_probe


int main() {
    catenae_probe::voice_block voice{};
    catenae_probe::music_block in{};
    catenae_probe::music_block out{};
    voice.fill(0.25f);
    in.fill(0.25f);
#if CATENAE_PROBE_STACK
    const std::size_t reset = catenae_probe::high_water([] { catenae_probe::probe_reset(); });
    const std::size_t process =
        catenae_probe::high_water([&voice, &in, &out] { catenae_probe::probe_process(voice, in, out); });
    std::printf("CATENAE_STACK reset %lu\n", static_cast<unsigned long>(reset));
    std::printf("CATENAE_STACK process %lu\n", static_cast<unsigned long>(process));
    const std::size_t state  = sizeof(catenae::state_of<decltype(catenae_probe::s_music)>);
    const std::size_t design = sizeof(example::duck_design);
    std::printf("CATENAE_SIZEOF state %lu\n", static_cast<unsigned long>(state));
    std::printf("CATENAE_SIZEOF design %lu\n", static_cast<unsigned long>(design));
    const bool ok = reset < catenae_probe::paint_bytes && process < catenae_probe::paint_bytes;
    std::printf("CATENAE_PROBE_DONE ok=%d\n", ok ? 1 : 0);
#else
    catenae_probe::probe_reset();
    catenae_probe::probe_process(voice, in, out);
#endif
    return 0;
}
