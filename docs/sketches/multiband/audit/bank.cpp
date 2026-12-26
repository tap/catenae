// Copyright 2026 Timothy Place

/// @file bank.cpp
/// @brief A filter bank whose design ramps between bands of unlike dampings, the same moves taken
/// through designs between, a design stepped from near Nyquist, one section's own growth, the makers'
/// edges and lists, and the band meter's float level and its band's energy in silence.
///
/// Throwaway (docs/sketches/multiband/audit).

#include <memory>
#include <utility>

#include "sketch/band_meter.h"
#include "sketch/bands.h"
#include "sketch/filter_bank.h"
#include "support.h"

namespace {

    using audit::k_pi;
    using sketch::band_fit;

    struct band {
        double hz;
        double q;
    };

    double decibels(double ratio) {
        return 20.0 * std::log10(ratio);
    }


    template <typename S>
    sketch::filter_bank_spec<S, 1> spec_of(band at, band_fit fit) {
        sketch::filter_bank_spec<S, 1> spec{};
        spec.fit          = fit;
        spec.bands.centre = {static_cast<S>(at.hz / 48000.0)};
        spec.bands.q      = {static_cast<S>(at.q)};
        return spec;
    }


    /// The largest any of 64 tones of peak 1 comes to in one band that goes from `from` to `to` in
    /// `legs` designs, even in the logarithm of centre and Q, each reached over `ramp` frames.
    template <std::size_t Sections>
    double moved(band from, band to, band_fit fit, std::uint32_t ramp, int legs, double& where) {
        constexpr std::size_t tones    = 64;
        using stage_type               = sketch::filter_bank<float, tones, 1, Sections, sketch::redesign::ramps>;
        constexpr std::size_t     call = 32;
        std::array<double, tones> step{};
        std::array<double, tones> peak{};
        for (std::size_t t = 0; t < tones; ++t) {
            step[t] = 2.0 * k_pi * 30.0 * std::pow(22000.0 / 30.0, static_cast<double>(t) / 63.0) / 48000.0;
        }
        const auto design = [&](int leg) {
            const double part = static_cast<double>(leg) / static_cast<double>(legs);
            const band   at{from.hz * std::pow(to.hz / from.hz, part), from.q * std::pow(to.q / from.q, part)};
            return stage_type::design_type::from_spec(spec_of<float>(at, fit), ramp).value();
        };
        auto stage = std::make_unique<stage_type>(design(0));
        auto state = std::make_unique<typename stage_type::state>();
        stage->reset(*state);
        catenae::no_workspace none{};
        std::vector<float>    in(call * tones);
        std::vector<float>    out(call * tones);
        const std::size_t     settle = 19200 / call;
        const std::size_t     each   = (ramp + call - 1) / call;
        const std::size_t     calls  = settle + each * static_cast<std::size_t>(legs) + 9600 / call;
        std::size_t           n      = 0;
        for (std::size_t c = 0; c < calls; ++c) {
            if (c >= settle && (c - settle) % each == 0 && (c - settle) / each < static_cast<std::size_t>(legs)) {
                stage->set_design(design(static_cast<int>((c - settle) / each) + 1));
            }
            for (std::size_t f = 0; f < call; ++f, ++n) {
                for (std::size_t t = 0; t < tones; ++t) {
                    in[f * tones + t] = static_cast<float>(std::sin(step[t] * static_cast<double>(n)));
                }
            }
            stage->run(*state, none, in, out);
            for (std::size_t i = 0; c >= settle && i < out.size(); ++i) {
                peak[i % tones] = std::max(peak[i % tones], static_cast<double>(std::fabs(out[i])));
            }
        }
        const auto most = std::max_element(peak.begin(), peak.end());
        where           = step[static_cast<std::size_t>(most - peak.begin())] * 48000.0 / (2.0 * k_pi);
        return *most;
    }


    template <std::size_t Sections>
    void unlike(band from, band to, band_fit fit) {
        std::printf("  %zu sections by %-6s %8.1f Hz Q %-6.4g to %8.1f Hz Q %-6.4g", Sections,
                    fit == band_fit::edges ? "edges" : "centre", from.hz, from.q, to.hz, to.q);
        for (const std::uint32_t ramp : {480U, 48000U}) {
            double       where = 0.0;
            const double most  = moved<Sections>(from, to, fit, ramp, 1, where);
            std::printf("   %5u: %+6.2f dB at %5.0f Hz", ramp, decibels(most), where);
        }
        std::printf("\n");
    }


    template <std::size_t Sections>
    void between(band from, band to, band_fit fit) {
        std::printf("  %zu sections by %-6s %6.1f Hz Q %-5.3g to %7.1f Hz Q %-5.3g:", Sections,
                    fit == band_fit::edges ? "edges" : "centre", from.hz, from.q, to.hz, to.q);
        for (const int legs : {1, 4, 8, 16, 32}) {
            double       where = 0.0;
            const double most  = moved<Sections>(from, to, fit, 480, legs, where);
            std::printf("  %2d: %+6.2f", legs, decibels(most));
        }
        std::printf(" dB\n");
    }


    /// The largest a tone of peak 1 makes one band after one change of design, over 11 tones and 16
    /// phases.
    template <std::size_t Sections>
    void near_nyquist(band from, band to, band_fit fit) {
        using stage_type = sketch::filter_bank<float, 16, 1, Sections, sketch::redesign::ramps>;
        std::printf("  %zu sections by %-6s %5.0f Hz Q %-6.4g to %4.0f Hz:", Sections,
                    fit == band_fit::edges ? "edges" : "centre", from.hz, from.q, to.hz);
        std::vector<double> tones;
        for (double hz = 1000.0; hz < 23990.0; hz += hz < 21000.0 ? 1000.0 : 100.0) {
            tones.push_back(hz);
        }
        for (const std::uint32_t ramp : {0U, 64U, 480U}) {
            double most  = 0.0;
            double where = 0.0;
            for (const double tone : tones) {
                auto                       stage = stage_type::from_spec(spec_of<float>(from, fit), ramp).value();
                typename stage_type::state state{};
                stage.reset(state);
                catenae::no_workspace none{};
                std::vector<float>    in(24000 * 16);
                std::vector<float>    out(24000 * 16);
                for (std::size_t i = 0; i < in.size(); ++i) {
                    in[i] = static_cast<float>(std::sin(2.0 * k_pi * tone / 48000.0 * static_cast<double>(i / 16)
                                                        + static_cast<double>(i % 16) * k_pi / 16.0));
                }
                const catenae::span<const float> all(in);
                stage.run(state, none, all.first(std::size_t{12000} * 16), out);
                stage.set_design(stage_type::design_type::from_spec(spec_of<float>(to, fit), ramp).value());
                stage.run(state, none, all.subspan(std::size_t{12000} * 16), out);
                for (std::size_t i = 0; i < std::size_t{12000} * 16; ++i) {
                    const double v = std::fabs(static_cast<double>(out[i]));
                    if (v > most) {
                        most  = v;
                        where = tone;
                    }
                }
            }
            std::printf("   %3u: %6.2f at %5.0f Hz", ramp, most, where);
        }
        std::printf("\n");
    }


    /// How far one section's band passes the louder of its two designs at rest, at one tone.
    void against_rest(band from, band to, std::uint32_t ramp) {
        constexpr std::size_t ways   = 256;
        using stage_type             = sketch::filter_bank<double, ways, 1, 1, sketch::redesign::ramps>;
        constexpr std::size_t settle = 24000;
        constexpr std::size_t after  = 48000;
        const auto first  = stage_type::design_type::from_spec(spec_of<double>(from, band_fit::centre), ramp).value();
        const auto second = stage_type::design_type::from_spec(spec_of<double>(to, band_fit::centre), ramp).value();
        stage_type stage(first);
        auto       state = std::make_unique<typename stage_type::state>();
        stage.reset(*state);
        catenae::no_workspace    none{};
        std::vector<double>      in(480 * ways);
        std::vector<double>      out(480 * ways);
        std::array<double, ways> before{};
        std::array<double, ways> moving{};
        std::array<double, ways> rested{};
        const auto tone = [](std::size_t w) { return 700.0 * std::pow(2.0, static_cast<double>(w / 4) / 63.0); };
        for (std::size_t n = 0; n < settle + after; n += 480) {
            for (std::size_t i = 0; i < in.size(); ++i) {
                const std::size_t w = i % ways;
                in[i]               = std::sin(2.0 * k_pi * tone(w) / 48000.0 * static_cast<double>(n + i / ways)
                                               + static_cast<double>(w % 4) * k_pi / 4.0);
            }
            if (n == settle) {
                stage.set_design(second);
            }
            stage.run(*state, none, in, out);
            for (std::size_t i = 0; i < out.size(); ++i) {
                const std::size_t w = i % ways;
                if (n >= settle) {
                    moving[w] = std::max(moving[w], std::fabs(out[i]));
                }
                if (n >= settle / 2 && n < settle) {
                    before[w] = std::max(before[w], std::fabs(out[i]));
                }
                if (n >= settle + after / 2) {
                    rested[w] = std::max(rested[w], std::fabs(out[i]));
                }
            }
        }
        double most  = 0.0;
        double where = 0.0;
        for (std::size_t w = 0; w < ways; ++w) {
            const double louder = std::max(before[w], rested[w]);
            if (moving[w] / louder > most) {
                most  = moving[w] / louder;
                where = tone(w);
            }
        }
        std::printf(
            "  1 section at %.0f Hz, Q %.0f to %.0f over %4u frames: %+.2f dB over the louder design at rest, at %.0f "
            "Hz\n",
            from.hz, from.q, to.q, ramp, decibels(most), where);
    }


    void makers() {
        const auto uneven = sketch::explicit_bands(std::array<double, 4>{100.0, 200.0, 1000.0, 4000.0}).value();
        const auto edges  = sketch::band_edges(uneven);
        for (std::size_t i = 0; i < 4; ++i) {
            const double half = 0.5 / uneven.q[i];
            const double root = std::sqrt(1.0 + half * half);
            std::printf(
                "  a list of 100, 200, 1000 and 4000 Hz: band_edges() of %4.0f Hz are %6.1f and %6.1f, its band's "
                "own %6.1f and %6.1f\n",
                uneven.centre[i], edges[i], edges[i + 1], uneven.centre[i] * (root - half),
                uneven.centre[i] * (root + half));
        }
        sketch::filter_bank_spec<float, 3> spec{};
        spec.bands.centre = {0.45F, 0.45F, 0.2F};
        spec.bands.q      = {20.0F, 20.0F, 20.0F};
        std::printf("  centres 0.45, 0.45 and 0.2, written as an aggregate: %s\n",
                    sketch::filter_bank_design<float, 3, 1>::from_spec(spec) ? "made" : "refused");
        const auto close  = sketch::spaced_bands<64>(1000.0F, 1000.002F);
        int        order  = 0;
        int        broken = 0;
        for (std::size_t i = 0; close && i < 64; ++i) {
            order += i > 0 && !(close->centre[i] > close->centre[i - 1]) ? 1 : 0;
            broken += std::isfinite(close->q[i]) ? 0 : 1;
        }
        std::printf(
            "  64 bands spaced from 1000 to 1000.002 Hz in float: %s, %d neighbours that do not ascend, %d Qs not "
            "finite\n",
            close ? "made" : "refused", order, broken);
        const auto wide = sketch::spaced_bands<3>(1.0e-30F, 1.0e30F);
        std::printf("  3 bands spaced from 1e-30 to 1e30 in float: %s, the middle centre %s\n",
                    wide ? "made" : "refused", wide && std::isfinite(wide->centre[1]) ? "finite" : "not finite");
        using meter    = sketch::band_meter_design<float, 2, 1>;
        const auto own = meter::from_spec(sketch::band_meter_spec<float, 2>{}).value();
        std::printf(
            "  the meter's coefficient at a time constant of one frame, its shortest: %.6f; from_table() takes %.2f\n",
            static_cast<double>(meter::coefficient_of(1.0F).value()),
            static_cast<double>(meter::from_table(own.bank(), 1.0F).coefficient()));
    }


    /// Whether the spec that is written `{}` is made, at one count of bands.
    template <typename S, std::size_t Sections, std::size_t Bands>
    void default_spec() {
        static sketch::filter_bank_table<S, Bands, Sections> table{};
        sketch::filter_bank_numbers                          numbers{};
        const auto outcome = sketch::filter_bank_table<S, Bands, Sections>::designed(
            sketch::filter_bank_spec<S, Bands>{}, table.sections.data(), numbers);
        std::printf(" %zu %s", Bands, outcome.made ? "made" : "refused");
    }


    /// A one-band meter of a tone whose period is `cycle` frames, in S, after ten time constants.
    template <typename S>
    double level(double time_constant, std::size_t cycle, double amplitude, double phase) {
        using meter = sketch::band_meter<S, 1, 1, 1>;
        sketch::band_meter_spec<S, 1> spec{};
        spec.bank.bands.centre     = {static_cast<S>(1.0 / static_cast<double>(cycle))};
        spec.bank.bands.q          = {static_cast<S>(4.3334)};
        spec.time_constant_frames  = static_cast<S>(time_constant);
        const auto            made = meter::from_spec(spec).value();
        typename meter::state state{};
        std::vector<S>        in(480);
        for (std::size_t n = 0; n < in.size(); ++n) {
            in[n] = static_cast<S>(
                amplitude * std::sin(2.0 * k_pi * static_cast<double>(n) / static_cast<double>(cycle) + phase));
        }
        for (int call = 0; call < static_cast<int>(time_constant / 48.0); ++call) {
            made.analyze(state, in);
        }
        return static_cast<double>(made.result(state)[0]);
    }


    void dead_band(double time_constant) {
        double most = 0.0;
        double loud = 0.0;
        double turn = 0.0;
        for (const double amplitude : {0.70, 0.735}) {
            for (const double phase : {0.0, k_pi / 4.0}) {
                const double off = 10.0
                                   * std::log10(level<float>(time_constant, 4, amplitude, phase)
                                                / level<double>(time_constant, 4, amplitude, phase));
                if (std::fabs(off) > std::fabs(most)) {
                    most = off;
                    loud = amplitude;
                    turn = phase;
                }
            }
        }
        std::printf(
            "  a time constant of %7.0f frames, a tone at a quarter of the rate: float reads %+.4f dB from double "
            "(peak %.3f, phase %.2f)\n",
            time_constant, most, loud, turn);
    }


    /// The most a band's energy grows by in a frame of silence, its first section's and all three's.
    void energy() {
        using stage_type = sketch::filter_bank<double, 1, 1, 3, sketch::redesign::steps>;
        const auto stage = stage_type::from_spec(spec_of<double>({1000.0, 4.33}, band_fit::centre)).value();
        typename stage_type::state state{};
        catenae::no_workspace      none{};
        double                     in     = 1.0;
        double                     out    = 0.0;
        const auto                 stored = [&state](std::size_t sections) {
            double sum = 0.0;
            for (std::size_t s = 0; s < sections; ++s) {
                sum += state.ic[0][0][s][0] * state.ic[0][0][s][0] + state.ic[0][0][s][1] * state.ic[0][0][s][1];
            }
            return sum;
        };
        stage.run(state, none, catenae::span<const double>(&in, 1), catenae::span<double>(&out, 1));
        in            = 0.0;
        double first  = stored(1);
        double all    = stored(3);
        double grew   = -1.0;
        double growth = -1.0;
        for (int n = 0; n < 5000; ++n) {
            stage.run(state, none, catenae::span<const double>(&in, 1), catenae::span<double>(&out, 1));
            grew   = std::max(grew, stored(1) / first - 1.0);
            growth = std::max(growth, stored(3) / all - 1.0);
            first  = stored(1);
            all    = stored(3);
        }
        std::printf(
            "  three sections at 1 kHz, Q 4.33, one design, after an impulse: a frame changes the first section's "
            "energy by at most %+.2e of itself, the band's by %+.2e\n",
            grew, growth);
    }

} // namespace


int main() {
    audit::flush_to_zero();
    std::printf(
        "A. One band ramped between two dampings, 64 tones of peak 1 from 30 Hz to 22 kHz, the float stage: the\n"
        "   largest that comes out, by the ramp's frames. Neither end passes 0 dB at rest.\n");
    unlike<2>({232.73, 0.0626}, {12636.31, 5.24}, band_fit::centre);
    unlike<3>({391.82, 0.0627}, {12326.99, 8.64}, band_fit::centre);
    unlike<4>({157.0, 0.07}, {12837.6, 3.1}, band_fit::centre);
    unlike<4>({730.73, 0.36}, {15139.15, 19.02}, band_fit::centre);
    unlike<2>({3230.2, 0.10}, {20617.74, 16.59}, band_fit::edges);
    unlike<3>({106.02, 0.0702}, {19784.33, 43.4}, band_fit::edges);
    unlike<2>({2862.676, 0.109}, {23323.787, 0.109}, band_fit::edges);
    unlike<4>({20746.415, 0.103}, {2412.04, 0.103}, band_fit::edges);
    unlike<3>({1000.0, 1.4193}, {8000.0, 4.3334}, band_fit::edges);
    unlike<4>({125.0, 1.4193}, {8000.0, 4.3334}, band_fit::edges);

    std::printf(
        "\nB. The same moves taken through designs between, even in the logarithm of centre and Q, each reached\n"
        "   over 480 frames, by how many\n");
    between<4>({157.0, 0.07}, {12837.6, 3.1}, band_fit::centre);
    between<3>({391.82, 0.0627}, {12326.99, 8.64}, band_fit::centre);
    between<4>({730.73, 0.36}, {15139.15, 19.02}, band_fit::centre);
    between<2>({3230.2, 0.10}, {20617.74, 16.59}, band_fit::edges);
    between<4>({125.0, 1.4193}, {8000.0, 4.3334}, band_fit::edges);

    std::printf("\nC. One change of design from near Nyquist, the largest a tone of peak 1 makes the band\n");
    near_nyquist<1>({20000.0, 1.4193}, {1000.0, 1.4193}, band_fit::edges);
    near_nyquist<3>({20000.0, 1.4193}, {1000.0, 1.4193}, band_fit::edges);
    near_nyquist<3>({22900.0, 4.3334}, {1000.0, 4.3334}, band_fit::edges);
    near_nyquist<1>({23900.0, 4.3334}, {1000.0, 4.3334}, band_fit::centre);
    near_nyquist<1>({23900.0, 1.4}, {1000.0, 1.4}, band_fit::centre);

    std::printf("\nD. One section by centre, over 64 tones from 700 to 1400 Hz and four phases\n");
    against_rest({1000.0, 20.0}, {1000.0, 5.0}, 64);
    against_rest({1000.0, 20.0}, {1000.0, 5.0}, 480);
    against_rest({1000.0, 20.0}, {1000.0, 5.0}, 4800);

    std::printf("\nE. The makers and the meter's table\n");
    makers();
    std::printf("  filter_bank_spec{} in float, one section, bands:");
    default_spec<float, 1, 40>();
    default_spec<float, 1, 500>();
    default_spec<float, 1, 600>();
    std::printf("\n  the same at four sections:");
    default_spec<float, 4, 40>();
    default_spec<float, 4, 200>();
    default_spec<float, 4, 300>();
    std::printf("\n");

    std::printf("\nF. The meter's level in float, and a band's energy in silence\n");
    dead_band(48000.0);
    dead_band(524288.0);
    dead_band(1048576.0);
    energy();
    return 0;
}
