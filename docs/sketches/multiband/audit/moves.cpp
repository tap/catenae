// Copyright 2026 Timothy Place

/// @file moves.cpp
/// @brief A crossover whose design moves: how loud its sum can be by where its top corner was, under an
/// input within full scale and under a sine, and with its memory cleared or carried over; the click over
/// a tone's phases; a knob; silence after a move; and a design set before a frame ran.
///
/// Throwaway (docs/sketches/multiband/audit).

#include "support.h"

namespace {

    using audit::k_pi;
    using audit::spread;
    using audit::worst_input;


    template <std::size_t Order>
    void two_bands(double before, double after, double rate) {
        std::printf("  LR%zu %6.0f to %5.0f Hz at %5.0f, g %5.1f:", Order, before, after, rate,
                    std::tan(k_pi * before / rate));
        for (const std::uint32_t ramp : {0U, 64U, 480U}) {
            // A corner this near Nyquist is remembered for thousands of frames.
            const std::size_t    settle = before / rate > 0.495 ? 4000 : 1000;
            const audit::loudest most   = worst_input<2, Order>({before}, {after}, rate, ramp, settle);
            std::printf("   %3u: sum %6.1f band %6.1f", ramp, most.sum, most.band);
        }
        std::printf("\n");
    }


    template <std::size_t Bands, std::size_t Order>
    void more_bands(double low, double high, double to_low, double to_high) {
        std::printf("  LR%zu %2zu bands %5.0f..%5.0f to %4.0f..%4.0f Hz:", Order, Bands, low, high, to_low, to_high);
        for (const std::uint32_t ramp : {0U, 64U, 480U}) {
            const audit::loudest most = worst_input<Bands, Order>(spread<Bands - 1>(low, high),
                                                                  spread<Bands - 1>(to_low, to_high), 48000.0, ramp);
            std::printf("   %3u: sum %5.1f band %5.1f", ramp, most.sum, most.band);
        }
        std::printf("\n");
    }


    /// The largest a sine of peak 1 makes the sum of the `float` stage after a step, over 16 phases and
    /// its frequency: 2 % apart to 0.45 of the rate, then 100 even steps to 0.49975 of it.
    template <std::size_t Order>
    void sine(double before, double after, double rate) {
        using stage_type  = sketch::crossover<float, 1, 2, Order, sketch::redesign::steps>;
        const auto first  = stage_type::from_spec(audit::spec_of<float>(std::array<double, 1>{before}, rate)).value();
        const auto second = stage_type::from_spec(audit::spec_of<float>(std::array<double, 1>{after}, rate)).value();
        double     most   = 0.0;
        double     where  = 0.0;
        double     heard  = 0.0;
        constexpr std::size_t settle = 4000;
        std::vector<float>    in(settle + 200);
        std::vector<float>    out(2 * settle);
        catenae::no_workspace none{};
        std::vector<double>   tones;
        for (double hz = 200.0; hz < rate * 0.45; hz *= 1.02) {
            tones.push_back(hz);
        }
        for (int i = 0; i <= 100; ++i) {
            tones.push_back(rate * (0.45 + 0.04975 * i / 100.0));
        }
        for (const double hz : tones) {
            for (int phase = 0; phase < 16; ++phase) {
                for (std::size_t n = 0; n < in.size(); ++n) {
                    in[n] = static_cast<float>(
                        std::sin(2.0 * k_pi * hz / rate * static_cast<double>(n) + phase * k_pi / 16.0));
                }
                typename stage_type::state       state{};
                const catenae::span<const float> all(in);
                first.run(state, none, all.first(settle), out);
                second.run(state, none, all.subspan(settle), out);
                for (std::size_t n = 0; n < 200; ++n) {
                    const double sum = std::fabs(static_cast<double>(out[2 * n]) + static_cast<double>(out[2 * n + 1]));
                    if (sum > most) {
                        most  = sum;
                        where = hz;
                    }
                    if (hz <= 20000.0) {
                        heard = std::max(heard, sum);
                    }
                }
            }
        }
        std::printf("  LR%zu %6.0f to %4.0f Hz at %5.0f: %6.2f at %5.0f Hz; by tones to 20 kHz %6.2f\n", Order, before,
                    after, rate, most, where, heard);
    }


    /// A two-way Linkwitz-Riley of the audit's own, in `double`, whose memory a step keeps, clears or
    /// carries over: a section's two outputs kept where they are and its integrators' states written
    /// again for the new corner, `v + g f` for the slope f each integrates.
    enum class memory { kept, cleared, carried };

    template <std::size_t Order>
    struct model {
        static constexpr std::size_t half     = Order / 2;    // second-order sections a side
        static constexpr std::size_t sections = 2 * half - 1; // the first feeds both sides
        std::array<double, sections> v1{};
        std::array<double, sections> v2{};
        std::array<double, sections> s1{};
        std::array<double, sections> s2{};
        std::array<double, sections> last{};

        static double damping(std::size_t place) {
            constexpr std::size_t pairs = Order / 4;
            return 2.0 * std::cos(k_pi * static_cast<double>(2 * (place % pairs) + 1) / static_cast<double>(4 * pairs));
        }

        double section(std::size_t i, double k, double g, double x, double& high) {
            const double a = 1.0 / (1.0 + g * (g + k));
            v1[i]          = a * (s1[i] + g * (x - s2[i]));
            v2[i]          = s2[i] + g * v1[i];
            s1[i]          = 2.0 * v1[i] - s1[i];
            s2[i]          = 2.0 * v2[i] - s2[i];
            last[i]        = x;
            high           = x - k * v1[i] - v2[i];
            return v2[i];
        }

        double frame(double g, double x) {
            double none = 0.0;
            double high = 0.0;
            double low  = section(0, damping(0), g, x, high);
            for (std::size_t i = 1; i < half; ++i) {
                low = section(i, damping(i), g, low, none);
                static_cast<void>(section(half - 1 + i, damping(i), g, high, high));
            }
            return low + high;
        }

        void step(double g, memory way) {
            for (std::size_t i = 0; i < sections; ++i) {
                if (way == memory::cleared) {
                    s1[i] = 0.0;
                    s2[i] = 0.0;
                }
                else if (way == memory::carried) {
                    const double k = damping(i < half ? i : i - half + 1);
                    s1[i]          = v1[i] + g * (last[i] - k * v1[i] - v2[i]);
                    s2[i]          = v2[i] + g * v1[i];
                }
            }
        }
    };


    template <std::size_t Order>
    double modelled(double before, double after, memory way) {
        constexpr std::size_t settle = 1000;
        constexpr std::size_t kept   = 400;
        const double          g0     = std::tan(k_pi * before / 48000.0);
        const double          g1     = std::tan(k_pi * after / 48000.0);
        std::vector<double>   total(kept, 0.0);
        for (std::size_t m = 0; m < settle + kept; ++m) {
            model<Order> filter;
            for (std::size_t n = std::min(m, settle); n < settle; ++n) {
                static_cast<void>(filter.frame(g0, n == m ? 1.0 : 0.0));
            }
            filter.step(g1, way);
            for (std::size_t n = 0; n < kept; ++n) {
                total[n] += std::fabs(filter.frame(g1, settle + n == m ? 1.0 : 0.0));
            }
        }
        return *std::max_element(total.begin(), total.end());
    }


    template <std::size_t Order>
    void ways(double before, double after) {
        std::printf("  LR%zu %5.0f to %5.0f Hz:   kept %6.1f   cleared %5.2f   carried %5.2f\n", Order, before, after,
                    modelled<Order>(before, after, memory::kept), modelled<Order>(before, after, memory::cleared),
                    modelled<Order>(before, after, memory::carried));
    }


    /// The sum of a two-band LR4 crossover under a sine, its design changed at frame `settle`.
    std::vector<double> moved_sine(double before, double after, double tone, double phase, std::uint32_t ramp,
                                   std::size_t settle, std::size_t frames) {
        using stage_type = sketch::crossover<double, 1, 2, 4, sketch::redesign::ramps>;
        stage_type                 stage(audit::design_of<stage_type>(std::array<double, 1>{before}, 48000.0, ramp));
        typename stage_type::state state{};
        catenae::no_workspace      none{};
        stage.reset(state);
        std::vector<double> in(frames);
        std::vector<double> out(2 * frames);
        for (std::size_t n = 0; n < frames; ++n) {
            in[n] = std::sin(2.0 * k_pi * tone / 48000.0 * static_cast<double>(n) + phase);
        }
        const catenae::span<const double> from(in);
        const catenae::span<double>       to(out);
        stage.run(state, none, from.first(settle), to);
        stage.set_design(audit::design_of<stage_type>(std::array<double, 1>{after}, 48000.0, ramp));
        stage.run(state, none, from.subspan(settle), to.subspan(2 * settle));
        std::vector<double> sum(frames);
        for (std::size_t n = 0; n < frames; ++n) {
            sum[n] = out[2 * n] + out[2 * n + 1];
        }
        return sum;
    }


    void clicks() {
        for (const std::uint32_t ramp : {0U, 64U}) {
            double least = 1.0e9;
            double most  = 0.0;
            double first = 0.0;
            for (int p = 0; p < 48; ++p) {
                const auto sum  = moved_sine(500.0, 2000.0, 1000.0, 2.0 * k_pi * p / 48.0, ramp, 4800, 9600);
                double     jump = 0.0;
                for (std::size_t n = 4799; n < sum.size(); ++n) {
                    jump = std::max(jump, std::fabs(sum[n] - sum[n - 1]));
                }
                least = std::min(least, jump);
                most  = std::max(most, jump);
                first = p == 0 ? jump : first;
            }
            std::printf("  500 to 2000 Hz under 1 kHz, over %2u frames: the largest jump between two frames %.4f at "
                        "phase 0, %.4f to %.4f over 48 phases\n",
                        ramp, first, least, most);
        }
        for (const std::uint32_t ramp : {0U, 480U}) {
            double least = 1.0e9;
            double most  = 0.0;
            double first = 0.0;
            for (int p = 0; p < 48; ++p) {
                const auto sum  = moved_sine(8000.0, 200.0, 1000.0, 2.0 * k_pi * p / 48.0, ramp, 4800, 14400);
                double     peak = 0.0;
                for (std::size_t n = 4800; n < sum.size(); ++n) {
                    peak = std::max(peak, std::fabs(sum[n]));
                }
                least = std::min(least, peak);
                most  = std::max(most, peak);
                first = p == 0 ? peak : first;
            }
            std::printf("  8000 to 200 Hz under 1 kHz, over %3u frames: the largest sum %.2f at phase 0, %.2f to %.2f "
                        "over 48 phases\n",
                        ramp, first, least, most);
        }
    }


    /// A design every `every` frames, the corner from `low` to `high` and back in `seconds` each way.
    template <std::size_t Order>
    void knob(double low, double high, double seconds, std::size_t every, std::uint32_t ramp, double rate) {
        using stage_type = sketch::crossover<double, 1, 2, Order, sketch::redesign::ramps>;
        const std::size_t                             steps = static_cast<std::size_t>(seconds * rate) / every;
        std::vector<typename stage_type::design_type> designs;
        for (std::size_t i = 0; i <= 2 * steps; ++i) {
            const double along = static_cast<double>(i <= steps ? i : 2 * steps - i) / static_cast<double>(steps);
            designs.push_back(
                audit::design_of<stage_type>(std::array<double, 1>{low * std::pow(high / low, along)}, rate, ramp));
        }
        double                most  = 0.0;
        double                where = 0.0;
        std::vector<double>   in(every);
        std::vector<double>   out(2 * every);
        catenae::no_workspace none{};
        for (int t = 0; t < 40; ++t) {
            const double tone = 20.0 * std::pow(0.48 * rate / 20.0, t / 39.0);
            for (int quarter = 0; quarter < 2; ++quarter) {
                stage_type                 stage(designs.front());
                typename stage_type::state state{};
                stage.reset(state);
                std::size_t n = 0;
                for (std::size_t call = 0; call < 4096 / every + designs.size(); ++call) {
                    const bool settled = call >= 4096 / every;
                    if (settled) {
                        stage.set_design(designs[call - 4096 / every]);
                    }
                    for (double& x : in) {
                        x = std::sin(2.0 * k_pi * tone / rate * static_cast<double>(n) + quarter * k_pi / 2.0);
                        ++n;
                    }
                    stage.run(state, none, in, out);
                    for (std::size_t f = 0; settled && f < every; ++f) {
                        const double sum = std::fabs(out[2 * f] + out[2 * f + 1]);
                        if (sum > most) {
                            most  = sum;
                            where = tone;
                        }
                    }
                }
            }
        }
        std::printf("  LR%zu %4.0f to %5.0f Hz and back in %.1f s each way, a design every %3zu frames, ramp %3u, at "
                    "%5.0f: %.2f (%5.0f Hz)\n",
                    Order, low, high, seconds, every, ramp, rate, most, where);
    }


    /// The largest sum after an input within full scale stops at the frame the design moves.
    void silent(double before, double after, std::uint32_t ramp) {
        using stage_type             = sketch::crossover<double, 1, 2, 4, sketch::redesign::ramps>;
        constexpr std::size_t settle = 600;
        constexpr std::size_t kept   = 1500;
        const auto            first  = audit::design_of<stage_type>(std::array<double, 1>{before}, 48000.0, ramp);
        const auto            second = audit::design_of<stage_type>(std::array<double, 1>{after}, 48000.0, ramp);
        std::vector<double>   total(kept, 0.0);
        std::vector<double>   in(settle + kept);
        std::vector<double>   out(2 * kept);
        catenae::no_workspace none{};
        for (std::size_t m = 0; m < settle; ++m) {
            std::fill(in.begin(), in.end(), 0.0);
            in[m] = 1.0;
            stage_type                 stage(first);
            typename stage_type::state state{};
            stage.reset(state);
            const catenae::span<const double> from(in);
            stage.run(state, none, from.first(settle), out);
            stage.set_design(second);
            stage.run(state, none, from.subspan(settle), out);
            for (std::size_t n = 0; n < kept; ++n) {
                total[n] += std::fabs(out[2 * n] + out[2 * n + 1]);
            }
        }
        std::printf("  LR4 %5.0f to %4.0f Hz over %2u frames, silent from the move: the sum reaches %.2f\n", before,
                    after, ramp, *std::max_element(total.begin(), total.end()));
    }


    /// A random corner every frame and no input: the first section's energy, and what is left at the end.
    void random_designs() {
        using stage_type              = sketch::crossover<double, 1, 2, 4, sketch::redesign::ramps>;
        double                largest = 0.0;
        double                left    = 0.0;
        std::uint32_t         seed    = 1;
        catenae::no_workspace none{};
        const auto            draw = [&seed] {
            seed = seed * 1664525U + 1013904223U;
            return static_cast<double>(seed) / 4294967296.0;
        };
        for (int run = 0; run < 20; ++run) {
            const auto corner = [&draw] { return std::array<double, 1>{24.0 * std::pow(23000.0 / 24.0, draw())}; };
            stage_type stage(audit::design_of<stage_type>(corner(), 48000.0, 0));
            typename stage_type::state state{};
            stage.reset(state);
            std::array<double, 2> out{};
            for (int n = 0; n < 300; ++n) {
                const double x = draw() < 0.5 ? -1.0 : 1.0;
                stage.run(state, none, catenae::span<const double>(&x, 1), out);
            }
            const double quiet  = 0.0;
            const auto   energy = [&state] {
                const auto& first = state.ic[0];
                return first[0] * first[0] + first[1] * first[1];
            };
            double before = energy();
            for (int n = 0; n < 20000; ++n) {
                stage.set_design(audit::design_of<stage_type>(corner(), 48000.0, 0));
                stage.run(state, none, catenae::span<const double>(&quiet, 1), out);
                const double now = energy();
                if (before > 1.0e-200) {
                    largest = std::max(largest, now / before);
                }
                before = now;
            }
            left = std::max({left, std::fabs(out[0]), std::fabs(out[1])});
        }
        std::printf(
            "  LR4, a random corner every frame and no input, 20 runs of 20000 frames: the first section's energy "
            "is at most %.12f of the frame before's; the bands end at %.1e\n",
            largest, left);
    }


    void set_before_a_frame() {
        using stage_type                  = sketch::crossover<double, 1, 2, 4, sketch::redesign::ramps>;
        const auto                 first  = audit::design_of<stage_type>(std::array<double, 1>{200.0}, 48000.0, 480);
        const auto                 second = audit::design_of<stage_type>(std::array<double, 1>{8000.0}, 48000.0, 480);
        stage_type                 set(first);
        const stage_type           made(second);
        typename stage_type::state a{};
        typename stage_type::state b{};
        catenae::no_workspace      none{};
        set.reset(a);
        set.set_design(second);
        made.reset(b);
        std::array<double, 2> x{};
        std::array<double, 2> y{};
        double                apart = 0.0;
        std::uint32_t         left  = 0;
        for (int n = 0; n < 600; ++n) {
            const double in = n == 0 ? 1.0 : 0.0;
            set.run(a, none, catenae::span<const double>(&in, 1), x);
            made.run(b, none, catenae::span<const double>(&in, 1), y);
            left  = n == 0 ? a.remaining : left;
            apart = std::max({apart, std::fabs(x[0] - y[0]), std::fabs(x[1] - y[1])});
        }
        std::printf(
            "  reset at 200 Hz, then 8000 Hz set before a frame ran, ramp 480: %u frames of ramp left after one "
            "frame; under an impulse the bands stand up to %.3f from a stage reset at 8000 Hz\n",
            left, apart);
    }

} // namespace


int main() {
    audit::flush_to_zero();
    std::printf("A. Two bands, one change of design over 0, 64 and 480 frames: the largest the sum and a band of the\n"
                "   float stage come to under an input of at most 1, each by its own input; g is the old corner's\n");
    for (const double before : {5000.0, 10000.0, 15000.0, 20000.0, 22000.0, 23000.0, 23520.0}) {
        two_bands<4>(before, 1000.0, 48000.0);
    }
    for (const double before : {5000.0, 10000.0, 15000.0, 20000.0, 22000.0, 23000.0, 23520.0}) {
        two_bands<8>(before, 1000.0, 48000.0);
    }
    two_bands<8>(15000.0, 100.0, 48000.0);
    two_bands<8>(23520.0, 100.0, 48000.0);
    two_bands<4>(1000.0, 23520.0, 48000.0);
    two_bands<8>(1000.0, 23520.0, 48000.0);
    two_bands<4>(20000.0, 1000.0, 44100.0);
    two_bands<8>(20000.0, 1000.0, 44100.0);
    two_bands<4>(22000.0, 1000.0, 44100.0);
    two_bands<8>(22000.0, 1000.0, 44100.0);

    std::printf("\nB. The same with more bands, their corners evenly in the logarithm, at 48 kHz\n");
    more_bands<10, 8>(2000.0, 20000.0, 30.0, 300.0);
    more_bands<11, 8>(2000.0, 20000.0, 30.0, 300.0);
    more_bands<12, 8>(2000.0, 20000.0, 30.0, 300.0);
    more_bands<10, 8>(2000.0, 23000.0, 30.0, 300.0);
    more_bands<10, 8>(2000.0, 23520.0, 100.0, 1000.0);
    more_bands<4, 8>(23000.0, 23500.0, 5.0, 50.0);

    std::printf("\nC. A sine of peak 1, any phase, and a step: the largest sum of the float stage\n");
    sine<4>(15000.0, 1000.0, 48000.0);
    sine<8>(15000.0, 100.0, 48000.0);
    sine<4>(20000.0, 1000.0, 48000.0);
    sine<8>(20000.0, 1000.0, 48000.0);
    sine<4>(20000.0, 1000.0, 44100.0);
    sine<8>(20000.0, 1000.0, 44100.0);
    sine<4>(22000.0, 1000.0, 44100.0);
    sine<8>(22000.0, 1000.0, 44100.0);

    std::printf("\nD. A step by what is done with the memory, in a model of the audit's own: the largest sum under an\n"
                "   input of at most 1, the memory kept as the library's filters keep it, cleared, or carried over\n");
    for (const double before : {15000.0, 20000.0, 23000.0, 23520.0}) {
        ways<4>(before, 1000.0);
        ways<8>(before, 1000.0);
    }
    ways<8>(23520.0, 100.0);
    ways<4>(1000.0, 20000.0);
    ways<8>(1000.0, 23520.0);
    ways<4>(500.0, 2000.0);

    std::printf("\nE. The click over a tone's phases, two bands of LR4\n");
    clicks();

    std::printf("\nF. A knob turned under a tone of 1, two bands: the largest sum over 40 tones and two phases\n");
    knob<4>(200.0, 4000.0, 1.0, 64, 0, 48000.0);
    knob<8>(200.0, 4000.0, 1.0, 64, 0, 48000.0);
    knob<4>(1000.0, 20000.0, 1.0, 512, 0, 48000.0);
    knob<8>(1000.0, 20000.0, 1.0, 512, 0, 48000.0);
    knob<4>(1000.0, 20000.0, 1.0, 512, 0, 44100.0);
    knob<8>(1000.0, 20000.0, 1.0, 512, 0, 44100.0);
    knob<4>(1000.0, 20000.0, 0.2, 512, 0, 48000.0);
    knob<8>(1000.0, 20000.0, 0.2, 512, 0, 48000.0);
    knob<4>(1000.0, 20000.0, 0.2, 64, 0, 48000.0);
    knob<8>(1000.0, 20000.0, 0.2, 64, 0, 48000.0);
    knob<8>(1000.0, 20000.0, 1.0, 512, 512, 44100.0);
    knob<8>(1000.0, 20000.0, 0.2, 512, 512, 48000.0);

    std::printf("\nG. Silence after a move, and while a crossover moves every frame\n");
    silent(23000.0, 1000.0, 0);
    silent(23000.0, 1000.0, 64);
    random_designs();

    std::printf("\nH. A design set after reset() and before a frame ran\n");
    set_before_a_frame();
    return 0;
}
