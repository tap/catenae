// Copyright 2026 Timothy Place

/// @file between.cpp
/// @brief How loud a band of the ramping bank gets on the way between two designs, and what a move
/// through designs between takes from it.
///
/// Throwaway (docs/sketches/multiband). The ramp moves `g`, `k` and the mix in a straight line, and
/// the words between two designs are no design. Contraction off, at 48 kHz where a frequency is in
/// Hz. What it prints README.md quotes ("How loud a band is on the way"); it returns 0 when each band
/// it asked for was made and each search met its own check.
///
///   1  the largest gain of the words between two designs, at rest on them, searched over every band
///      the format accepts and over the bands a listener meets, by order and by fit
///   2  the stage, in `float`, at the pairs the first section found, by the ramp's length
///   3  moves a host makes, in one ramp and through designs between
///   4  the largest gain of the words, by how far apart in centre and in Q the two designs are
///   5  the rule of README.md on the stage, searched over the bands a listener meets
///   6  a band's own memory, where its Q falls: one centre, by the move's length
///   7  one design to another from near the top of the band
///   8  no input and one design: a section's energy, and the whole band's
///
/// The words of the first and fourth sections are worked here in `double` (`words_of`), a search asking
/// for millions; every pair a search ends on is designed by the sketch's designer too, and the two
/// must agree on its gain.

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <type_traits>
#include <utility>
#include <vector>

#include "catenae/stage_traits.h"
#include "host_thread.h"
#include "sketch/filter_bank.h"

namespace {

    using sketch::band_fit;
    using sketch::redesign;
    using cplx = std::complex<double>;

    constexpr double k_rate = 48000.0;
    constexpr double k_pi   = 3.14159265358979323846;

    bool g_good = true; ///< cleared where a band is refused or a check fails

    template <std::size_t N>
    using count = std::integral_constant<std::size_t, N>;

    const char* name_of(band_fit fit) {
        return fit == band_fit::edges ? "edges " : "centre";
    }

    double decibels(double x) {
        return 20.0 * std::log10(std::max(x, 1e-300));
    }

    /// A band: its centre in cycles per sample and its Q.
    struct band {
        double f;
        double q;
    };

    struct move {
        band from;
        band to;
    };

    /// The point `part` of the way from one band to another, evenly in the logarithms of both.
    band between(const move& m, double part) {
        return {m.from.f * std::pow(m.to.f / m.from.f, part), m.from.q * std::pow(m.to.q / m.from.q, part)};
    }

    /// How far a move goes, in octaves: the larger of its centre's and its Q's.
    double octaves_of(const move& m) {
        return std::max(std::fabs(std::log2(m.to.f / m.from.f)), std::fabs(std::log2(m.to.q / m.from.q)));
    }

    /// The bands a search draws from.
    struct domain {
        const char* title;
        double      f_low;
        double      f_high;
        double      q_low;
        double      q_high;
    };

    /// Every band the format accepts: the centres it has, and Qs past any its dampings allow, which the
    /// kernel's own bounds then refuse.
    template <typename S>
    domain accepted(const char* title) {
        return {title, static_cast<double>(catenae::svf_min_frequency<S>),
                static_cast<double>(catenae::svf_max_frequency<S>), sizeof(S) == sizeof(float) ? 1e-4 : 1e-12, 1e5};
    }

    constexpr domain k_met = {"20 Hz to 20 kHz at 48 kHz, Q 0.35 to 20", 20.0 / k_rate, 20000.0 / k_rate, 0.35, 20.0};

    // ---- The words, worked here ------------------------------------------------------------------

    struct row {
        double g;
        double k;
        double m;
    };

    template <std::size_t N>
    using rows = std::array<row, N>;

    double warped(double f) {
        return f < 0.25 ? std::tan(k_pi * f) : 1.0 / std::tan(k_pi * (0.5 - f));
    }

    /// Its inverse: the frequency, in cycles per sample, of a warped one.
    double unwarped(double w) {
        return w < 1.0 ? std::atan(w) / k_pi : 0.5 - std::atan(1.0 / w) / k_pi;
    }

    /// The sections of a band, as filter_bank_design.cpp's comment gives them, or false where the format S
    /// refuses it.
    template <typename S, std::size_t N>
    bool words_of(const band& b, band_fit fit, rows<N>& out) {
        const double low  = static_cast<double>(catenae::svf_min_frequency<S>);
        const double high = static_cast<double>(catenae::svf_max_frequency<S>);
        const double held = static_cast<double>(sketch::filter_bank_highest_edge<S>);
        double       g0   = 0;
        double       d    = 0;
        if (fit == band_fit::centre) {
            if (b.f < low || b.f > high) {
                return false;
            }
            g0 = warped(b.f);
            d  = 1.0 / b.q;
        }
        else {
            const double h     = 0.5 / b.q;
            const double root  = std::sqrt(1.0 + h * h);
            const double lower = b.f / (root + h);
            // A hair under the held edge, so that a designer in either format takes the centre.
            if (lower < low || !(b.f < held * (1.0 - 1e-6))) {
                return false;
            }
            const double t1 = warped(lower);
            const double t2 = warped(std::min(held, b.f * (root + h)));
            g0              = std::sqrt(t1 * t2);
            d               = (t2 - t1) / g0;
        }
        std::size_t at = 0;
        if (N % 2 == 1) {
            out[at++] = {g0, d, d};
        }
        for (std::size_t i = 0; i < N / 2; ++i) {
            const double angle = static_cast<double>(2 * i + 1 + (N % 2)) * k_pi / static_cast<double>(2 * N);
            const cplx   a     = d * cplx(-std::cos(angle), std::sin(angle));
            cplx         r     = std::sqrt(a * a - 4.0);
            if ((std::conj(a) * r).real() < 0) {
                r = -r;
            }
            const cplx   upper  = (a + r) / 2.0;
            const double radius = std::abs(upper);
            const double k      = -2.0 * upper.real() / radius;
            out[at++]           = {g0 / radius, k, d * radius};
            out[at++]           = {g0 * radius, k, d / radius};
        }
        // A hair inside the kernel's bounds, so that a designer in S, which rounds, takes what this takes.
        constexpr double k_in   = 1.0001;
        const auto       g_low  = static_cast<double>(catenae::detail::k_svf_g_low<S>);
        const auto       g_high = static_cast<double>(catenae::detail::k_svf_g_high<S>);
        return std::all_of(out.begin(), out.end(), [&](const row& w) {
            return w.k >= 0.010001 && w.k <= 15.999 && w.g >= g_low * k_in && w.g <= g_high / k_in;
        });
    }

    /// The gain at the warped frequency `w` of the words `part` of the way from `a` to `b`.
    template <std::size_t N>
    double gain_between(const rows<N>& a, const rows<N>& b, double part, double w) {
        double squared = 1.0;
        for (std::size_t i = 0; i < N; ++i) {
            const double g    = a[i].g + (b[i].g - a[i].g) * part;
            const double k    = a[i].k + (b[i].k - a[i].k) * part;
            const double m    = a[i].m + (b[i].m - a[i].m) * part;
            const double x    = w / g;
            const double away = 1.0 - x * x;
            squared *= m * m * x * x / (away * away + k * k * x * x);
        }
        return std::sqrt(squared);
    }

    /// What a search of the words found.
    struct found {
        double gain = -1e9; ///< dB, the largest
        move   pair{};
        double part = 0; ///< how far along the straight line
        double tone = 0; ///< cycles per sample
    };

    /// The largest gain on the way between two bands of `over`, no further apart than `f_octaves` in centre
    /// and `q_octaves` in Q: `starts` descents, each from the best of 400 draws, over the first band, the
    /// step to the second, the part of the way and the tone, a step length doubled and halved until it is
    /// under a millionth.
    template <typename S, std::size_t N>
    found searched(band_fit fit, const domain& over, double f_octaves, double q_octaves, int starts,
                   std::uint64_t seed) {
        using point             = std::array<double, 6>;
        constexpr double k_none = -1e9;
        std::mt19937_64  draw(seed);
        const auto       uniform = [&](double a, double b) {
            return a + (b - a) * std::uniform_real_distribution<double>()(draw);
        };
        std::normal_distribution<double> normal;
        // A band is drawn by the logarithms of its warped centre and its Q, so that a step is as fine near
        // Nyquist as it is low; the bound on two centres' distance is of the centres themselves.
        const double ln2  = std::log(2.0);
        const double c_lo = std::log(warped(over.f_low));
        const double c_hi = std::log(warped(over.f_high));
        const double q_lo = std::log(over.q_low);
        const double q_hi = std::log(over.q_high);
        const bool   near = f_octaves < 90.0;
        const double q_by = std::min(q_octaves * ln2, q_hi - q_lo);
        const auto   held = [](double x, double a, double b) { return std::min(std::max(x, a), b); };
        const auto   pair = [&](const point& x) {
            const double from = unwarped(std::exp(x[0]));
            const double to   = near ? from * std::exp(x[2]) : unwarped(std::exp(x[2]));
            return move{{from, std::exp(x[1])}, {to, std::exp(x[1] + x[3])}};
        };
        const auto part = [](double x) { return 1.0 / (1.0 + std::exp(-x)); };
        const auto cost = [&](point& x) {
            x[0] = held(x[0], c_lo, c_hi);
            x[1] = held(x[1], q_lo, q_hi);
            if (near) {
                const double from = std::log(unwarped(std::exp(x[0])));
                x[2]              = held(held(x[2], -f_octaves * ln2, f_octaves * ln2), std::log(over.f_low) - from,
                                         std::log(over.f_high) - from);
            }
            else {
                x[2] = held(x[2], c_lo, c_hi);
            }
            x[3]         = held(held(x[3], -q_by, q_by), q_lo - x[1], q_hi - x[1]);
            x[4]         = held(x[4], -16.0, 16.0);
            const move m = pair(x);
            rows<N>    a;
            rows<N>    b;
            if (!words_of<S, N>(m.from, fit, a) || !words_of<S, N>(m.to, fit, b)) {
                return k_none;
            }
            const double w = std::exp(x[5]);
            return unwarped(w) > 0.49999 ? k_none : decibels(gain_between(a, b, part(x[4]), w));
        };
        found best;
        for (int s = 0; s < starts; ++s) {
            point  x{};
            double top = k_none;
            for (int i = 0; i < 400; ++i) {
                const double c_to = near ? uniform(-f_octaves * ln2, f_octaves * ln2) : uniform(c_lo, c_hi);
                point        y    = {uniform(c_lo, c_hi),  uniform(q_lo, q_hi), c_to,
                                     uniform(-q_by, q_by), uniform(-6.0, 6.0),  uniform(c_lo, c_hi)};
                if (near) {
                    y[5] = y[0] + uniform(-1.0, 1.0);
                }
                const double c = cost(y);
                if (c > top) {
                    top = c;
                    x   = y;
                }
            }
            const point sizes  = {0.5, 0.5, near ? 0.3 * f_octaves * ln2 : 0.5, 0.3 * q_by, 0.5, 0.5};
            double      length = 1.0;
            for (int rounds = 0; top > k_none && length > 1e-6 && rounds < 400; ++rounds) {
                bool better = false;
                for (int i = 0; i < 60; ++i) {
                    point y = x;
                    for (std::size_t j = 0; j < y.size(); ++j) {
                        if (uniform(0.0, 1.0) < 0.5) {
                            y[j] += length * sizes[j] * normal(draw);
                        }
                    }
                    const double c = cost(y);
                    if (c > top) {
                        better = better || c > top + 1e-6;
                        top    = c;
                        x      = y;
                    }
                }
                length *= better ? 1.3 : 0.5;
            }
            if (top > best.gain) {
                best = {top, pair(x), part(x[4]), unwarped(std::exp(x[5]))};
            }
        }
        return best;
    }

    /// The largest gain between the pair's two rows over a grid: 4,001 parts, evenly in the logarithm of
    /// the part's odds and so close to both ends, by 8,001 tones evenly in the logarithm of the warped
    /// frequency, from 1e-6 of the rate to 0.49999.
    template <std::size_t N>
    double gridded(const rows<N>& a, const rows<N>& b) {
        const double        low = std::log(warped(1e-6));
        const double        by  = (std::log(warped(0.49999)) - low) / 8000.0;
        std::vector<double> at;
        for (int j = 0; j <= 8000; ++j) {
            at.push_back(std::exp(low + by * j));
        }
        double top = 0;
        for (int i = 0; i <= 4000; ++i) {
            const double part = 1.0 / (1.0 + std::exp(-(i - 2000) / 2000.0 * 16.0));
            for (const double w : at) {
                top = std::max(top, gain_between(a, b, part, w));
            }
        }
        return decibels(top);
    }

    // ---- The stage -------------------------------------------------------------------------------

    /// Tones a run is given at once: a band is linear, so each tone's cosine and sine are two channels, and
    /// the two outputs' magnitude is the most any phase of the tone gives at that frame.
    constexpr std::size_t k_tones = 32;
    using tones                   = std::array<double, k_tones>;

    template <std::size_t N>
    using stage_of = sketch::filter_bank<float, 2 * k_tones, 1, N, redesign::ramps>;

    template <std::size_t N>
    bool design_of(const band& b, band_fit fit, std::uint32_t ramp,
                   std::vector<typename stage_of<N>::design_type>& out) {
        sketch::filter_bank_spec<float, 1> spec{};
        spec.bands.centre = {static_cast<float>(b.f)};
        spec.bands.q      = {static_cast<float>(b.q)};
        spec.fit          = fit;
        const auto made   = stage_of<N>::design_type::from_spec(spec, ramp);
        if (made.has_value()) {
            out.push_back(*made);
        }
        return made.has_value();
    }

    struct heard {
        double top  = -1e9; ///< dB, the largest envelope
        double tone = 0;    ///< the tone that had it, cycles per sample
    };

    /// The largest envelope any of `at` has while a band moves through `designs` designs, the last the
    /// band it goes to, one before each buffer of `buffer` frames and each ramped to over that buffer, and
    /// `after` frames more. The band starts at rest in each tone, its memory the tone's own. A buffer of 0
    /// is a step to the last. A band the designer refuses is no move.
    template <std::size_t N>
    heard played(const move& m, band_fit fit, std::uint32_t buffer, std::size_t designs, const tones& at,
                 std::size_t after) {
        std::vector<typename stage_of<N>::design_type> made;
        if (buffer == 0) {
            designs = 1;
        }
        for (std::size_t i = 0; i <= designs; ++i) {
            const band b = i == 0         ? m.from
                           : i == designs ? m.to
                                          : between(m, static_cast<double>(i) / static_cast<double>(designs));
            if (!design_of<N>(b, fit, buffer, made)) {
                return {};
            }
        }
        stage_of<N>                        stage(made[0]);
        static typename stage_of<N>::state st;
        catenae::no_workspace              ws{};
        stage.reset(st);
        std::array<cplx, k_tones> turn;
        std::array<cplx, k_tones> phase;
        for (std::size_t t = 0; t < k_tones; ++t) {
            turn[t]  = std::polar(1.0, 2.0 * k_pi * at[t]);
            phase[t] = 1.0;
            cplx x   = 1.0;
            for (std::size_t s = 0; s < N; ++s) {
                const auto& w = made[0].filter.section(0, s);
                const cplx  z(0.0, warped(at[t]) / static_cast<double>(w.g));
                const cplx  band_node = x * z / (z * z + static_cast<double>(w.k) * z + 1.0);
                // ic1 of a frame is what the frame before left: 2 v1 - ic1, so v1 is the mean of the two.
                const cplx one = 2.0 * band_node / (1.0 + turn[t]);
                const cplx two = 2.0 * (band_node / z) / (1.0 + turn[t]);

                st.ic[0][2 * t][s]     = {static_cast<float>(one.real()), static_cast<float>(two.real())};
                st.ic[0][2 * t + 1][s] = {static_cast<float>(one.imag()), static_cast<float>(two.imag())};
                x                      = static_cast<double>(w.m1) * band_node;
            }
        }
        constexpr std::size_t                          k_most = 16;
        static std::array<float, 2 * k_tones * k_most> in;
        static std::array<float, 2 * k_tones * k_most> out;
        const std::size_t                              moving = std::size_t{buffer} * designs;
        heard                                          most;
        double                                         top  = 0;
        std::size_t                                    next = 1;
        for (std::size_t n = 0; n < moving + after;) {
            if (next <= designs && n == (next - 1) * buffer) {
                stage.set_design(made[next]);
                ++next;
            }
            const std::size_t end    = n < moving ? (n / buffer + 1) * buffer : moving + after;
            const std::size_t frames = std::min(k_most, end - n);
            for (std::size_t f = 0; f < frames; ++f) {
                for (std::size_t t = 0; t < k_tones; ++t) {
                    in[(f * k_tones + t) * 2]     = static_cast<float>(phase[t].real());
                    in[(f * k_tones + t) * 2 + 1] = static_cast<float>(phase[t].imag());
                    phase[t] *= turn[t];
                }
            }
            stage.run(st, ws, catenae::span<const float>(in.data(), frames * 2 * k_tones),
                      catenae::span<float>(out.data(), frames * 2 * k_tones));
            for (std::size_t f = 0; f < frames; ++f) {
                for (std::size_t t = 0; t < k_tones; ++t) {
                    const double re = static_cast<double>(out[(f * k_tones + t) * 2]);
                    const double im = static_cast<double>(out[(f * k_tones + t) * 2 + 1]);
                    if (re * re + im * im > top) {
                        top       = re * re + im * im;
                        most.tone = at[t];
                    }
                }
            }
            n += frames;
        }
        most.top = 10.0 * std::log10(std::max(top, 1e-300));
        return most;
    }

    /// Tones where a move is loud: a third of them about the band it leaves, within one and a half of its
    /// widths, a sixth about the one it goes to, and the rest by ratio over all it passes.
    tones about(const move& m) {
        tones       out{};
        std::size_t at     = 0;
        const auto  spread = [&](double low, double high, std::size_t n) {
            low  = std::max(low, 1e-5);
            high = std::min(high, 0.4999);
            for (std::size_t i = 0; i < n; ++i) {
                out[at++] = low * std::pow(high / low, static_cast<double>(i) / static_cast<double>(n - 1));
            }
        };
        const auto near = [&](const band& b, std::size_t n) {
            const double r = std::exp(1.5 / std::max(b.q, 0.5) / 2);
            spread(b.f / r, std::min(b.f * r, 0.4999), n);
        };
        near(m.from, k_tones / 3);
        near(m.to, k_tones / 6);
        spread(std::min(m.from.f, m.to.f) / 2, std::max(m.from.f, m.to.f) * 2, k_tones - at);
        return out;
    }

    /// The tones within `wide` times `tone` and no nearer Nyquist than 0.4999.
    tones finer_about(double tone, double wide) {
        tones out{};
        for (std::size_t t = 0; t < k_tones; ++t) {
            const double part = 2.0 * static_cast<double>(t) / (k_tones - 1.0) - 1.0;
            out[t]            = std::min(tone * std::pow(wide, part), 0.4999);
        }
        return out;
    }

    /// The largest envelope of a move over every tone, by three finer grids about the loudest.
    template <std::size_t N>
    heard loudest(const move& m, band_fit fit, std::uint32_t buffer, std::size_t designs, std::size_t after) {
        heard most  = played<N>(m, fit, buffer, designs, about(m), after);
        heard whole = played<N>(
            m, fit, buffer, designs,
            [] {
                tones all{};
                for (std::size_t i = 0; i < k_tones; ++i) {
                    all[i] = 2e-4 * std::pow(2499.0, static_cast<double>(i) / (k_tones - 1.0));
                }
                return all;
            }(),
            after);
        most        = whole.top > most.top ? whole : most;
        g_good      = g_good && most.top > -1e8;
        double wide = 1.3;
        for (int i = 0; i < 3; ++i) {
            const heard h = played<N>(m, fit, buffer, designs, finer_about(most.tone, wide), after);
            most          = h.top > most.top ? h : most;
            wide          = std::pow(wide, 0.15);
        }
        return most;
    }

    // ---- What it prints --------------------------------------------------------------------------

    void print_pair(const move& m) {
        std::printf("%8.1f Hz Q %-8.4g to %8.1f Hz Q %-8.4g", m.from.f * k_rate, m.from.q, m.to.f * k_rate, m.to.q);
    }

    template <typename S, std::size_t N>
    void words_row(band_fit fit, const domain& over, std::vector<move>* keep) {
        const found first  = searched<S, N>(fit, over, 99.0, 99.0, 100, 5);
        const found second = searched<S, N>(fit, over, 99.0, 99.0, 200, 77);
        const found best   = second.gain > first.gain ? second : first;
        rows<N>     a;
        rows<N>     b;
        words_of<S, N>(best.pair.from, fit, a);
        words_of<S, N>(best.pair.to, fit, b);
        const double grid = gridded(a, b);

        // The same pair by the sketch's designer, in double.
        const auto by_design = [&](const band& of, rows<N>& out) {
            sketch::filter_bank_spec<double, 1> spec{};
            spec.bands.centre = {of.f};
            spec.bands.q      = {of.q};
            spec.fit          = fit;
            const auto made   = sketch::filter_bank_table<double, 1, N>::from_spec(spec);
            g_good            = g_good && made.has_value();
            for (std::size_t s = 0; made.has_value() && s < N; ++s) {
                out[s] = {made->sections[s].g, made->sections[s].k, made->sections[s].m1};
            }
        };
        by_design(best.pair.from, a);
        by_design(best.pair.to, b);
        const double designed = decibels(gain_between(a, b, best.part, warped(best.tone)));
        const bool   met      = std::fabs(designed - best.gain) < 1e-3 && grid < best.gain + 0.05
                         && std::fabs(first.gain - second.gain) < 0.02;
        g_good = g_good && met;
        std::printf("  %zu  %s %+8.2f %+8.2f %+8.2f  ", N, name_of(fit), first.gain, second.gain, grid);
        print_pair(best.pair);
        std::printf(" %.4f of the way, %.1f Hz%s\n", best.part, best.tone * k_rate,
                    met ? "" : ": the searches, the grid and the designer do not agree");
        if (keep != nullptr) {
            keep->push_back(best.pair);
        }
    }

    template <typename S>
    void words_table(const domain& over, std::vector<move>* keep) {
        std::printf("\n%s\n  sections, fit  100 starts    200     grid   the pair, and where\n", over.title);
        for (const band_fit fit : {band_fit::centre, band_fit::edges}) {
            words_row<S, 1>(fit, over, keep);
            words_row<S, 2>(fit, over, keep);
            words_row<S, 3>(fit, over, keep);
            words_row<S, 4>(fit, over, keep);
        }
    }

    template <std::size_t N>
    void ramps_row(const move& m, band_fit fit) {
        std::printf("  %zu  %s ", N, name_of(fit));
        print_pair(m);
        for (const std::uint32_t ramp : {0u, 64u, 480u, 4800u, 48000u}) {
            std::printf(" %+8.2f", loudest<N>(m, fit, ramp, 1, 9600).top);
        }
        std::printf("\n");
        std::fflush(stdout);
    }

    void the_words() {
        std::printf("1. The largest gain of the words between two designs, at rest on them, dB over 0, by the\n"
                    "   straight line of g, k and the mix. Either design's own is 0 at most. Two searches of unlike\n"
                    "   seeds and starts, and the better pair over a grid of 4,001 parts by 8,001 tones to Nyquist,\n"
                    "   the three within 0.05 dB of each other.\n");
        std::vector<move> met;
        words_table<float>(accepted<float>("every band float accepts"), nullptr);
        words_table<double>(accepted<double>("every band double accepts"), nullptr);
        domain ones = accepted<float>("any centre float accepts, Q 1/16 to 100, the bands one section holds by centre");
        ones.q_low  = 0.0625;
        ones.q_high = 100.0;
        words_table<float>(ones, nullptr);
        words_table<float>(k_met, &met);
        std::printf("\n2. The stage, in float, at the pairs of the last table: the most any tone comes out at, dB,\n"
                    "   by the ramp's frames.\n\n%67s %8s %8s %8s %8s\n",
                    "a step", "64", "480", "4800", "48000");
        for (std::size_t i = 0; i < 2; ++i) {
            const band_fit fit = i == 0 ? band_fit::centre : band_fit::edges;
            ramps_row<1>(met[i * 4], fit);
            ramps_row<2>(met[i * 4 + 1], fit);
            ramps_row<3>(met[i * 4 + 2], fit);
            ramps_row<4>(met[i * 4 + 3], fit);
        }
    }

    /// A move of a list to another: each band's.
    struct example {
        const char*       title;
        band_fit          fit;
        std::vector<move> moves;
    };

    std::vector<example> examples() {
        const auto one = [](double from, double q, double to, double of) {
            return std::vector<move>{{{from / k_rate, q}, {to / k_rate, of}}};
        };
        // The ten octaves of 31.5 Hz to 16 kHz to ten thirds of 1 kHz to 8 kHz, band by band; and a
        // vocoder's 24 bands, by their centres.
        std::vector<move> graphic;
        const auto        octaves = sketch::at_rate<double>(*sketch::standard_bands<10>(31.5, 16000.0), k_rate);
        const auto        thirds  = sketch::at_rate<double>(*sketch::standard_bands<10>(1000.0, 8000.0), k_rate);
        g_good                    = g_good && octaves.has_value() && thirds.has_value();
        for (std::size_t b = 0; g_good && b < 10; ++b) {
            graphic.push_back({{octaves->centre[b], octaves->q[b]}, {thirds->centre[b], thirds->q[b]}});
        }
        std::vector<move> back;
        for (const move& m : graphic) {
            back.push_back({m.to, m.from});
        }
        std::vector<move> formant;
        std::vector<move> wide;
        for (int b = 0; b < 24; ++b) {
            const double f = 100.0 * std::pow(80.0, b / 23.0) / k_rate;
            formant.push_back({{f, 10.0}, {f * 1.5, 10.0}});
            wide.push_back({{f, 20.0}, {f, 5.0}});
        }
        return {{"an octave at 125 Hz to a third at 8 kHz", band_fit::edges, one(125, 1.4142, 8000, 4.3185)},
                {"a third at 8 kHz to an octave at 125 Hz", band_fit::edges, one(8000, 4.3185, 125, 1.4142)},
                {"an octave at 1 kHz to a third at 8 kHz", band_fit::edges, one(1000, 1.4142, 8000, 4.3185)},
                {"ten octaves' list to ten thirds'", band_fit::edges, graphic},
                {"ten thirds' list to ten octaves'", band_fit::edges, back},
                {"24 bands of Q 10, 100 Hz to 8 kHz, up a fifth", band_fit::centre, formant},
                {"24 bands from Q 20 to Q 5", band_fit::centre, wide},
                {"one Q of 10, 100 Hz to 8 kHz", band_fit::centre, one(100, 10, 8000, 10)},
                {"one Q of 1, 100 Hz to 8 kHz", band_fit::centre, one(100, 1, 8000, 1)},
                {"one Q of 1, 8 kHz to 100 Hz", band_fit::centre, one(8000, 1, 100, 1)}};
    }

    template <std::size_t N>
    double worst_of(const example& e, std::uint32_t buffer, std::size_t designs) {
        double top = -1e9;
        for (const move& m : e.moves) {
            top = std::max(top, loudest<N>(m, e.fit, buffer, designs, 9600).top);
        }
        return top;
    }

    template <std::size_t N>
    void example_rows(const example& e) {
        for (const std::uint32_t buffer : {64u, 480u}) {
            std::printf("  %zu  %4u ", N, static_cast<unsigned>(buffer));
            for (const std::size_t designs : {1u, 2u, 4u, 8u, 16u, 32u}) {
                std::printf(" %+7.2f", worst_of<N>(e, buffer, designs));
            }
            if (buffer == 480) {
                std::printf("   %+7.2f %+7.2f", worst_of<N>(e, 0, 1), worst_of<N>(e, 7680, 1));
            }
            std::printf("\n");
            std::fflush(stdout);
        }
    }

    void the_examples() {
        std::printf(
            "3. Moves a host makes, in float at 48 kHz: the most any tone comes out at, dB, the loudest band's.\n"
            "   A design before each buffer, ramped to over that buffer, evenly in the logarithms of centre and\n"
            "   Q, by the buffer's frames and the count of designs, the last the one gone to. Beside them a\n"
            "   step, and one ramp of 7,680 frames, which is sixteen buffers of 480.\n");
        for (const example& e : examples()) {
            std::printf(
                "\n%s, by %s\n  sections, buffer    1       2       4       8      16      32      a step    7,680\n",
                e.title, name_of(e.fit));
            example_rows<1>(e);
            example_rows<2>(e);
            example_rows<3>(e);
            example_rows<4>(e);
        }
    }

    template <std::size_t N>
    void step_cell(band_fit fit, const domain& over, double f, double q) {
        const double a = searched<float, N>(fit, over, f, q, 60, 5).gain;
        const double b = searched<float, N>(fit, over, f, q, 120, 77).gain;
        g_good         = g_good && std::fabs(a - b) < 0.05;
        std::printf(" %+7.2f", std::max(a, b));
    }

    void the_steps() {
        std::printf(
            "4. The largest gain of the words between two designs, dB, by how far apart they are: at most so\n"
            "   many octaves in centre and in Q. Two searches, of 60 and 120 starts, which agree to 0.05 dB.\n");
        const domain any = accepted<float>("every band float accepts");
        for (const domain* over : {&any, &k_met}) {
            for (const band_fit fit : {band_fit::centre, band_fit::edges}) {
                std::printf("\n%s, by %s\n  octaves of centre, of Q      1       2       3       4 sections\n",
                            over->title, name_of(fit));
                for (const auto& by : std::array<std::array<double, 2>, 8>{{{1.0, 1.0},
                                                                            {0.5, 0.5},
                                                                            {1.0 / 3.0, 1.0 / 3.0},
                                                                            {0.25, 0.25},
                                                                            {99.0, 0.0},
                                                                            {1.0 / 3.0, 0.0},
                                                                            {0.0, 1.0},
                                                                            {0.0, 1.0 / 3.0}}}) {
                    if (by[0] > 90) {
                        std::printf("               any  0.00 ");
                    }
                    else {
                        std::printf("              %.2f  %.2f ", by[0], by[1]);
                    }
                    step_cell<1>(fit, *over, by[0], by[1]);
                    step_cell<2>(fit, *over, by[0], by[1]);
                    step_cell<3>(fit, *over, by[0], by[1]);
                    step_cell<4>(fit, *over, by[0], by[1]);
                    std::printf("\n");
                    std::fflush(stdout);
                }
            }
        }
    }

    /// The moves a search of the stage draws: any, one Q throughout, or a Q that does not fall.
    enum class qs { any, one, not_falling };

    /// How a host spaces a move.
    struct plan {
        std::size_t   designs;
        std::uint32_t buffer;
    };

    /// How long a move's bands remember, in frames: the sharper of the two Qs over the lower of the two
    /// centres, which is Q cycles of that centre.
    double memory_of(const move& m) {
        return std::max(m.from.q, m.to.q) / std::min(m.from.f, m.to.f);
    }

    /// A design for each third of an octave, over `memories` of the move's memory, no buffer under `least`.
    plan by_the_rule(const move& m, double memories, double least = 64.0) {
        const auto designs  = std::max<std::size_t>(1, static_cast<std::size_t>(std::ceil(3.0 * octaves_of(m) - 1e-6)));
        const double buffer = std::ceil(memories * memory_of(m) / static_cast<double>(designs));
        return {designs, static_cast<std::uint32_t>(std::max(buffer, least))};
    }

    /// The loudest move a search met, and how loud the stage makes it.
    struct met {
        move   pair{};
        double top = -1e9;
    };

    /// The loudest move of the bands a listener meets, each spaced by `spaced`: `starts` climbs of the stage's
    /// own output, over both bands, each from the best of some draws, and one more from each of `seeds`, a
    /// narrower search's own. With `lattice`, twelve more: from the best moves of a lattice, one of each shape,
    /// where a shape is how many thirds of an octave a move goes and which way in centre and in Q.
    template <std::size_t N, typename Spaced>
    met stage_search(band_fit fit, qs which, const Spaced& spaced, int starts, int tries, bool lattice,
                     const std::vector<met>& seeds) {
        using point = std::array<double, 4>;
        std::mt19937_64 draw(9);
        const auto      uniform = [&](double a, double b) {
            return a + (b - a) * std::uniform_real_distribution<double>()(draw);
        };
        std::normal_distribution<double> normal;
        const point low  = {std::log(k_met.f_low), std::log(k_met.q_low), std::log(k_met.f_low), std::log(k_met.q_low)};
        const point high = {std::log(k_met.f_high), std::log(k_met.q_high), std::log(k_met.f_high),
                            std::log(k_met.q_high)};
        const auto  pair = [&](point& x) {
            for (std::size_t i = 0; i < 4; ++i) {
                x[i] = std::min(std::max(x[i], low[i]), high[i]);
            }
            x[3] = which == qs::one || (which == qs::not_falling && x[3] < x[1]) ? x[1] : x[3];
            return move{{std::exp(x[0]), std::exp(x[1])}, {std::exp(x[2]), std::exp(x[3])}};
        };
        // A move as far as it is or a little less or more, a whole count of thirds of an octave, which is where a
        // rule's count of designs is about to step.
        const auto to_a_count = [&](point& x) {
            const double far = 3.0 * octaves_of(pair(x));
            const double to  = std::max(std::round(far + uniform(-1.5, 1.5)), 1.0);
            if (far > 1.0e-3) {
                x[2] = x[0] + (x[2] - x[0]) * to / far;
                x[3] = x[1] + (x[3] - x[1]) * to / far;
            }
        };
        bool       fine = false; // finer tones about the loudest
        const auto cost = [&](point& x) {
            const move m = pair(x);
            const plan p = spaced(m);
            // As long after the move as its band remembers, to a fifth of a second: a low band's peak is late.
            const auto  after = static_cast<std::size_t>(std::min(std::max(memory_of(m), 1200.0), 9600.0));
            const heard h     = played<N>(m, fit, p.buffer, p.designs, about(m), after);
            if (!fine) {
                return h.top;
            }
            // A low band's loudest tone can stand between two of the climb's by a tenth of their own height.
            const heard nearer  = played<N>(m, fit, p.buffer, p.designs, finer_about(h.tone, 1.25), after);
            const heard nearest = played<N>(m, fit, p.buffer, p.designs, finer_about(nearer.tone, 1.02), after);
            return std::max({h.top, nearer.top, nearest.top});
        };
        std::vector<std::pair<double, point>> tops;
        std::vector<point>                    from;
        for (const met& s : seeds) {
            from.push_back(
                {std::log(s.pair.from.f), std::log(s.pair.from.q), std::log(s.pair.to.f), std::log(s.pair.to.q)});
        }
        if (lattice) {
            const double                          third = std::log(2.0) / 3.0;
            std::vector<std::pair<double, point>> shapes;
            for (const int thirds : {1, 2, 3, 4, 6, 9, 12, 16}) {
                for (const int way : {-1, 0, 1}) {
                    for (const int widen : {-1, 0, 1}) {
                        std::pair<double, point> most{-1e8, {}};
                        for (std::size_t i = 0; (way != 0 || widen != 0) && i < 15; ++i) {
                            const double f = low[0] + (high[0] - low[0]) * static_cast<double>(i % 5) / 4.0;
                            const double q = low[1] + (high[1] - low[1]) * static_cast<double>(i / 5) / 2.0;
                            point        y = {f, q, f + way * thirds * third, q + widen * thirds * third};
                            if (const double c = cost(y); c > most.first) {
                                most = {c, y};
                            }
                        }
                        shapes.push_back(most);
                    }
                }
            }
            std::sort(shapes.begin(), shapes.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
            for (std::size_t i = 0; i < 12; ++i) {
                from.push_back(shapes[i].second);
            }
        }
        const auto climb = [&](point& x, double& top, int steps, double length) {
            for (int i = 0; i < steps; ++i) {
                point y = x;
                for (std::size_t j = 0; j < 4; ++j) {
                    if (uniform(0.0, 1.0) < 0.5) {
                        y[j] += length * (high[j] - low[j]) * normal(draw);
                    }
                }
                // The loudest moves stand at an end of the domain or where a count of designs is about to step,
                // which steps drawn at random do not meet: one in three is put there.
                if (uniform(0.0, 1.0) < 0.33) {
                    const auto j = static_cast<std::size_t>(uniform(0.0, 3.999));
                    if (uniform(0.0, 1.0) < 0.4) {
                        y[j] = uniform(0.0, 1.0) < 0.5 ? low[j] : high[j];
                    }
                    else {
                        to_a_count(y);
                    }
                }
                const double c = cost(y);
                length         = std::max(c > top ? length * 1.5 : length * 0.93, 0.002);
                if (c > top) {
                    top = c;
                    x   = y;
                }
            }
        };
        for (std::size_t s = 0; s < static_cast<std::size_t>(starts) + from.size(); ++s) {
            point      x{};
            double     top    = -1e9;
            const bool seeded = s >= static_cast<std::size_t>(starts);
            if (seeded) {
                x   = from[s - static_cast<std::size_t>(starts)];
                top = cost(x);
            }
            for (int i = 0; !seeded && i < tries / 3; ++i) {
                point y{};
                for (std::size_t j = 0; j < 4; ++j) {
                    // A fifth past either end, held there, so that the ends are drawn too.
                    y[j] = uniform(low[j] - 0.2 * (high[j] - low[j]), high[j] + 0.2 * (high[j] - low[j]));
                }
                const double c = cost(y);
                if (c > top) {
                    top = c;
                    x   = y;
                }
            }
            climb(x, top, tries, 0.2);
            tops.push_back({top, x});
        }
        const auto louder = [](const auto& a, const auto& b) { return a.first > b.first; };
        std::sort(tops.begin(), tops.end(), louder);
        // A climb ends on the nearest of the ripples a count of designs, a tone's phase and the climbs' own grid of
        // tones make. So the ends are weighed again with finer tones, and from the best two each of the four
        // numbers is scanned over its whole range, the others held, and the climb goes on from there.
        fine = true;
        for (auto& [top, x] : tops) {
            top = cost(x);
        }
        std::sort(tops.begin(), tops.end(), louder);
        for (std::size_t s = 0; s < 2; ++s) {
            auto& [best, where] = tops[s];
            for (double before = best - 1.0; best > before + 0.005;) {
                before = best;
                for (std::size_t j = 0; j < 4; ++j) {
                    const point held = where;
                    for (int i = 0; i <= 48; ++i) {
                        point y        = held;
                        y[j]           = low[j] + (high[j] - low[j]) * i / 48.0;
                        const double c = cost(y);
                        if (c > best) {
                            best  = c;
                            where = y;
                        }
                    }
                }
                climb(where, best, tries / 2, 0.01);
            }
        }
        std::sort(tops.begin(), tops.begin() + 2, louder);
        point where = tops[0].second;
        move  m     = pair(where);
        heard h     = loudest<N>(m, fit, spaced(m).buffer, spaced(m).designs, 9600);
        // A climb knows its moves by fewer tones than this, so a narrower search's end may still be the louder.
        for (const met& s : seeds) {
            if (s.top > h.top) {
                m = s.pair;
                h = loudest<N>(m, fit, spaced(m).buffer, spaced(m).designs, 9600);
            }
        }
        const plan p = spaced(m);
        std::printf("  %zu  %s %+7.2f  %+7.2f  ", N, name_of(fit), h.top, tops[1].first);
        print_pair(m);
        std::printf(" %3zu of %6u, %.1f Hz\n", p.designs, static_cast<unsigned>(p.buffer), h.tone * k_rate);
        std::fflush(stdout);
        return {m, h.top};
    }

    /// The moves a table's eight searches ended on, by centre and then by edges, by sections.
    using ends = std::vector<met>;

    /// A table of eight searches. `inside` is the ends of narrower tables spaced alike, whose moves this one
    /// holds too: each search climbs from them besides its own starts, so no row of it is under theirs.
    template <typename Spaced>
    ends rule_table(const char* title, qs which, const Spaced& spaced, int starts, int tries, bool lattice,
                    const std::vector<ends>& inside = {}) {
        std::printf("\n%s\n  sections, fit    dB    the next   the pair, its designs of so many frames, the tone\n",
                    title);
        ends       out;
        const auto seeds = [&] {
            std::vector<met> from;
            for (const ends& e : inside) {
                from.push_back(e[out.size()]);
            }
            return from;
        };
        for (const band_fit fit : {band_fit::centre, band_fit::edges}) {
            out.push_back(stage_search<1>(fit, which, spaced, starts, tries, lattice, seeds()));
            out.push_back(stage_search<2>(fit, which, spaced, starts, tries, lattice, seeds()));
            out.push_back(stage_search<3>(fit, which, spaced, starts, tries, lattice, seeds()));
            out.push_back(stage_search<4>(fit, which, spaced, starts, tries, lattice, seeds()));
        }
        return out;
    }

    void the_rule(int part) {
        const auto one     = [](const move&) { return plan{1, 480}; };
        const auto sixteen = [](const move&) { return plan{16, 480}; };
        const auto thirds  = [](const move& m) { return plan{by_the_rule(m, 0).designs, 480}; };
        const auto brief   = [](const move& m) { return by_the_rule(m, 0); };
        const auto once    = [](const move& m) { return by_the_rule(m, 1); };
        const auto twice   = [](const move& m) { return by_the_rule(m, 2); };
        const auto both    = [](const move& m) { return by_the_rule(m, 1, 480.0); };
        if (part == 0) {
            std::printf(
                "5. The loudest move on the stage, in float, searched over %s,\n"
                "   by how a host spaces it: climbs of the output's own peak, the best two then scanned and\n"
                "   climbed again, and the louder and the other one's end. A move's memory is Q / f frames, the sharper\n"
                "   of its two Qs over the lower of its two centres, f in cycles per sample. A table whose moves hold\n"
                "   another's climbs from that one's ends too.\n",
                k_met.title);
            rule_table("one ramp of 480 frames", qs::any, one, 6, 120, false);
            rule_table("sixteen designs, a buffer of 480 frames each", qs::any, sixteen, 6, 90, false);
            rule_table("a design each third of an octave, a buffer of 480 frames each", qs::any, thirds, 6, 90, false);
        }
        else if (part == 1) {
            rule_table("a design each third of an octave, over one memory, no buffer under 64 frames", qs::any, once, 6,
                       90, false);
            rule_table("a design each third of an octave, over one memory, no buffer under 480 frames", qs::any, both,
                       4, 90, true);
            rule_table("a design each third of an octave, over two memories, no buffer under 64 frames", qs::any, twice,
                       6, 90, false);
        }
        else if (part == 2) {
            const ends q1 = rule_table("one Q, one ramp of 480 frames", qs::one, one, 6, 120, false);
            rule_table("a Q that does not fall, one ramp of 480 frames", qs::not_falling, one, 6, 120, false, {q1});
            rule_table("a Q that does not fall, sixteen designs, a buffer of 480 frames each", qs::not_falling, sixteen,
                       6, 90, false);
        }
        else if (part == 3) {
            const ends q1 = rule_table("one Q, a design each third of an octave, a buffer of 480 frames each", qs::one,
                                       thirds, 4, 90, true);
            rule_table("a Q that does not fall, a design each third of an octave, a buffer of 480 frames each",
                       qs::not_falling, thirds, 4, 90, true, {q1});
        }
        else {
            const ends q1 = rule_table("one Q, a design each third of an octave, a buffer of 64 frames each", qs::one,
                                       brief, 4, 90, true);
            rule_table("a Q that does not fall, a design each third of an octave, a buffer of 64 frames each",
                       qs::not_falling, brief, 4, 90, true, {q1});
            rule_table(
                "a Q that does not fall, a design each third of an octave, over one memory, no buffer under 64 frames",
                qs::not_falling, once, 4, 90, true);
            rule_table(
                "a Q that does not fall, a design each third of an octave, over one memory, no buffer under 480 frames",
                qs::not_falling, both, 4, 90, true);
        }
    }

    template <std::size_t N>
    void memory_rows() {
        for (const double hertz : {21.0, 1000.0}) {
            for (const double to : {5.0, 1.25, 0.35}) {
                const move m = {{hertz / k_rate, 20.0}, {hertz / k_rate, to}};
                std::printf("  %zu  %6.0f Hz, Q 20 to %-5.2f", N, hertz, to);
                for (const double memories : {0.0, 0.25, 0.5, 1.0, 2.0, 4.0, 8.0}) {
                    const auto buffer = static_cast<std::uint32_t>(std::ceil(memories * memory_of(m) / 16.0));
                    std::printf(" %+7.2f", played<N>(m, band_fit::centre, buffer, 16, about(m), 480).top);
                }
                std::printf("\n");
            }
        }
    }

    template <std::size_t N>
    void top_row(double hertz, double q, band_fit fit) {
        const move m = {{hertz / k_rate, q}, {1000.0 / k_rate, q}};
        std::printf("  %zu  %s %8.0f Hz, Q %.4g ", N, name_of(fit), hertz, q);
        for (const std::uint32_t ramp : {0u, 64u, 480u, 4800u}) {
            std::printf(" %+8.2f", loudest<N>(m, fit, ramp, 1, 4800).top);
        }
        const std::size_t designs = by_the_rule(m, 0).designs;
        std::printf("   %+8.2f %+8.2f (%zu)\n", loudest<N>(m, fit, 64, designs, 4800).top,
                    loudest<N>(m, fit, 480, designs, 4800).top, designs);
    }

    constexpr std::array<double, 8> k_silent_q = {0.1, 0.35, 0.5, 0.7071, 1.4142, 4.3185, 20.0, 38.0};

    sketch::filter_bank_spec<double, 1> row_of(double hertz, double q) {
        sketch::filter_bank_spec<double, 1> spec{};
        spec.bands.centre = {hertz / k_rate};
        spec.bands.q      = {q};
        return spec;
    }

    /// The most a band's first section's `ic1^2 + ic2^2`, and the band's sum of them, grows in a frame of
    /// silence, of itself, after an impulse, one design run throughout.
    template <std::size_t N>
    void silent_row(double hertz, double q) {
        using bank_type = sketch::filter_bank<double, 1, 1, N>;
        const auto bank = bank_type::from_spec(row_of(hertz, q));
        g_good          = g_good && bank.has_value();
        if (!bank.has_value()) {
            return;
        }
        typename bank_type::state st{};
        catenae::no_workspace     ws{};
        std::array<double, 1>     in   = {1.0};
        std::array<double, 1>     out  = {0.0};
        std::array<double, 2>     was  = {};
        std::array<double, 2>     most = {-1.0, -1.0};
        for (int n = 0; n < 4000; ++n) {
            bank->run(st, ws, in, out);
            in[0] = 0.0;
            std::array<double, 2> now{};
            for (std::size_t s = 0; s < N; ++s) {
                const auto&  ic = st.ic[0][0][s];
                const double e  = ic[0] * ic[0] + ic[1] * ic[1];
                now[0]          = s == 0 ? e : now[0];
                now[1] += e;
            }
            for (std::size_t i = 0; n > 0 && i < 2; ++i) {
                most[i] = std::max(most[i], now[i] / was[i] - 1.0);
            }
            was = now;
        }
        std::printf("  %zu  %6.0f Hz, Q %.4g   the first section's %+.2e, the band's %+.2e\n", N, hertz, q, most[0],
                    most[1]);
    }

    /// The most the band's sum grows in a frame of silence, of itself, from any memory whatever: the square of
    /// the largest singular value of the frame's map of the memory, less 1, by the power method.
    template <std::size_t N>
    double most_growth(const sketch::filter_bank<double, 1, 1, N>& bank) {
        constexpr std::size_t                                values = 2 * N;
        std::array<std::array<double, values>, values>       map{};
        typename sketch::filter_bank<double, 1, 1, N>::state st{};
        catenae::no_workspace                                ws{};
        const std::array<double, 1>                          in  = {0.0};
        std::array<double, 1>                                out = {0.0};
        for (std::size_t from = 0; from < values; ++from) {
            for (std::size_t at = 0; at < values; ++at) {
                st.ic[0][0][at / 2][at % 2] = at == from ? 1.0 : 0.0;
            }
            bank.run(st, ws, in, out);
            for (std::size_t to = 0; to < values; ++to) {
                map[to][from] = st.ic[0][0][to / 2][to % 2];
            }
        }
        std::array<double, values> v{};
        v.fill(1.0);
        double most = 0.0;
        for (int pass = 0; pass < 20000; ++pass) {
            std::array<double, values> image{};
            std::array<double, values> back{};
            for (std::size_t i = 0; i < values; ++i) {
                for (std::size_t j = 0; j < values; ++j) {
                    image[i] += map[i][j] * v[j];
                }
            }
            double length = 0.0;
            for (std::size_t j = 0; j < values; ++j) {
                for (std::size_t i = 0; i < values; ++i) {
                    back[j] += map[i][j] * image[i];
                }
                length += back[j] * back[j];
            }
            most = std::sqrt(length);
            for (std::size_t j = 0; j < values; ++j) {
                v[j] = back[j] / most;
            }
        }
        return most - 1.0;
    }

    /// That, by Q: the most over eight centres and where; a band the designer refuses is passed over.
    template <std::size_t N>
    void growth_row() {
        std::printf("  %zu ", N);
        for (const double q : k_silent_q) {
            double most = -1.0;
            double at   = 0.0;
            for (const double hertz : {50.0, 200.0, 1000.0, 4000.0, 8000.0, 12000.0, 16000.0, 20000.0}) {
                const auto bank = sketch::filter_bank<double, 1, 1, N>::from_spec(row_of(hertz, q));
                if (!bank.has_value()) {
                    continue;
                }
                const double grown = most_growth<N>(*bank);
                if (grown > most) {
                    most = grown;
                    at   = hertz;
                }
            }
            if (at > 0.0) {
                std::printf(" %+9.1e %5.0f", most, at);
            }
            else {
                std::printf(" %9s %5s", "refused", "");
            }
        }
        std::printf("\n");
    }

    void the_rest() {
        std::printf(
            "6. One centre and a Q that falls, by centre, through sixteen designs: the most any tone near the\n"
            "   centre comes out at, dB, by the whole move's length in the memory of the band it leaves, Q / f\n"
            "   frames (20 cycles of the centre). 0 is a step.\n\n%31s %7s %7s %7s %7s %7s %7s %7s\n",
            "", "0", "0.25", "0.5", "1", "2", "4", "8");
        memory_rows<1>();
        memory_rows<2>();
        memory_rows<3>();
        memory_rows<4>();
        std::printf(
            "\n7. From near the top to 1 kHz, one Q: the most any tone comes out at, dB, by one ramp's frames, and\n"
            "   through a design each third of an octave, a buffer of 64 and of 480 frames each (how many).\n\n"
            "%39s %8s %8s %8s   %8s %8s\n",
            "a step", "64", "480", "4800", "by 64", "by 480");
        top_row<1>(20000.0, 1.4142, band_fit::edges);
        top_row<3>(20000.0, 1.4142, band_fit::edges);
        top_row<3>(22900.0, 4.3185, band_fit::edges);
        top_row<1>(20000.0, 4.3185, band_fit::centre);
        top_row<1>(23520.0, 4.3185, band_fit::centre);
        top_row<1>(23900.0, 4.3185, band_fit::centre);
        top_row<1>(23900.0, 1.4142, band_fit::centre);
        top_row<3>(23900.0, 4.3185, band_fit::centre);
        std::printf(
            "\n8. After an impulse, silence, and one design throughout, in double: the most the sections' ic1^2 +\n"
            "   ic2^2 grows in a frame, of itself.\n\n");
        silent_row<1>(1000.0, 4.3185);
        silent_row<2>(1000.0, 4.3185);
        silent_row<3>(1000.0, 4.3185);
        silent_row<4>(1000.0, 4.3185);
        std::printf(
            "\n   From any memory whatever, the most the band's can grow in a frame, of itself, by Q: the most of\n"
            "   eight centres from 50 Hz to 20 kHz, and the centre in Hz.\n\n    ");
        for (const double q : k_silent_q) {
            std::printf("  Q %-12.4g", q);
        }
        std::printf("\n");
        growth_row<1>();
        growth_row<2>();
        growth_row<3>();
        growth_row<4>();
    }

} // namespace

/// One part of the output, so that they run side by side: 0 to 8, in the order they are read.
int main(int argc, char** argv) {
    bank_host::flush_subnormals_on_this_thread();
    const int part = argc > 1 ? std::atoi(argv[1]) : -1;
    if (part == 0) {
        the_words();
    }
    else if (part == 1) {
        the_examples();
    }
    else if (part == 2) {
        the_steps();
    }
    else if (part >= 3 && part <= 7) {
        the_rule(part - 3);
    }
    else if (part == 8) {
        the_rest();
    }
    else {
        std::fprintf(stderr, "usage: %s PART, 0 to 8\n", argv[0]);
        return 2;
    }
    return g_good ? 0 : 1;
}
