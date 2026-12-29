// Copyright 2026 Timothy Place

/// @file motion.cpp
/// @brief A crossover whose design moves under a signal, and one at rest under a quiet tone on a
/// constant: what its Limits say, over tones, directions and ramps.
///
/// Throwaway (docs/sketches/multiband). The moving form in `double` unless a section says `float`, at
/// 48 kHz, contraction off. A crossover is linear, so its two channels are given a tone's cosine and
/// its sine and the magnitude of the two outputs, sqrt(l^2 + r^2), is the most any phase of the tone
/// gives at that frame: one run a tone is every phase. The input's peak is 1, so a peak is in full
/// scales and the sum's is 1 while nothing moves. What it prints README.md quotes; it returns 0 when
/// every design was made.
///
///   A  one redesign under a tone, over tones, layouts and both directions, by the ramp's length
///   B  a redesign every buffer under a tone
///   C  a redesign every so many frames under full-scale noise of two values, +1 and -1
///   D  two crossovers moved at two times: when the first one lands
///   E  how far a crossover followed by a design a buffer is behind it
///   F  a quiet tone on a constant, at rest, in `float`

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "catenae/stage_traits.h"
#include "sketch/crossover.h"

#if defined(__SSE__)
#include <xmmintrin.h>
#endif

namespace {

    using sketch::crossover;
    using sketch::crossover_spec;
    using sketch::redesign;

    constexpr double k_rate = 48000.0;
    constexpr double k_pi   = 3.14159265358979323846;

    bool g_made = true; ///< cleared where a design is refused

    template <std::size_t Bands>
    using hertz = std::array<double, Bands - 1>;

    template <std::size_t Bands>
    struct move {
        hertz<Bands> from;
        hertz<Bands> to;
    };

    /// Crossovers evenly in the logarithm from `low` to `high` Hz.
    template <std::size_t Bands>
    hertz<Bands> evenly(double low, double high) {
        hertz<Bands> out{};
        for (std::size_t i = 0; i + 1 < Bands; ++i) {
            out[i] =
                low * std::pow(high / low, Bands > 2 ? static_cast<double>(i) / static_cast<double>(Bands - 2) : 0.0);
        }
        return out;
    }

    template <typename Stage, std::size_t Bands>
    Stage make(const hertz<Bands>& corners, std::uint32_t ramp) {
        using real = typename Stage::input_port::value_type;
        crossover_spec<real, Bands> spec{};
        for (std::size_t i = 0; i + 1 < Bands; ++i) {
            spec.frequency[i] = static_cast<real>(corners[i] / k_rate);
        }
        const auto made = Stage::from_spec(spec, ramp);
        g_made          = g_made && made.has_value();
        return *made;
    }

    /// A stage with its state, run a call at a time.
    template <typename Stage>
    struct running {
        using sample = typename Stage::input_port::value_type;

        Stage                 stage;
        typename Stage::state st{};
        catenae::no_workspace ws{};
        std::vector<sample>   in;
        std::vector<sample>   out;

        explicit running(const Stage& s)
        : stage(s) {
            catenae::stage_traits<Stage>::reset(stage, st);
        }

        void size(std::size_t frames) {
            in.assign(frames * Stage::input_port::channels, sample{});
            out.assign(frames * Stage::output_port::channels, sample{});
        }

        void call() {
            static_cast<void>(stage.run(st, ws, catenae::span<const sample>(in.data(), in.size()),
                                        catenae::span<sample>(out.data(), out.size())));
        }
    };

    /// The largest the bands' sum and any one band reached.
    struct peaks {
        double sum  = 0.0;
        double band = 0.0;
    };

    /// The magnitudes of one stereo call's bands and their sum, into `most`.
    template <std::size_t Bands>
    void take(peaks& most, const std::vector<double>& out) {
        for (std::size_t at = 0; at < out.size(); at += 2 * Bands) {
            double left  = 0.0;
            double right = 0.0;
            for (std::size_t b = 0; b < Bands; ++b) {
                const double l = out[at + 2 * b];
                const double r = out[at + 2 * b + 1];
                most.band      = std::max(most.band, l * l + r * r);
                left += l;
                right += r;
            }
            most.sum = std::max(most.sum, left * left + right * right);
        }
    }

    void tone(std::vector<double>& in, double f, std::size_t from) {
        for (std::size_t i = 0; i < in.size() / 2; ++i) {
            const double turn = std::fmod(f * static_cast<double>(from + i), 1.0) * 2.0 * k_pi;
            in[2 * i]         = std::cos(turn);
            in[2 * i + 1]     = std::sin(turn);
        }
    }

    std::vector<double> tones() {
        std::vector<double> out;
        for (double f = 30.0; f < 20000.0; f *= 1.06) {
            out.push_back(f);
        }
        return out;
    }

    /// The most over tones and moves, and where.
    template <std::size_t Bands>
    struct worst {
        peaks              most;
        double             sum_tone  = 0.0;
        double             band_tone = 0.0;
        const move<Bands>* sum_move  = nullptr;
        const move<Bands>* band_move = nullptr;

        void take_run(const peaks& got, double f, const move<Bands>& m) {
            if (got.sum > most.sum) {
                most.sum = got.sum;
                sum_tone = f;
                sum_move = &m;
            }
            if (got.band > most.band) {
                most.band = got.band;
                band_tone = f;
                band_move = &m;
            }
        }
    };

    template <std::size_t Bands>
    void print_worst(const char* what, std::uint32_t ramp, const worst<Bands>& w) {
        const auto name = [](const move<Bands>& m) { std::printf(" (%.0f to %.0f Hz", m.from[0], m.to[0]); };
        std::printf("   %-28s %5lu   %5.2f = %5.1f dB at %5.0f Hz", what, static_cast<unsigned long>(ramp),
                    std::sqrt(w.most.sum), 10.0 * std::log10(w.most.sum), w.sum_tone);
        name(*w.sum_move);
        std::printf(")   %5.2f = %5.1f dB at %5.0f Hz", std::sqrt(w.most.band), 10.0 * std::log10(w.most.band),
                    w.band_tone);
        name(*w.band_move);
        std::printf(")\n");
    }

    constexpr std::size_t k_settle = 14400; ///< frames of a tone before a design moves

    template <std::size_t Bands, std::size_t Order>
    void one_redesign(const char* what, const std::vector<move<Bands>>& moves,
                      const std::vector<std::uint32_t>& ramps) {
        using stage = crossover<double, 2, Bands, Order, redesign::ramps>;
        for (const std::uint32_t ramp : ramps) {
            worst<Bands> all;
            for (const move<Bands>& m : moves) {
                const stage before = make<stage, Bands>(m.from, ramp);
                const auto  after  = make<stage, Bands>(m.to, ramp).design();
                for (const double f : tones()) {
                    running<stage> r(before);
                    r.size(k_settle);
                    tone(r.in, f / k_rate, 0);
                    r.call();
                    r.stage.set_design(after);
                    r.size(ramp + 4800);
                    tone(r.in, f / k_rate, k_settle);
                    r.call();
                    peaks got;
                    take<Bands>(got, r.out);
                    all.take_run(got, f, m);
                }
            }
            print_worst(what, ramp, all);
        }
    }

    template <std::size_t Bands>
    std::vector<move<Bands>> both_ways(const std::vector<move<Bands>>& given) {
        std::vector<move<Bands>> out;
        for (const move<Bands>& m : given) {
            out.push_back(m);
            out.push_back({m.to, m.from});
        }
        return out;
    }

    template <std::size_t Bands>
    std::vector<move<Bands>> every_pair(const std::vector<hertz<Bands>>& given) {
        std::vector<move<Bands>> out;
        for (std::size_t i = 0; i < given.size(); ++i) {
            for (std::size_t j = 0; j < given.size(); ++j) {
                if (i != j) {
                    out.push_back({given[i], given[j]});
                }
            }
        }
        return out;
    }

    std::vector<move<2>> two_octaves() {
        std::vector<move<2>> out;
        for (const double low : {125.0, 250.0, 500.0, 1000.0, 2000.0}) {
            out.push_back({{low}, {4.0 * low}});
        }
        return both_ways<2>(out);
    }

    std::vector<move<4>> two_octaves_of_three() {
        return both_ways<4>({{evenly<4>(60.0, 1500.0), evenly<4>(240.0, 6000.0)},
                             {evenly<4>(100.0, 2000.0), evenly<4>(400.0, 8000.0)}});
    }

    std::vector<move<2>> widest_of_one() {
        return every_pair<2>({{100.0}, {200.0}, {500.0}, {2000.0}, {8000.0}, {15000.0}});
    }

    std::vector<move<4>> widest_of_three() {
        return every_pair<4>({evenly<4>(60.0, 600.0), evenly<4>(120.0, 1200.0), evenly<4>(200.0, 5000.0),
                              evenly<4>(1000.0, 10000.0), evenly<4>(2000.0, 16000.0)});
    }

    void section_one_redesign() {
        std::printf(
            "A. One redesign under a tone of peak 1, the largest over 111 tones from 30 Hz to 20 kHz, every phase and\n"
            "   the moves named, both directions: the bands' sum and the largest single band, with the tone and the\n"
            "   lowest crossover's move where each was. A ramp of 0 is a step, and the static form's every redesign.\n\n"
            "   what moves                    ramp   the sum                                        a band\n");
        const std::vector<std::uint32_t> ramps = {0, 64, 480, 4800};
        one_redesign<2, 4>("2 bands LR4, two octaves", two_octaves(), ramps);
        one_redesign<2, 8>("2 bands LR8, two octaves", two_octaves(), ramps);
        one_redesign<4, 4>("4 bands LR4, two octaves", two_octaves_of_three(), ramps);
        one_redesign<4, 8>("4 bands LR8, two octaves", two_octaves_of_three(), ramps);
        one_redesign<2, 4>("2 bands LR4, 8000 to 200 Hz", {{{8000.0}, {200.0}}}, ramps);
        one_redesign<2, 4>("2 bands LR4, the widest", widest_of_one(), ramps);
        one_redesign<2, 8>("2 bands LR8, the widest", widest_of_one(), ramps);
        one_redesign<4, 4>("4 bands LR4, the widest", widest_of_three(), ramps);
        one_redesign<4, 8>("4 bands LR8, the widest", widest_of_three(), ramps);
        std::printf(
            "   Two octaves: one crossover from each of 125 to 2000 Hz to four times it and back; three from 60 to\n"
            "   1500 Hz and from 100 to 2000 Hz, evenly in the logarithm, likewise. The widest: every pair of one\n"
            "   crossover at 100, 200, 500, 2000, 8000 and 15000 Hz; of three from 60 to 600 Hz, 120 to 1200,\n"
            "   200 to 5000, 1000 to 10000 and 2000 to 16000 Hz.\n\n");
    }

    /// A design a call of 64 frames: `corner(call)` says where the lowest crossover is.
    template <std::size_t Bands, std::size_t Order, typename Corners>
    void every_buffer(const char* what, std::uint32_t ramp, std::size_t calls, const Corners& corners) {
        using stage = crossover<double, 2, Bands, Order, redesign::ramps>;
        std::vector<typename stage::design_type> designs;
        for (std::size_t i = 0; i < calls; ++i) {
            designs.push_back(make<stage, Bands>(corners(i), ramp).design());
        }
        const move<Bands> named{corners(0), corners(calls / 2)};
        worst<Bands>      all;
        for (const double f : tones()) {
            running<stage> r(make<stage, Bands>(corners(0), ramp));
            r.size(k_settle);
            tone(r.in, f / k_rate, 0);
            r.call();
            r.size(64);
            peaks got;
            for (std::size_t i = 0; i < calls; ++i) {
                r.stage.set_design(designs[i]);
                tone(r.in, f / k_rate, k_settle + 64 * i);
                r.call();
                take<Bands>(got, r.out);
            }
            all.take_run(got, f, named);
        }
        print_worst(what, ramp, all);
    }

    void section_every_buffer() {
        std::printf(
            "B. A redesign every buffer of 64 frames under a tone of peak 1, the same tones and phases, for a second.\n"
            "   A knob turned from 200 to 4000 Hz and back, evenly in the logarithm; and the two ends of a move of\n"
            "   two octaves, 500 and 2000 Hz, in turn.\n\n"
            "   what moves                    ramp   the sum                                        a band\n");
        constexpr std::size_t calls = 750;
        const auto            knob  = [](std::size_t i) {
            const double at = static_cast<double>(i) / static_cast<double>(calls / 2);
            return hertz<2>{200.0 * std::pow(20.0, at < 1.0 ? at : 2.0 - at)};
        };
        const auto turn = [](std::size_t i) { return hertz<2>{i % 2 == 0 ? 2000.0 : 500.0}; };
        for (const std::uint32_t ramp : {0U, 64U, 480U}) {
            every_buffer<2, 4>("2 bands LR4, the knob", ramp, calls, knob);
        }
        for (const std::uint32_t ramp : {0U, 64U, 480U}) {
            every_buffer<2, 8>("2 bands LR8, the knob", ramp, calls, knob);
        }
        for (const std::uint32_t ramp : {0U, 64U}) {
            every_buffer<2, 4>("2 bands LR4, in turn", ramp, calls, turn);
        }
        std::printf("\n");
    }

    /// Two designs in turn every `every` frames under +1 and -1 at random, 400,000 frames.
    template <std::size_t Bands, std::size_t Order>
    void under_noise(const hertz<Bands>& a, const hertz<Bands>& b, std::uint32_t ramp, std::size_t every) {
        using stage        = crossover<double, 1, Bands, Order, redesign::ramps>;
        const auto     one = make<stage, Bands>(a, ramp).design();
        const auto     two = make<stage, Bands>(b, ramp).design();
        running<stage> r(make<stage, Bands>(a, ramp));
        r.size(std::min<std::size_t>(every, 64));
        std::uint32_t seed  = 1;
        double        band  = 0.0;
        double        sum   = 0.0;
        double        state = 0.0;
        std::size_t   since = 0;
        bool          other = false;
        for (std::size_t at = 0; at < 400000; at += r.in.size()) {
            if (every != 0 && since >= every) {
                other = !other;
                r.stage.set_design(other ? two : one);
                since = 0;
            }
            r.size(every == 0 ? 64 : std::min<std::size_t>(every - since, 64));
            since += r.in.size();
            for (double& v : r.in) {
                seed = seed * 1664525u + 1013904223u;
                v    = (seed >> 31u) != 0 ? 1.0 : -1.0;
            }
            r.call();
            for (std::size_t f = 0; f < r.in.size(); ++f) {
                double s = 0.0;
                for (std::size_t c = 0; c < Bands; ++c) {
                    const double v = r.out[f * Bands + c];
                    band           = std::max(band, std::fabs(v));
                    s += v;
                }
                sum = std::max(sum, std::fabs(s));
            }
            const auto*       words = reinterpret_cast<const double*>(&r.st.ic);
            const std::size_t held  = sizeof(r.st.ic) / sizeof(double);
            for (std::size_t w = 0; w < held; ++w) {
                state = std::max(state, std::fabs(words[w]));
            }
        }
        if (every == 0) {
            std::printf("   %2lu bands LR%lu      at rest         -   %6.2f   %6.2f   %6.2f\n",
                        static_cast<unsigned long>(Bands), static_cast<unsigned long>(Order), band, sum, state);
        }
        else {
            std::printf("   %2lu bands LR%lu   every %5lu     %5lu   %6.2f   %6.2f   %6.2f\n",
                        static_cast<unsigned long>(Bands), static_cast<unsigned long>(Order),
                        static_cast<unsigned long>(every), static_cast<unsigned long>(ramp), band, sum, state);
        }
    }

    template <std::size_t Bands, std::size_t Order>
    void noise_rows(const hertz<Bands>& a, const hertz<Bands>& b) {
        under_noise<Bands, Order>(a, b, 0, 0);
        for (const std::size_t every :
             {std::size_t{9}, std::size_t{33}, std::size_t{64}, std::size_t{300}, std::size_t{480}}) {
            under_noise<Bands, Order>(a, b, 0, every);
        }
        under_noise<Bands, Order>(a, b, 64, 64);
        under_noise<Bands, Order>(a, b, 480, 480);
    }

    void section_noise() {
        std::printf(
            "C. Two designs in turn under full-scale noise of +1 and -1, 400,000 frames: the largest band, the largest\n"
            "   sum and the largest state at a call's end, in full scales. What was met, not a bound: the worst input\n"
            "   is model/q8_headroom.py's. Extremes: 30 to 300 Hz and 2 to 20 kHz; a usual pair, 100 to 2000 Hz\n"
            "   and two octaves above.\n\n"
            "   the extremes       a design       ramp     band      sum    state\n");
        noise_rows<4, 4>(evenly<4>(30.0, 300.0), evenly<4>(2000.0, 20000.0));
        noise_rows<10, 4>(evenly<10>(30.0, 300.0), evenly<10>(2000.0, 20000.0));
        noise_rows<10, 8>(evenly<10>(30.0, 300.0), evenly<10>(2000.0, 20000.0));
        std::printf("   the usual pair\n");
        noise_rows<4, 4>(evenly<4>(100.0, 2000.0), evenly<4>(400.0, 8000.0));
        noise_rows<4, 8>(evenly<4>(100.0, 2000.0), evenly<4>(400.0, 8000.0));
        std::printf("\n");
    }

    void section_landing() {
        std::printf(
            "D. Two crossovers, one count of frames. At frame 0 the upper of 200 and 2000 Hz is sent to 4000 Hz; at the\n"
            "   frame named the lower is sent to 300 Hz. A new design starts every crossover's ramp again from where it\n"
            "   is, so the upper one lands later than its own ramp's length.\n\n"
            "   ramp   the lower sent at   the upper lands at\n");
        using stage = crossover<double, 1, 3, 4, redesign::ramps>;
        for (const std::uint32_t ramp : {480U, 4800U}) {
            for (const std::uint32_t eighths : {1U, 4U, 7U}) {
                running<stage> r(make<stage, 3>({200.0, 2000.0}, ramp));
                r.size(1);
                r.call();
                r.stage.set_design(make<stage, 3>({200.0, 4000.0}, ramp).design());
                const std::uint32_t when  = ramp / 8 * eighths;
                std::uint32_t       frame = 0;
                for (; frame < when; ++frame) {
                    r.call();
                }
                r.stage.set_design(make<stage, 3>({300.0, 4000.0}, ramp).design());
                do {
                    r.call();
                    ++frame;
                } while (r.st.remaining != 0);
                std::printf("   %4lu   %17lu   %18lu\n", static_cast<unsigned long>(ramp),
                            static_cast<unsigned long>(when), static_cast<unsigned long>(frame));
            }
        }
        std::printf("\n");
    }

    void section_lag() {
        std::printf(
            "E. A knob turned from 200 to 4000 Hz in a second, a design every buffer of 64 frames: the most the\n"
            "   crossover that runs is behind the design last set, at a buffer's end.\n\n"
            "   ramp   behind by at most, octaves\n");
        using stage = crossover<double, 1, 2, 4, redesign::ramps>;
        for (const std::uint32_t ramp : {64U, 128U, 480U, 1920U, 4800U}) {
            running<stage> r(make<stage, 2>({200.0}, ramp));
            r.size(64);
            r.call();
            double most = 0.0;
            for (int i = 1; i <= 750; ++i) {
                const double corner = 200.0 * std::pow(20.0, static_cast<double>(i) / 750.0);
                r.stage.set_design(make<stage, 2>({corner}, ramp).design());
                r.call();
                const double g  = r.st.goal[0] - r.st.step[0] * static_cast<double>(r.st.remaining);
                const double at = std::atan(g) / k_pi * k_rate;
                most            = std::max(most, std::log2(corner / at));
            }
            std::printf("   %4lu   %.3f\n", static_cast<unsigned long>(ramp), most);
        }
        std::printf("\n");
    }

    /// The change in dB of a tone's level in the bands' sum, a tone of `level` dBFS on a constant.
    template <std::size_t Bands, std::size_t Order>
    double off_by(const hertz<Bands>& corners, double f, double level, double constant) {
        using stage = crossover<float, 1, Bands, Order, redesign::ramps>;
        running<stage> r(make<stage, Bands>(corners, 0));
        r.size(4800);
        const double a        = std::pow(10.0, level / 20.0);
        double       in_phase = 0.0;
        double       across   = 0.0;
        double       own_in   = 0.0;
        double       own_over = 0.0;
        for (std::size_t call = 0; call < 180; ++call) {
            std::vector<double> turns(4800);
            for (std::size_t i = 0; i < 4800; ++i) {
                turns[i] = std::fmod(f / k_rate * static_cast<double>(call * 4800 + i), 1.0) * 2.0 * k_pi;
                r.in[i]  = static_cast<float>(constant + a * std::sin(turns[i]));
            }
            r.call();
            if (call < 80) {
                continue; // 8 s to settle, and 10 s, whole periods of every tone here, to measure
            }
            for (std::size_t i = 0; i < 4800; ++i) {
                float sum = 0.0F;
                for (std::size_t b = 0; b < Bands; ++b) {
                    sum += r.out[i * Bands + b];
                }
                const double x = static_cast<double>(r.in[i]);
                in_phase += static_cast<double>(sum) * std::sin(turns[i]);
                across += static_cast<double>(sum) * std::cos(turns[i]);
                own_in += x * std::sin(turns[i]);
                own_over += x * std::cos(turns[i]);
            }
        }
        return 20.0 * std::log10(std::hypot(in_phase, across) / std::hypot(own_in, own_over));
    }

    template <std::size_t Bands, std::size_t Order>
    void quiet_rows(const char* what, const hertz<Bands>& corners) {
        for (const double f : {20.0, 100.0, 1000.0}) {
            for (const double constant : {0.5, 0.0}) {
                std::printf("   %-24s %5.0f       %.1f", what, f, constant);
                for (const double level : {-20.0, -40.0, -60.0, -80.0, -100.0}) {
                    std::printf("  %9.3f", off_by<Bands, Order>(corners, f, level, constant));
                }
                std::printf("\n");
            }
        }
    }

    void section_quiet() {
        std::printf(
            "F. At rest, in float: how far a tone's level in the bands' sum is from its level in the input, dB, the\n"
            "   tone alone and on a constant of 0.5, by the tone's level in dBFS. A state's update smaller than half\n"
            "   its last place is lost, and a constant makes the last place large.\n\n"
            "   the crossover             tone  constant        -20        -40        -60        -80       -100\n");
        quiet_rows<4, 4>("4 LR4, 100 to 8000 Hz", evenly<4>(100.0, 8000.0));
        quiet_rows<10, 4>("10 LR4, 45 to 11220 Hz", evenly<10>(44.67, 11220.0));
        quiet_rows<10, 8>("10 LR8, 45 to 11220 Hz", evenly<10>(44.67, 11220.0));
    }

} // namespace


int main() {
#if defined(__SSE__)
    _mm_setcsr(_mm_getcsr() | 0x8040U); // the build states that its threads flush subnormals to zero
#endif
    std::printf("A crossover whose design moves, and one at rest under a quiet tone (48 kHz, double but for F)\n\n");
    section_one_redesign();
    section_every_buffer();
    section_noise();
    section_landing();
    section_lag();
    section_quiet();
    return g_made ? 0 : 1;
}
