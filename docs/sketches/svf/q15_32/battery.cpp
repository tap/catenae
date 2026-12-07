// Copyright 2026 Timothy Place
//
// Throwaway evidence for P1 (docs/design/svf.md section 15): the 32-bit q15 kernel of
// kernel32.h, on a host, through the 64-bit battery's procedures (tests/test_svf_fixed.cpp) at
// each headroom H from 4 to 8 bits. The words are the float designer's rows rounded as
// src/svf_design.cpp rounds them; a1 and a2 are the library's own reciprocal.
//
//   sketch_battery steps        the step grid of AStepSettlesOnItsInputExactly
//   sketch_battery lowest       per response, the lowest corner at which steps and zero input behave
//   sketch_battery zero         zero input after full-scale noise, AfterItsTail...'s grid and Q 64, 100
//   sketch_battery saturation   ASaturatedStageComesBackToRest's grid, and every sum's widest value
//   sketch_battery vectors F    short runs written to F (JSON) for q15_32.py's cross-check
//   sketch_battery rest         at H 6, the output at rest against a bound by each rounding's path

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "catenae/svf_design.h"
#include "kernel32.h"

namespace {

    using catenae::svf_response;
    using sketch::pair_t;
    using sketch::row_t;

    template <std::size_t N>
    using rows_n = std::array<row_t, N>;
    template <std::size_t N>
    using pairs_n = std::array<pair_t, N>;

    constexpr std::array<int, 5> k_headrooms = {4, 5, 6, 7, 8};

    struct request {
        svf_response r;
        double       f;
        double       q;
        double       db;
        double       res;
    };

    const char* name_of(svf_response r) {
        switch (r) {
        case svf_response::lowpass: return "lowpass";
        case svf_response::highpass: return "highpass";
        case svf_response::bandpass: return "bandpass";
        case svf_response::notch: return "notch";
        case svf_response::allpass: return "allpass";
        case svf_response::peak: return "peak";
        case svf_response::bell: return "bell";
        case svf_response::low_shelf: return "low_shelf";
        case svf_response::high_shelf: return "high_shelf";
        case svf_response::morph: return "morph";
        }
        return "?";
    }

    template <typename S>
    catenae::svf_spec<S> spec_of(const request& q, std::size_t sections) {
        using real = typename catenae::svf_spec<S>::real;
        auto s     = catenae::svf_spec<S>{}
                     .with_response(q.r)
                     .with_frequency(static_cast<real>(q.f))
                     .with_gain_db(static_cast<real>(q.db));
        return sections == 1 ? s.with_q(static_cast<real>(q.q)) : s.with_resonance(static_cast<real>(q.res));
    }

    /// The float design's rows rounded to Q5.26 as the library's fixed designer rounds them: to
    /// nearest, a tie to even, a high shelf's m2 then 1 less its m0.
    template <std::size_t N>
    bool words_of(const request& q, rows_n<N>& out) {
        const auto d = catenae::svf_design<float, N>::make(spec_of<float>(q, N));
        if (!d) {
            return false;
        }
        for (std::size_t s = 0; s < N; ++s) {
            for (std::size_t j = 0; j < 5; ++j) {
                const double v = std::nearbyint(static_cast<double>(d->rows()[s][j]) * 67108864.0);
                if (!(std::fabs(v) < 2147483648.0)) {
                    return false;
                }
                out[s][j] = static_cast<std::int32_t>(v);
            }
            if (q.r == svf_response::high_shelf) {
                out[s][4] = 67108864 - out[s][0];
            }
        }
        return true;
    }

    template <std::size_t N>
    pairs_n<N> derived_of(const rows_n<N>& rows) {
        pairs_n<N> d{};
        for (std::size_t s = 0; s < N; ++s) {
            d[s] = catenae::detail::svf_derived(rows[s][0], rows[s][1]);
        }
        return d;
    }

    /// The 64-bit q15 design's exact tail, or 0 where the library refuses it.
    template <std::size_t N>
    std::size_t tail64(const request& q) {
        const auto d = catenae::svf_design<catenae::q15, N>::make(spec_of<catenae::q15>(q, N));
        return d ? d->tail_frames() : 0;
    }

    /// The frames in which the slowest section's poles decay from the 32-bit state's limit,
    /// 180 2^23, to below its last bit: r^2 = (1 - g k + g^2) / (1 + g k + g^2), for k up to 2.
    template <std::size_t N>
    std::size_t decay32(const rows_n<N>& rows) {
        double slowest = 0.0;
        for (const row_t& w : rows) {
            const double g     = w[0] / 67108864.0;
            const double k     = w[1] / 67108864.0;
            const double r2    = (1.0 - g * k + g * g) / (1.0 + g * k + g * g);
            const double rate  = -0.5 * std::log(r2);
            slowest            = std::max(slowest, std::log(180.0 * 8388608.0) / rate);
        }
        return static_cast<std::size_t>(slowest);
    }

    /// A deterministic generator of int16 and int32 values (the battery's own, not catenae_test's).
    struct lcg {
        std::uint32_t s;
        std::uint32_t next() {
            s = s * 1664525u + 1013904223u;
            return s;
        }
        std::int16_t q15() {
            return static_cast<std::int16_t>(static_cast<std::int32_t>(next() >> 16u) - 32768);
        }
    };

    /// Ch channels of N sections' words at headroom H, one frame at a time.
    template <int H, std::size_t N, std::size_t Ch>
    struct rig {
        rows_n<N>                    rows;
        pairs_n<N>                   derived;
        std::array<pairs_n<N>, Ch>   ic{};

        explicit rig(const rows_n<N>& r) : rows(r), derived(derived_of(r)) {}

        std::int16_t step(std::size_t c, std::int16_t x) {
            return sketch::through<H, N>(rows, derived, ic[c], x);
        }
    };

    /// What the words give at rest from a constant input x: v1 = 0 and v2 = v0 in each section,
    /// so (m0 + m2) v0 through the joints.
    template <int H, std::size_t N>
    std::int16_t at_rest(const rows_n<N>& rows, std::int16_t x) {
        constexpr int up = 16 - H;
        std::int32_t  v  = sketch::shift_left(static_cast<std::int32_t>(x), up);
        std::int64_t  acc{};
        for (std::size_t s = 0; s < N; ++s) {
            acc = (static_cast<std::int64_t>(rows[s][2]) + rows[s][4]) * v;
            if (s + 1 < N) {
                v = sketch::clamp(sketch::rnd(acc, 26), sketch::k_joint_limit);
            }
        }
        const std::int64_t y = sketch::rnd(acc, 26 + up);
        return static_cast<std::int16_t>(y > 32767 ? 32767 : (y < -32768 ? -32768 : y));
    }

    const std::array<std::int16_t, 8> k_levels = {32767, -32768, 1, -1, 327, -7345, 12345, -23456};

    /// The eight steps held for `hold` frames and 256 more: the largest distance from the value at
    /// rest over those 256, in the sample's last bit.
    template <int H, std::size_t N>
    long steps_off(const rows_n<N>& rows, std::size_t hold) {
        rig<H, N, 8>            one(rows);
        std::array<long, 8>     expected{};
        for (std::size_t c = 0; c < 8; ++c) {
            expected[c] = at_rest<H, N>(rows, k_levels[c]);
        }
        long off = 0;
        for (std::size_t n = 0; n < hold + 256; ++n) {
            for (std::size_t c = 0; c < 8; ++c) {
                const std::int16_t y = one.step(c, k_levels[c]);
                if (n >= hold) {
                    off = std::max(off, std::labs(static_cast<long>(y) - expected[c]));
                }
            }
        }
        return off;
    }

    /// Zero input for `tail` frames and as long again after `noise` frames of full-scale noise on
    /// two channels: the largest output over the second stretch, and how many distinct values it
    /// took (1 a value held, more a cycle).
    template <int H, std::size_t N>
    std::pair<long, std::size_t> zero_after_noise(const rows_n<N>& rows, std::size_t noise, std::size_t tail) {
        rig<H, N, 2> one(rows);
        lcg          gen{7};
        for (std::size_t n = 0; n < noise; ++n) {
            for (std::size_t c = 0; c < 2; ++c) {
                one.step(c, gen.q15());
            }
        }
        long                                     largest = 0;
        std::array<std::vector<std::int16_t>, 2> seen;
        for (std::size_t n = 0; n < 2 * tail; ++n) {
            for (std::size_t c = 0; c < 2; ++c) {
                const std::int16_t y = one.step(c, 0);
                if (n >= tail) {
                    largest = std::max(largest, std::labs(static_cast<long>(y)));
                    if (seen[c].size() < 64 && std::find(seen[c].begin(), seen[c].end(), y) == seen[c].end()) {
                        seen[c].push_back(y);
                    }
                }
            }
        }
        return {largest, std::max(seen[0].size(), seen[1].size())};
    }

    template <typename F>
    void each_headroom(F&& f) {
        f(std::integral_constant<int, 4>{});
        f(std::integral_constant<int, 5>{});
        f(std::integral_constant<int, 6>{});
        f(std::integral_constant<int, 7>{});
        f(std::integral_constant<int, 8>{});
    }

    // --- steps ---------------------------------------------------------------------------------

    void steps() {
        const std::vector<double> corners = {1e-4, 1e-3, 1e-2, 0.1, 0.3, 0.45};
        const std::vector<double> qs      = {0.5, 0.7071, 1.0, 4.0, 20.0};
        std::printf("steps: low-passes given the eight levels, held for the 64-bit design's exact tail; 'yes' where each "
                    "output is its value at rest, else the largest distance from it in the sample's last bit\n");
        each_headroom([&](auto h) {
            constexpr int H = decltype(h)::value;
            std::printf("H %d (%d bits below the sample)\n  corner   ", H, 16 - H);
            for (const double q : qs) {
                std::printf("  Q %-6g", q);
            }
            std::printf("  four\n");
            for (const double f : corners) {
                std::printf("  %-8g ", f);
                for (const double q : qs) {
                    const request r{svf_response::lowpass, f, q, 0.0, 0.0};
                    rows_n<1>     w{};
                    words_of(r, w);
                    const long off = steps_off<H, 1>(w, tail64<1>(r));
                    std::printf("  %-8s", off == 0 ? "yes" : std::to_string(off).c_str());
                }
                const request r{svf_response::lowpass, f, 0.0, 0.0, 0.0};
                rows_n<4>     w{};
                words_of(r, w);
                const long off = steps_off<H, 4>(w, tail64<4>(r));
                std::printf("  %s\n", off == 0 ? "yes" : std::to_string(off).c_str());
            }
        });
    }

    // --- the lowest corner -----------------------------------------------------------------------

    void lowest() {
        const std::vector<double>  corners = {1e-4, 2e-4, 5e-4, 1e-3, 2e-3, 5e-3, 1e-2, 2e-2, 5e-2, 0.1, 0.2, 0.4};
        const std::vector<request> kinds   = {
            {svf_response::lowpass, 0, 0.7071, 0, 0},  {svf_response::lowpass, 0, 10.0, 0, 0},
            {svf_response::highpass, 0, 0.7071, 0, 0}, {svf_response::highpass, 0, 10.0, 0, 0},
            {svf_response::bandpass, 0, 0.7071, 0, 0}, {svf_response::bandpass, 0, 10.0, 0, 0},
            {svf_response::peak, 0, 0.7071, 0, 0},     {svf_response::peak, 0, 10.0, 0, 0},
            {svf_response::notch, 0, 0.7071, 0, 0},    {svf_response::notch, 0, 10.0, 0, 0},
            {svf_response::allpass, 0, 0.7071, 0, 0},  {svf_response::allpass, 0, 10.0, 0, 0},
            {svf_response::bell, 0, 1.0, 24.0, 0},     {svf_response::low_shelf, 0, 0.7071, 24.0, 0},
            {svf_response::high_shelf, 0, 0.7071, 24.0, 0}};
        std::printf("lowest: per response, the lowest corner of %zu, from 1e-4 to 0.4, above which every corner's eight "
                    "steps settle on their values at rest and zero input after noise is 0 after the tail; then the "
                    "largest step distance and output at rest found below it, in the sample's last bit\n",
                    corners.size());
        std::printf("  %-11s %-6s", "response", "Q");
        for (const int H : k_headrooms) {
            std::printf("  H %d                ", H);
        }
        std::printf("\n");
        for (request k : kinds) {
            std::printf("  %-11s %-6g", name_of(k.r), k.q);
            each_headroom([&](auto h) {
                constexpr int H      = decltype(h)::value;
                double        low    = 0.0; // the lowest corner above which every one behaved; 0: none did
                bool          broken = false;
                long          worst  = 0;
                long          rest   = 0;
                for (auto f = corners.rbegin(); f != corners.rend(); ++f) {
                    k.f = *f;
                    rows_n<1> w{};
                    if (!words_of(k, w)) {
                        broken = true;
                        continue;
                    }
                    const std::size_t tail = std::max(tail64<1>(k), decay32<1>(w));
                    const long        off  = steps_off<H, 1>(w, tail);
                    const long        z    = zero_after_noise<H, 1>(w, 8192, tail).first;
                    if (off != 0 || z != 0) {
                        broken = true;
                        worst  = std::max(worst, off);
                        rest   = std::max(rest, z);
                    }
                    else if (!broken) {
                        low = *f;
                    }
                }
                char cell[40];
                std::snprintf(cell, sizeof cell, "%g (%ld, %ld)", low, worst, rest);
                std::printf("  %-20s", low == 0.0 ? "none" : cell);
            });
            std::printf("\n");
        }
    }

    // --- zero input ----------------------------------------------------------------------------

    void zero() {
        const std::vector<request> grid = {
            {svf_response::lowpass, 1e-4, 0.7071, 0, 0}, {svf_response::bandpass, 1e-3, 4.0, 0, 0},
            {svf_response::peak, 0.01, 20.0, 0, 0},      {svf_response::highpass, 0.1, 0.5, 0, 0},
            {svf_response::notch, 0.1, 64.0, 0, 0},     {svf_response::allpass, 0.25, 10.0, 0, 0},
            {svf_response::lowpass, 0.4, 0.7071, 0, 0},  {svf_response::highpass, 0.49, 2.0, 0, 0},
            {svf_response::lowpass, 0.001, 64.0, 0, 0},  {svf_response::lowpass, 0.01, 64.0, 0, 0},
            {svf_response::lowpass, 0.01, 100.0, 0, 0},  {svf_response::bandpass, 0.1, 100.0, 0, 0},
            {svf_response::peak, 0.1, 64.0, 0, 0},       {svf_response::highpass, 0.02, 50.0, 0, 0},
            {svf_response::lowpass, 0.3, 64.0, 0, 0},    {svf_response::allpass, 0.01, 100.0, 0, 0}};
        std::printf("zero: zero input after 8,192 frames of full-scale noise, for the tail and as long again: the "
                    "largest output over the second, in the sample's last bit, and the most values one channel took there "
                    "(1: held; more: it cycles)\n");
        std::printf("  %-10s %-7s %-6s", "response", "corner", "Q");
        for (const int H : k_headrooms) {
            std::printf("  H %d       ", H);
        }
        std::printf("\n");
        for (const request& k : grid) {
            rows_n<1> w{};
            words_of(k, w);
            const std::size_t tail = std::max(tail64<1>(k), decay32<1>(w));
            std::printf("  %-10s %-7g %-6g", name_of(k.r), k.f, k.q);
            each_headroom([&](auto h) {
                constexpr int H = decltype(h)::value;
                const auto    z = zero_after_noise<H, 1>(w, 8192, tail);
                char          cell[32];
                std::snprintf(cell, sizeof cell, "%ld (%zu)", z.first, z.second);
                std::printf("  %-10s", cell);
            });
            std::printf("\n");
        }
    }

    // --- saturation ----------------------------------------------------------------------------

    /// Every int64 sum's widest magnitude, as a part of 2^63, over what the saturation runs drove.
    struct widest {
        double s1, product, acc;
    };

    template <std::size_t N>
    void note_sums(const rows_n<N>& rows, const pairs_n<N>& derived, const pairs_n<N>& ic, std::int32_t v0, widest& w) {
        // Section 0 alone: v3, v1 and the three sums, in long double from the same integers.
        const long double a  = derived[0][0], b = derived[0][1];
        const long double v3 = static_cast<long double>(v0) - ic[0][1];
        const long double s1 = a * ic[0][0] + b * v3;
        const long double v1 = std::floor((s1 + 536870912.0L) / 1073741824.0L);
        const long double p  = static_cast<long double>(rows[0][0]) * v1;
        const long double v2 = std::min(2147483647.0L, std::max(-2147483647.0L, ic[0][1] + std::floor((p + 33554432.0L) / 67108864.0L)));
        const long double acc =
            std::fabs(static_cast<long double>(rows[0][2]) * v0) + std::fabs(static_cast<long double>(rows[0][3]) * v1)
            + std::fabs(static_cast<long double>(rows[0][4]) * v2);
        constexpr long double top = 9223372036854775808.0L;
        w.s1                      = std::max(w.s1, static_cast<double>(std::fabs(s1) / top));
        w.product                 = std::max(w.product, static_cast<double>(std::fabs(p) / top));
        w.acc                     = std::max(w.acc, static_cast<double>(acc / top));
    }

    /// What a saturated stage did after its input went to zero: the frame after which every output
    /// is 0 (0 if none), and over the last 2048 frames the largest output and the most values one
    /// channel took (1: held; more: it cycles).
    struct recovery {
        std::size_t quiet_from;
        long        last_largest;
        std::size_t last_values;
    };

    /// Six channels: full-scale noise, a full-scale square at the corner, four random states within
    /// the limit; then zero input.
    template <int H>
    recovery back_to_rest(const rows_n<1>& rows, double f, std::size_t drive, std::size_t limit, std::uint32_t seed,
                          widest& w) {
        rig<H, 1, 6> one(rows);
        lcg          gen{seed};
        const double period = 1.0 / f;
        for (std::size_t n = 0; n < drive; ++n) {
            const double phase = std::fmod(static_cast<double>(n), period) / period;
            const std::int16_t in[2] = {gen.q15(), static_cast<std::int16_t>(phase < 0.5 ? 32767 : -32768)};
            for (std::size_t c = 0; c < 2; ++c) {
                note_sums<1>(one.rows, one.derived, one.ic[c], sketch::shift_left(static_cast<std::int32_t>(in[c]), 16 - H), w);
                one.step(c, in[c]);
            }
        }
        for (std::size_t c = 2; c < 6; ++c) {
            for (auto& v : one.ic[c][0]) {
                const double u = static_cast<double>(static_cast<std::int32_t>(gen.next())) / 2147483648.0;
                v              = static_cast<std::int32_t>(u * sketch::k_state_limit);
            }
        }
        recovery                              r{};
        std::array<std::vector<std::int16_t>, 6> last{};
        for (std::size_t n = 0; n < limit + 2048; ++n) {
            for (std::size_t c = 0; c < 6; ++c) {
                const std::int16_t y = one.step(c, 0);
                if (y != 0) {
                    r.quiet_from = n + 1;
                }
                if (n >= limit) {
                    r.last_largest = std::max(r.last_largest, std::labs(static_cast<long>(y)));
                    if (std::find(last[c].begin(), last[c].end(), y) == last[c].end()) {
                        last[c].push_back(y);
                    }
                }
            }
        }
        for (const auto& v : last) {
            r.last_values = std::max(r.last_values, v.size());
        }
        return r;
    }

    void saturation() {
        struct point {
            double f, q;
        };
        const std::vector<point>        grid      = {{1e-4, 0.5}, {1e-4, 5.0},   {1e-3, 30.0},  {0.01, 100.0}, {0.1, 0.5},
                                                     {0.1, 30.0}, {0.1, 100.0},  {0.25, 100.0}, {0.4, 5.0},    {0.4, 100.0},
                                                     {0.45, 100.0}, {0.49, 0.7071}, {0.49, 100.0}};
        const std::vector<svf_response> responses = {svf_response::lowpass, svf_response::highpass, svf_response::bandpass,
                                                     svf_response::peak};
        std::printf("saturation: driven into the limit by full-scale noise and a square at the corner, and from random "
                    "states within it, then zero input: the largest part of the poles' decay from the limit taken to "
                    "an output of 0 that stays (over %zu designs), and any that did not come back within twice it\n",
                    grid.size() * responses.size());
        each_headroom([&](auto h) {
            constexpr int H     = decltype(h)::value;
            double        worst = 0.0;
            const char*   where = "";
            double        at_f = 0.0, at_q = 0.0;
            int           stuck = 0;
            int           cycling = 0;
            long          held_most = 0;
            std::size_t   values_most = 0;
            std::string   which;
            widest        w{};
            std::uint32_t seed = 11;
            for (const point p : grid) {
                for (const svf_response r : responses) {
                    const request     k{r, p.f, p.q, 0.0, 0.0};
                    rows_n<1>         rows{};
                    words_of(k, rows);
                    const std::size_t rest  = decay32<1>(rows);
                    const std::size_t drive = std::min<std::size_t>(4 * rest / 5, 1u << 17);
                    const recovery    got   = back_to_rest<H>(rows, p.f, drive, 2 * rest, ++seed, w);
                    const std::size_t back  = got.quiet_from;
                    if (back > 2 * rest) {
                        ++stuck;
                        held_most  = std::max(held_most, got.last_largest);
                        values_most = std::max(values_most, got.last_values);
                        if (got.last_values > 1) {
                            ++cycling;
                        }
                        char one[96];
                        std::snprintf(one, sizeof one, " %s %g Q %g: %ld (%zu);", name_of(r), p.f, p.q,
                                      got.last_largest, got.last_values);
                        which += one;
                        continue;
                    }
                    const double part = static_cast<double>(back) / static_cast<double>(rest);
                    if (part > worst) {
                        worst = part;
                        where = name_of(r);
                        at_f  = p.f;
                        at_q  = p.q;
                    }
                }
            }
            std::printf("  H %d: of those back to 0, at most %.3f of the decay (a %s at %g, Q %g); not back to 0 within "
                        "twice it: %d, of which %d cycle, the largest output they hold or reach %ld in the sample's "
                        "last bit, at most %zu values; the widest a1 ic1 + a2 v3 %.4f of 2^63, g v1 %.4f, the "
                        "output's sum of magnitudes %.4f\n",
                        H, worst, where, at_f, at_q, stuck, cycling, held_most, values_most, w.s1, w.product, w.acc);
            if (!which.empty()) {
                std::printf("    not back, the largest output over the last 2048 frames (values one channel took):%s\n",
                            which.c_str());
            }
        });
    }

    // --- vectors for the model's cross-check -----------------------------------------------------

    template <std::size_t N>
    void vector_case(std::FILE* out, const request& k, bool& first) {
        rows_n<N> rows{};
        if (!words_of(k, rows)) {
            return;
        }
        each_headroom([&](auto h) {
            constexpr int H = decltype(h)::value;
            rig<H, N, 1>  one(rows);
            lcg           gen{99};
            std::fprintf(out, "%s{\"H\": %d, \"rows\": [", first ? "" : ",\n", H);
            first = false;
            for (std::size_t s = 0; s < N; ++s) {
                std::fprintf(out, "%s[%d, %d, %d, %d, %d]", s == 0 ? "" : ", ", rows[s][0], rows[s][1], rows[s][2],
                             rows[s][3], rows[s][4]);
            }
            std::fprintf(out, "], \"x\": [");
            std::vector<std::int16_t> x(3000), y(3000);
            for (std::size_t n = 0; n < x.size(); ++n) {
                // Full-scale noise, then a full-scale square, then zero: saturation and rest both.
                const double phase = std::fmod(static_cast<double>(n) * k.f, 1.0);
                x[n] = n < 1000 ? gen.q15() : (n < 2000 ? static_cast<std::int16_t>(phase < 0.5 ? 32767 : -32768) : 0);
                y[n] = one.step(0, x[n]);
                std::fprintf(out, "%s%d", n == 0 ? "" : ", ", x[n]);
            }
            std::fprintf(out, "], \"y\": [");
            for (std::size_t n = 0; n < y.size(); ++n) {
                std::fprintf(out, "%s%d", n == 0 ? "" : ", ", y[n]);
            }
            std::fprintf(out, "]}");
        });
    }

    void vectors(const char* path) {
        std::FILE* out = std::fopen(path, "w");
        if (out == nullptr) {
            std::perror(path);
            std::exit(1);
        }
        std::fprintf(out, "[\n");
        bool first = true;
        vector_case<1>(out, {svf_response::lowpass, 0.01, 0.7071, 0, 0}, first);
        vector_case<1>(out, {svf_response::bandpass, 0.1, 30.0, 0, 0}, first);
        vector_case<1>(out, {svf_response::lowpass, 0.3, 100.0, 0, 0}, first);
        vector_case<1>(out, {svf_response::bandpass, 0.05, 50.0, 0, 0}, first);
        vector_case<1>(out, {svf_response::highpass, 0.45, 20.0, 0, 0}, first);
        vector_case<1>(out, {svf_response::high_shelf, 0.01, 0.7071, 24.0, 0}, first);
        vector_case<1>(out, {svf_response::bell, 0.05, 2.0, 24.0, 0}, first);
        vector_case<4>(out, {svf_response::lowpass, 0.1, 0.0, 0, 0.9}, first);
        vector_case<4>(out, {svf_response::peak, 0.25, 0.0, 0, 0.5}, first);
        std::fprintf(out, "\n]\n");
        std::fclose(out);
        std::printf("vectors: written to %s\n", path);
    }

    // --- the rest, against a bound by each rounding's path -----------------------------------

    /// One section's linear frame in double from its words, `inj` added to v1 and to v2: the
    /// exact system the rounded kernel departs from by at most half a state's bit at each.
    struct lin {
        double g, m0, m1, m2, a1, a2, ic1 = 0.0, ic2 = 0.0;

        lin(const row_t& w, const pair_t& d)
        : g(w[0] / 67108864.0), m0(w[2] / 67108864.0), m1(w[3] / 67108864.0), m2(w[4] / 67108864.0),
          a1(d[0] / 1073741824.0), a2(d[1] / 1073741824.0) {}

        double frame(double v0, double e1, double e2) {
            const double v1 = a1 * ic1 + a2 * (v0 - ic2) + e1;
            const double v2 = ic2 + g * v1 + e2;
            ic1             = 2.0 * v1 - ic1;
            ic2             = 2.0 * v2 - ic2;
            return m0 * v0 + m1 * v1 + m2 * v2;
        }

        double states() const {
            return std::fabs(ic1) + std::fabs(ic2);
        }
    };

    /// The frames to run an impulse response for: until each section's poles have fallen by e^-40.
    template <std::size_t N>
    std::size_t l1_frames(const rows_n<N>& rows) {
        double slowest = 0.0;
        for (const row_t& w : rows) {
            const double g  = w[0] / 67108864.0;
            const double k  = w[1] / 67108864.0;
            const double r2 = (1.0 - g * k + g * g) / (1.0 + g * k + g * g);
            slowest         = std::max(slowest, 40.0 / (-0.5 * std::log(r2)));
        }
        return static_cast<std::size_t>(slowest) + 64;
    }

    /// The sum of the magnitudes of the output's response, through sections `from` to the last,
    /// to a unit at `where` of section `from` at frame 0: 0 its input, 1 its v1, 2 its v2.
    template <std::size_t N>
    double l1_from(const rows_n<N>& rows, const pairs_n<N>& d, std::size_t from, int where, std::size_t to,
                   std::size_t frames) {
        std::vector<lin> s;
        for (std::size_t i = from; i <= to; ++i) {
            s.emplace_back(rows[i], d[i]);
        }
        double sum = 0.0;
        for (std::size_t n = 0; n < frames; ++n) {
            double v = n == 0 && where == 0 ? 1.0 : 0.0;
            for (std::size_t i = 0; i < s.size(); ++i) {
                const bool here = n == 0 && i == 0;
                v               = s[i].frame(v, here && where == 1 ? 1.0 : 0.0, here && where == 2 ? 1.0 : 0.0);
            }
            sum += std::fabs(v);
        }
        return sum;
    }

    /// The sums of the magnitudes from the input to each section's states and joint, against
    /// H 6's limits, 45 and 16 full scales of 2^25 bits, a part in 1,024 more: whether make()
    /// at H 6 would accept the words.
    template <std::size_t N>
    bool accepted_at6(const rows_n<N>& rows, const pairs_n<N>& d, std::size_t frames) {
        std::vector<lin>              s;
        std::array<std::array<double, 3>, N> sums{};
        for (std::size_t i = 0; i < N; ++i) {
            s.emplace_back(rows[i], d[i]);
        }
        for (std::size_t n = 0; n < frames; ++n) {
            double v = n == 0 ? 1.0 : 0.0;
            for (std::size_t i = 0; i < N; ++i) {
                v = s[i].frame(v, 0.0, 0.0);
                sums[i][0] += std::fabs(s[i].ic1);
                sums[i][1] += std::fabs(s[i].ic2);
                sums[i][2] += std::fabs(v);
            }
        }
        constexpr double scale = 1.0009765625;
        for (std::size_t i = 0; i < N; ++i) {
            if (sums[i][0] * scale > 45.0 || sums[i][1] * scale > 45.0 || (i + 1 < N && sums[i][2] * scale > 16.0)) {
                return false;
            }
        }
        return true;
    }

    /// The bounds on the output at rest, in the sample's last bit at H (16 - H bits below it):
    /// each rounding's half bit times the sum of the magnitudes of its path to the output, exact
    /// through the cascade, and as each section's own sums times the later sections' input to
    /// output, which a designer can count a section at a time.
    template <int H, std::size_t N>
    std::pair<double, double> rest_bounds(const rows_n<N>& rows, const pairs_n<N>& d, std::size_t frames) {
        constexpr double unit = 1.0 / static_cast<double>(1 << (16 - H));
        double           exact = 0.0;
        for (std::size_t s = 0; s < N; ++s) {
            exact += 0.5 * (l1_from(rows, d, s, 1, N - 1, frames) + l1_from(rows, d, s, 2, N - 1, frames));
            if (s + 1 < N) {
                exact += 0.5 * l1_from(rows, d, s + 1, 0, N - 1, frames);
            }
        }
        std::array<double, N> own_in{}, own_err{};
        for (std::size_t s = 0; s < N; ++s) {
            own_in[s]  = l1_from(rows, d, s, 0, s, frames);
            own_err[s] = 0.5 * (l1_from(rows, d, s, 1, s, frames) + l1_from(rows, d, s, 2, s, frames));
        }
        double product = 0.0;
        for (std::size_t s = 0; s < N; ++s) {
            double later = 1.0;
            for (std::size_t t = s + 1; t < N; ++t) {
                later *= own_in[t];
            }
            product += own_err[s] * later;
            if (s + 1 < N) {
                product += 0.5 * later; // the joint's rounding enters section s + 1, whose sum is in `later`
            }
        }
        return {exact * unit, product * unit};
    }

    /// The largest output at rest after full-scale noise from four seeds, and the largest
    /// distance from the value at rest after the eight steps, in the sample's last bit.
    template <int H, std::size_t N>
    std::pair<long, long> rest_measured(const rows_n<N>& rows, std::size_t tail) {
        long largest = 0;
        for (const std::uint32_t seed : {7u, 11u, 1234567u, 0xdeadbeefu}) {
            rig<H, N, 2> one(rows);
            lcg          gen{seed};
            for (std::size_t n = 0; n < 8192; ++n) {
                for (std::size_t c = 0; c < 2; ++c) {
                    one.step(c, gen.q15());
                }
            }
            for (std::size_t n = 0; n < 2 * tail; ++n) {
                for (std::size_t c = 0; c < 2; ++c) {
                    const std::int16_t y = one.step(c, 0);
                    if (n >= tail) {
                        largest = std::max(largest, std::labs(static_cast<long>(y)));
                    }
                }
            }
        }
        return {largest, steps_off<H, N>(rows, tail)};
    }

    template <std::size_t N>
    void rest_one(const request& k) {
        rows_n<N> w{};
        if (!words_of(k, w)) {
            return;
        }
        const pairs_n<N>  d      = derived_of(w);
        const std::size_t frames = l1_frames<N>(w);
        const bool        ok     = accepted_at6<N>(w, d, frames);
        const auto        b      = rest_bounds<6, N>(w, d, frames);
        const std::size_t tail   = std::max(tail64<N>(k), decay32<N>(w));
        const auto        m      = rest_measured<6, N>(w, tail);
        std::printf("  %-10s %-7g %zu  %-6g %-4g %-3s  %10.3f %10.3f  %6ld %6ld\n", name_of(k.r), k.f, N, N == 1 ? k.q : k.res,
                    k.db, ok ? "yes" : "no", b.first, b.second, m.first, m.second);
    }

    void rest() {
        std::printf("rest: at H 6, the output at rest bounded by each rounding's half bit through its path to the output, "
                    "exact through the cascade and as each section's own sums times the later sections', in the sample's "
                    "last bit; beside it the largest output at rest after noise (four seeds) and the largest step's distance "
                    "from its value at rest\n");
        std::printf("  %-10s %-7s %s  %-6s %-4s %-3s  %10s %10s  %6s %6s\n", "response", "corner", "N", "Q/res", "dB", "ok?",
                    "exact", "product", "rest", "step");
        for (const svf_response r : {svf_response::lowpass, svf_response::highpass, svf_response::bandpass, svf_response::peak}) {
            for (const double f : {1e-4, 1e-3, 0.01, 0.1, 0.4}) {
                for (const double q : {0.5, 0.7071, 5.0, 30.0, 100.0}) {
                    rest_one<1>({r, f, q, 0.0, 0.0});
                }
            }
        }
        for (const svf_response r : {svf_response::lowpass, svf_response::allpass}) {
            for (const double f : {1e-4, 0.01, 0.3}) {
                for (const double z : {0.0, 0.9}) {
                    rest_one<4>({r, f, 0.0, 0.0, z});
                }
            }
        }
        for (const double f : {1e-4, 2e-4, 5e-4, 1e-3, 2e-3, 5e-3, 0.01}) {
            rest_one<1>({svf_response::low_shelf, f, 0.7071, 24.0, 0.0});
            rest_one<1>({svf_response::high_shelf, f, 0.7071, 24.0, 0.0});
            rest_one<1>({svf_response::bell, f, 1.0, 24.0, 0.0});
            rest_one<1>({svf_response::notch, f, 0.7071, 0.0, 0.0});
            rest_one<1>({svf_response::allpass, f, 0.7071, 0.0, 0.0});
        }
    }

} // namespace


int main(int argc, char** argv) {
    const std::string what = argc > 1 ? argv[1] : "all";
    if (what == "vectors") {
        vectors(argc > 2 ? argv[2] : "vectors.json");
        return 0;
    }
    if (what == "steps" || what == "all") {
        steps();
    }
    if (what == "lowest" || what == "all") {
        lowest();
    }
    if (what == "zero" || what == "all") {
        zero();
    }
    if (what == "saturation" || what == "all") {
        saturation();
    }
    if (what == "rest") {
        rest();
    }
    return 0;
}
