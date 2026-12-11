/// @file oscillator_probe.cpp
/// @brief The link-stage gate's probe image for the oscillator (D36, PLAN.md 7.3): a voice, a
/// synced saw under a frequency control whose sync source is a phasor, and a free pulse, stereo,
/// in float.
//
// Copyright 2026 Timothy Place
//
// The gate (scripts/link_gate.py) refuses an image of the float profile that links a
// software-double or double-libm routine. This image's designs are constants, so their double
// members are realised at compile time; the controls are converted from their bits and the edges
// found in integers, and the path calls no maths library at all. A design made at run time is
// the fixture bench/link_gate/oscillator_retuned.cpp's.

#include <array>
#include <cstddef>

#include "call_marker.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/emit.h"
#include "catenae/named.h"
#include "catenae/oscillator.h"
#include "catenae/phasor.h"

#if CATENAE_PROBE_STACK
#include <cstdio>

#include "stack_meter.h"
#endif

namespace catenae_probe {

    /// A callback's buffer, a fixed extent: 64 stereo frames, and 64 frames of a mono control.
    using stereo  = std::array<float, 64 * 2>;
    using control = std::array<float, 64>;

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept;
    CATENAE_PROBE_NOINLINE void probe_voice(const control& frequency, control& source, stereo& out) noexcept;
    CATENAE_PROBE_NOINLINE void probe_free(stereo& out) noexcept;

    namespace {

        struct voice;

        using synced_t =
            catenae::oscillator<float, 2, catenae::oscillator_control::frequency | catenae::oscillator_control::sync>;

        /// The sync source at 110 Hz of 48 kHz.
        constexpr auto s_source = catenae::chain(catenae::emit{catenae::phasor<float>{110.0 / 48000.0}});

        /// The synced saw, its frequency a control.
        constexpr auto s_voice = catenae::chain(catenae::name<voice>(catenae::emit{
            synced_t{catenae::oscillator_design<float>{}.with_frequency(440.0 / 48000.0).with_amplitude(0.5f)}}));

        /// A free pulse of width 0.3 at 220 Hz.
        constexpr auto s_free = catenae::chain(catenae::emit{catenae::oscillator<float, 2>{
            catenae::oscillator_design<float>{catenae::oscillator_shape::pulse, 220.0 / 48000.0, 0.5f, 0.0, 0.3}}});

        CATENAE_CONSTINIT catenae::memory_of<decltype(s_source)> s_source_memory{};
        CATENAE_CONSTINIT catenae::memory_of<decltype(s_voice)> s_voice_memory{};
        CATENAE_CONSTINIT catenae::memory_of<decltype(s_free)> s_free_memory{};

    } // namespace

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept {
        s_source.reset(s_source_memory.state);
        s_voice.reset(s_voice_memory.state);
        s_free.reset(s_free_memory.state);
    }

    CATENAE_PROBE_NOINLINE void probe_voice(const control& frequency, control& source, stereo& out) noexcept {
        s_source.process(s_source_memory, source, source);
        s_voice.process(s_voice_memory, out, out, catenae::control<voice, catenae::unit::frequency>(frequency),
                        catenae::control<voice, catenae::unit::phase>(source));
    }

    CATENAE_PROBE_NOINLINE void probe_free(stereo& out) noexcept {
        s_free.process(s_free_memory, out, out);
    }

} // namespace catenae_probe


int main() {
    catenae_probe::control frequency{};
    frequency.fill(0.05f);
    catenae_probe::control source{};
    catenae_probe::stereo  out{};
#if CATENAE_PROBE_STACK
    const std::size_t reset = catenae_probe::high_water([] { catenae_probe::probe_reset(); });
    const std::size_t voice =
        catenae_probe::high_water([&frequency, &source, &out] { catenae_probe::probe_voice(frequency, source, out); });
    const std::size_t free = catenae_probe::high_water([&out] { catenae_probe::probe_free(out); });
    std::printf("CATENAE_STACK reset %lu\n", static_cast<unsigned long>(reset));
    std::printf("CATENAE_STACK voice %lu\n", static_cast<unsigned long>(voice));
    std::printf("CATENAE_STACK free %lu\n", static_cast<unsigned long>(free));
    const std::size_t voice_state = sizeof(catenae::state_of<decltype(catenae_probe::s_voice)>);
    const std::size_t free_state  = sizeof(catenae::state_of<decltype(catenae_probe::s_free)>);
    std::printf("CATENAE_SIZEOF voice_state %lu\n", static_cast<unsigned long>(voice_state));
    std::printf("CATENAE_SIZEOF free_state %lu\n", static_cast<unsigned long>(free_state));
    const bool ok =
        reset < catenae_probe::paint_bytes && voice < catenae_probe::paint_bytes && free < catenae_probe::paint_bytes;
    std::printf("CATENAE_PROBE_DONE ok=%d\n", ok ? 1 : 0);
#else
    catenae_probe::probe_reset();
    catenae_probe::probe_voice(frequency, source, out);
    catenae_probe::probe_free(out);
#endif
    return 0;
}
