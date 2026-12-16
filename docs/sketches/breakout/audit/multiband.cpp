// The lead's check of the audit's finding on the multiband compressor: two bands over a stereo
// signal from stages and holders catenae has today and no new one. `mix` copies the two channels
// to four, `parallel` runs a band on each pair (two cookbook sections each way at 1 kHz, a
// Linkwitz-Riley split of the fourth order, then a compressor), and `mix` sums the pairs.
//
// Copyright 2026 Timothy Place

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <type_traits>
#include <vector>

#include "catenae/biquad.h"
#include "catenae/chain.h"
#include "catenae/compressor.h"
#include "catenae/mix.h"
#include "catenae/parallel.h"

namespace {

    constexpr double rate      = 48000.0;
    constexpr double crossover = 1000.0;

    using section_type    = catenae::biquad<float, 2>;
    using compressor_type = catenae::compressor<float, 2>;

    section_type section(catenae::biquad_response response) {
        return section_type::from_spec(catenae::biquad_spec{response, crossover / rate, 0.70710678118654752, 0.0}).value();
    }

    compressor_type squash(double threshold_db) {
        // threshold, ratio 4, a hard knee, attack 1 ms, release 50 ms, no make-up
        return compressor_type::from_spec(catenae::compressor_spec{threshold_db, 4.0, 0.0, 48.0, 2400.0, 0.0}).value();
    }

    template <typename A, typename B>
    auto two_bands(const A& a, const B& b) {
        return catenae::parallel<A, B, catenae::align::by_caller>(a, b);
    }

    double rms_db(const std::vector<float>& x, std::size_t from, std::size_t to) {
        double sum = 0.0;
        for (std::size_t f = from; f < to; ++f) {
            sum += static_cast<double>(x[2 * f]) * static_cast<double>(x[2 * f]);
        }
        return 10.0 * std::log10(sum / static_cast<double>(to - from));
    }

    // A compressor's static curve at a hard knee: above T the level is T + (x - T) / R.
    double curve_db(double level_db, double threshold_db) {
        return level_db > threshold_db ? threshold_db + (level_db - threshold_db) / 4.0 : level_db;
    }

} // namespace

int main() {
    const catenae::mix<float, 2, 4> fan({1, 0, 0, 1, 1, 0, 0, 1}, 0);
    const catenae::mix<float, 4, 2> sum({1, 0, 1, 0, 0, 1, 0, 1}, 0);
    auto low  = section(catenae::biquad_response::lowpass) | section(catenae::biquad_response::lowpass);
    auto high = section(catenae::biquad_response::highpass) | section(catenae::biquad_response::highpass);
    auto low_band  = low | squash(-30.0);
    auto high_band = high | squash(-12.0);

    const auto split     = fan | two_bands(low, high) | sum;
    const auto multiband = fan | two_bands(low_band, high_band) | sum;

    static catenae::state_of<decltype(split)>         split_state{};
    static catenae::workspace_of<decltype(split)>     split_workspace{};
    static catenae::state_of<decltype(multiband)>     multiband_state{};
    static catenae::workspace_of<decltype(multiband)> multiband_workspace{};

    const std::size_t frames = 48000;
    const double      level  = 0.5;
    const double      level_db = 20.0 * std::log10(level);
    std::printf("a tone at %.2f dB peak, its RMS over the last half second, dB re the input's\n", level_db);
    for (const double hz : {50.0, 100.0, 300.0, 1000.0, 3000.0, 8000.0, 15000.0}) {
        std::vector<float> in(2 * frames);
        std::vector<float> flat(2 * frames);
        std::vector<float> squashed(2 * frames);
        for (std::size_t f = 0; f < frames; ++f) {
            const auto s  = static_cast<float>(level * std::sin(6.283185307179586 * hz / rate * static_cast<double>(f)));
            in[2 * f]     = s;
            in[2 * f + 1] = s;
        }
        split.reset(split_state);
        multiband.reset(multiband_state);
        const std::size_t wrote = split.process(split_state, split_workspace, in, flat);
        const std::size_t also  = multiband.process(multiband_state, multiband_workspace, in, squashed);
        if (wrote != frames || also != frames) {
            std::printf("a chain wrote %zu and %zu of %zu frames\n", wrote, also, frames);
            return 1;
        }
        const double reference = rms_db(in, frames / 2, frames);
        std::printf("%6.0f Hz: the split %+6.2f, the multiband %+6.2f", hz, rms_db(flat, frames / 2, frames) - reference,
                    rms_db(squashed, frames / 2, frames) - reference);
        if (hz <= 100.0) {
            std::printf(" (the low band's curve %+6.2f)", curve_db(level_db, -30.0) - level_db);
        }
        if (hz >= 8000.0) {
            std::printf(" (the high band's curve %+6.2f)", curve_db(level_db, -12.0) - level_db);
        }
        std::printf("\n");
    }
    std::printf("the multiband is a chain: configuration %zu bytes, state %zu, workspace %zu\n", sizeof(multiband),
                sizeof(multiband_state), sizeof(multiband_workspace));
    return 0;
}
