/// @file lfo_sweep.cpp
/// @brief The filter of lfo_sweep.h swept by its LFO: each callback runs the LFO's chain into a
/// buffer of cutoffs and the filter's chain with them, and a 1 kHz tone through it rises to the
/// resonance as the cutoff passes it and falls as the cutoff goes two octaves below it (guide: A
/// filter an LFO sweeps).
//
// Copyright 2026 Timothy Place

#include "lfo_sweep.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>

#include "flush_to_zero.h"

namespace {

    // ANCHOR: memory
    /// The filter as a chain of one stage, a constant; the memory of each chain, static.
    constexpr auto filter = catenae::chain(example::lfo_filter);

    CATENAE_CONSTINIT catenae::memory_of<decltype(filter)> s_filter_memory{};
    CATENAE_CONSTINIT catenae::memory_of<decltype(example::lfo)> s_lfo_memory{};
    // ANCHOR_END: memory

    // ANCHOR: callback
    /// A callback of 64 frames on the stereo bus: the LFO's cutoffs first, a frame each, then the
    /// filter with them.
    void callback(const std::array<float, 64 * 2>& in, std::array<float, 64 * 2>& out,
                  std::array<float, 64>& cutoff) noexcept {
        static constexpr std::array<float, 64> clock{};
        example::lfo.process(s_lfo_memory, clock, cutoff);
        filter.process(s_filter_memory, in, out,
                       catenae::control<example::lfo_filter_t, catenae::unit::frequency>(cutoff));
    }
    // ANCHOR_END: callback

    /// A cutoff in hertz at 48 kHz, from a fraction of Nyquist.
    double hertz(float fraction) noexcept {
        return static_cast<double>(fraction) * 24000.0;
    }

} // namespace


int main() {
#if CATENAE_FLUSH_TO_ZERO
    example::flush_subnormals_on_this_thread(); // the audio thread's, before its first callback (AOU-008)
#endif
    bool ok = true;
    filter.reset(s_filter_memory.state);
    example::lfo.reset(s_lfo_memory.state);

    // A tone of 1 kHz at -20 dB re full scale in both channels, the LFO's centre. Two of the LFO's
    // periods, 2 s each; the second is measured, a level a callback: the RMS of its last 48
    // frames, one period of the tone, in dB re the tone's.
    constexpr std::size_t  calls_a_period = 96000 / 64;
    std::array<float, 128> in{};
    std::array<float, 128> out{};
    std::array<float, 64>  cutoff{};
    double                 phase       = 0.0;
    double                 loudest     = -1000.0;
    double                 quietest    = 1000.0;
    double                 lowest      = 1e9;
    double                 highest     = 0.0;
    double                 at_loudest  = 0.0;
    double                 at_quietest = 0.0;
    for (std::size_t call = 0; call < 2 * calls_a_period; ++call) {
        for (std::size_t f = 0; f < 64; ++f) {
            const auto v  = static_cast<float>(0.1 * std::sin(phase));
            in[2 * f]     = v;
            in[2 * f + 1] = v;
            phase += 2.0 * 3.14159265358979323846 * 1000.0 / 48000.0;
        }
        callback(in, out, cutoff);
        if (call < calls_a_period) {
            continue;
        }
        double squares = 0.0;
        for (std::size_t f = 0; f < 64; ++f) {
            if (f >= 16) {
                squares += static_cast<double>(out[2 * f]) * static_cast<double>(out[2 * f]);
            }
            lowest  = std::fmin(lowest, hertz(cutoff[f]));
            highest = std::fmax(highest, hertz(cutoff[f]));
        }
        const double level = 20.0 * std::log10(std::sqrt(squares / 48.0) / (0.1 / std::sqrt(2.0)));
        if (level > loudest) {
            loudest    = level;
            at_loudest = hertz(cutoff[63]);
        }
        if (level < quietest) {
            quietest    = level;
            at_quietest = hertz(cutoff[63]);
        }
    }

    // The LFO's cutoffs: two octaves each way about 1 kHz, 250 Hz to 4 kHz.
    std::printf("cutoff: %.1f Hz to %.1f Hz\n", lowest, highest);
    ok = ok && std::fabs(lowest - 250.0) < 1.0 && std::fabs(highest - 4000.0) < 10.0;

    // The tone at the resonance, the +12.1 dB of a low-pass at Q 4, as the cutoff passes just above
    // 1 kHz; and two octaves above the cutoff at its lowest, where such a low-pass is 23.5 dB down
    // in an analogue filter, 23.6 dB in this one, whose response the bilinear transform warps.
    std::printf("tone: %+.1f dB with the cutoff at %.0f Hz, %+.1f dB at %.0f Hz\n", loudest, at_loudest, quietest,
                at_quietest);
    ok = ok && loudest > 11.0 && loudest < 12.5 && quietest > -25.0 && quietest < -22.0;

    std::printf("CATENAE_EXAMPLE_DONE ok=%d\n", ok ? 1 : 0);
    return ok ? 0 : 1;
}
