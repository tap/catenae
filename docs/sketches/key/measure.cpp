// Throwaway (docs/sketches/key): what the keyed stages do, measured on the sketch over the
// library's own kernel, at 48 kHz in float unless a section says otherwise. Sections:
//
//   duck     music ducked by a voice: the depth and the times, from rest and after
//   deess    a de-esser: the reduction on a vowel and on a sibilant, together and each alone,
//            with the filter and without
//   fir      a de-esser's filter of latency: a linear-phase FIR against the same, realigned
//   silent   each stage with a key that is silence, by run and by run_held
//   late     a key out of time with the audio by a latency the caller did not match
//   flush    a gate and a ducker behind a latency the key was matched to, at a flush
//   copy     fixed point: a level taken of q31's Q4.27 copy against q31's own, both signs
//   headroom Q4.27 above full scale through a filter that boosts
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
#include "catenae/gain.h"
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
        if constexpr (tr::has_key) {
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

/// A voice: a sawtooth's spectrum, a 180 Hz fundamental's first twelve harmonics each 1/h, the
/// sum times `scale` / 2, on for `on` frames and off for `off`, beginning on.
std::vector<float> voice(std::size_t frames, double scale, std::size_t on = 24000, std::size_t off = 24000) {
    std::vector<float> v(frames);
    for (std::size_t f = 0; f < frames; ++f) {
        if (f % (on + off) >= on) {
            continue;
        }
        double s = 0.0;
        for (int h = 1; h <= 12; ++h) {
            s += std::sin(2.0 * k_pi * 180.0 * h * static_cast<double>(f) / k_rate) / h;
        }
        v[f] = static_cast<float>(scale * s / 2.0);
    }
    return v;
}

/// Frames from `from` until the gain is within 1 dB of `goal_db`, looking at most `most` frames.
std::size_t settle(const std::vector<double>& g, std::size_t from, double goal_db, std::size_t most) {
    std::size_t n = 0;
    while (n < most && std::fabs(db(g[from + n]) - goal_db) > 1.0) {
        ++n;
    }
    return n;
}

void duck() {
    std::printf("duck: a compressor keyed by a mono voice (threshold -40 dB, ratio 8, knee 6 dB, attack 480 frames,\n"
                "      release 14,400, no make-up); its gain over 4 s of key, the audio a constant 1e-3 (a keyed\n"
                "      gain does not depend on its audio)\n");
    const std::size_t frames = 4 * 48000;
    const auto        key    = voice(frames, 0.25);
    double            vpeak  = 0.0;
    for (const float v : key) {
        vpeak = std::max(vpeak, std::fabs(static_cast<double>(v)));
    }
    std::printf("  the voice's peak                                            %7.3f\n", vpeak);
    const auto des = compressor_design<float>::make(compressor_spec{-40.0, 8.0, 6.0, 480.0, 14400.0, 0.0}).value();
    const auto g   = gains(sketch::compressor<float, 2, d::key<1>>(des), 2, &key, frames);
    // The third burst: on for [2.0, 2.5) s, off for [2.5, 3.0) s.
    const double on   = db(g[2 * 48000 + 23999]);
    const double off  = db(g[2 * 48000 + 47999]);
    const double on1  = db(g[23999]);
    const auto   rest = settle(g, 0, on1, 24000);
    const auto   down = settle(g, 2 * 48000, on, 24000);
    std::printf("  gain at the end of the third burst                          %7.2f dB\n", on);
    std::printf("  gain at the end of the pause after it                       %7.2f dB\n", off);
    std::printf("  gain at the third burst's start                             %7.2f dB\n", db(g[2 * 48000]));
    std::printf("  frames from rest to within 1 dB of the first burst's depth  %zu (%.2f ms)\n", rest, rest / 48.0);
    std::printf("  frames from the third burst's start to within 1 dB of it   %zu (%.2f ms)\n", down, down / 48.0);
    // Recovery: one burst of 0.5 s, then 3 s of silence.
    const auto        one = voice(frames, 0.25, 24000, frames);
    const auto        g1  = gains(sketch::compressor<float, 2, d::key<1>>(des), 2, &one, frames);
    const std::size_t up  = settle(g1, 24000, 0.0, frames - 24000);
    std::printf("  frames from a burst's end to within 1 dB of unity           %zu (%.1f ms)\n", up, up / 48.0);
}

/// Stereo speech for the de-esser: a vowel (duck's voice) for 0.25 s then a sibilant (white noise
/// through a band-pass at 7 kHz, Q 2) for 0.25 s, repeated; with `vowel` or `sibilant` false that
/// part is silence.
std::vector<float> speech(std::size_t frames, bool vowel_on, bool sibilant_on, unsigned seed) {
    std::vector<float>               x(frames * 2);
    std::mt19937                     gen(seed);
    std::normal_distribution<double> n(0.0, 1.0);
    const auto bp = biquad_design<double>::make(biquad_spec{biquad_response::bandpass_peak, 7000.0 / k_rate, 2.0, 0.0}).value();
    const biquad<double, 1>                band(bp);
    stage_traits<biquad<double, 1>>::state bs{};
    no_workspace                           nw{};
    stage_traits<biquad<double, 1>>::reset(band, bs);
    for (std::size_t f = 0; f < frames; ++f) {
        const bool vowel = (f / 12000) % 2 == 0;
        double     s     = 0.0;
        if (vowel) {
            for (int h = 1; h <= 12; ++h) {
                s += std::sin(2.0 * k_pi * 180.0 * h * static_cast<double>(f) / k_rate) / h;
            }
            s *= vowel_on ? 0.25 / 2.0 : 0.0;
        }
        double w = 0.08 * n(gen);
        double b = 0.0;
        band.run(bs, nw, span<const double>(&w, 1), span<double>(&b, 1));
        if (!vowel) {
            s = sibilant_on ? b : 0.0;
        }
        x[2 * f] = x[2 * f + 1] = static_cast<float>(s);
    }
    return x;
}

/// The power ratio of y to x in dB over [a, b), or nothing where x is silent there.
std::string ratio_or_none(const std::vector<float>& y, const std::vector<float>& x, std::size_t a, std::size_t b) {
    double px = 0.0;
    for (std::size_t i = a * 2; i < b * 2; ++i) {
        px += static_cast<double>(x[i]) * x[i];
    }
    if (px == 0.0) {
        return "-";
    }
    char cell[32];
    std::snprintf(cell, sizeof cell, "%.2f", ratio_db(y, x, 2, a, b));
    return cell;
}

void deess() {
    std::printf("deess: stereo speech, a vowel (duck's voice) for 0.25 s then a sibilant (white noise through a\n"
                "       band-pass at 7 kHz, Q 2) for 0.25 s, repeated; a compressor (threshold -30 dB, ratio 4,\n"
                "       knee 6, attack 48, release 2,400) detecting its input, and through a high-pass at 5 kHz, Q\n"
                "       0.7071 (detect::input<F>); the reduction on each over frames 144,000 to 168,000, one vowel\n"
                "       and one sibilant, in dB, for four seeds of the noise\n");
    const std::size_t frames = 4 * 48000;
    const auto des = compressor_design<float>::make(compressor_spec{-30.0, 4.0, 6.0, 48.0, 2400.0, 0.0}).value();
    const auto hp  = biquad_design<float>::make(biquad_spec{biquad_response::highpass, 5000.0 / k_rate, 0.7071, 0.0}).value();
    {
        const auto x      = speech(frames, true, true, 7);
        double     peak_s = 0.0;
        double     peak_v = 0.0;
        for (std::size_t f = 0; f < 12000; ++f) {
            peak_v = std::max(peak_v, std::fabs(static_cast<double>(x[2 * f])));
        }
        for (std::size_t f = 12000; f < 24000; ++f) {
            peak_s = std::max(peak_s, std::fabs(static_cast<double>(x[2 * f])));
        }
        std::printf("  the vowel's peak: %.3f; the sibilant's in the first cycle (seed 7): %.3f\n", peak_v, peak_s);
        // The high-pass's gain at the vowel's twelfth harmonic, 2,160 Hz, measured on a tone.
        const biquad<float, 1>                 f1(hp);
        stage_traits<biquad<float, 1>>::state  fs{};
        no_workspace                           nw{};
        stage_traits<biquad<float, 1>>::reset(f1, fs);
        std::vector<float> tone(48000);
        std::vector<float> out(48000);
        for (std::size_t i = 0; i < tone.size(); ++i) {
            tone[i] = static_cast<float>(std::sin(2.0 * k_pi * 2160.0 * static_cast<double>(i) / k_rate));
        }
        f1.run(fs, nw, span<const float>(tone), span<float>(out));
        std::printf("  the high-pass at 2,160 Hz: %.2f dB\n", ratio_db(out, tone, 1, 24000, 48000));
    }
    const std::size_t a = 3 * 48000;
    std::printf("  %-44s %-9s %22s %22s\n", "", "", "vowel", "sibilant");
    struct row {
        const char* name;
        bool        vowel;
        bool        sibilant;
    };
    for (const row r : {row{"together", true, true}, row{"the vowel alone", true, false}, row{"the sibilant alone", false, true}}) {
        for (int filtered = 0; filtered < 2; ++filtered) {
            std::string v;
            std::string sb;
            for (unsigned seed : {7u, 11u, 13u, 17u}) {
                const auto x = speech(frames, r.vowel, r.sibilant, seed);
                const auto y = filtered != 0
                                   ? run_over(sketch::compressor<float, 2, d::input<biquad<float, 2>>>(des, biquad<float, 2>(hp)), x, 2)
                                   : run_over(sketch::compressor<float, 2>(des), x, 2);
                v += (v.empty() ? "" : " ") + ratio_or_none(y, x, a, a + 12000);
                sb += (sb.empty() ? "" : " ") + ratio_or_none(y, x, a + 12000, a + 24000);
            }
            std::printf("  %-22s %-30s %22s %22s\n", filtered != 0 ? "" : r.name,
                        filtered != 0 ? "through the high-pass" : "its input detected", v.c_str(), sb.c_str());
        }
    }
}

/// A linear-phase FIR high-pass at 5 kHz of `taps` taps, a Hann-windowed sinc, run over `x` in
/// double: each channel's output, delayed by (taps - 1) / 2 frames as the filter's latency.
std::vector<float> fir_highpass(const std::vector<float>& x, std::size_t ch, std::size_t taps) {
    const double        fc = 5000.0 / k_rate;
    const double        m  = static_cast<double>(taps - 1) / 2.0;
    std::vector<double> h(taps);
    for (std::size_t i = 0; i < taps; ++i) {
        const double t  = static_cast<double>(i) - m;
        const double lp = t == 0.0 ? 2.0 * fc : std::sin(2.0 * k_pi * fc * t) / (k_pi * t);
        const double w  = 0.5 - 0.5 * std::cos(2.0 * k_pi * static_cast<double>(i) / static_cast<double>(taps - 1));
        h[i]            = (t == 0.0 ? 1.0 : 0.0) - lp * w;
    }
    const std::size_t  frames = x.size() / ch;
    std::vector<float> y(x.size());
    for (std::size_t f = 0; f < frames; ++f) {
        for (std::size_t c = 0; c < ch; ++c) {
            double acc = 0.0;
            for (std::size_t i = 0; i < taps && i <= f; ++i) {
                acc += h[i] * x[(f - i) * ch + c];
            }
            y[f * ch + c] = static_cast<float>(acc);
        }
    }
    return y;
}

void fir() {
    std::printf("fir: deess's compressor detecting its input through a linear-phase FIR high-pass at 5 kHz (a\n"
                "     Hann-windowed sinc), against the same filter's output realigned by its latency (taps - 1) / 2:\n"
                "     the largest difference of the output's level over each sibilant's first 20 ms (frames of\n"
                "     the first 4 s), and of the mean over frames 144,000 to 168,000, in dB (seed 7)\n");
    const std::size_t frames = 4 * 48000;
    const auto des = compressor_design<float>::make(compressor_spec{-30.0, 4.0, 6.0, 48.0, 2400.0, 0.0}).value();
    const auto x   = speech(frames, true, true, 7);
    for (std::size_t taps : {15u, 31u, 63u}) {
        const auto        late    = fir_highpass(x, 2, taps);
        const std::size_t lag     = (taps - 1) / 2;
        std::vector<float> aligned(late.size(), 0.0f);
        for (std::size_t i = 0; i + lag * 2 < late.size(); ++i) {
            aligned[i] = late[i + lag * 2];
        }
        const sketch::compressor<float, 2, d::key<2>> s(des);
        auto run_keyed = [&](const std::vector<float>& key) {
            using tr = stage_traits<decltype(s)>;
            tr::state     st{};
            tr::workspace ws{};
            tr::reset(s, st);
            std::vector<float> y(x.size());
            for (std::size_t f = 0; f < frames; f += 64) {
                s.run(st, ws, span<const float>(x.data() + f * 2, 128), span<float>(y.data() + f * 2, 128),
                      span<const float>(key.data() + f * 2, 128));
            }
            return y;
        };
        const auto ya    = run_keyed(late);
        const auto yb    = run_keyed(aligned);
        double     onset = 0.0;
        for (std::size_t start = 12000; start < frames; start += 24000) {
            onset = std::max(onset, std::fabs(ratio_db(ya, x, 2, start, start + 960) - ratio_db(yb, x, 2, start, start + 960)));
        }
        const std::size_t a = 3 * 48000;
        std::printf("  %2zu taps (latency %2zu frames): onsets %.2f dB, mean %.3f dB\n", taps, lag, onset,
                    std::fabs(ratio_db(ya, x, 2, a, a + 24000) - ratio_db(yb, x, 2, a, a + 24000)));
    }
}

/// The gain of a keyed stage over `frames` frames of a silent key by run_held: a flush.
template <typename Stage>
double held_gain(const Stage& s, std::size_t frames) {
    using tr = stage_traits<Stage>;
    typename tr::state     st{};
    typename tr::workspace ws{};
    tr::reset(s, st);
    std::vector<float> in(frames * 2, 1e-3f);
    std::vector<float> out(frames * 2);
    for (std::size_t f = 0; f < frames; f += 64) {
        s.run_held(st, ws, span<const float>(in.data() + f * 2, 128), span<float>(out.data() + f * 2, 128));
    }
    return out.back() / 1e-3;
}

void silent() {
    std::printf("silent: each stage keyed by a key of zeros for 2 s, by run and by run_held; its gain on the last frame\n");
    const std::size_t        frames = 2 * 48000;
    const std::vector<float> zero(frames, 0.0f);
    const auto c  = compressor_design<float>::make(compressor_spec{-30.0, 4.0, 6.0, 48.0, 4800.0, 3.0}).value();
    const auto e  = expander_design<float>::make(expander_spec{-40.0, 3.0, 4.0, 40.0, 24.0, 480u, 2400.0}).value();
    const auto gc = gains(sketch::compressor<float, 2, d::key<1>>(c), 2, &zero, frames);
    const auto ge = gains(sketch::expander<float, 2, d::key<1>>(e), 2, &zero, frames);
    std::printf("  compressor (make-up 3 dB)   run %7.2f dB, run_held %7.2f dB: its make-up, no reduction\n",
                db(gc.back()), db(held_gain(sketch::compressor<float, 2, d::key<1>>(c), frames)));
    std::printf("  expander (range 40 dB)      run %7.2f dB, run_held %7.2f dB: it attenuates by its range\n",
                db(ge.back()), db(held_gain(sketch::expander<float, 2, d::key<1>>(e), frames)));
    // The leveler: brought up by a key of a tone at -29 dBFS RMS for 2 s, inside its limit of +12 dB,
    // then a silent key for 2 s, below its gate.
    std::vector<float> k(2 * frames);
    for (std::size_t f = 0; f < frames; ++f) {
        k[f] = static_cast<float>(0.05 * std::sin(2.0 * k_pi * 1000.0 * f / k_rate));
    }
    const auto a  = agc_design<float, 1>::make(agc_spec{-20.0, 12.0, -12.0, -50.0, 9600.0, 480.0, 4800.0, 24000.0, 0.0}).value();
    const auto ga = gains(sketch::agc<float, 2, d::key<1>>(a), 2, &k, 2 * frames);
    double     lo = 1e9;
    double     hi = -1e9;
    for (std::size_t f = frames; f < 2 * frames; ++f) {
        lo = std::min(lo, db(ga[f]));
        hi = std::max(hi, db(ga[f]));
    }
    std::printf("  agc (target -20, most +12)  %7.2f dB at the key's end; over 2 s of silence after, %7.2f to %7.2f dB\n",
                db(ga[frames - 1]), lo, hi);
}

void late() {
    std::printf("late: a kick ducking a bass, the kick also in the audio; the audio, kick and bass together, `lag`\n"
                "      frames after the key (a latency ahead not matched: lag > 0) or before it (a key made by a path\n"
                "      with latency: lag < 0).\n"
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
            const double u = t - lag / k_rate;
            const double s = kick(u) + 0.1 * std::sin(2.0 * k_pi * 55.0 * (u * k_rate + at) / k_rate);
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
        std::printf("  lag %6d frames (%7.2f ms): the peak over the audio kick's first 20 ms %.4f, %+6.2f dB\n", lag,
                    lag / 48.0, peak, db(peak / base));
    }
}

void flush() {
    std::printf("flush: a stage behind a delay of 300 frames ahead of it in the chain, its key delayed by the caller\n"
                "       by the same 300 (latency_before), so key and audio agree; a hit of 200 frames at -6 dBFS\n"
                "       begins 250 frames before the input ends, and comes out in the flush. Its level there, the\n"
                "       flush's key silent (run_held), against the key's last 300 frames given (run), in dB\n");
    const std::size_t frames = 48000;
    const std::size_t delay  = 300;
    const std::size_t hit    = frames - 250;
    // The audio the stage sees: the input delayed by 300, then the flush's 300 frames.
    std::vector<float> x((frames + delay) * 2, 0.0f);
    std::vector<float> key(frames + delay, 0.0f);
    for (std::size_t f = 0; f < 200; ++f) {
        const auto v = static_cast<float>(0.5 * std::sin(2.0 * k_pi * 1000.0 * static_cast<double>(f) / k_rate));
        x[(hit + delay + f) * 2] = x[(hit + delay + f) * 2 + 1] = v;
        key[hit + delay + f]                                      = v;
    }
    auto level = [&](auto stage) {
        using tr = stage_traits<decltype(stage)>;
        typename tr::state     st{};
        typename tr::workspace ws{};
        tr::reset(stage, st);
        std::vector<float> held(x.size());
        std::vector<float> given(x.size());
        stage.run(st, ws, span<const float>(x.data(), frames * 2), span<float>(held.data(), frames * 2),
                  span<const float>(key.data(), frames));
        typename tr::state st2 = st;
        std::copy(held.begin(), held.begin() + static_cast<std::ptrdiff_t>(frames * 2), given.begin());
        stage.run_held(st, ws, span<const float>(x.data() + frames * 2, delay * 2), span<float>(held.data() + frames * 2, delay * 2));
        stage.run(st2, ws, span<const float>(x.data() + frames * 2, delay * 2), span<float>(given.data() + frames * 2, delay * 2),
                  span<const float>(key.data() + frames, delay));
        const std::size_t a = hit + delay;
        return std::pair<double, double>{ratio_db(held, x, 2, a, a + 200), ratio_db(given, x, 2, a, a + 200)};
    };
    const auto gate = expander_design<float>::make(expander_spec{-40.0, 10.0, 0.0, 60.0, 24.0, 480u, 2400.0}).value();
    const auto duck = compressor_design<float>::make(compressor_spec{-40.0, 8.0, 6.0, 480.0, 14400.0, 0.0}).value();
    const auto g    = level(sketch::expander<float, 2, d::key<1>>(gate));
    const auto c    = level(sketch::compressor<float, 2, d::key<1>>(duck));
    std::printf("  a gate (threshold -40 dB, ratio 10, range 60, attack 24, hold 480)  held %7.2f dB, given %7.2f dB\n",
                g.first, g.second);
    std::printf("  a ducker (duck's compressor)                                       held %7.2f dB, given %7.2f dB\n",
                c.first, c.second);
}

void copy() {
    std::printf("copy: a q31 sample's level from its own bits and from its Q4.27 copy (the signed value rounded half\n"
                "      up, a shift of 4: convert's bits), the largest difference in dB over every sample in the\n"
                "      octave below each level, positive and negative\n");
    for (int level : {-24, -60, -100, -120, -140, -160}) {
        const double top   = std::ldexp(1.0, 31) * std::pow(10.0, level / 20.0);
        const auto   hi    = static_cast<std::uint32_t>(top);
        const auto   lo    = hi / 2;
        double       worst[2] = {0.0, 0.0};
        for (std::uint32_t a = std::max(lo, 1u); a <= hi; ++a) {
            const std::int32_t own = detail::log2_q7_24(a) - 31 * detail::k_log_one;
            for (int sign = 0; sign < 2; ++sign) {
                const std::int64_t  x = sign == 0 ? static_cast<std::int64_t>(a) : -static_cast<std::int64_t>(a);
                const std::int64_t  r = (x + 8) >> 4;
                const auto          c = static_cast<std::uint32_t>(r < 0 ? -r : r);
                const std::int32_t from =
                    c == 0 ? detail::k_dynamics_fixed_floor : detail::log2_q7_24(c) - 27 * detail::k_log_one;
                const double diff = std::fabs(static_cast<double>(own - from)) / detail::k_log_one * 6.0206;
                worst[sign]       = std::max(worst[sign], diff);
            }
        }
        std::printf("  %5d dBFS: positive %.4f dB, negative %.4f dB\n", level, worst[0], worst[1]);
    }
}

void headroom() {
    std::printf("headroom: a compressor (threshold -30 dB, ratio 4, knee 6, attack 48, release 4,800) detecting its\n"
                "          input through a gain of +12 dB, given a constant 8.0 (+18 dBFS) on both channels for 1 s;\n"
                "          its reduction at the end in Q4.27 (the copy at its rail of 16) and in float, in dB\n");
    const auto        spec   = compressor_spec{-30.0, 4.0, 6.0, 48.0, 4800.0, 0.0};
    const std::size_t frames = 48000;
    const double      boost  = std::pow(10.0, 12.0 / 20.0);
    {
        const auto des = compressor_design<float>::make(spec).value();
        using G        = gain<float, 2>;
        const sketch::compressor<float, 2, d::input<G>> s(des, G(static_cast<float>(boost), 0u));
        std::vector<float> x(frames * 2, 8.0f);
        const auto         y = run_over(s, x, 2);
        std::printf("  float  %7.2f dB\n", -db(y.back() / 8.0));
    }
    {
        const auto des = compressor_design<q4_27>::make(spec).value();
        using G        = gain<q4_27, 2>;
        const sketch::compressor<q4_27, 2, d::input<G>> s(des, G(static_cast<std::int32_t>(boost * 134217728.0), 0u));
        using tr = stage_traits<decltype(s)>;
        tr::state     st{};
        tr::workspace ws{};
        tr::reset(s, st);
        std::vector<std::int32_t> x(frames * 2, std::int32_t{8} << 27);
        std::vector<std::int32_t> y(x.size());
        for (std::size_t f = 0; f < frames; f += 64) {
            s.run(st, ws, span<const std::int32_t>(x.data() + f * 2, 128), span<std::int32_t>(y.data() + f * 2, 128));
        }
        std::printf("  Q4.27  %7.2f dB\n", -db(static_cast<double>(y.back()) / static_cast<double>(x.back())));
    }
}

} // namespace

int main(int argc, char** argv) {
    const char* all[] = {"duck", "deess", "fir", "silent", "late", "flush", "copy", "headroom"};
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
        else if (w == "fir") fir();
        else if (w == "flush") flush();
        else if (w == "headroom") headroom();
        else if (w == "silent") silent();
        else if (w == "late") late();
        else if (w == "copy") copy();
        std::printf("\n");
    }
    return 0;
}
