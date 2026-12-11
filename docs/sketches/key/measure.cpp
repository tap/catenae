// Throwaway (docs/sketches/key): what the keyed stages do, measured on the sketch over the
// library's own kernel, at 48 kHz in float unless a section says otherwise. Sections:
//
//   duck    music ducked by a voice: the depth and the times
//   deess   a de-esser: the reduction on a vowel and on a sibilant, with the filter and without
//   silent  each stage with a key that is silence
//   late    a key out of time with the audio by a latency the caller did not match
//   copy    fixed point: a level taken of q31's Q4.27 copy against q31's own
//
//   build-key/measure [SECTION...]
//
// Copyright 2026 Timothy Place

#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#include "catenae/biquad.h"
#include "key_sketch.h"

using namespace catenae;
namespace d = sketch::detect;

namespace {

constexpr double k_rate = 48000.0;
constexpr double k_pi   = 3.14159265358979323846;

double db(double x) {
    return 20.0 * std::log10(x);
}

/// The gain a stage applied to each frame: its output over its input, where the input is not
/// near zero; the stage is run with an input of a constant 1e-3 on every channel, so its output
/// is the gain times that constant.
template <typename Stage>
std::vector<double> gains(const Stage& s, std::size_t ch, const std::vector<float>* key, std::size_t frames) {
    using tr = stage_traits<Stage>;
    typename tr::state     st{};
    typename tr::workspace ws{};
    tr::reset(s, st);
    std::vector<float>  in(frames * ch, 1e-3f);
    std::vector<float>  out(frames * ch);
    std::vector<double> g(frames);
    const std::size_t   kch = key == nullptr ? 0 : key->size() / frames;
    for (std::size_t f = 0; f < frames; f += 64) {
        const std::size_t n = std::min<std::size_t>(64, frames - f);
        if constexpr (tr::has_controls) {
            s.run(st, ws, span<const float>(in.data() + f * ch, n * ch), span<float>(out.data() + f * ch, n * ch),
                  span<const float>(key->data() + f * kch, n * kch));
        }
        else {
            s.run(st, ws, span<const float>(in.data() + f * ch, n * ch), span<float>(out.data() + f * ch, n * ch));
        }
    }
    for (std::size_t f = 0; f < frames; ++f) {
        g[f] = out[f * ch] / 1e-3;
    }
    return g;
}

/// The gain of an unkeyed stage over its own input `x`: run, then out / in sample by sample,
/// averaged as a power over the frames whose input is not tiny.
template <typename Stage>
std::vector<float> run_over(const Stage& s, const std::vector<float>& x, std::size_t ch) {
    using tr = stage_traits<Stage>;
    typename tr::state     st{};
    typename tr::workspace ws{};
    tr::reset(s, st);
    std::vector<float> y(x.size());
    for (std::size_t f = 0; f < x.size() / ch; f += 64) {
        const std::size_t n = std::min<std::size_t>(64, x.size() / ch - f);
        s.run(st, ws, span<const float>(x.data() + f * ch, n * ch), span<float>(y.data() + f * ch, n * ch));
    }
    return y;
}

/// The power ratio of y to x over frames [a, b), in dB.
double ratio_db(const std::vector<float>& y, const std::vector<float>& x, std::size_t ch, std::size_t a, std::size_t b) {
    double py = 0.0;
    double px = 0.0;
    for (std::size_t i = a * ch; i < b * ch; ++i) {
        py += static_cast<double>(y[i]) * y[i];
        px += static_cast<double>(x[i]) * x[i];
    }
    return 10.0 * std::log10(py / px);
}

/// A voice: a 180 Hz pulse train's first twelve harmonics, each 1/h, the sum times `peak` / 2,
/// on for 0.5 s and off for 0.5 s, beginning on.
std::vector<float> voice(std::size_t frames, double peak) {
    std::vector<float> v(frames);
    for (std::size_t f = 0; f < frames; ++f) {
        if ((f / 24000) % 2 != 0) {
            continue;
        }
        double s = 0.0;
        for (int h = 1; h <= 12; ++h) {
            s += std::sin(2.0 * k_pi * 180.0 * h * static_cast<double>(f) / k_rate) / h;
        }
        v[f] = static_cast<float>(peak * s / 2.0);
    }
    return v;
}

void duck() {
    std::printf("duck: a compressor over music, keyed by a mono voice (threshold -40 dB, ratio 8, knee 6 dB,\n"
                "      attack 480 frames, release 14,400, no make-up); its gain, from 4 s of key\n");
    const std::size_t  frames = 4 * 48000;
    const auto         key    = voice(frames, 0.25);
    double             vpeak  = 0.0;
    for (const float v : key) {
        vpeak = std::max(vpeak, std::fabs(static_cast<double>(v)));
    }
    std::printf("  the voice's peak               %7.3f\n", vpeak);
    const auto         des    = compressor_design<float>::make(compressor_spec{-40.0, 8.0, 6.0, 480.0, 14400.0, 0.0}).value();
    const auto         g      = gains(sketch::compressor<float, 2, d::key<1>>(des), 2, &key, frames);
    // The last second: on for [2.0, 2.5) s, off for [2.5, 3.0) s.
    double             on     = g[2 * 48000 + 23999];
    double             off    = g[2 * 48000 + 47999];
    std::size_t        down   = 0;
    while (down < 24000 && db(g[2 * 48000 + down]) > db(on) + 1.0) {
        ++down;
    }
    std::size_t up = 0;
    while (up < 24000 && db(g[2 * 48000 + 24000 + up]) < -1.0) {
        ++up;
    }
    std::printf("  gain at the end of the voice  %7.2f dB\n", db(on));
    std::printf("  gain at the end of the pause  %7.2f dB\n", db(off));
    std::printf("  frames from the voice's start to within 1 dB of its depth  %zu (%.1f ms)\n", down, down / 48.0);
    std::printf("  frames from the voice's end to within 1 dB of unity        %zu (%.1f ms)\n", up, up / 48.0);
}

void deess() {
    std::printf("deess: stereo speech, a vowel (180 Hz, the voice of duck) for 0.25 s then a sibilant (white noise through\n"
                "       a band-pass at 7 kHz, Q 2) for 0.25 s, repeated; a compressor (threshold -30 dB,\n"
                "       ratio 4, knee 6, attack 48, release 2,400) detecting its input, and through a high-pass at 5 kHz,\n"
                "       Q 0.7071; the mean reduction on each over the last second, in dB\n");
    const std::size_t                    frames = 4 * 48000;
    std::vector<float>                   x(frames * 2);
    std::mt19937                         gen(7);
    std::normal_distribution<double>     n(0.0, 1.0);
    const auto bp = biquad_design<double>::make(biquad_spec{biquad_response::bandpass_peak, 7000.0 / k_rate, 2.0, 0.0}).value();
    const biquad<double, 1>              band(bp);
    stage_traits<biquad<double, 1>>::state bs{};
    no_workspace                         nw{};
    stage_traits<biquad<double, 1>>::reset(band, bs);
    for (std::size_t f = 0; f < frames; ++f) {
        const bool vowel = (f / 12000) % 2 == 0;
        double     s     = 0.0;
        if (vowel) {
            for (int h = 1; h <= 12; ++h) {
                s += std::sin(2.0 * k_pi * 180.0 * h * static_cast<double>(f) / k_rate) / h;
            }
            s *= 0.25 / 2.0;
        }
        double       w = 0.08 * n(gen);
        double       b = 0.0;
        band.run(bs, nw, span<const double>(&w, 1), span<double>(&b, 1));
        if (!vowel) {
            s = b;
        }
        x[2 * f] = x[2 * f + 1] = static_cast<float>(s);
    }
    const auto des = compressor_design<float>::make(compressor_spec{-30.0, 4.0, 6.0, 48.0, 2400.0, 0.0}).value();
    const auto hp  = biquad_design<float>::make(biquad_spec{biquad_response::highpass, 5000.0 / k_rate, 0.7071, 0.0}).value();
    const auto y0  = run_over(sketch::compressor<float, 2>(des), x, 2);
    const auto y1  = run_over(sketch::compressor<float, 2, d::input<biquad<float, 2>>>(des, biquad<float, 2>(hp)), x, 2);
    double     peak_s = 0.0;
    for (std::size_t f = 12000; f < 24000; ++f) {
        peak_s = std::max(peak_s, std::fabs(static_cast<double>(x[2 * f])));
    }
    double peak_v = 0.0;
    for (std::size_t f = 0; f < 12000; ++f) {
        peak_v = std::max(peak_v, std::fabs(static_cast<double>(x[2 * f])));
    }
    std::printf("  the vowel's peak: %.3f; the sibilant's in the first cycle: %.3f\n", peak_v, peak_s);
    const std::size_t a = 3 * 48000;
    std::printf("  %-34s %10s %10s\n", "", "vowel", "sibilant");
    std::printf("  %-34s %10.2f %10.2f\n", "the input detected", ratio_db(y0, x, 2, a, a + 12000),
                ratio_db(y0, x, 2, a + 12000, a + 24000));
    std::printf("  %-34s %10.2f %10.2f\n", "its copy through the high-pass", ratio_db(y1, x, 2, a, a + 12000),
                ratio_db(y1, x, 2, a + 12000, a + 24000));
}

void silent() {
    std::printf("silent: each stage keyed by a key of zeros for 2 s; its gain on the last frame\n");
    const std::size_t  frames = 2 * 48000;
    const std::vector<float> zero(frames, 0.0f);
    const auto c  = compressor_design<float>::make(compressor_spec{-30.0, 4.0, 6.0, 48.0, 4800.0, 3.0}).value();
    const auto e  = expander_design<float>::make(expander_spec{-40.0, 3.0, 4.0, 40.0, 24.0, 480u, 2400.0}).value();
    const auto gc = gains(sketch::compressor<float, 2, d::key<1>>(c), 2, &zero, frames);
    const auto ge = gains(sketch::expander<float, 2, d::key<1>>(e), 2, &zero, frames);
    std::printf("  compressor (make-up 3 dB)        %7.2f dB: its make-up, no reduction\n", db(gc.back()));
    std::printf("  expander (range 40 dB)           %7.2f dB: its range, shut\n", db(ge.back()));
    // The leveler: brought up by a key at -40 dBFS for 2 s, then a silent key for 2 s.
    std::vector<float> k(2 * frames);
    for (std::size_t f = 0; f < frames; ++f) {
        k[f] = static_cast<float>(0.01 * std::sin(2.0 * k_pi * 1000.0 * f / k_rate));
    }
    const auto a  = agc_design<float, 1>::make(agc_spec{-20.0, 12.0, -12.0, -50.0, 9600.0, 480.0, 4800.0, 24000.0, 0.0}).value();
    const auto ga = gains(sketch::agc<float, 2, d::key<1>>(a), 2, &k, 2 * frames);
    std::printf("  agc (target -20, most +12 dB)    %7.2f dB at the key's end, %7.2f dB 2 s of silence later: held\n",
                db(ga[frames - 1]), db(ga.back()));
}

void late() {
    std::printf("late: a kick ducking a bass, the kick also in the audio; the audio's kick `lag` frames after the key's\n"
                "      (a latency ahead not matched: lag > 0) or before it (a key made by a path with latency: lag < 0).\n"
                "      Compressor: threshold -30 dB, ratio 20, knee 0, attack 48, release 4800. The peak of the output\n"
                "      over the audio's kick's first 20 ms, against lag 0\n");
    const std::size_t frames = 48000;
    const std::size_t at     = 12000;
    auto              kick   = [](double t) {
        return t < 0.0 ? 0.0 : 0.5 * std::exp(-t / 0.05) * std::sin(2.0 * k_pi * 60.0 * t * (1.0 + 2.0 * std::exp(-t / 0.01)));
    };
    const auto des = compressor_design<float>::make(compressor_spec{-30.0, 20.0, 0.0, 48.0, 4800.0, 0.0}).value();
    double     base = 0.0;
    for (int lag : {0, -1024, -256, -64, -16, 16, 64, 256, 1024}) {
        std::vector<float> key(frames);
        std::vector<float> x(frames * 2);
        for (std::size_t f = 0; f < frames; ++f) {
            const double t = (static_cast<double>(f) - at) / k_rate;
            key[f]         = static_cast<float>(kick(t));
            const double s = kick(t - lag / k_rate) + 0.1 * std::sin(2.0 * k_pi * 55.0 * f / k_rate);
            x[2 * f] = x[2 * f + 1] = static_cast<float>(s);
        }
        const sketch::compressor<float, 2, d::key<1>> s(des);
        using tr = stage_traits<decltype(s)>;
        tr::state     st{};
        tr::workspace ws{};
        tr::reset(s, st);
        std::vector<float> y(x.size());
        s.run(st, ws, span<const float>(x), span<float>(y), span<const float>(key));
        double peak = 0.0;
        for (std::size_t f = at + lag; f < at + lag + 960; ++f) {
            peak = std::max(peak, std::fabs(static_cast<double>(y[2 * f])));
        }
        if (lag == 0) {
            base = peak;
        }
        std::printf("  lag %6d frames (%7.2f ms): peak %.4f, %+6.2f dB\n", lag, lag / 48.0, peak, db(peak / base));
    }
}

void copy() {
    std::printf("copy: a q31 magnitude's level from its own bits and from its Q4.27 copy (round half up, a shift of 4),\n"
                "      the largest difference in dB over every magnitude in the octave below each level\n");
    for (int level : {-24, -60, -100, -120, -140, -160}) {
        const double  top = std::ldexp(1.0, 31) * std::pow(10.0, level / 20.0);
        const auto    hi  = static_cast<std::uint32_t>(top);
        const auto    lo  = hi / 2;
        double        worst = 0.0;
        for (std::uint32_t a = std::max(lo, 1u); a <= hi; ++a) {
            const std::int32_t own  = detail::log2_q7_24(a) - 31 * detail::k_log_one;
            const std::uint32_t c   = (a + 8u) >> 4u;
            const std::int32_t from = c == 0 ? detail::k_dynamics_fixed_floor : detail::log2_q7_24(c) - 27 * detail::k_log_one;
            const double diff = std::fabs(static_cast<double>(own - from)) / detail::k_log_one * 6.0206;
            worst = std::max(worst, diff);
        }
        std::printf("  %5d dBFS: %.4f dB\n", level, worst);
    }
}

} // namespace

int main(int argc, char** argv) {
    const char* all[] = {"duck", "deess", "silent", "late", "copy"};
    std::vector<std::string> want;
    for (int i = 1; i < argc; ++i) {
        want.emplace_back(argv[i]);
    }
    if (want.empty()) {
        want.assign(std::begin(all), std::end(all));
    }
    for (const auto& w : want) {
        if (w == "duck") duck();
        else if (w == "deess") deess();
        else if (w == "silent") silent();
        else if (w == "late") late();
        else if (w == "copy") copy();
        std::printf("\n");
    }
    return 0;
}
