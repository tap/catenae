// Copyright 2026 Timothy Place

/// @file floor.cpp
/// @brief The crossover in Q4.27 beside the same tree in long double: `floor error`, `ramp`, `flat`, `quiet`,
/// `settle` and `tails`. A second argument gives one order, 4 and 8 by default.
///
/// Throwaway (docs/sketches/crossover_fixed). The integers are the library's kernel through walk.h, which
/// `kernel check` holds to the stage's own shape. Every draw is seeded.

#include <complex>
#include <cstring>
#include <random>
#include <string>

#include "numbers.h"

namespace {

    using namespace sketch;
    using real = long double;

    constexpr double k_lsb = 1.0 / 134217728.0;

    double decibels(double x) {
        return 20.0 * std::log10(std::max(x, 1.0e-300));
    }

    struct layout {
        const char*         name;
        std::vector<double> cycles;
    };

    /// Corners low, usual, wide, crowded and high.
    std::vector<layout> layouts(std::size_t bands) {
        std::vector<layout> out = {{"100 Hz to 10 kHz", spread(bands, 100.0 / 48000.0, 10000.0 / 48000.0)}};
        if (bands == 2) {
            out[0].name = "100 Hz";
            out.push_back({"4.8 Hz", {1.0e-4}});
            out.push_back({"20 Hz", {20.0 / 48000.0}});
            out.push_back({"1 kHz", {1000.0 / 48000.0}});
            out.push_back({"10 kHz", {10000.0 / 48000.0}});
            out.push_back({"23.52 kHz", {0.49}});
            return out;
        }
        std::vector<double> third = {1.0e-4};
        while (third.size() + 1 < bands) {
            third.push_back(third.back() * 1.2589254117941673);
        }
        out.push_back({"4.8 Hz up, thirds", third});
        out.push_back({"4.8 Hz to 23.52 kHz", spread(bands, 1.0e-4, 0.49)});
        out.push_back(
            {"crowded at 4.8 Hz", spread(bands, 1.0e-4, 1.0e-4 * std::pow(1.0001, static_cast<double>(bands - 2)))});
        out.push_back({"20 to 23.52 kHz", spread(bands, 0.41666666, 0.49)});
        return out;
    }

    std::vector<real> exact_gs(const std::vector<double>& cycles) {
        std::vector<real> out;
        for (const double f : cycles) {
            out.push_back(std::tan(3.14159265358979323846264338327950288L * static_cast<real>(static_cast<float>(f))));
        }
        return out;
    }

    /// The float designer's own.
    std::vector<real> float_gs(const std::vector<double>& cycles) {
        std::vector<real> out;
        for (const double f : cycles) {
            out.push_back(static_cast<real>(g_of(f)));
        }
        return out;
    }

    /// A tree in the kernel's integers whose `g` move by svf.md 10.7's law.
    struct moving_tree {
        const walk&             t;
        std::vector<word>       ks;
        std::vector<word>       goal;
        std::vector<value>      step;
        std::uint32_t           left = 0;
        std::vector<four<word>> words;
        std::vector<value>      ic, v;

        moving_tree(const walk& tree, const std::vector<word>& gs)
        : t(tree)
        , ks(ks_at(tree.order))
        , goal(gs)
        , step(gs.size(), 0)
        , words(fixed_words(gs, tree.order))
        , ic(2 * tree.sections, 0)
        , v(tree.values) {}

        void to(const std::vector<word>& gs, std::uint32_t frames) {
            for (std::size_t s = 0; s < gs.size(); ++s) {
                step[s] = frames == 0 ? 0 : d::svf_ramp_step(words[s * t.pairs].g, gs[s], frames);
            }
            goal = gs;
            left = frames;
            if (frames <= 1) {
                left  = 0;
                words = fixed_words(gs, t.order);
            }
        }

        template <typename Watch = unwatched>
        void run(value x, value* y, Watch&& saw = {}) {
            if (left > 0) {
                --left;
                if (left == 0) {
                    words = fixed_words(goal, t.order);
                }
                else {
                    for (four<word>& w : words) {
                        const std::size_t s = static_cast<std::size_t>(&w - words.data()) / t.pairs;
                        const word        g =
                            static_cast<word>(goal[s] - catenae::shift_right(step[s] * static_cast<value>(left), 30));
                        const std::uint64_t to = d::svf_divisor(g, w.k), before = d::svf_divisor(w.g, w.k);
                        const std::uint64_t moved = to > before ? to - before : before - to;
                        const std::uint32_t a1 =
                            moved <= (before >> 8u)
                                ? d::svf_newton(d::svf_newton(static_cast<std::uint32_t>(w.a1), to), to)
                                : d::svf_reciprocal(to);
                        w = {g, w.k, static_cast<word>(a1), d::svf_a2(g, a1)};
                    }
                }
            }
            frame(t, words, ic, x, v, y, saw);
        }
    };

    struct errors {
        double      most = 0.0, squares = 0.0;
        std::size_t count = 0;

        void take(double e) {
            most = std::max(most, std::fabs(e));
            squares += e * e;
            ++count;
        }

        double rms() const {
            return std::sqrt(squares / static_cast<double>(std::max<std::size_t>(count, 1)));
        }
    };

    /// The tree in T whose `g` move linearly.
    template <typename T>
    struct moving_real {
        const walk&          t;
        std::vector<real>    now, goal, step;
        std::uint32_t        left = 0;
        std::vector<four<T>> words;
        std::vector<T>       ic, v;

        moving_real(const walk& tree, const std::vector<real>& gs)
        : t(tree)
        , now(gs)
        , goal(gs)
        , step(gs.size(), 0)
        , ic(2 * tree.sections, T{0})
        , v(tree.values) {
            derive();
        }

        void derive() {
            words.clear();
            for (const real g : now) {
                for (const double k : real_ks_at(t.order)) {
                    const d::svf_pair<T> p = d::svf_derived(static_cast<T>(g), static_cast<T>(k));
                    words.push_back({static_cast<T>(g), static_cast<T>(k), p[0], p[1]});
                }
            }
        }

        void to(const std::vector<real>& gs, std::uint32_t frames) {
            for (std::size_t s = 0; s < gs.size(); ++s) {
                step[s] = frames == 0 ? 0 : (gs[s] - now[s]) / static_cast<real>(frames);
            }
            goal = gs;
            left = frames;
            if (frames == 0) {
                now = goal;
                derive();
            }
        }

        void run(T x, T* y) {
            if (left > 0) {
                --left;
                for (std::size_t s = 0; s < now.size(); ++s) {
                    now[s] = goal[s] - step[s] * static_cast<real>(left);
                }
                derive();
            }
            frame(t, words, ic, x, v, y);
        }
    };

    /// The error of the bands and of the sum over a run whose design moves at `move`, over `ramp` frames.
    struct run_errors {
        errors own_band, own_sum, ideal_band, ideal_sum, float_band, float_sum;
    };

    run_errors compare(const walk& t, const std::vector<double>& from, const std::vector<double>& to,
                       std::size_t frames, std::size_t move, std::uint32_t ramp, std::size_t settle, double tone) {
        moving_tree             fixed(t, g_words(from));
        moving_real<real>       ideal(t, exact_gs(from));
        moving_real<float>      single(t, float_gs(from));
        std::vector<real>       own_ic(2 * t.sections, 0), own_v(t.values);
        std::vector<value>      y(t.bands);
        std::vector<real>       a(t.bands), b(t.bands);
        std::vector<float>      c(t.bands);
        std::vector<four<real>> own_words = as_numbers<real>(fixed.words);
        std::mt19937            draw(1);
        run_errors              out;
        for (std::size_t n = 0; n < frames; ++n) {
            if (n == move && move != 0) {
                fixed.to(g_words(to), ramp);
                ideal.to(exact_gs(to), ramp);
                single.to(float_gs(to), ramp);
                own_words = as_numbers<real>(fixed.words);
            }
            const auto x     = tone > 0.0 ? static_cast<sample>(std::lround(
                                            std::cos(6.283185307179586 * tone * static_cast<double>(n)) * 134217727.0))
                                          : static_cast<sample>(catenae::shift_right(static_cast<std::int32_t>(draw()), 4));
            const bool moves = fixed.left > 0;
            fixed.run(catenae::shift_left(static_cast<value>(x), k_below), y.data());
            if (moves) {
                own_words = as_numbers<real>(fixed.words);
            }
            const real in = static_cast<real>(x) / 134217728.0L;
            frame(t, own_words, own_ic, in, own_v, a.data());
            ideal.run(in, b.data());
            single.run(static_cast<float>(x) / 134217728.0F, c.data());
            if (n < settle) {
                continue;
            }
            real         whole = 0, own = 0, best = 0;
            float        f   = 0.0F;
            std::int64_t sum = 0;
            for (std::size_t i = 0; i < t.bands; ++i) {
                const sample s = as_sample(y[i]);
                const real   v = static_cast<real>(s) / 134217728.0L;
                sum += s;
                own += a[i];
                best += b[i];
                f += c[i];
                out.own_band.take(static_cast<double>(v - a[i]));
                out.ideal_band.take(static_cast<double>(v - b[i]));
                out.float_band.take(static_cast<double>(static_cast<real>(c[i]) - b[i]));
            }
            whole = static_cast<real>(sum) / 134217728.0L;
            out.own_sum.take(static_cast<double>(whole - own));
            out.ideal_sum.take(static_cast<double>(whole - best));
            out.float_sum.take(static_cast<double>(static_cast<real>(f) - best));
        }
        return out;
    }

    void print(const run_errors& e) {
        std::printf(" %6.3f %6.3f  %7.1f  %6.3f %6.3f  %7.1f   %7.1f %7.1f   %7.1f %7.1f\n", e.own_band.most / k_lsb,
                    e.own_band.rms() / k_lsb, decibels(e.own_band.rms()), e.own_sum.most / k_lsb,
                    e.own_sum.rms() / k_lsb, decibels(e.own_sum.rms()), decibels(e.ideal_band.rms()),
                    decibels(e.ideal_sum.rms()), decibels(e.float_band.rms()), decibels(e.float_sum.rms()));
    }

    void header() {
        std::printf(
            "                                            over its own words, last bits and dB rms      over the exact "
            "corners, dB rms\n"
            "order bands  corners                  band most  rms     dB    sum most   rms     dB      band     sum    "
            "float band   sum\n");
    }

    void error(std::size_t order) {
        for (const std::size_t bands : {2u, 3u, 4u, 6u, 10u, 16u}) {
            const walk t(bands, order);
            for (const layout& l : layouts(bands)) {
                const std::size_t frames = l.cycles[0] < 0.001 ? 200000 : 60000;
                std::printf("LR%-3zu %5zu  %-20s ", order, bands, l.name);
                print(compare(t, l.cycles, l.cycles, frames, 0, 0, frames / 4, 0.0));
            }
        }
    }

    void ramp(std::size_t order) {
        for (const std::size_t bands : {2u, 4u, 10u}) {
            const walk t(bands, order);
            struct way {
                const char*         name;
                std::vector<double> from, to;
            };
            const std::vector<way> ways = {
                {"an octave up", spread(bands, 100.0 / 48000.0, 5000.0 / 48000.0),
                 spread(bands, 200.0 / 48000.0, 10000.0 / 48000.0)},
                {"4.8 Hz to 1 kHz up", spread(bands, 1.0e-4, 1000.0 / 48000.0), spread(bands, 200.0 / 48000.0, 0.45)},
                {"the top to the lowest", spread(bands, 0.45, 0.49), spread(bands, 1.0e-4, 0.002)}};
            for (const way& w : ways) {
                for (const std::uint32_t frames : {64u, 480u, 4800u, 48000u}) {
                    std::printf("LR%-3zu %5zu  %-21s over %5u", order, bands, w.name, frames);
                    const run_errors e = compare(t, w.from, w.to, 4000 + frames, 4000, frames, 4000, 0.0);
                    std::printf("  %6.3f %8.1f   %6.3f %8.1f    %8.1f %8.1f    %8.1f\n", e.own_band.most / k_lsb,
                                decibels(e.own_band.rms()), e.own_sum.most / k_lsb, decibels(e.own_sum.rms()),
                                decibels(e.ideal_band.rms()), decibels(e.ideal_sum.rms()), decibels(e.float_sum.rms()));
                }
            }
        }
    }

    /// The response of every band at z = e^(jw) over words in long double.
    std::vector<std::complex<real>> response(const walk& t, const std::vector<four<real>>& words, real w) {
        using c          = std::complex<real>;
        const c        z = std::polar(real{1}, w);
        std::vector<c> v(t.values);
        v[0] = 1;
        for (const op& p : t.ops) {
            const four<real>& s = words[p.split * t.pairs + p.pair];
            // (ic1, ic2) = (zI - A)^-1 B, A = ((2 a1 - 1, -2 a2), (2 g a1, 1 - 2 g a2)), B = (2 a2, 2 g a2).
            const c a = z - (2 * s.a1 - 1), b = 2 * s.a2, e = -2 * s.g * s.a1, f = z - (1 - 2 * s.g * s.a2);
            const c det = a * f - b * e;
            const c i1  = (f * (2 * s.a2) - b * (2 * s.g * s.a2)) / det,
                    i2  = (a * (2 * s.g * s.a2) - e * (2 * s.a2)) / det;
            const c v1 = s.a1 * i1 + s.a2 * (real{1} - i2), v2 = i2 + s.g * v1;
            const c x   = v[p.from];
            const c low = x * v2, high = x * (real{1} - s.k * v1 - v2), pass = x * (real{1} - 2 * s.k * v1);
            v[p.to] = p.kind == part::high ? high : (p.kind == part::pass ? pass : low);
            if (p.kind == part::split) {
                v[p.to_high] = high;
            }
        }
        std::vector<c> out;
        for (const std::size_t o : t.outs) {
            out.push_back(v[o]);
        }
        return out;
    }

    /// Every section's words as the float designer makes them.
    std::vector<four<real>> single_words(const std::vector<double>& cycles, std::size_t order) {
        std::vector<four<real>> out;
        for (const double f : cycles) {
            for (const double k : real_ks_at(order)) {
                const d::svf_pair<float> p = d::svf_derived(g_of(f), static_cast<float>(k));
                out.push_back({static_cast<real>(g_of(f)), static_cast<real>(static_cast<float>(k)),
                               static_cast<real>(p[0]), static_cast<real>(p[1])});
            }
        }
        return out;
    }

    /// The most the sum of the words' response leaves 0 dB by over 2,001 frequencies, and where.
    std::array<double, 2> unflat(const walk& t, const std::vector<four<real>>& words) {
        double at = 0.0, by = 0.0;
        for (int i = 0; i <= 2000; ++i) {
            const double       f   = 2.0e-5 * std::pow(0.4999 / 2.0e-5, i / 2000.0);
            std::complex<real> sum = 0;
            for (const auto& b : response(t, words, 2 * 3.14159265358979323846264338327950288L * f)) {
                sum += b;
            }
            const double off = std::fabs(decibels(static_cast<double>(std::abs(sum))));
            if (off > by) {
                by = off;
                at = f;
            }
        }
        return {by, at};
    }

    /// A tone's gain, dB, by its own quadrature: what `run` is given and what it gives, from `from` frames on.
    template <typename Run>
    double tone_gain(double f, double constant, double peak, std::size_t from, std::size_t frames, Run&& run) {
        double c = 0.0, s = 0.0, cx = 0.0, sx = 0.0;
        for (std::size_t n = 0; n < frames; ++n) {
            const double                phase   = 6.283185307179586 * std::fmod(f * static_cast<double>(n), 1.0);
            const std::array<double, 2> through = run(constant + peak * std::cos(phase));
            if (n >= from) {
                c += through[1] * std::cos(phase);
                s += through[1] * std::sin(phase);
                cx += through[0] * std::cos(phase);
                sx += through[0] * std::sin(phase);
            }
        }
        return decibels(std::hypot(c, s) / std::hypot(cx, sx));
    }

    /// The integers from a value to the bands' sum: what went in and what came out.
    class through_integers {
        moving_tree        m_stage;
        std::vector<value> m_y;
        double             m_full;

      public:
        through_integers(const walk& t, const std::vector<double>& cycles, double full)
        : m_stage(t, g_words(cycles))
        , m_y(t.bands)
        , m_full(full) {}

        std::array<double, 2> operator()(double x) {
            const auto   q   = static_cast<sample>(std::lround(x * m_full));
            std::int64_t sum = 0;
            m_stage.run(catenae::shift_left(static_cast<value>(q), k_below), m_y.data());
            for (const value b : m_y) {
                sum += as_sample(b);
            }
            return {q * k_lsb, static_cast<double>(sum) * k_lsb};
        }
    };

    void flat(std::size_t order) {
        for (const std::size_t bands : {2u, 4u, 10u, 16u}) {
            const walk t(bands, order);
            for (const layout& l : layouts(bands)) {
                const std::array<double, 2> own = unflat(t, as_numbers<real>(fixed_words(g_words(l.cycles), order)));
                const std::array<double, 2> in_float = unflat(t, single_words(l.cycles, order));
                // Tones through the integers, each long enough to settle, over whole periods of every one.
                const std::size_t settle = l.cycles[0] < 0.001 ? 150000 : 30000;
                double            heard  = 0.0;
                for (const double f : {0.0005, 0.004, 0.03, 0.2, 0.45}) {
                    heard = std::max(heard, std::fabs(tone_gain(f, 0.0, 1.0, settle, settle + 20000,
                                                                through_integers(t, l.cycles, 134217727.0))));
                }
                std::printf("LR%-3zu %5zu  %-20s %12.2e at %-9.3g %12.2e %14.2e\n", order, bands, l.name, own[0],
                            own[1], heard, in_float[0]);
            }
        }
    }

    /// A quiet low tone on a constant, and a constant alone.
    void quiet(std::size_t order) {
        for (const std::size_t bands : {2u, 4u, 10u}) {
            const walk t(bands, order);
            for (const double low : {20.0, 100.0}) {
                const std::vector<double> cycles = spread(bands, low / 48000.0, 8000.0 / 48000.0);
                std::printf("LR%-3zu %5zu  %5.0f Hz to 8 kHz ", order, bands, low);
                for (const double level : {-60.0, -80.0, -100.0, -120.0}) {
                    const double peak = std::pow(10.0, level / 20.0);
                    const double fixed =
                        tone_gain(1.0 / 2400.0, 0.5, peak, 72000, 96000, through_integers(t, cycles, 134217728.0));
                    moving_real<float> stage(t, float_gs(cycles));
                    std::vector<float> z(bands);
                    const double       single =
                        tone_gain(1.0 / 2400.0, 0.5, peak, 72000, 96000, [&](double x) -> std::array<double, 2> {
                            double sum = 0.0;
                            stage.run(static_cast<float>(x), z.data());
                            for (const float b : z) {
                                sum += static_cast<double>(b);
                            }
                            return {static_cast<double>(static_cast<float>(x)), sum};
                        });
                    std::printf("  %9.4f (%8.3f)", fixed, single);
                }
                std::printf("\n");
            }
        }
    }

    /// The last frame of `frames` of silence at which a band is not 0, counted from 1, and the largest it is from
    /// `tail` on, each kept where it is the larger.
    void silence(moving_tree& stage, std::vector<value>& y, std::size_t frames, std::size_t tail, std::size_t& last,
                 std::int64_t& left) {
        for (std::size_t n = 0; n < frames; ++n) {
            stage.run(0, y.data());
            for (const value b : y) {
                if (as_sample(b) != 0) {
                    last = std::max(last, n + 1);
                    left = n >= tail ? std::max<std::int64_t>(left, std::abs(as_sample(b))) : left;
                }
            }
        }
    }

    /// How far the sum rests from a constant, how much of it a band above the lowest has, and what silence leaves.
    struct rested {
        std::int64_t off = 0, spilt = 0, left = 0, state = 0;
        std::size_t  last = 0;

        void hold(const walk& t, const std::vector<word>& g, std::size_t tail, std::int64_t x) {
            moving_tree        stage(t, g);
            std::vector<value> y(t.bands);
            for (std::size_t i = 0; i < tail; ++i) {
                stage.run(catenae::shift_left(static_cast<value>(x), k_below), y.data());
            }
            std::int64_t sum = 0;
            for (std::size_t b = 0; b < t.bands; ++b) {
                sum += as_sample(y[b]);
                // The lowest band alone passes a constant.
                spilt = std::max<std::int64_t>(spilt, b == 0 ? 0 : std::abs(as_sample(y[b])));
            }
            off = std::max(off, std::abs(sum - x));
            silence(stage, y, 2 * tail, tail, last, left);
            for (const value v : stage.ic) {
                state = std::max(state, std::abs(v));
            }
        }
    };

    /// A constant held, and then silence: how far the sum rests from the constant, and what is left of it.
    void settle(std::size_t order) {
        for (const std::size_t bands : {2u, 4u, 10u, 16u}) {
            const walk t(bands, order);
            for (const layout& l : layouts(bands)) {
                const std::vector<word> g    = g_words(l.cycles);
                const fixed_numbers     n    = numbers_for<float>(t, fixed_words(g, order));
                const auto              tail = static_cast<std::size_t>(n.exact);
                std::mt19937            draw(static_cast<std::uint32_t>(bands));
                rested                  r;
                for (const std::int64_t x : {std::int64_t{1}, std::int64_t{-1}, std::int64_t{327}, std::int64_t{-7345},
                                             std::int64_t{134217728}, std::int64_t{-134217728},
                                             std::int64_t{static_cast<std::int32_t>(draw()) >> 4},
                                             std::int64_t{static_cast<std::int32_t>(draw()) >> 14}}) {
                    r.hold(t, g, tail, x);
                }
                std::printf("LR%-3zu %5zu  %-20s %6lld %6lld   %10zu %10zu %8lld %14.2e %12.3f\n", order, bands, l.name,
                            static_cast<long long>(r.off), static_cast<long long>(r.spilt), tail, r.last,
                            static_cast<long long>(r.left), static_cast<double>(r.state) / 16777216.0,
                            n.rounding + n.left);
            }
        }
    }

    /// The largest of the closed forms over the layouts it is shown.
    struct forms {
        double              most = 0.0, left = 0.0, apart = 0.0, exact = 0.0;
        std::size_t         made = 0, past = 0;
        std::vector<double> where;

        void look(const walk& t, const std::vector<double>& f) {
            const std::vector<word> g = g_words(f);
            if (std::adjacent_find(g.begin(), g.end(), [](word a, word b) { return b <= a; }) != g.end()) {
                return;
            }
            const std::vector<four<word>> w = fixed_words(g, t.order);
            const fixed_numbers           a = numbers_for<float>(t, w), b = numbers_for<double>(t, w);
            ++made;
            past += a.rounding + a.left >= 0.5 ? 1 : 0;
            apart = std::max(apart, std::fabs(a.exact / b.exact - 1.0));
            exact = std::max(exact, a.exact);
            left  = std::max(left, a.left);
            if (a.rounding > most) {
                most  = a.rounding;
                where = f;
            }
        }
    };

    using uniform = std::uniform_real_distribution<double>;

    void tail_forms(std::size_t order, std::mt19937& draw, uniform& unit) {
        for (const std::size_t bands : {2u, 4u, 10u, 16u}) {
            const walk t(bands, order);
            forms      all;
            for (const layout& l : layouts(bands)) {
                all.look(t, l.cycles);
            }
            const int tries = bands < 10 ? 3000 : 500;
            for (int i = 0; i < tries; ++i) {
                const double a = 1.0e-4 * std::pow(4900.0, unit(draw)), b = 1.0e-4 * std::pow(4900.0, unit(draw));
                std::vector<double> f;
                for (std::size_t s = 0; s + 1 < bands; ++s) {
                    f.push_back(std::min(a, b) * std::pow(std::max(a, b) / std::min(a, b), unit(draw)));
                }
                std::sort(f.begin(), f.end());
                all.look(t, f);
            }
            std::printf("LR%-3zu %5zu %6zu  %12.3g %10.3g %8zu   %12.0f %10.1e   lowest %.3g, highest %.3g\n", order,
                        bands, all.made, all.most, all.left, all.past, all.exact, all.apart, all.where.front(),
                        all.where.back());
        }
    }

    void tail_memories(std::size_t order, std::mt19937& draw, uniform& unit) {
        for (const std::size_t bands : {2u, 4u, 10u}) {
            const walk t(bands, order);
            for (const layout& l : layouts(bands)) {
                const std::vector<word> g = g_words(l.cycles);
                const auto   tail = static_cast<std::size_t>(numbers_for<float>(t, fixed_words(g, order)).exact);
                std::size_t  last = 0;
                std::int64_t left = 0;
                for (int i = 0; i < 6; ++i) {
                    moving_tree        stage(t, g);
                    std::vector<value> y(bands);
                    for (value& v : stage.ic) {
                        const double x = unit(draw);
                        v              = static_cast<value>((i < 3 ? (x < 0.5 ? -1.0 : 1.0) : 2.0 * x - 1.0)
                                                            * static_cast<double>(d::k_svf_state_limit<value> - 1024));
                    }
                    silence(stage, y, tail + tail / 2, tail, last, left);
                }
                std::printf("LR%-3zu %5zu  %-24s %15zu %18zu %14lld\n", order, bands, l.name, tail, last,
                            static_cast<long long>(left));
            }
        }
    }

    /// The closed forms over many layouts, in float beside double, and the memory from its limit to rest.
    void tails(std::size_t order) {
        std::mt19937 draw(static_cast<std::uint32_t>(order));
        uniform      unit(0.0, 1.0);
        tail_forms(order, draw, unit);
        std::printf(
            "the memory put at random within its limit and then silence: frames until every band is 0 for good\n"
            "order bands  corners                    the exact tail     the last not 0   the largest after the tail\n");
        tail_memories(order, draw, unit);
    }

} // namespace

int main(int argc, char** argv) {
    const std::string              mode = argc > 1 ? argv[1] : "";
    const std::vector<std::size_t> orders =
        argc > 2 ? std::vector<std::size_t>{std::stoul(argv[2])} : std::vector<std::size_t>{4, 8};
    if (mode == "error") {
        std::printf(
            "At rest, white noise of peak 1.0, the first quarter of the run left out; the float stage's beside, both over the "
            "exact corners\n");
        header();
        for (const std::size_t o : orders) {
            error(o);
        }
    }
    else if (mode == "ramp") {
        std::printf(
            "Inside a ramp, white noise of peak 1.0, the ramp's frames alone\n"
            "                                             over the words it ran: band most, dB rms; sum most, dB rms    "
            "over a ramp of the exact corners: band, sum; float's sum\n");
        for (const std::size_t o : orders) {
            ramp(o);
        }
    }
    else if (mode == "flat") {
        std::printf(
            "The sum's magnitude, the most it leaves 0 dB by: of the words' response at 2,001 frequencies; of five "
            "tones at full level through\nthe integers; and of float's words' response at the same frequencies\n"
            "order bands  corners                   the words, dB             tones, dB   float's words, dB\n");
        for (const std::size_t o : orders) {
            flat(o);
        }
    }
    else if (mode == "quiet") {
        std::printf(
            "A tone of 20 Hz on a constant of 0.5 through the sum, dB, and in brackets float's\n"
            "order bands  corners             at -60 dB              at -80                 at -100                at -120\n");
        for (const std::size_t o : orders) {
            quiet(o);
        }
    }
    else if (mode == "settle") {
        std::printf(
            "Eight constants, each held for the exact tail, then silence for twice it\n"
            "order bands  corners       the sum off, a high band   exact tail   last not 0   left after   the memory at rest   the bound, last bits\n");
        for (const std::size_t o : orders) {
            settle(o);
        }
    }
    else if (mode == "tails") {
        std::printf(
            "The closed forms in float over layouts drawn log-evenly: the most the roundings can hold a band at and the "
            "most the memory leaves it, in the\nsample's last bit; how many designs pass half of it; the longest exact "
            "tail; how far float's is from double's\n"
            "order bands   made    roundings       left     past   longest tail      apart\n");
        for (const std::size_t o : orders) {
            tails(o);
        }
    }
    else {
        return 2;
    }
    return 0;
}
