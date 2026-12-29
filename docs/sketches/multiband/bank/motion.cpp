// Copyright 2026 Timothy Place

/// @file motion.cpp
/// @brief A band of the ramping bank whose design moves under a tone, by the ramp's length: what its
/// Limits say, measured on the stage where model/q9_bank_motion.py works it in numpy.
///
/// Throwaway (docs/sketches/multiband). At 48 kHz, contraction off. A band is linear, so its two
/// channels are given a tone's cosine and its sine: the two outputs' magnitude is the most any phase of
/// the tone gives at that frame, and the length of their difference from the tone's turn of the frame
/// before is the envelope's jump. What it prints README.md quotes; it returns 0 when every design was
/// made.
///
///   A  seven moves of a band, at three orders and four lengths, over 51 tones: the model's section A,
///      its columns and its rows, in `double`
///   B  the words between two designs louder than either: pairs the model found, ramped slowly
///   C  no input, and a new design before every frame, in `float`: whether anything grows

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdio>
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

    bool g_made = true; ///< cleared where a design is refused

    /// A band as a spec reads it: a centre in Hz, a Q and how they are read.
    struct band {
        double   hertz;
        double   q;
        band_fit fit;
    };

    struct move {
        const char* title;
        band        from;
        band        to;
    };

    double decibels(double x) {
        return 20.0 * std::log10(std::max(x, 1e-300));
    }

    template <typename S, std::size_t Ch, std::size_t Sections>
    using bank_t = sketch::filter_bank<S, Ch, 1, Sections, redesign::ramps>;

    template <typename S, std::size_t Sections>
    typename bank_t<S, 1, Sections>::design_type design_of(const band& b, std::uint32_t length) {
        using design_t = typename bank_t<S, 1, Sections>::design_type;
        sketch::filter_bank_spec<S, 1> spec{};
        spec.bands.centre = {static_cast<S>(b.hertz / k_rate)};
        spec.bands.q      = {static_cast<S>(b.q)};
        spec.fit          = b.fit;
        const auto made   = design_t::from_spec(spec, length);
        g_made            = g_made && made.has_value();
        return made.has_value() ? *made : *design_t::from_spec(sketch::filter_bank_spec<S, 1>{}, length);
    }

    /// A design's response at `hertz`, from its words.
    template <std::size_t Sections>
    cplx response_of(const sketch::filter_bank_design<double, 1, Sections>& design, double hertz) {
        const cplx s(0.0, std::tan(k_pi * hertz / k_rate));
        cplx       h = 1.0;
        for (std::size_t i = 0; i < Sections; ++i) {
            const auto& w = design.section(0, i);
            const cplx  x = s / w.g;
            h *= w.m1 * x / (x * x + w.k * x + 1.0);
        }
        return h;
    }

    /// What a tone saw of a move.
    struct seen {
        double      jump    = 0;
        double      peak    = 0;
        double      louder  = 0;
        std::size_t settled = 0;
    };

    template <std::size_t Sections>
    seen under(const move& m, std::uint32_t length, double hertz, std::size_t before, std::size_t after) {
        const auto                                  from = design_of<double, Sections>(m.from, length);
        const auto                                  to   = design_of<double, Sections>(m.to, length);
        bank_t<double, 2, Sections>                 bank(from);
        typename bank_t<double, 2, Sections>::state st{};
        catenae::no_workspace                       ws{};
        bank.reset(st);
        const double        w  = 2.0 * k_pi * hertz / k_rate;
        const cplx          h0 = response_of(from.filter, hertz);
        const cplx          h1 = response_of(to.filter, hertz);
        std::vector<double> in(2 * std::max(before, after));
        std::vector<double> out(in.size());
        const auto          run = [&](std::size_t frames, double first) {
            for (std::size_t n = 0; n < frames; ++n) {
                const double phase = std::fmod(w * (first + static_cast<double>(n)), 2.0 * k_pi);
                in[2 * n]          = std::cos(phase);
                in[2 * n + 1]      = std::sin(phase);
            }
            static_cast<void>(bank.run(st, ws, catenae::span<const double>(in.data(), 2 * frames),
                                                catenae::span<double>(out.data(), 2 * frames)));
        };
        const auto envelope = [&](std::size_t n) {
            return cplx(out[2 * n], out[2 * n + 1]) / cplx(in[2 * n], in[2 * n + 1]);
        };
        run(before, -static_cast<double>(before));
        cplx last = envelope(before - 1);
        bank.set_design(to);
        run(after, 0.0);
        seen got{};
        got.louder = std::max(std::abs(h0), std::abs(h1));
        for (std::size_t n = 0; n < after; ++n) {
            const cplx now = envelope(n);
            got.jump       = std::max(got.jump, std::abs(now - last));
            got.peak       = std::max(got.peak, std::abs(now));
            if (std::abs(now - h1) > 0.01) {
                got.settled = n + 1;
            }
            last = now;
        }
        return got;
    }

    constexpr std::size_t k_spread = 49;

    /// The model's tones: both centres, then 49 evenly in ratio from an octave and a half under the lower
    /// to as far over the higher, no higher than 0.49 of the rate.
    std::array<double, k_spread + 2> tones_of(const move& m) {
        const double low  = std::min(m.from.hertz, m.to.hertz) / std::pow(2.0, 1.5);
        const double high = std::min(std::max(m.from.hertz, m.to.hertz) * std::pow(2.0, 1.5), 0.49 * k_rate);
        std::array<double, k_spread + 2> out{};
        out[0] = m.from.hertz;
        out[1] = m.to.hertz;
        for (std::size_t i = 0; i < k_spread; ++i) {
            out[i + 2] = low * std::pow(high / low, static_cast<double>(i) / static_cast<double>(k_spread - 1));
        }
        return out;
    }

    template <std::size_t Sections>
    void moved(const std::array<move, 7>& moves) {
        for (const move& m : moves) {
            for (const std::uint32_t length : std::array<std::uint32_t, 4>{0, 64, 480, 4800}) {
                seen   all{};
                double over    = 0;
                double at_peak = 0;
                double at_over = 0;
                for (const double hertz : tones_of(m)) {
                    const seen got = under<Sections>(m, length, hertz, 40000, 24000);
                    all.jump       = std::max(all.jump, got.jump);
                    all.settled    = std::max(all.settled, got.settled);
                    if (got.peak > all.peak) {
                        all.peak = got.peak;
                        at_peak  = hertz;
                    }
                    if (got.louder >= 0.1 && got.peak / got.louder > over) {
                        over    = got.peak / got.louder;
                        at_over = hertz;
                    }
                }
                std::printf("%-18s  %5d  %6d  %6.2f  %+6.2f  %4.0f  %+6.2f  %4.0f  %7d\n", m.title,
                            static_cast<int>(2 * Sections), static_cast<int>(length), decibels(all.jump),
                            decibels(all.peak), at_peak, decibels(over), at_over, static_cast<int>(all.settled));
            }
        }
    }

    // --- B ------------------------------------------------------------------------------------------

    /// A slow ramp between two unlike bands: the most a tone reaches, over 121 tones evenly in ratio from
    /// `lowest` to `highest`, Hz.
    template <std::size_t Sections>
    void between(const move& m, double lowest = 20.0, double highest = 20000.0) {
        std::printf("%-46s %5d ", m.title, static_cast<int>(2 * Sections));
        for (const std::uint32_t length : std::array<std::uint32_t, 4>{0, 480, 4800, 48000}) {
            double peak = 0;
            double at   = 0;
            for (int i = 0; i <= 120; ++i) {
                const double hertz = lowest * std::pow(highest / lowest, static_cast<double>(i) / 120.0);
                const seen   got   = under<Sections>(m, length, hertz, 60000, length + 12000);
                if (got.peak > peak) {
                    peak = got.peak;
                    at   = hertz;
                }
            }
            std::printf("  %+7.2f at %5.0f", decibels(peak), at);
        }
        std::printf("\n");
    }

    // --- C ------------------------------------------------------------------------------------------

    /// A bank of 31 bands under noise and then under nothing, a design of other words set before every
    /// frame and ramped to over `length`: the most any band's first section's `ic1^2 + ic2^2` grows in a
    /// frame of no input, and what is left.
    template <typename S, std::size_t Sections>
    void silent(std::uint32_t length) {
        using stage_t                                   = sketch::filter_bank<S, 1, 31, Sections, redesign::ramps>;
        using filter_t                                  = typename stage_t::filter_type;
        using table_t                                   = sketch::filter_bank_table<S, 31, Sections>;
        constexpr std::size_t                 k_designs = 32;
        static std::array<table_t, k_designs> tables{};
        std::uint32_t                         seed = 7;
        const auto                            part = [&] {
            seed = seed * 1664525u + 1013904223u;
            return static_cast<double>(seed / 256u) / 16777216.0;
        };
        for (table_t& t : tables) {
            sketch::filter_bank_spec<S, 31> spec{};
            spec.fit = band_fit::centre;
            for (std::size_t b = 0; b < 31; ++b) {
                spec.bands.centre[b] = static_cast<S>(20.0 * std::pow(1000.0, part()) / k_rate);
                spec.bands.q[b]      = static_cast<S>(0.35 * std::pow(20.0 / 0.35, part()));
            }
            const auto made = table_t::from_spec(spec);
            g_made          = g_made && made.has_value();
            t               = made.has_value() ? *made : *table_t::from_spec(sketch::filter_bank_spec<S, 31>{});
        }
        const auto filter = [&](std::size_t i) { return filter_t::from_table(tables[i].sections, tables[i].numbers); };
        stage_t    bank(filter(0), length);
        static typename stage_t::state st{};
        catenae::no_workspace          ws{};
        std::array<S, 1>               x{};
        std::array<S, 31>              y{};
        bank.reset(st);
        const auto energy = [&](std::size_t b) {
            const auto&  ic = st.ic[b][0][0];
            const double e1 = static_cast<double>(ic[0]);
            const double e2 = static_cast<double>(ic[1]);
            return e1 * e1 + e2 * e2;
        };
        const auto frame = [&](S input) {
            x[0] = input;
            bank.set_design({filter(static_cast<std::size_t>(part() * static_cast<double>(k_designs))), length});
            static_cast<void>(bank.run(st, ws, x, y));
        };
        for (int n = 0; n < 4000; ++n) {
            frame(static_cast<S>(2.0 * part() - 1.0));
        }
        std::array<double, 31> before{};
        double                 growth = 0;
        double                 most   = 0;
        for (std::size_t b = 0; b < 31; ++b) {
            before[b] = energy(b);
        }
        for (int n = 0; n < 40000; ++n) {
            frame(S{0});
            for (std::size_t b = 0; b < 31; ++b) {
                const double now = energy(b);
                if (before[b] > 1e-30) {
                    growth = std::max(growth, now / before[b] - 1.0);
                }
                before[b] = now;
                most      = std::max(most, std::fabs(static_cast<double>(y[b])));
            }
        }
        double left = 0;
        for (const S v : y) {
            left = std::max(left, std::fabs(static_cast<double>(v)));
        }
        std::printf("%-6s  %5d  %6d  %17.2e  %14.2f  %21.1e\n", sizeof(S) == 4 ? "float" : "double",
                    static_cast<int>(2 * Sections), static_cast<int>(length), growth, most, left);
    }

} // namespace


int main() {
    bank_host::flush_subnormals_on_this_thread();
    const double              third = 1.0 / (std::pow(2.0, 1.0 / 6.0) - std::pow(2.0, -1.0 / 6.0));
    const double              up    = std::pow(2.0, 1.0 / 3.0);
    const auto                by    = [&](double hertz) { return band{hertz, third, band_fit::edges}; };
    const auto                q     = [](double hertz, double of) { return band{hertz, of, band_fit::centre}; };
    const std::array<move, 7> moves = {{{"1 kHz a third up", by(1000.0), by(1000.0 * up)},
                                        {"1 kHz an octave up", by(1000.0), by(2000.0)},
                                        {"1 kHz to 8 kHz", by(1000.0), by(8000.0)},
                                        {"8 kHz to 1 kHz", by(8000.0), by(1000.0)},
                                        {"100 Hz a third up", by(100.0), by(100.0 * up)},
                                        {"Q 20 to 5 at 1 kHz", q(1000.0, 20.0), q(1000.0, 5.0)},
                                        {"Q 5 to 20 at 1 kHz", q(1000.0, 5.0), q(1000.0, 20.0)}}};
    std::printf(
        "A. One band ramped to a new design under a tone (model/q9_bank_motion.py says what each column is).\n\n");
    std::printf("move                order  length    jump    peak    Hz    over    Hz  settled\n");
    std::printf("------------------  -----  ------  ------  ------  ----  ------  ----  -------\n");
    moved<1>(moves);
    moved<2>(moves);
    moved<3>(moves);
    std::printf(
        "\nB. Unlike bands, by their centres: the most any tone of 121 from 20 Hz to 20 kHz comes out at, dB,\n");
    std::printf("   and the tone, by the ramp's frames. Either band at rest passes 0 dB at most.\n\n");
    std::printf("%-46s order  %16s  %16s  %16s  %16s\n", "move", "a step", "480", "4800", "48000");
    between<1>({"256 Hz, Q 0.35 to 11.18", q(256.0, 0.35), q(256.0, 11.18)});
    between<2>({"256 Hz, Q 0.35 to 11.18", q(256.0, 0.35), q(256.0, 11.18)});
    between<3>({"256 Hz, Q 0.35 to 11.18", q(256.0, 0.35), q(256.0, 11.18)});
    between<1>({"30 Hz, Q 0.45 to 13545 Hz, Q 7.51", q(30.0, 0.45), q(13545.0, 7.51)});
    between<2>({"30 Hz, Q 0.45 to 13545 Hz, Q 7.51", q(30.0, 0.45), q(13545.0, 7.51)});
    between<3>({"30 Hz, Q 0.45 to 13545 Hz, Q 7.51", q(30.0, 0.45), q(13545.0, 7.51)});
    between<3>({"30 Hz, Q 7.51 to 13545 Hz, Q 7.51", q(30.0, 7.51), q(13545.0, 7.51)});
    std::printf(
        "\n   Bands of one Q by their edges, 121 tones from 2 kHz to 0.49 of the rate. The first two pairs' upper\n");
    std::printf("   edges are held there, so their dampings differ; the last's are not, one 27 Hz under it.\n\n");
    std::printf("%-46s order  %16s  %16s  %16s  %16s\n", "move", "a step", "480", "4800", "48000");
    const auto   edges = [](double hertz, double of) { return band{hertz, of, band_fit::edges}; };
    const double top   = 0.49 * k_rate;
    between<1>({"Q 0.353, 7986 Hz to 23218 Hz", edges(7986.0, 0.353), edges(23218.0, 0.353)}, 2000.0, top);
    between<2>({"Q 0.353, 7986 Hz to 23218 Hz", edges(7986.0, 0.353), edges(23218.0, 0.353)}, 2000.0, top);
    between<3>({"Q 0.353, 7986 Hz to 23218 Hz", edges(7986.0, 0.353), edges(23218.0, 0.353)}, 2000.0, top);
    between<4>({"Q 0.353, 7986 Hz to 23218 Hz", edges(7986.0, 0.353), edges(23218.0, 0.353)}, 2000.0, top);
    between<4>({"Q 1.417, 17455 Hz to 23193 Hz", edges(17455.0, 1.417), edges(23193.0, 1.417)}, 2000.0, top);
    between<4>({"Q 1.618, 17329 Hz to 15172 Hz", edges(17329.0, 1.618), edges(15172.0, 1.618)}, 2000.0, top);
    std::printf(
        "\nC. 31 bands, 4,000 frames of noise and 40,000 of silence, a new design before every frame, each band's\n");
    std::printf("   centre drawn from 20 Hz to 20 kHz and its Q from 0.35 to 20: the most a band's first section's\n");
    std::printf(
        "   ic1^2 + ic2^2 grows in a frame of silence, the largest output in the silence, and the last frame's.\n\n");
    std::printf("format  order  length  energy, a frame  largest output  output, 40,000 frames\n");
    for (const std::uint32_t length : std::array<std::uint32_t, 3>{0, 5, 480}) {
        silent<float, 1>(length);
        silent<float, 3>(length);
        silent<double, 3>(length);
    }
    return g_made ? 0 : 1;
}
