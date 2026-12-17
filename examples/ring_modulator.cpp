/// @file ring_modulator.cpp
/// @brief The ring modulator of ring_modulator.h in a callback: the key delayed by its chain, the
/// input band-limited and multiplied by it; a stereo chord times a 6 kHz key holds the sums and
/// differences and neither the chord nor the key, and a flush is silence (guide: A key).
//
// Copyright 2026 Timothy Place

#include "ring_modulator.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>

#include "catenae/compiler.h"

namespace {

    // ANCHOR: memory
    /// The memory of each chain, static.
    CATENAE_CONSTINIT catenae::memory_of<example::modulated_t> s_modulated{};
    CATENAE_CONSTINIT catenae::memory_of<example::key_path_t> s_key{};
    // ANCHOR_END: memory

    // ANCHOR: callback
    /// A callback of 64 frames: the key through its delay first, then the input times it.
    void callback(const std::array<float, 64>& key_in, const std::array<float, 64 * 2>& in, std::array<float, 64>& key,
                  std::array<float, 64 * 2>& out) noexcept {
        example::key_path.process(s_key, key_in, key);
        example::modulated.process(s_modulated, in, out, catenae::key<example::ring_t>(key));
    }
    // ANCHOR_END: callback

    constexpr double k_pi = 3.14159265358979323846;

    /// A tone's amplitude at `hz` in `frames` values of one channel of `x`, every `stride`-th from
    /// `first`: the DFT's bin there, by Goertzel's recurrence, times 2 / frames. The window holds a
    /// whole number of the tone's periods, so a steady tone at another bin adds nothing.
    double amplitude(const float* x, std::size_t first, std::size_t stride, std::size_t frames, double hz) {
        const double w  = 2.0 * k_pi * hz / 48000.0;
        const double c  = 2.0 * std::cos(w);
        double       s1 = 0.0;
        double       s2 = 0.0;
        for (std::size_t n = 0; n < frames; ++n) {
            const double s0 = static_cast<double>(x[first + n * stride]) + c * s1 - s2;
            s2              = s1;
            s1              = s0;
        }
        const double re = s1 - s2 * std::cos(w);
        const double im = s2 * std::sin(w);
        return 2.0 * std::sqrt(re * re + im * im) / static_cast<double>(frames);
    }

    double db(double a) {
        return 20.0 * std::log10(a);
    }

} // namespace


int main() {
    bool ok = true;
    example::modulated.reset(s_modulated.state);
    example::key_path.reset(s_key.state);

    // The key reaches the ring modulator as late as the input does: the low-pass's 31 frames.
    const float input_late = example::modulated.latency_before<example::ring_t>().nominal;
    const float key_late   = example::key_path.latency().nominal;
    std::printf("the input reaches the ring modulator %.0f frames late; the key %.0f\n",
                static_cast<double>(input_late), static_cast<double>(key_late));
    ok = ok && std::fabs(input_late - key_late) < 0.5f;

    // A second: 440 Hz on the left and 660 Hz on the right at half of full scale, each with a
    // partial at 20 kHz a tenth as loud, times a full-scale key at 6 kHz. The last 4,800 frames
    // are kept, a tenth of a second, a whole number of periods of every tone measured.
    std::array<float, 64>          key_in{};
    std::array<float, 128>         in{};
    std::array<float, 64>          key{};
    std::array<float, 128>         out{};
    static std::array<float, 9600> kept{};
    for (std::size_t call = 0; call < 48000 / 64; ++call) {
        for (std::size_t f = 0; f < 64; ++f) {
            const double t   = static_cast<double>(call * 64 + f) / 48000.0;
            const double air = 0.05 * std::sin(2.0 * k_pi * 20000.0 * t);
            in[2 * f]        = static_cast<float>(0.5 * std::sin(2.0 * k_pi * 440.0 * t) + air);
            in[2 * f + 1]    = static_cast<float>(0.5 * std::sin(2.0 * k_pi * 660.0 * t) + air);
            key_in[f]        = static_cast<float>(std::sin(2.0 * k_pi * 6000.0 * t));
        }
        callback(key_in, in, key, out);
        if (call >= (48000 - 4800) / 64) {
            for (std::size_t i = 0; i < 128; ++i) {
                kept[(call - (48000 - 4800) / 64) * 128 + i] = out[i];
            }
        }
    }

    // Each channel's sum and difference with the key, each at half the product of the two
    // amplitudes, 0.25 or -12.04 dB re full scale; and neither the chord's tone nor the key.
    const double left_sum   = db(amplitude(kept.data(), 0, 2, 4800, 6440.0));
    const double left_diff  = db(amplitude(kept.data(), 0, 2, 4800, 5560.0));
    const double right_sum  = db(amplitude(kept.data(), 1, 2, 4800, 6660.0));
    const double right_diff = db(amplitude(kept.data(), 1, 2, 4800, 5340.0));
    std::printf("left: %+.2f dB at 6440 Hz, %+.2f at 5560; right: %+.2f at 6660, %+.2f at 5340\n", left_sum, left_diff,
                right_sum, right_diff);
    for (const double d : {left_sum, left_diff, right_sum, right_diff}) {
        ok = ok && std::fabs(d - db(0.25)) < 0.05;
    }
    const double chord   = db(amplitude(kept.data(), 0, 2, 4800, 440.0));
    const double carrier = db(amplitude(kept.data(), 0, 2, 4800, 6000.0));
    std::printf("left: %+.1f dB at 440 Hz, %+.1f at 6000\n", chord, carrier);
    ok = ok && chord < -100.0 && carrier < -100.0;

    // The partial at 20 kHz, low-passed 80 dB down before the key: its difference at 14 kHz, and
    // its sum at 26 kHz, which would have folded to 22 kHz, are each more than 100 dB down.
    const double difference = db(amplitude(kept.data(), 0, 2, 4800, 14000.0));
    const double folded     = db(amplitude(kept.data(), 0, 2, 4800, 22000.0));
    std::printf("left: %+.1f dB at 14 kHz, %+.1f at 22 kHz\n", difference, folded);
    ok = ok && difference < -100.0 && folded < -100.0;

    // A flush: the low-pass's tail reaches the ring modulator held, its key silent, and what
    // leaves is silence.
    std::array<float, 128 * 2> tail{};
    tail.fill(1.0f);
    const std::size_t written = example::modulated.flush(s_modulated, catenae::span<float>(tail));
    bool              silent  = true;
    for (std::size_t i = 0; i < written * 2; ++i) {
        silent = silent && std::fpclassify(tail[i]) == FP_ZERO;
    }
    std::printf("a flush writes %lu frames, %s\n", static_cast<unsigned long>(written),
                silent ? "all silent" : "NOT silent");
    ok = ok && written > 0 && silent;

    std::printf("CATENAE_EXAMPLE_DONE ok=%d\n", ok ? 1 : 0);
    return ok ? 0 : 1;
}
