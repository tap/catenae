// Copyright 2026 Timothy Place and the catenae contributors
//
// SampleRateTap's asynchronous converter in the scenario of examples/two_clocks.cpp and
// notebooks/two_clocks.ipynb: stereo float on the balanced profile, a target of 128 frames, a
// 997 Hz sine at half of full scale pushed 48 frames at a time at 48 kHz (1 + 200e-6) and pulled
// 64 at a time at 48 kHz, for 60 s. It prints the converter's state over the last 20 s, the
// range of its estimate there, and the last second's SNR after the battery's tracked sine fit
// (tests/support/async_sine_fit.h, shared). The guide's Two clocks quotes it beside catenae's
// converter in the same scenario. Built and run out of tree, as tools/reference/srt_async_quality.cpp is:
//
//   g++-13 -std=c++20 -O2 -ffp-contract=off -I SampleRateTap/async/include
//          -I dsptap-4b30a02/include -I tests/support tools/reference/srt_async_blocks.cpp -o blocks
//   ./blocks
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <vector>

#include "async_sine_fit.h"
#include "tap/sr/async/converter.h"

namespace {

    namespace as = tap::sr::async;
    namespace af = catenae_test::async_fit;

    constexpr double      k_rate    = 48000.0;
    constexpr double      k_ppm     = 200.0;
    constexpr std::size_t k_push    = 48;
    constexpr std::size_t k_pull    = 64;
    constexpr double      k_seconds = 60.0;

} // namespace

int main() {
    as::config cfg;
    cfg.filter                = as::filter_spec::balanced();
    cfg.target_latency_frames = 128;
    as::basic_converter<float, 2> c(cfg);
    const double                  in_rate = k_rate * (1.0 + k_ppm * 1e-6);
    std::vector<float>            in(k_push * 2);
    std::vector<float>            out(k_pull * 2);
    std::vector<double>           kept;
    double                        t_in = 0.0, t_out = 0.0, low = 1e9, high = -1e9;
    std::size_t                   k = 0, pulls = 0, acquiring = 0, locked = 0;
    while (t_out < k_seconds) {
        if (t_in <= t_out) {
            for (std::size_t i = 0; i < k_push; ++i, ++k) {
                const auto v =
                    static_cast<float>(0.5 * std::sin(2.0 * af::pi * 997.0 * static_cast<double>(k) / in_rate));
                in[2 * i]     = v;
                in[2 * i + 1] = v;
            }
            static_cast<void>(c.push(in.data(), k_push));
            t_in += static_cast<double>(k_push) / in_rate;
            continue;
        }
        static_cast<void>(c.pull(out.data(), k_pull));
        t_out += static_cast<double>(k_pull) / k_rate;
        if (t_out > k_seconds - 20.0) {
            const as::converter_status s = c.status();
            low                          = std::fmin(low, s.ppm);
            high                         = std::fmax(high, s.ppm);
            ++pulls;
            acquiring += s.state == as::converter_state::acquiring ? 1u : 0u;
            locked += s.state == as::converter_state::locked ? 1u : 0u;
        }
        if (t_out > k_seconds - 1.0) {
            for (std::size_t i = 0; i < k_pull; ++i) {
                kept.push_back(static_cast<double>(out[2 * i]));
            }
        }
    }
    kept.resize(static_cast<std::size_t>(k_rate));
    const af::sine_fit         fit = af::fit_sine_tracked(kept, 997.0 / k_rate);
    const as::converter_status s   = c.status();
    std::printf(
        "SampleRateTap, 48 beside 64, %+.0f ppm, the last 20 s of %.0f: %zu of %zu pulls acquiring, %zu locked; "
        "estimate %+.2f to %+.2f ppm; %.2f dB over the last second; %llu underruns, %llu overruns, %llu resyncs\n",
        k_ppm, k_seconds, acquiring, pulls, locked, low, high, af::snr_db(fit),
        static_cast<unsigned long long>(s.underruns), static_cast<unsigned long long>(s.overruns),
        static_cast<unsigned long long>(s.resyncs));
    return 0;
}
