/// @file ducking.cpp
/// @brief The voice-over of ducking.h: each callback runs the voice's chain, then the music's with
/// the voice as its key, then mixes the two; a tone under half-seconds of a vowel falls by some 28
/// dB while the vowel sounds and climbs back to within 6 dB of itself in each pause (guide: Ducking and de-essing).
//
// Copyright 2026 Timothy Place

#include "ducking.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>

#include "flush_to_zero.h"

namespace {

    // ANCHOR: memory
    /// The memory of each chain, static.
    CATENAE_CONSTINIT catenae::memory_of<example::voice_path_t> s_voice_memory{};
    CATENAE_CONSTINIT catenae::memory_of<example::music_bus_t> s_music_memory{};
    // ANCHOR_END: memory

    // ANCHOR: callback
    /// A callback of 64 frames: the voice first, then the music keyed by it, then the mix, the voice
    /// in both of the music's channels.
    void callback(const std::array<float, 64>& voice_in, const std::array<float, 64 * 2>& music_in,
                  std::array<float, 64>& voice, std::array<float, 64 * 2>& music,
                  std::array<float, 64 * 2>& out) noexcept {
        example::voice_path.process(s_voice_memory, voice_in, voice);
        example::music_bus.process(s_music_memory, music_in, music, catenae::key<example::ducker_t>(voice));
        for (std::size_t f = 0; f < 64; ++f) {
            out[2 * f]     = music[2 * f] + voice[f];
            out[2 * f + 1] = music[2 * f + 1] + voice[f];
        }
    }
    // ANCHOR_END: callback

    constexpr double k_pi = 3.14159265358979323846;

    /// A vowel: a sawtooth's spectrum, a 180 Hz fundamental's first twelve harmonics each 1/h, its
    /// peak 0.216, on for the first half of each second and silent for the second.
    float vowel(std::size_t frame) noexcept {
        if (frame % 48000 >= 24000) {
            return 0.0f;
        }
        double s = 0.0;
        for (int h = 1; h <= 12; ++h) {
            s += std::sin(2.0 * k_pi * 180.0 * h * static_cast<double>(frame) / 48000.0) / h;
        }
        return static_cast<float>(0.125 * s);
    }

} // namespace


int main() {
#if CATENAE_FLUSH_TO_ZERO
    example::flush_subnormals_on_this_thread(); // the audio thread's, before its first callback (AOU-008)
#endif
    bool ok = true;
    example::voice_path.reset(s_voice_memory.state);
    example::music_bus.reset(s_music_memory.state);

    // The voice reaches the ducker as late as the music does: its ceiling's look-ahead, beside a
    // high-pass whose delay at its passband is a small fraction of a frame.
    const double voice_late = static_cast<double>(example::voice_path.latency().nominal);
    const double music_late = static_cast<double>(example::music_bus.latency_before<example::ducker_t>().nominal);
    std::printf("the voice leaves %.2f frames late; the music reaches the ducker %.2f late\n", voice_late, music_late);
    ok = ok && std::fabs(voice_late - music_late) < 0.5;

    // Three seconds: the vowel of each second's first half over a tone of 1 kHz at -20 dB re full
    // scale. A level a callback: the RMS of the music's last 48 frames, one period of the tone, in
    // dB re the tone's. The third second is measured, at the end of its vowel and of its pause.
    std::array<float, 64>  voice_in{};
    std::array<float, 128> music_in{};
    std::array<float, 64>  voice{};
    std::array<float, 128> music{};
    std::array<float, 128> out{};
    double                 speaking = 0.0;
    double                 paused   = 0.0;
    double                 loudest  = 0.0;
    double                 peak     = 0.0;
    for (std::size_t call = 0; call < 3 * 48000 / 64; ++call) {
        for (std::size_t f = 0; f < 64; ++f) {
            const std::size_t frame = call * 64 + f;
            const auto        tone =
                static_cast<float>(0.1 * std::sin(2.0 * k_pi * 1000.0 * static_cast<double>(frame) / 48000.0));
            voice_in[f]         = vowel(frame);
            music_in[2 * f]     = tone;
            music_in[2 * f + 1] = tone;
        }
        callback(voice_in, music_in, voice, music, out);
        double squares = 0.0;
        for (std::size_t f = 16; f < 64; ++f) {
            squares += static_cast<double>(music[2 * f]) * static_cast<double>(music[2 * f]);
            loudest = std::fmax(loudest, std::fabs(static_cast<double>(out[2 * f])));
        }
        for (const float v : voice) {
            peak = std::fmax(peak, std::fabs(static_cast<double>(v)));
        }
        const double level = 20.0 * std::log10(std::sqrt(squares / 48.0) / (0.1 / std::sqrt(2.0)));
        if (call == (2 * 48000 + 24000) / 64 - 1) {
            speaking = level;
        }
        if (call == 3 * 48000 / 64 - 1) {
            paused = level;
        }
    }

    // The voice as the ducker reads it: the de-esser's make-up of 3 dB has raised it, and the
    // high-pass has moved its harmonics' phases, so its peak is 0.216 no longer.
    std::printf("the voice's peak: %.3f, %+.1f dB re full scale\n", peak, 20.0 * std::log10(peak));
    ok = ok && peak > 0.35 && peak < 0.45;

    // The music under the vowel, and after the vowel's half-second pause: the ducker's release,
    // 300 ms, has brought it most of the way back.
    std::printf("the music: %+.2f dB at the end of the vowel, %+.2f dB at the end of the pause\n", speaking, paused);
    ok = ok && speaking > -30.0 && speaking < -27.0 && paused > -7.0 && paused < -4.5;

    // The mix never passes full scale: the voice is held under -1 dB and the music under it.
    std::printf("the mix's largest sample: %.3f\n", loudest);
    ok = ok && loudest < 1.0;

    std::printf("CATENAE_EXAMPLE_DONE ok=%d\n", ok ? 1 : 0);
    return ok ? 0 : 1;
}
