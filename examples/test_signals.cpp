/// @file test_signals.cpp
/// @brief The chains of test_signals.h run: pink noise at a set level and crest factor at the
/// head of one, a pilot tone added under a programme, a click that reads a latency, and a tone
/// onto a 16-bit path (guide: Test signals).
//
// Copyright 2026 Timothy Place

#include "test_signals.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <type_traits>

namespace {

    // ANCHOR: design
    // The source the callback runs: a copy of the constant, since its design is set at run time.
    CATENAE_CONSTINIT std::remove_const_t<example::noise_source_t> s_source = example::noise_source;
    CATENAE_CONSTINIT catenae::memory_of<example::noise_source_t> s_source_memory{};

    // Off the audio path, once: the level and the crest factor are a spec, whose design can fail.
    bool design_the_source(double rms, double crest_db) noexcept {
        const auto spec = catenae::pink_noise_spec{}.with_rms(rms).with_crest_db(crest_db);
        const auto made = catenae::pink_noise_design<float>::from_spec(spec);
        if (!made) {
            return false;
        }
        s_source.stage<example::noise>().generator().set_design(*made);
        s_source.reset(s_source_memory.state);
        return true;
    }

    void noise_callback(std::array<float, 64 * 2>& out) noexcept {
        s_source.process(s_source_memory, out, out);
    }

    // ANCHOR_END: design

    CATENAE_CONSTINIT catenae::memory_of<example::with_pilot_t> s_pilot_memory{};
    CATENAE_CONSTINIT catenae::memory_of<example::clicked_t> s_click_memory{};

    // ANCHOR: sixteen_callback
    CATENAE_CONSTINIT catenae::memory_of<example::to_sixteen_t> s_sixteen_memory{};

    void sixteen_callback(std::array<std::int16_t, 64>& out) noexcept {
        static constexpr std::array<float, 64> clock{};
        example::to_sixteen.process(s_sixteen_memory, clock, out);
    }

    // ANCHOR_END: sixteen_callback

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
    const auto clip = static_cast<double>(s_source.stage<example::noise>().generator().peak());
    ok              = ok && !(peak < clip) && !(peak > clip);

    // A crest factor outside 3 to 12 dB is refused, and nothing changes.
    ok = ok && !design_the_source(0.1, 2.0);

    // The pilot under a programme of 0.25 on both channels: half of it, plus the tone.
    example::with_pilot.reset(s_pilot_memory.state);
    std::array<float, 64 * 2> programme{};
    programme.fill(0.25f);
    std::array<float, 64 * 2> sum{};
    example::with_pilot.process(s_pilot_memory, programme, sum);
    double pilot_peak = 0.0;
    for (std::size_t f = 0; f < 64; ++f) {
        pilot_peak = std::fmax(pilot_peak, std::fabs(static_cast<double>(sum[2 * f]) - 0.125));
    }
    std::printf("pilot under a programme: the output is half the programme within %.6f\n", pilot_peak);
    ok = ok && pilot_peak < 0.00101 && pilot_peak > 0.00099;

    // The click: where it comes out is the chain's latency.
    example::clicked.reset(s_click_memory.state);
    std::array<float, 64 * 2> block{};
    example::clicked.process(s_click_memory, block, block);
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
    example::to_sixteen.reset(s_sixteen_memory.state);
    std::array<std::int16_t, 64> sixteen{};
    sixteen_callback(sixteen);
    std::printf("tone at 16 bits: frames 0, 16, 32, 48 are %d %d %d %d\n", static_cast<int>(sixteen[0]),
                static_cast<int>(sixteen[16]), static_cast<int>(sixteen[32]), static_cast<int>(sixteen[48]));
    ok = ok && sixteen[0] == 0 && sixteen[16] == 32767 && sixteen[32] == 0 && sixteen[48] == -32768;

    std::printf("CATENAE_EXAMPLE_DONE ok=%d\n", ok ? 1 : 0);
    return ok ? 0 : 1;
}
