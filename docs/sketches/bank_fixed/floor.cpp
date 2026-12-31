// Copyright 2026 Timothy Place

/// @file floor.cpp
/// @brief What the bank and the meter lose in integers, beside `long double` and beside the library's `float`.
///
/// Throwaway (docs/sketches/bank_fixed). Decibels are of 1.0: full scale in q15 and q31, 24 dB under it in Q4.27.
///
///   floor words      which bands `float` accepts and the fixed words do not
///   floor error      each band's error, over its own words and over the exact filter
///   floor quiet      a tone of -120 dB in the 20 Hz band beside one of -6 dB at 1 kHz
///   floor square     a square wave of full scale in the third-octave at its own frequency: the band's peak
///   floor settle     silence after any memory: when the output is 0 for good, the exact tail, what the roundings hold
///   floor bound      what the roundings can hold a band at, the most over every design
///   floor step       a step the kernel's limits do not hold: how long the band is pinned, and wrong
///   floor meter      a meter's reading against `long double`'s, by level and by time constant
///   floor tones      quiet tones through the meter by frequency, the worst of their phases
///   floor loud       a square wave past 1.0 through the meter, whose band is held at 16.0
///   floor direct     silence in bank.h's other form, `direct`: what its roundings keep a band at

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <random>
#include <vector>

#include "bank.h"
#include "catenae/band_meter.h"
#include "catenae/bands.h"
#include "catenae/filter_bank.h"
#include "design.h"

namespace {

    namespace d = catenae::detail;
    using catenae::band_fit;
    using catenae::q15;
    using catenae::q31;
    using catenae::q4_27;
    using real = long double;
    using sketch::section;
    using sketch::split;
    using sketch::words;

    constexpr real k_pi = 3.14159265358979323846264338327950288L;

    double db(real power) {
        return power > 0 ? static_cast<double>(10 * std::log10(power)) : -999.0;
    }

    /// A band in `long double`.
    struct exact {
        std::vector<section<real>>       s;
        std::vector<std::array<real, 2>> a, ic;
        explicit exact(const std::vector<section<real>>& from)
        : s(from)
        , a(from.size())
        , ic(from.size()) {
            for (std::size_t i = 0; i < s.size(); ++i) {
                const real a1 = 1 / (1 + s[i].g * (s[i].g + s[i].k));
                a[i]          = {a1, s[i].g * a1};
            }
        }
        real tick(real x) {
            for (std::size_t i = 0; i < s.size(); ++i) {
                const real v1 = a[i][0] * ic[i][0] + a[i][1] * (x - ic[i][1]);
                ic[i][0]      = 2 * v1 - ic[i][0];
                ic[i][1] += 2 * s[i].g * v1;
                x = s[i].m1 * v1;
            }
            return x;
        }
    };

    /// A band of the format S at any count of sections, its input and its output in units of 1.0.
    template <typename S>
    struct band {
        std::vector<words>      w;
        sketch::memory<S, 4>    ic{};
        static constexpr double k_one =
            static_cast<double>(std::uint64_t{1} << catenae::format_traits<S>::fraction_bits);
        explicit band(const std::vector<words>& from)
        : w(from) {}

        template <std::size_t N>
        catenae::storage_t<S> of(d::svf_state_t<S> x) {
            std::array<words, N> now{};
            sketch::memory<S, N> m{};
            for (std::size_t s = 0; s < N; ++s) {
                now[s] = w[s];
                m[s]   = ic[s];
            }
            const auto y = sketch::band_frame<S, N>(now, m, x);
            for (std::size_t s = 0; s < N; ++s) {
                ic[s] = m[s];
            }
            return y;
        }
        catenae::storage_t<S> raw(d::svf_state_t<S> x) {
            return w.size() == 1 ? of<1>(x) : (w.size() == 2 ? of<2>(x) : (w.size() == 3 ? of<3>(x) : of<4>(x)));
        }
        real tick(real x) {
            const auto in = static_cast<catenae::storage_t<S>>(std::llrint(x * static_cast<real>(k_one)));
            return static_cast<real>(raw(sketch::taken_up<S, S>(in))) / static_cast<real>(k_one);
        }
        static real taken(real x) {
            return static_cast<real>(std::llrint(x * static_cast<real>(k_one))) / static_cast<real>(k_one);
        }
    };

    /// A band of bank.h's other form in Q4.27, from the same `float` numbers, with the band<S>'s interface.
    struct straight {
        std::vector<sketch::direct>          w;
        std::array<sketch::direct_memory, 4> at{};
        std::array<std::int32_t, 2>          past{};
        static constexpr real                k_one = 134217728;
        explicit straight(const std::vector<section<float>>& from) {
            for (const auto& s : from) {
                w.push_back(sketch::direct_of(s));
            }
        }
        template <std::size_t N>
        std::int32_t of(std::int32_t x) {
            std::array<sketch::direct, N>        now{};
            std::array<sketch::direct_memory, N> m{};
            for (std::size_t s = 0; s < N; ++s) {
                now[s] = w[s];
                m[s]   = at[s];
            }
            const std::int32_t y = sketch::direct_frame<N>(now, m, x, past[1]);
            for (std::size_t s = 0; s < N; ++s) {
                at[s] = m[s];
            }
            past = {x, past[0]};
            return y;
        }
        std::int32_t raw(std::int32_t x) {
            return w.size() == 1 ? of<1>(x) : (w.size() == 2 ? of<2>(x) : (w.size() == 3 ? of<3>(x) : of<4>(x)));
        }
        real tick(real x) {
            return static_cast<real>(raw(static_cast<std::int32_t>(std::llrint(x * k_one)))) / k_one;
        }
        static real taken(real x) {
            return static_cast<real>(std::llrint(x * k_one)) / k_one;
        }
    };

    /// A band in `float`, the library's own frame over design.h's words with float's own split.
    struct in_float {
        std::vector<catenae::band_section<float>> w;
        std::array<d::svf_pair<float>, 4>         ic{};
        explicit in_float(const std::vector<section<float>>& from) {
            for (const auto& s : from) {
                const auto a = d::svf_derived(s.g, s.k);
                w.push_back({s.g, s.k, s.m1, a[0], a[1]});
            }
        }
        real tick(real x) {
            auto v = static_cast<float>(x);
            for (std::size_t s = 0; s < w.size(); ++s) {
                v = w[s].m1 * d::two_pole_tick(w[s].g, w[s].k, d::svf_pair<float>{w[s].a1, w[s].a2}, ic[s], v).band;
            }
            return v;
        }
        static real taken(real x) {
            return static_cast<float>(x);
        }
    };

    struct spec {
        real     centre, q;
        band_fit fit;
        int      count;
    };

    std::vector<section<float>> made_in_float(const spec& b, split how) {
        return sketch::design<float>(static_cast<float>(b.centre), static_cast<float>(b.q), b.fit, b.count, how);
    }
    std::vector<section<real>> meant(const spec& b) {
        return sketch::design<real>(b.centre, b.q, b.fit, b.count, split::even);
    }

    // --- Which bands the words hold ------------------------------------------------------------

    void which() {
        std::printf(
            "Bands of 40 centres from 1e-4 to 0.4999 of the rate by 40 Qs from 1/16 to 100, evenly in the logarithm: how many the "
            "library's float designer accepts, and of those how many the fixed words refuse, and how many of the rest the other form's\n");
        std::printf("%8s %8s %9s | %22s | %s\n", "read by", "sections", "accepted", "a pair's scale even",
                    "a pair's scale as float has it");
        std::printf("%8s %8s %9s | %10s %11s | %10s %11s\n", "", "", "", "a corner", "a scale", "a corner",
                    "a scale | the other form");
        for (const band_fit fit : {band_fit::centre, band_fit::edges}) {
            for (int count = 1; count <= 4; ++count) {
                int  accepted  = 0;
                int  corner[2] = {}, scale[2] = {}, straight_not = 0;
                spec least{1, 1000, fit, count}, most{0, 0, fit, count};
                for (int i = 0; i < 40; ++i) {
                    for (int j = 0; j < 40; ++j) {
                        const auto                          f = static_cast<float>(1e-4 * std::pow(4999.0, i / 39.0));
                        const auto                          q = static_cast<float>(0.0625 * std::pow(1600.0, j / 39.0));
                        catenae::normalized_bands<float, 1> one{};
                        one.centre[0] = f, one.q[0] = q;
                        const catenae::filter_bank_spec<float, 1> asked{one, fit};
                        const bool                                ok =
                            count == 1 ? static_cast<bool>(catenae::filter_bank_table<float, 1, 1>::from_spec(asked))
                                                           : count == 2 ? static_cast<bool>(catenae::filter_bank_table<float, 1, 2>::from_spec(asked))
                                                           : count == 3 ? static_cast<bool>(catenae::filter_bank_table<float, 1, 3>::from_spec(asked))
                                                                        : static_cast<bool>(catenae::filter_bank_table<float, 1, 4>::from_spec(asked));
                        if (!ok) {
                            continue;
                        }
                        ++accepted;
                        for (const split how : {split::even, split::corners}) {
                            const auto made = sketch::design<float>(f, q, fit, count, how);
                            bool       high = false, wide = false;
                            for (const auto& s : made) {
                                high = high || !(s.g <= 31.9f);
                                wide = wide || !(s.m1 < 32.0f);
                            }
                            const int at = how == split::even ? 0 : 1;
                            corner[at] += high;
                            scale[at] += !high && wide;
                            if (how == split::even && !high) {
                                bool held = true;
                                for (const auto& s : made) {
                                    held = held && sketch::holds(sketch::direct_of(s));
                                }
                                straight_not += !held;
                            }
                            if (how == split::even && !high && wide) {
                                least = {std::min<real>(least.centre, f), std::min<real>(least.q, q), fit, count};
                                most  = {std::max<real>(most.centre, f), std::max<real>(most.q, q), fit, count};
                            }
                        }
                    }
                }
                std::printf("%8s %8d %9d | %10d %11d | %10d %11d | %6d", fit == band_fit::centre ? "centre" : "edges",
                            count, accepted, corner[0], scale[0], corner[1], scale[1], straight_not);
                if (scale[0] != 0) {
                    std::printf("   the scales refused, even: centres %.3g to %.3g, Q %.3g to %.3g",
                                static_cast<double>(least.centre), static_cast<double>(most.centre),
                                static_cast<double>(least.q), static_cast<double>(most.q));
                }
                std::printf("\n");
            }
        }
    }

    // --- The error -----------------------------------------------------------------------------

    struct losses {
        double own, whole; ///< dB of 1.0, over the band's own words and over the exact filter
    };

    /// `signal` through a band of `B`, whose words' own numbers are `own`, once the first part has died away.
    template <typename B, typename F>
    losses error_of(B&& run, const std::vector<section<real>>& own, const std::vector<section<real>>& whole,
                    std::size_t settle, std::size_t frames, F&& signal) {
        exact mine(own), ideal(whole);
        real  e1 = 0, e2 = 0;
        for (std::size_t n = 0; n < settle + frames; ++n) {
            const real x = std::decay_t<B>::taken(signal(n));
            const real y = run.tick(x), y1 = mine.tick(x), y2 = ideal.tick(x);
            if (n >= settle) {
                e1 += (y - y1) * (y - y1);
                e2 += (y - y2) * (y - y2);
            }
        }
        return {db(e1 / static_cast<real>(frames)), db(e2 / static_cast<real>(frames))};
    }

    std::vector<section<real>> widened(const std::vector<section<float>>& from) {
        std::vector<section<real>> out;
        for (const auto& s : from) {
            out.push_back({s.g, s.k, s.m1});
        }
        return out;
    }

    template <typename F>
    std::array<losses, 5> all_formats(const spec& b, std::size_t settle, std::size_t frames, F&& signal) {
        const auto even = sketch::words_of(made_in_float(b, split::even));
        const auto own  = sketch::numbers_of<real>(even);
        const auto as   = made_in_float(b, split::corners);
        const auto goal = meant(b);
        return {error_of(band<q15>(even), own, goal, settle, frames, signal),
                error_of(band<q31>(even), own, goal, settle, frames, signal),
                error_of(band<q4_27>(even), own, goal, settle, frames, signal),
                error_of(in_float(as), widened(as), goal, settle, frames, signal),
                error_of(straight(made_in_float(b, split::even)), goal, goal, settle, frames, signal)};
    }

    void row(const std::array<losses, 5>& e) {
        for (const bool whole : {false, true}) {
            std::printf(" |");
            for (std::size_t i = 0; i < e.size(); ++i) {
                if (whole || i < 4) {
                    std::printf(" %7.1f", whole ? e[i].whole : e[i].own);
                }
            }
        }
        std::printf("\n");
    }

    template <std::size_t N>
    void lists(double rate, double low, int count) {
        const auto            list = *catenae::standard_bands<N>(low, 20000.0);
        std::array<losses, 5> first{}, worst{};
        worst.fill({-999.0, -999.0});
        for (std::size_t b = 0; b < N; ++b) {
            const spec    at{static_cast<real>(list.centre[b]) / rate, static_cast<real>(list.q[b]), band_fit::edges,
                          count};
            std::uint32_t x     = 7;
            const auto    noise = [&x](std::size_t) {
                x = x * 1664525u + 1013904223u;
                return static_cast<real>(static_cast<std::int32_t>(x) >> 17)
                       / 32768; // peak 0.5, in every format's words
            };
            const auto            settle = static_cast<std::size_t>(rate / 4);
            std::array<losses, 5> e{};
            // The same noise in each format: all_formats runs them one after the other, so each starts it again.
            const auto even   = sketch::words_of(made_in_float(at, split::even));
            const auto own    = sketch::numbers_of<real>(even);
            const auto as     = made_in_float(at, split::corners);
            const auto goal   = meant(at);
            const auto frames = static_cast<std::size_t>(rate);
            x = 7, e[0] = error_of(band<q15>(even), own, goal, settle, frames, noise);
            x = 7, e[1] = error_of(band<q31>(even), own, goal, settle, frames, noise);
            x = 7, e[2] = error_of(band<q4_27>(even), own, goal, settle, frames, noise);
            x = 7, e[3] = error_of(in_float(as), widened(as), goal, settle, frames, noise);
            x = 7, e[4] = error_of(straight(made_in_float(at, split::even)), goal, goal, settle, frames, noise);
            if (b == 0) {
                first = e;
            }
            for (std::size_t i = 0; i < e.size(); ++i) {
                worst[i].own   = std::max(worst[i].own, e[i].own);
                worst[i].whole = std::max(worst[i].whole, e[i].whole);
            }
        }
        std::printf("%7.0f %8d  the %4.0f Hz band  ", rate, count, low);
        row(first);
        std::printf("%7.0f %8d  the worst of %zu  ", rate, count, N);
        row(worst);
    }

    void error() {
        std::printf(
            "Each band's error, dB of 1.0, rms: white noise of peak 0.5 through third-octaves by their edges; `direct` is Q4.27 in the "
            "other form\n");
        std::printf("%7s %8s %18s |%25s own words |%22s exact filter\n", "rate", "sections", "", "over the band's",
                    "over the");
        std::printf("%7s %8s %18s | %7s %7s %7s %7s | %7s %7s %7s %7s %7s\n", "", "", "", "q15", "q31", "Q4.27",
                    "float", "q15", "q31", "Q4.27", "float", "direct");
        for (const int count : {1, 3}) {
            lists<31>(48000.0, 20.0, count);
            lists<30>(192000.0, 25.0, count);
        }
        std::printf("\nThe same for a tone of 0.5 at the band's upper edge, by the centre, one section\n");
        std::printf("%10s %8s %15s |\n", "centre", "Q", "");
        for (const auto& [f, q] : std::vector<std::pair<real, real>>{{20.0L / 48000, 4.32L},
                                                                     {20.0L / 48000, 20},
                                                                     {20.0L / 48000, 100},
                                                                     {25.0L / 192000, 4.32L},
                                                                     {25.0L / 192000, 100},
                                                                     {1000.0L / 48000, 4.32L},
                                                                     {1000.0L / 48000, 100},
                                                                     {20000.0L / 48000, 4.32L},
                                                                     {20000.0L / 48000, 100}}) {
            const spec at{f, q, band_fit::centre, 1};
            const real edge  = f * (std::sqrt(1 + 1 / (4 * q * q)) + 1 / (2 * q));
            const auto last  = static_cast<std::size_t>(5 * q / (k_pi * f));
            const auto whole = static_cast<std::size_t>(20 / f);
            std::printf("%10.3g %8.4g %15s", static_cast<double>(f), static_cast<double>(q), "");
            row(all_formats(at, last, whole,
                            [edge](std::size_t n) { return std::sin(2 * k_pi * edge * static_cast<real>(n)) / 2; }));
        }
    }

    // --- A quiet tone ----------------------------------------------------------------------------

    template <typename B>
    double heard(B&& run, real f, std::size_t settle, std::size_t frames, bool loud) {
        real s = 0, c = 0;
        for (std::size_t n = 0; n < settle + frames; ++n) {
            const real t = 2 * k_pi * f * static_cast<real>(n);
            const real x = 1e-6L * std::sin(t) + (loud ? std::sin(2 * k_pi * static_cast<real>(n) / 48) / 2 : 0);
            const real y = run.tick(std::decay_t<B>::taken(x));
            if (n >= settle) {
                s += y * std::sin(t);
                c += y * std::cos(t);
            }
        }
        return db(4 * (s * s + c * c) / static_cast<real>(frames) / static_cast<real>(frames));
    }

    struct taken_whole : exact {
        using exact::exact;
        static real taken(real x) {
            return x;
        }
    };

    void quiet() {
        std::printf(
            "A tone of 20 Hz at -120 dB in the 20 Hz third-octave at 48 kHz: its level at the band's output, dB of 1.0\n");
        std::printf("%8s %26s %9s %9s %9s %9s %9s\n", "sections", "", "exact", "q31", "Q4.27", "float", "direct");
        for (const int count : {1, 3}) {
            for (const bool loud : {false, true}) {
                const spec at{20.0L / 48000, 4.3184L, band_fit::edges, count};
                const auto even = sketch::words_of(made_in_float(at, split::even));
                std::printf("%8d %26s %9.3f %9.3f %9.3f %9.3f %9.3f\n", count, loud ? "beside 0.5 at 1 kHz" : "alone",
                            heard(taken_whole(meant(at)), at.centre, 96000, 48000, loud),
                            heard(band<q31>(even), at.centre, 96000, 48000, loud),
                            heard(band<q4_27>(even), at.centre, 96000, 48000, loud),
                            heard(in_float(made_in_float(at, split::corners)), at.centre, 96000, 48000, loud),
                            heard(straight(made_in_float(at, split::even)), at.centre, 96000, 48000, loud));
            }
        }
    }

    // --- A square wave --------------------------------------------------------------------------------

    void square() {
        std::printf(
            "A square wave of 1 kHz and peak 1.0 in the third-octave at 1 kHz, 48 kHz: the band's largest magnitude, dB of 1.0, and how "
            "many of 48,000 samples stand at the port's end\n");
        std::printf("%8s %8s | %8s %8s | %8s %8s\n", "sections", "exact", "q31", "at end", "Q4.27", "at end");
        for (int count = 1; count <= 4; ++count) {
            const spec  at{1000.0L / 48000, 4.3184L, band_fit::edges, count};
            const auto  even = sketch::words_of(made_in_float(at, split::even));
            exact       ideal(meant(at));
            band<q31>   narrow(even);
            band<q4_27> wide(even);
            real        most[3] = {};
            std::size_t ends[2] = {};
            for (std::size_t n = 0; n < 96000; ++n) {
                const real x    = (n / 24) % 2 == 0 ? 1 - std::ldexp(1.0L, -27) : -1;
                const real y[3] = {ideal.tick(x), narrow.tick(x), wide.tick(x)};
                if (n >= 48000) {
                    for (std::size_t i = 0; i < 3; ++i) {
                        most[i] = std::max(most[i], std::fabs(y[i]));
                    }
                    ends[0] += std::fabs(y[1]) >= 1 - std::ldexp(1.0L, -31);
                    ends[1] += std::fabs(y[2]) >= 16 - std::ldexp(1.0L, -27);
                }
            }
            std::printf("%8d %+8.2f | %+8.2f %8zu | %+8.2f %8zu\n", count, db(most[0] * most[0]), db(most[1] * most[1]),
                        ends[0], db(most[2] * most[2]), ends[1]);
        }
    }

    // --- Rest --------------------------------------------------------------------------------------

    /// The sum of the magnitudes of the output's response to 1 at a node of section `from`: 0 its input, 1 its v1,
    /// 2 its v2, in double over the words.
    double response(const std::vector<section<double>>& s, std::size_t from, int node) {
        std::array<std::array<double, 2>, 4> ic{};
        std::array<double, 4>                a1{};
        double                               sum = 0.0;
        for (std::size_t i = 0; i < s.size(); ++i) {
            a1[i] = 1.0 / (1.0 + s[i].g * (s[i].g + s[i].k));
        }
        for (std::size_t n = 0; n < 60000000; ++n) {
            double v = n == 0 && node == 0 ? 1.0 : 0.0;
            for (std::size_t i = from; i < s.size(); ++i) {
                const bool   hit = n == 0 && i == from;
                const double v1  = a1[i] * ic[i][0] + s[i].g * a1[i] * (v - ic[i][1]) + (hit && node == 1 ? 1.0 : 0.0);
                const double v2  = ic[i][1] + s[i].g * v1 + (hit && node == 2 ? 1.0 : 0.0);
                ic[i][0]         = 2.0 * v1 - ic[i][0];
                ic[i][1]         = 2.0 * v2 - ic[i][1];
                v                = s[i].m1 * v1;
            }
            sum += std::fabs(v);
            if (n % 1024 == 1023) {
                bool done = true;
                for (std::size_t i = from; i < s.size(); ++i) {
                    done = done
                           && std::fabs(ic[i][0]) + std::fabs(ic[i][1])
                                  < 1e-9 * sum * s[i].k * std::min(s[i].g, 1.0 / s[i].g);
                }
                if (done) {
                    break;
                }
            }
        }
        return sum;
    }

    /// What the kernel's roundings can hold a band's output at, in a state's last bit.
    double held_by(const std::vector<section<double>>& s) {
        double sum = 0.0;
        for (std::size_t i = 0; i < s.size(); ++i) {
            for (int node = i == 0 ? 1 : 0; node < 3; ++node) {
                sum += 0.5 * response(s, i, node);
            }
        }
        return sum;
    }

    /// The exact tail: each section's frames from any memory its limits allow to a 1,024th of the sample's last bit,
    /// by its own decay, one after the other, as the float bank adds its sections'.
    template <typename S>
    double tail(const std::vector<words>& w) {
        double frames = 0.0;
        for (const words& s : w) {
            const double g = s.g / 67108864.0, k = s.k / 67108864.0, a1 = s.a1 / 1073741824.0, a2 = s.a2 / 1073741824.0;
            const double h    = 1.0 - a1 - g * a2;
            const double disc = h * h - 4.0 * a1 * g * a2;
            const double r    = disc > 0.0 ? std::sqrt(disc) : 0.0;
            const double decay =
                disc < 0.0
                    ? -std::log1p(-std::min(2.0 * h, 0.9999)) / 2.0
                    : -std::log1p(-std::min(
                          2.0 * std::min(g * a2 * (1.0 + 2.0 * a1 / (h + r)), a1 * (1.0 + 2.0 * g * a2 / (h + r))),
                          0.9999));
            const double  kappa = std::fabs(2.0 - k) > 1e-6 ? std::sqrt((2.0 + k) / std::fabs(2.0 - k)) : 1e3;
            constexpr int word  = 8 * static_cast<int>(sizeof(d::svf_state_t<S>));
            const double  from  = std::log(180.0) + (word - 9 - d::k_svf_below<S> + 10) * std::log(2.0);
            frames += (from + 0.35 + std::log(kappa)) / decay + 2.0;
        }
        return std::ceil(frames);
    }

    template <typename S>
    void silence(const char* name, const spec& b) {
        const auto      w = sketch::words_of(made_in_float(b, split::even));
        band<S>         run(w);
        std::mt19937_64 draw(3);
        using value                 = d::svf_state_t<S>;
        const auto   limit          = d::k_svf_state_limit<value>;
        const auto   stated         = tail<S>(w);
        std::size_t  last           = 0;
        std::int64_t late           = 0;
        double       most_in_memory = 0.0;
        for (int seed = 0; seed < 4; ++seed) {
            for (auto& pair : run.ic) {
                for (auto& ic : pair) {
                    ic = seed == 0 ? limit
                                   : (seed == 1 ? static_cast<value>(-limit)
                                                : static_cast<value>(static_cast<std::int64_t>(draw()) % limit));
                }
            }
            if (seed == 1) {
                run.ic[0][0] = limit;
            }
            const auto frames = static_cast<std::size_t>(stated * 1.25) + 1000;
            for (std::size_t n = 0; n < frames; ++n) {
                const std::int64_t y = run.raw(0);
                if (y != 0) {
                    last = std::max(last, n + 1);
                    if (static_cast<double>(n) >= stated) {
                        late = std::max(late, y < 0 ? -y : y);
                    }
                }
            }
            for (std::size_t s = 0; s < w.size(); ++s) {
                for (const auto ic : run.ic[s]) {
                    most_in_memory = std::max(most_in_memory, std::fabs(static_cast<double>(ic)));
                }
            }
        }
        const double below = std::ldexp(1.0, d::k_svf_below<S>);
        const double held  = held_by(sketch::numbers_of<double>(w)) / below;
        std::printf("%6s %9.3g %7.3g %6s %8d | %11zu %11.0f | %8lld %13.3g | %10.3g %7.0f\n", name,
                    static_cast<double>(b.centre), static_cast<double>(b.q),
                    b.fit == band_fit::edges ? "edges" : "centre", b.count, last, stated, static_cast<long long>(late),
                    most_in_memory / below, held, std::floor(held + 0.5));
    }

    void settle() {
        std::printf(
            "Silence after a memory at the kernel's limits, and after three others within them: the last frame whose output is not 0, the exact "
            "tail stated, the most the output is after it, what the memory keeps, of the sample's last bit, and what the roundings can hold the "
            "output at, the same, with the residue that says\n");
        std::printf("%6s %9s %7s %6s %8s | %11s %11s | %8s %13s | %10s %7s\n", "", "centre", "Q", "read", "sections",
                    "last", "tail", "after", "memory", "roundings", "residue");
        const std::vector<spec> all = {{20.0L / 48000, 4.3184L, band_fit::edges, 1},
                                       {20.0L / 48000, 4.3184L, band_fit::edges, 3},
                                       {25.0L / 192000, 4.3184L, band_fit::edges, 1},
                                       {25.0L / 192000, 4.3184L, band_fit::edges, 3},
                                       {1.05e-4L, 100, band_fit::centre, 1},
                                       {2.0e-4L, 38, band_fit::centre, 4},
                                       {0.002L, 0.0625L, band_fit::centre, 1},
                                       {0.003L, 0.0625L, band_fit::centre, 4},
                                       {1000.0L / 48000, 4.3184L, band_fit::edges, 3},
                                       {16000.0L / 48000, 4.3184L, band_fit::edges, 3},
                                       {0.48L, 20, band_fit::centre, 1}};
        for (const spec& b : all) {
            silence<q15>("q15", b), silence<q31>("q31", b), silence<q4_27>("Q4.27", b);
        }
    }

    void bound() {
        std::printf(
            "What the roundings can hold a band's output at, of the sample's last bit, the most over 20 centres from 1.05e-4 to 0.489 and 12 "
            "Qs from 1/16 to 100, where the words hold the band\n");
        std::printf("%6s %8s %8s | %12s %9s | %8s | %s\n", "read", "sections", "designs", "Q4.27, q31", "q15", "centre",
                    "Q");
        for (const band_fit fit : {band_fit::centre, band_fit::edges}) {
            for (int count = 1; count <= 4; ++count) {
                double worst = 0.0, at_f = 0.0, at_q = 0.0;
                int    made = 0;
                for (int i = 0; i < 20; ++i) {
                    for (int j = 0; j < 12; ++j) {
                        const double f = 1.05e-4 * std::pow(0.489 / 1.05e-4, i / 19.0),
                                     q = 0.0625 * std::pow(1600.0, j / 11.0);
                        const auto s   = made_in_float({f, q, fit, count}, split::even);
                        if (!sketch::holds(s)) {
                            continue;
                        }
                        ++made;
                        const double held = held_by(sketch::numbers_of<double>(sketch::words_of(s)));
                        if (held > worst) {
                            worst = held, at_f = f, at_q = q;
                        }
                    }
                }
                std::printf("%6s %8d %8d | %12.3g %9.3g | %8.3g | %.3g\n", fit == band_fit::edges ? "edges" : "centre",
                            count, made, worst / 16777216.0, worst / 1024.0, at_f, at_q);
            }
        }
    }

    // --- A step the limits do not hold --------------------------------------------------------------

    void step() {
        std::printf(
            "Q4.27: a square wave of 1.0 at the corner of a band at 20 kHz, Q 20, then the band's words set to a centre of 70 Hz, Q 0.35, at 48 "
            "kHz, and white noise of peak 0.5: the band's peak with no limits, how many frames the port stands at 16.0, and the last of the next "
            "48,000 at which the band is off the one with no limits by over 1e-4, and by over 1e-6, of 1.0; `direct` is the other form\n");
        std::printf("%8s | %8s %7s %7s %7s | %15s %7s %7s\n", "sections", "peak", "pinned", "1e-4", "1e-6",
                    "direct: pinned", "1e-4", "1e-6");
        for (int count = 1; count <= 4; ++count) {
            const auto    before = made_in_float({20000.0L / 48000, 20, band_fit::centre, count}, split::even);
            const auto    after  = made_in_float({70.0L / 48000, 0.35L, band_fit::centre, count}, split::even);
            const auto    from = sketch::words_of(before), to = sketch::words_of(after);
            band<q4_27>   run(from);
            straight      other(before);
            exact         free(sketch::numbers_of<real>(from)), fresh(sketch::numbers_of<real>(to));
            std::uint32_t x      = 5;
            const real    corner = std::atan(sketch::numbers_of<real>(from)[0].g) / k_pi;
            for (std::size_t n = 0; n < 20000; ++n) {
                const real in = std::sin(2 * k_pi * corner * static_cast<real>(n)) >= 0 ? 1 : -1;
                run.tick(in), free.tick(in), other.tick(in);
            }
            run.w                 = to;
            other.w               = straight(after).w;
            const auto kept       = free.ic;
            free                  = exact(sketch::numbers_of<real>(to));
            free.ic               = kept;
            std::size_t pinned[2] = {}, last[2][2] = {};
            real        peak = 0;
            for (std::size_t n = 0; n < 48000; ++n) {
                x               = x * 1664525u + 1013904223u;
                const real in   = static_cast<real>(static_cast<std::int32_t>(x) >> 17) / 32768;
                const real y[2] = {run.tick(in), other.tick(in)}, z = free.tick(in);
                // Two forms hold different memories, so the other is told by the band that never moved.
                const real still = fresh.tick(in);
                peak             = std::max(peak, std::fabs(z));
                for (const int i : {0, 1}) {
                    const real off = std::fabs(y[i] - (i == 0 ? z : still));
                    pinned[i] += std::fabs(y[i]) > 15.9999L;
                    last[i][0] = off > 1e-4L ? n + 1 : last[i][0];
                    last[i][1] = off > 1e-6L ? n + 1 : last[i][1];
                }
            }
            std::printf("%8d | %8.4g %7zu %7zu %7zu | %15zu %7zu %7zu\n", count, static_cast<double>(peak), pinned[0],
                        last[0][0], last[0][1], pinned[1], last[1][0], last[1][1]);
        }
    }

    // --- The meter --------------------------------------------------------------------------------

    std::uint32_t coefficient(real frames) {
        return static_cast<std::uint32_t>(std::llrint(-std::expm1(-1 / frames) * 4294967296.0L));
    }

    const double k_unit = std::ldexp(1.0, -54);

    template <typename S>
    std::int64_t taken_in(real x) {
        const real one = static_cast<real>(std::uint64_t{1} << catenae::format_traits<S>::fraction_bits);
        return sketch::taken_up<q4_27, S>(static_cast<catenae::storage_t<S>>(std::llrint(x * one)));
    }

    void readings(real hertz, int count, real frames_of) {
        const spec at{hertz / 48000, 4.3184L, band_fit::edges, count};
        const auto even = sketch::words_of(made_in_float(at, split::even));
        const auto a    = coefficient(frames_of);
        const auto as_a = d::band_meter_coefficient(static_cast<float>(frames_of));
        const real a_is = -std::expm1(-1 / frames_of);
        std::printf("\nthe %.0f Hz third-octave, %d section%s, a time constant of %.0f frames\n",
                    static_cast<double>(hertz), count, count == 1 ? "" : "s", static_cast<double>(frames_of));
        std::printf("%8s %10s | %9s %9s %9s | %11s %11s %9s | %9s\n", "tone, dB", "reads", "Q4.27", "from q31",
                    "from q15", "q15's own", "no carry", "direct", "float");
        for (const int level : {0, -20, -40, -60, -80, -100, -120, -140, -160}) {
            const real    amplitude = std::pow(10.0L, static_cast<real>(level) / 20) * (level == 0 ? 0.999L : 1);
            taken_whole   ideal(meant(at));
            band<q4_27>   q(even), from31(even), from15(even);
            band<q15>     own(even);
            in_float      f(made_in_float(at, split::corners));
            straight      other(made_in_float(at, split::even));
            sketch::level m{}, m31{}, m15{}, mown{}, mother{};
            std::int64_t  mround = 0;
            float         mf     = 0.0f;
            real          mi     = 0;
            const auto    settle = static_cast<std::size_t>(14 * frames_of + 60000);
            for (std::size_t n = 0; n < settle; ++n) {
                const real x  = amplitude * std::sin(2 * k_pi * hertz / 48000 * static_cast<real>(n));
                const real yi = ideal.tick(x);
                mi += (yi * yi - mi) * a_is;
                const std::int32_t y = q.raw(taken_in<q4_27>(x));
                sketch::weigh(m, y, a);
                sketch::weigh_rounded(mround, y, a);
                sketch::weigh(m31, from31.raw(taken_in<q31>(x)), a);
                sketch::weigh(m15, from15.raw(taken_in<q15>(x)), a);
                sketch::weigh(mown,
                              static_cast<std::int32_t>(own.raw(
                                  sketch::taken_up<q15, q15>(static_cast<std::int16_t>(std::llrint(x * 32768)))))
                                  * 4096,
                              a);
                sketch::weigh(mother, other.raw(static_cast<std::int32_t>(taken_in<q4_27>(x) >> 24)), a);
                const auto yf = static_cast<float>(f.tick(static_cast<float>(x)));
                mf += (yf * yf - mf) * as_a;
            }
            const double want = db(mi);
            const auto   off  = [want](double power) {
                static char text[8][16];
                static int  at_text = 0;
                char*       out     = text[at_text = (at_text + 1) % 8];
                if (power > 0.0) {
                    std::snprintf(out, 16, "%+.4f", 10.0 * std::log10(power) - want);
                }
                else {
                    std::snprintf(out, 16, "reads 0");
                }
                return out;
            };
            std::printf("%8d %10.3f | %9s %9s %9s | %11s %11s %9s | %9s\n", level, want,
                        off(static_cast<double>(m.high) * k_unit), off(static_cast<double>(m31.high) * k_unit),
                        off(static_cast<double>(m15.high) * k_unit), off(static_cast<double>(mown.high) * k_unit),
                        off(static_cast<double>(mround) * k_unit), off(static_cast<double>(mother.high) * k_unit),
                        off(static_cast<double>(mf)));
        }
    }

    // The same by frequency: the worst of 8 phases of a tone at its own band's centre.
    void tones() {
        std::printf(
            "A quiet tone at a third-octave's centre at 48 kHz, a time constant of 6,000 frames: how far each meter is from `long double`'s, dB, the "
            "furthest over 8 phases, 0 to 7/8 of a frame's turn\n");
        std::printf("%8s %8s %8s | %9s %9s %9s %9s\n", "sections", "Hz", "tone, dB", "Q4.27", "from q31", "direct",
                    "float");
        const real a_is = -std::expm1(-1 / 6000.0L);
        const auto a    = coefficient(6000);
        const auto as_a = d::band_meter_coefficient(6000.0f);
        for (const int count : {1, 3}) {
            for (const int level : {-100, -120, -130, -140}) {
                double all[4] = {};
                for (const real hertz :
                     {20.0L, 1000.0L, 4000.0L, 8000.0L, 10000.0L, 12000.0L, 12500.0L, 16000.0L, 20000.0L}) {
                    const spec at{hertz / 48000, 4.3184L, band_fit::edges, count};
                    const auto even   = sketch::words_of(made_in_float(at, split::even));
                    double     off[4] = {};
                    for (int phase = 0; phase < 8; ++phase) {
                        taken_whole   ideal(meant(at));
                        band<q4_27>   q(even), from31(even);
                        straight      other(made_in_float(at, split::even));
                        in_float      f(made_in_float(at, split::corners));
                        sketch::level m[3]{};
                        float         mf        = 0.0f;
                        real          mi        = 0;
                        const real    amplitude = std::pow(10.0L, static_cast<real>(level) / 20);
                        for (std::size_t n = 0; n < 110000; ++n) {
                            const real x = amplitude
                                           * std::sin(2 * k_pi * hertz / 48000
                                                      * (static_cast<real>(n) + static_cast<real>(phase) / 8));
                            const real yi = ideal.tick(x);
                            mi += (yi * yi - mi) * a_is;
                            sketch::weigh(m[0], q.raw(taken_in<q4_27>(x)), a);
                            sketch::weigh(m[1], from31.raw(taken_in<q31>(x)), a);
                            sketch::weigh(m[2], other.raw(static_cast<std::int32_t>(taken_in<q4_27>(x) >> 24)), a);
                            const auto yf = static_cast<float>(f.tick(static_cast<float>(x)));
                            mf += (yf * yf - mf) * as_a;
                        }
                        for (int i = 0; i < 4; ++i) {
                            const double by =
                                db((i == 3 ? static_cast<real>(mf) : static_cast<real>(m[i].high) * k_unit) / mi);
                            off[i] = std::fabs(by) > std::fabs(off[i]) ? by : off[i];
                            all[i] = std::fabs(by) > std::fabs(all[i]) ? by : all[i];
                        }
                    }
                    std::printf("%8d %8.0f %8d | %+9.3f %+9.3f %+9.3f %+9.4f\n", count, static_cast<double>(hertz),
                                level, off[0], off[1], off[2], off[3]);
                }
                std::printf("%8d %8s %8d | %+9.3f %+9.3f %+9.3f %+9.4f\n", count, "worst", level, all[0], all[1],
                            all[2], all[3]);
            }
        }
    }

    // A Q4.27 input past 1.0: the meter squares its band after the port's word has held it.
    void loud() {
        std::printf(
            "A square wave of 1 kHz in Q4.27 through the third-octave at 1 kHz, 48 kHz, F: the meter against `long double`'s, dB, and how many of "
            "50,000 frames its band stands at 16.0\n");
        std::printf("%8s %8s | %9s %9s | %9s %9s\n", "sections", "peak", "Q4.27", "at 16", "direct", "at 16");
        for (const int count : {1, 3}) {
            for (const real peak : {12.0L, 12.5L, 13.0L, 14.0L, 15.99L}) {
                const spec    at{1000.0L / 48000, 4.3184L, band_fit::edges, count};
                exact         ideal(meant(at));
                band<q4_27>   q(sketch::words_of(made_in_float(at, split::even)));
                straight      other(made_in_float(at, split::even));
                sketch::level m[2]{};
                std::size_t   ends[2] = {};
                real          mi      = 0;
                const auto    a       = coefficient(6000);
                for (std::size_t n = 0; n < 150000; ++n) {
                    const real x = (n / 24) % 2 == 0 ? peak : -peak, y = ideal.tick(x);
                    mi += (y * y - mi) * -std::expm1(-1 / 6000.0L);
                    const std::int32_t got[2] = {q.raw(taken_in<q4_27>(x)),
                                                 other.raw(static_cast<std::int32_t>(std::llrint(x * 134217728)))};
                    for (const int i : {0, 1}) {
                        sketch::weigh(m[i], got[i], a);
                        ends[i] += n >= 100000 && (got[i] == 2147483647 || got[i] < -2147483647);
                    }
                }
                std::printf("%8d %8.2f | %+9.3f %9zu | %+9.3f %9zu\n", count, static_cast<double>(peak),
                            db(static_cast<real>(m[0].high) * k_unit / mi), ends[0],
                            db(static_cast<real>(m[1].high) * k_unit / mi), ends[1]);
            }
        }
    }

    // Silence in the other form, after noise: what its roundings go on giving.
    void direct_silence() {
        std::printf(
            "The other form in Q4.27: 60,000 frames of noise of peak 0.5, then silence: the most the band is, in last bits, over 20,000 frames once "
            "a memory has had 30 of its time constants; read by the edges and the centre, 16 centres from 4.17e-4 to 0.489, where its words hold\n");
        std::printf("%8s %8s | %8s %9s %7s | %s\n", "sections", "Q", "designs", "most", "centre",
                    "designs that never reach 0");
        for (int count = 1; count <= 4; ++count) {
            for (const real q : {0.35L, 0.7L, 1.41L, 4.32L, 10.0L, 20.0L}) {
                int          made = 0, not_still = 0;
                std::int64_t most  = 0;
                double       where = 0.0;
                for (const band_fit fit : {band_fit::edges, band_fit::centre}) {
                    for (int i = 0; i < 16; ++i) {
                        const real f    = 4.17e-4L * std::pow(0.489L / 4.17e-4L, static_cast<real>(i) / 15);
                        const auto from = made_in_float({f, q, fit, count}, split::even);
                        straight   run(from);
                        bool       held = !from.empty();
                        double     time = 0.0;
                        for (std::size_t s = 0; s < from.size(); ++s) {
                            held           = held && sketch::holds(run.w[s]);
                            const double g = static_cast<double>(from[s].g), k = static_cast<double>(from[s].k);
                            time = std::max(time, (1.0 + g * (g + k)) / (g * std::min(k, 1.0 / k)));
                        }
                        if (!held) {
                            continue;
                        }
                        ++made;
                        std::uint32_t x = 7;
                        for (int n = 0; n < 60000; ++n) {
                            x = x * 1664525u + 1013904223u;
                            run.raw(static_cast<std::int32_t>(x) >> 5);
                        }
                        const auto wait = static_cast<std::size_t>(30.0 * time) + 1000;
                        for (std::size_t n = 0; n < wait; ++n) {
                            run.raw(0);
                        }
                        std::int64_t here = 0;
                        for (int n = 0; n < 20000; ++n) {
                            const std::int64_t y = run.raw(0);
                            here                 = std::max(here, y < 0 ? -y : y);
                        }
                        not_still += here != 0;
                        if (here > most) {
                            most = here, where = static_cast<double>(f);
                        }
                    }
                }
                std::printf("%8d %8.3g | %8d %9lld %7.3g | %d\n", count, static_cast<double>(q), made,
                            static_cast<long long>(most), where, not_still);
            }
        }
    }

    void meter() {
        std::printf(
            "A tone at a band's centre: what `long double` reads, and how far each other meter is from it, dB. The meter runs Q4.27's kernel "
            "whatever format its input is in; `q15's own` runs q15's; `no carry` rounds each step to the level's last bit, 2^-54 of 1.0 squared; `direct` "
            "is the other form\n");
        readings(1000.0L, 1, 6000);
        readings(1000.0L, 1, 48000);
        readings(1000.0L, 1, 1048576);
        readings(20.0L, 1, 6000);
        readings(20.0L, 3, 48000);

        std::printf("\nA steady square, met from below and from above: where the level stops, dB from it\n");
        std::printf("%10s %8s | %10s %10s | %10s %10s | %10s %10s\n", "frames", "tone, dB", "carried", "", "no carry",
                    "", "float", "");
        for (const real t : {6000.0L, 48000.0L, 1048576.0L}) {
            for (const int level : {0, -60, -100, -140}) {
                const auto y =
                    static_cast<std::int32_t>(std::llrint(std::pow(10.0L, static_cast<real>(level) / 20) * 134217728));
                const auto         a  = coefficient(t);
                const float        af = d::band_meter_coefficient(static_cast<float>(t));
                const float        yf = static_cast<float>(y) / 134217728.0f;
                const std::int64_t sq = static_cast<std::int64_t>(y) * y;
                double             off[6];
                for (const int above : {0, 1}) {
                    sketch::level m{above != 0 ? 2 * sq : 0, 0};
                    std::int64_t  mr = m.high;
                    float         mf = above != 0 ? 2.0f * yf * yf : 0.0f;
                    for (std::size_t n = 0; n < static_cast<std::size_t>(40 * t); ++n) {
                        sketch::weigh(m, y, a);
                        sketch::weigh_rounded(mr, y, a);
                        mf += (yf * yf - mf) * af;
                    }
                    const auto from = [sq](double v) { return 10.0 * std::log10(v / static_cast<double>(sq)); };
                    off[above]      = from(static_cast<double>(m.high));
                    off[2 + above]  = from(static_cast<double>(mr));
                    off[4 + above]  = 10.0 * std::log10(static_cast<double>(mf) / static_cast<double>(yf * yf));
                }
                std::printf("%10.0f %8d | %+10.4f %+10.4f | %+10.4f %+10.4f | %+10.4f %+10.4f\n",
                            static_cast<double>(t), level, off[0], off[1], off[2], off[3], off[4], off[5]);
            }
        }

        std::printf("\nSilence: frames from the largest level, 2^62 units, to 0, by time constant, carried and not\n");
        for (const real t : {1.0L, 6000.0L, 48000.0L, 1048576.0L}) {
            const auto    a = coefficient(t);
            sketch::level m{std::int64_t{1} << 62, 0};
            std::int64_t  mr = m.high;
            std::size_t   n = 0, nr = 0;
            for (std::size_t i = 1; i < static_cast<std::size_t>(80 * t) + 100; ++i) {
                sketch::weigh(m, 0, a);
                sketch::weigh_rounded(mr, 0, a);
                n  = m.high != 0 ? i + 1 : n;
                nr = mr != 0 ? i + 1 : nr;
            }
            std::printf("%10.0f: carried %zu, to %lld; not carried, rests at %lld, which reads %.1f dB\n",
                        static_cast<double>(t), n, static_cast<long long>(m.high), static_cast<long long>(mr),
                        mr != 0 ? 10.0 * std::log10(std::fabs(static_cast<double>(mr)) * k_unit) : -999.0);
        }

        std::printf("\nThe time constant a coefficient of 32 fraction bits stands for, off the one asked, parts\n");
        for (const real t : {1.0L, 6000.0L, 48000.0L, 192000.0L, 1048576.0L}) {
            const real held = static_cast<real>(coefficient(t)) / 4294967296.0L;
            std::printf("%10.0f: %+.2e\n", static_cast<double>(t), static_cast<double>(-1 / std::log1p(-held) / t - 1));
        }
    }

} // namespace

int main(int argc, char** argv) {
    const struct {
        const char* name;
        void (*run)();
    } all[] = {{"words", which},          {"error", error}, {"quiet", quiet}, {"square", square}, {"settle", settle},
               {"bound", bound},          {"step", step},   {"meter", meter}, {"tones", tones},   {"loud", loud},
               {"direct", direct_silence}};
    for (const auto& [name, run] : all) {
        if (argc == 2 && std::strcmp(argv[1], name) == 0) {
            run();
            return 0;
        }
    }
    return 2;
}
