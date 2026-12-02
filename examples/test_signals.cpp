/// @file test_signals.cpp
/// @brief Generators in a chain: pink noise at a set level and crest factor at the head of one,
/// a pilot tone added under a programme, a click that reads a latency, and a tone onto a
/// 16-bit path (guide: Test signals).
// Copyright 2026 Timothy Place and the catenae contributors
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <type_traits>

#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/convert.h"
#include "catenae/delay.h"
#include "catenae/emit.h"
#include "catenae/gain.h"
#include "catenae/impulse_train.h"
#include "catenae/inject.h"
#include "catenae/pink_noise.h"
#include "catenae/tone.h"

namespace {

    // ANCHOR: source
    // A stereo noise source: pink noise at the head of a chain, then a level that ramps. The
    // emit's input is only its clock, and every stage is in place, so the chain runs over the
    // buffer it fills.
    CATENAE_CONSTINIT auto s_source = catenae::emit{catenae::pink_noise<2>{}} | catenae::gain<2>{1.0f, 96};
    using source_t                  = std::remove_cv_t<decltype(s_source)>;
    CATENAE_CONSTINIT catenae::memory_of<source_t> s_source_memory{};

    // Off the audio path, once: the level and the crest factor are a design, which can fail.
    bool design_the_source(double rms, double crest_db) noexcept {
        const auto made = catenae::pink_noise_design<float>::make({rms, crest_db});
        if (!made) {
            return false;
        }
        s_source.stage<0>().generator().set_design(*made);
        s_source.reset(s_source_memory.state);
        return true;
    }

    void noise_callback(std::array<float, 64 * 2>& out) noexcept {
        static_cast<void>(s_source.process(s_source_memory, out, out));
    }
    // ANCHOR_END: source

    // ANCHOR: pilot
    // A pilot tone under a programme: 1 kHz at 48 kHz, 60 dB below full scale, added to whatever
    // passes through.
    constexpr auto with_pilot = catenae::gain<2>{0.5f, 0} | catenae::inject{catenae::tone<2>{1000.0 / 48000.0, 0.001f}};
    using with_pilot_t        = std::remove_cv_t<decltype(with_pilot)>;
    CATENAE_CONSTINIT catenae::memory_of<with_pilot_t> s_pilot_memory{};
    // ANCHOR_END: pilot

    // ANCHOR: click
    // A click through a chain reads its latency: one impulse, then the chain under test.
    constexpr auto clicked = catenae::emit{catenae::impulse_train<2>{}} | catenae::delay<2, 32>{};
    using clicked_t        = std::remove_cv_t<decltype(clicked)>;
    static_assert(clicked_t::exact_latency.up == 32, "what the click should find");
    CATENAE_CONSTINIT catenae::memory_of<clicked_t> s_click_memory{};
    // ANCHOR_END: click

    // ANCHOR: sixteen
    // A full-scale tone onto a 16-bit path. The chain is not in place (float in, q15 out), so it
    // is given a block of floats as its clock; what they hold is never read.
    constexpr auto to_sixteen =
        catenae::emit{catenae::tone<1>{1.0 / 64.0, 1.0f}} | catenae::convert<float, catenae::q15, 1>{};
    using to_sixteen_t = std::remove_cv_t<decltype(to_sixteen)>;
    CATENAE_CONSTINIT catenae::memory_of<to_sixteen_t> s_sixteen_memory{};

    void sixteen_callback(std::array<std::int16_t, 64>& out) noexcept {
        static constexpr std::array<float, 64> clock{};
        static_cast<void>(to_sixteen.process(s_sixteen_memory, clock, out));
    }
    // ANCHOR_END: sixteen

    /// The RMS and the largest magnitude of the left channel over `blocks` callbacks.
    void measure(std::size_t blocks, double& rms, double& peak) {
        std::array<float, 64 * 2> out{};
        double                    squares = 0.0;
        peak                              = 0.0;
        for (std::size_t b = 0; b < blocks; ++b) {
            noise_callback(out);
            for (std::size_t f = 0; f < 64; ++f) {
                const auto v = static_cast<double>(out[2 * f]);
                squares += v * v;
                peak = std::fmax(peak, std::fabs(v));
            }
        }
        rms = std::sqrt(squares / static_cast<double>(64 * blocks));
    }

} // namespace

int main() {
    bool ok = true;

    // The source at -20 dB re full scale and a crest factor of 6 dB, over 2^16 frames.
    ok          = ok && design_the_source(0.1, 6.0);
    double rms  = 0.0;
    double peak = 0.0;
    measure(1024, rms, peak);
    const double level_db = 20.0 * std::log10(rms);
    const double crest_db = 20.0 * std::log10(peak / rms);
    std::printf("pink noise, 0.1 RMS at 6 dB: RMS %.2f dB re full scale, peak %.4f, crest factor %.2f dB\n", level_db,
                peak, crest_db);
    ok = ok && std::fabs(level_db + 20.0) < 0.5 && std::fabs(crest_db - 6.0) < 0.5;
    // The largest sample is the design's peak: the clip is reached, and nothing passes it.
    const auto clip = static_cast<double>(s_source.stage<0>().generator().peak());
    ok              = ok && !(peak < clip) && !(peak > clip);

    // A crest factor outside 3 to 12 dB is refused, and nothing changes.
    ok = ok && !design_the_source(0.1, 2.0);

    // The pilot under a programme of 0.25 on both channels: half of it, plus the tone.
    with_pilot.reset(s_pilot_memory.state);
    std::array<float, 64 * 2> programme{};
    programme.fill(0.25f);
    std::array<float, 64 * 2> sum{};
    static_cast<void>(with_pilot.process(s_pilot_memory, programme, sum));
    double pilot_peak = 0.0;
    for (std::size_t f = 0; f < 64; ++f) {
        pilot_peak = std::fmax(pilot_peak, std::fabs(static_cast<double>(sum[2 * f]) - 0.125));
    }
    std::printf("pilot under a programme: the output is half the programme within %.6f\n", pilot_peak);
    ok = ok && pilot_peak < 0.00101 && pilot_peak > 0.00099;

    // The click: where it comes out is the chain's latency.
    clicked.reset(s_click_memory.state);
    std::array<float, 64 * 2> block{};
    static_cast<void>(clicked.process(s_click_memory, block, block));
    std::size_t found = 64;
    for (std::size_t f = 0; f < 64; ++f) {
        if (block[2 * f] > 0.0f) {
            found = found == 64 ? f : found;
        }
    }
    std::printf("click through a 32-frame delay: found at frame %u\n", static_cast<unsigned>(found));
    ok = ok && found == 32;

    // The tone at 16 bits: a period of 64 frames, its crest at frame 16 saturated at +1.0 (32767)
    // and its trough at frame 48 the format's -1.0 (-32768).
    to_sixteen.reset(s_sixteen_memory.state);
    std::array<std::int16_t, 64> sixteen{};
    sixteen_callback(sixteen);
    std::printf("tone at 16 bits: frames 0, 16, 32, 48 are %d %d %d %d\n", static_cast<int>(sixteen[0]),
                static_cast<int>(sixteen[16]), static_cast<int>(sixteen[32]), static_cast<int>(sixteen[48]));
    ok = ok && sixteen[0] == 0 && sixteen[16] == 32767 && sixteen[32] == 0 && sixteen[48] == -32768;

    std::printf("CATENAE_EXAMPLE_DONE ok=%d\n", ok ? 1 : 0);
    return ok ? 0 : 1;
}
