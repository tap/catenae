// Copyright 2026 Timothy Place

/// @file loud.cpp
/// @brief How loud a crossover is after its design moves, over the whole range of corners it takes, by
/// where its top corner was: under any input within full scale and under a tone; the click; a knob; and
/// silence.
///
/// Throwaway (docs/sketches/multiband). A section's memory is left by its old corner and grows with that
/// corner's `g`, so a step, which reads it at the new corner, is the louder the higher the old one was.
///
/// **Under any input.** A stage at one design, then moved, is linear, so each output at frame n after the
/// move is a sum over every input before it, and the largest an input within +1 and -1 makes it is the
/// sum of the magnitudes of the weights. The weights are worked in the `double` stage in two parts: what
/// an impulse a frames before the move leaves in the memory, once for every a, times what each value of
/// memory gives every output after the move, once for each; and what an impulse at each frame after the
/// move gives. The memory is followed until what is left of it is 1e-10 of its largest, and the frames
/// looked at after the move are the ramp's and `k_after` more; section G does both again longer. Then the
/// signs of the largest row's weights are played through the `float` stage, and what comes out is what is
/// printed (H follows its memory to 1e-8, and I climbs on less and works its best to 1e-9): a value the stage was seen
/// to reach, the largest over the moves the line names and not a bound over others. What a stage at rest can reach is
/// worked beside it, since after any move it comes to that.
///
/// **Under a tone.** The stage's two channels are given a tone's cosine and its sine, and the magnitude of
/// the two outputs is the most any phase gives at that frame. The tones are 240 to Nyquist, evenly in the
/// logarithm from 20 Hz to 0.45 of the rate and evenly above, and 60 more about the largest of them.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <random>
#include <string>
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

    constexpr double      k_pi    = 3.14159265358979323846;
    constexpr double      k_top   = 0.49;
    constexpr std::size_t k_after = 400;
    constexpr double      k_left  = 1.0e-10;


    template <std::size_t Bands>
    using hertz = std::array<double, Bands - 1>;


    /// The moving stage of W channels in S, whose ramp of 0 frames is the static form's step.
    template <typename S, std::size_t W, std::size_t Bands, std::size_t Order>
    using stage_of = crossover<S, W, Bands, Order, redesign::ramps>;


    template <std::size_t Bands>
    hertz<Bands> spread(double low, double high) {
        hertz<Bands> hz{};
        for (std::size_t i = 0; i + 1 < Bands; ++i) {
            hz[i] =
                Bands == 2 ? low : low * std::pow(high / low, static_cast<double>(i) / static_cast<double>(Bands - 2));
        }
        return hz;
    }


    /// A design of corners in hertz; the program stops where one is refused.
    template <typename X, std::size_t Edges>
    typename X::design_type design_of(const std::array<double, Edges>& hz, double rate, std::uint32_t ramp) {
        using value = typename X::input_port::value_type;
        crossover_spec<value, Edges + 1> spec{};
        for (std::size_t i = 0; i < Edges; ++i) {
            spec.frequency[i] = static_cast<value>(hz[i] / rate);
        }
        const auto made = X::design_type::from_spec(spec, ramp);
        if (!made) {
            std::printf("a design was refused\n");
            std::exit(1);
        }
        return *made;
    }


    /// The largest the sum and a band come to, and where.
    struct loudest {
        double      sum    = 0.0; ///< played through the `float` stage
        double      band   = 0.0; ///< the same, one band
        double      worked = 0.0; ///< the sum by the weights, in `double`
        double      silent = 0.0; ///< the sum where the input stops at the move, by the weights
        std::size_t at     = 0;   ///< the sum's frame after the move
        std::size_t memory = 0;   ///< how many frames before the move were followed
    };


    /// How much of a move `any_input()` works. A search asks for the sum alone, and reads its memory every frame
    /// for the first `k_dense` and then a frame in one, two, three and so on, each weighed as so many: what is
    /// left of a memory by then moves slowly, and `oldest` frames of it at the most. It works one frame of output in
    /// `k_apart` after the move. What a search ends on is worked whole.
    enum class extent { whole, sum_alone };
    constexpr std::size_t k_dense = 512;
    constexpr std::size_t k_apart = 4;
    constexpr std::size_t k_whole = 2000000; // past the end of every memory


    /// The largest under any input within full scale, one move of a design.
    template <std::size_t Bands, std::size_t Order>
    loudest any_input(const hertz<Bands>& before, const hertz<Bands>& after, double rate, std::uint32_t ramp,
                      std::size_t more = k_after, double left = k_left, extent what = extent::whole,
                      std::size_t oldest = k_whole) {
        constexpr std::size_t W     = 8;
        constexpr std::size_t heads = Bands + 1;
        using one                   = stage_of<double, 1, Bands, Order>;
        using many                  = stage_of<double, W, Bands, Order>;
        constexpr std::size_t D     = sizeof(typename one::state{}.ic[0]) / sizeof(double);
        const std::size_t     kept  = ramp + more;
        const std::size_t     first = what == extent::whole ? 0 : Bands; // the heads worked, the sum the last
        catenae::no_workspace none{};
        loudest               found{};

        // What an impulse leaves in the memory, by its age.
        std::vector<double> memory;
        {
            const one           stage(design_of<one>(before, rate, ramp));
            typename one::state st{};
            stage.reset(st);
            std::array<double, Bands> out{};
            double                    most = 0.0;
            double                    x    = 1.0;
            for (std::size_t age = 0; age < oldest; ++age) {
                stage.run(st, none, catenae::span<const double>(&x, 1), out);
                x           = 0.0;
                double size = 0.0;
                for (const double v : st.ic[0]) {
                    memory.push_back(v);
                    size = std::max(size, std::fabs(v));
                }
                most = std::max(most, size);
                if (size < left * most) {
                    break;
                }
            }
        }
        const std::size_t ages = memory.size() / D;
        found.memory           = ages;

        // The ages read, how many frames each stands for, and the memory at them by its value and then by age.
        std::vector<std::size_t> read;
        std::vector<double>      stands;
        for (std::size_t a = 0; a < ages;) {
            const std::size_t by = what == extent::whole || a < k_dense ? 1 : 1 + a / 64;
            read.push_back(a);
            stands.push_back(static_cast<double>(by));
            a += by;
        }
        std::vector<double> by_value(D * read.size());
        for (std::size_t d = 0; d < D; ++d) {
            for (std::size_t i = 0; i < read.size(); ++i) {
                by_value[d * read.size() + i] = memory[read[i] * D + d];
            }
        }

        // What each value of memory gives each output after the move, and an impulse at each frame after it.
        many                 stage(design_of<many>(before, rate, ramp));
        typename many::state fresh{};
        stage.reset(fresh);
        stage.set_design(design_of<many>(after, rate, ramp));
        std::vector<double> in(kept * W);
        std::vector<double> out(kept * W * Bands);
        std::vector<double> of_memory(kept * heads * D);
        std::vector<double> of_input(kept * heads * kept, 0.0);
        const auto          head = [&](std::size_t at, std::size_t h, std::size_t w) {
            if (h < Bands) {
                return out[(at * Bands + h) * W + w];
            }
            double sum = 0.0;
            for (std::size_t b = 0; b < Bands; ++b) {
                sum += out[(at * Bands + b) * W + w];
            }
            return sum;
        };
        for (std::size_t d = 0; d < D; d += W) {
            typename many::state st = fresh;
            for (std::size_t w = 0; w < W && d + w < D; ++w) {
                st.ic[w][d + w] = 1.0;
            }
            std::fill(in.begin(), in.end(), 0.0);
            stage.run(st, none, in, out);
            for (std::size_t at = 0; at < kept; ++at) {
                for (std::size_t h = first; h < heads; ++h) {
                    for (std::size_t w = 0; w < W && d + w < D; ++w) {
                        of_memory[(at * heads + h) * D + d + w] = head(at, h, w);
                    }
                }
            }
        }
        // `fresh` goes on in silence to the frame each impulse is at.
        std::fill(in.begin(), in.end(), 0.0);
        for (std::size_t m = 0; m < kept; m += W) {
            typename many::state        st = fresh;
            const std::size_t           to = std::min(m + W, kept);
            const catenae::span<double> from(in);
            const catenae::span<double> made(out);
            for (std::size_t w = 0; m + w < to; ++w) {
                in[(m + w) * W + w] = 1.0;
            }
            stage.run(st, none, from.subspan(m * W), made.subspan(m * W * Bands));
            for (std::size_t at = m; at < kept; ++at) {
                for (std::size_t h = first; h < heads; ++h) {
                    for (std::size_t w = 0; w < W && m + w < kept; ++w) {
                        of_input[(at * heads + h) * kept + m + w] = head(at, h, w);
                    }
                }
            }
            std::fill(in.begin(), in.end(), 0.0);
            stage.run(fresh, none, from.first((to - m) * W), made.first((to - m) * W * Bands));
        }

        // The largest row of the sum and of a band.
        double      best[2]  = {0.0, 0.0};
        std::size_t where[2] = {0, 0};
        for (std::size_t row = 0; row < kept * heads; ++row) {
            if (row % heads < first || (what != extent::whole && row / heads % k_apart != k_apart - 1)) {
                continue;
            }
            const double* const r     = &of_memory[row * D];
            double              total = 0.0;
            for (std::size_t i = 0; i < read.size(); i += 64) {
                const std::size_t      n = std::min<std::size_t>(64, read.size() - i);
                std::array<double, 64> v{};
                for (std::size_t d = 0; d < D; ++d) {
                    const double* const held = &by_value[d * read.size() + i];
                    for (std::size_t j = 0; j < n; ++j) {
                        v[j] += r[d] * held[j];
                    }
                }
                for (std::size_t j = 0; j < n; ++j) {
                    total += std::fabs(v[j]) * stands[i + j];
                }
            }
            const bool is_sum = row % heads == Bands;
            if (is_sum) {
                found.silent = std::max(found.silent, total);
            }
            for (std::size_t m = 0; m <= row / heads; ++m) {
                total += std::fabs(of_input[row * kept + m]);
            }
            if (total > best[is_sum ? 0 : 1]) {
                best[is_sum ? 0 : 1]  = total;
                where[is_sum ? 0 : 1] = row;
            }
        }
        found.worked = best[0];
        found.at     = where[0] / heads;
        if (what != extent::whole) {
            return found;
        }

        // Its input, played through the `float` stage.
        using played = stage_of<float, 1, Bands, Order>;
        for (std::size_t which = 0; which < 2; ++which) {
            const std::size_t  row = where[which];
            const std::size_t  end = row / heads;
            std::vector<float> signs(ages + end + 1);
            for (std::size_t a = 0; a < ages; ++a) {
                double v = 0.0;
                for (std::size_t d = 0; d < D; ++d) {
                    v += of_memory[row * D + d] * memory[a * D + d];
                }
                signs[ages - 1 - a] = v < 0.0 ? -1.0F : 1.0F;
            }
            for (std::size_t m = 0; m <= end; ++m) {
                signs[ages + m] = of_input[row * kept + m] < 0.0 ? -1.0F : 1.0F;
            }
            std::vector<float>     bands(signs.size() * Bands);
            played                 player(design_of<played>(before, rate, ramp));
            typename played::state st{};
            player.reset(st);
            const catenae::span<const float> all(signs);
            player.run(st, none, all.first(ages), bands);
            player.set_design(design_of<played>(after, rate, ramp));
            player.run(st, none, all.subspan(ages), bands);
            double sum = 0.0;
            for (std::size_t b = 0; b < Bands; ++b) {
                sum += static_cast<double>(bands[end * Bands + b]);
            }
            (which == 0 ? found.sum : found.band) =
                std::fabs(which == 0 ? sum : static_cast<double>(bands[end * Bands + row % heads]));
        }
        return found;
    }


    /// What a stage that does not move comes to under any input: the sum, and its loudest band.
    template <std::size_t Bands, std::size_t Order>
    std::array<double, 2> at_rest(const hertz<Bands>& hz, double rate) {
        using one = stage_of<double, 1, Bands, Order>;
        const one           stage(design_of<one>(hz, rate, 0));
        typename one::state st{};
        stage.reset(st);
        catenae::no_workspace     none{};
        std::array<double, Bands> out{};
        std::array<double, Bands> total{};
        double                    sum  = 0.0;
        double                    x    = 1.0;
        double                    most = 0.0;
        for (std::size_t n = 0; n < 4000000; ++n) {
            stage.run(st, none, catenae::span<const double>(&x, 1), out);
            x           = 0.0;
            double now  = 0.0;
            double size = 0.0;
            for (std::size_t b = 0; b < Bands; ++b) {
                now += out[b];
                total[b] += std::fabs(out[b]);
            }
            for (const double v : st.ic[0]) {
                size = std::max(size, std::fabs(v));
            }
            sum += std::fabs(now);
            most = std::max(most, size);
            if (size < 1.0e-9 * most) {
                break;
            }
        }
        return {sum, *std::max_element(total.begin(), total.end())};
    }


    /// The most any phase of a tone gives, one move of a design.
    struct heard {
        double most  = 0.0; ///< the sum's largest
        double tone  = 0.0; ///< its tone, hertz
        double to_20 = 0.0; ///< the largest by a tone of 20 kHz or lower
        double jump  = 0.0; ///< the largest step between two frames of the sum, over the tones asked for
    };


    /// The frames of the sum under one tone, from the move's frame less one, as a complex number a frame.
    template <std::size_t Order>
    void under_a_tone(double before, double after, double rate, std::uint32_t ramp, double tone, std::size_t kept,
                      std::vector<std::array<double, 2>>& sum) {
        using pair_of = stage_of<double, 2, 2, Order>;
        // The old corner's memory of the tone's start: past 40 of its own time constants, and 2,000 frames.
        const double        g      = std::tan(k_pi * before / rate);
        const std::size_t   settle = 2000 + static_cast<std::size_t>(60.0 * (g + 1.0 / g));
        std::vector<double> in((settle + kept) * 2);
        std::vector<double> out((settle + kept) * 4);
        for (std::size_t n = 0; n < settle + kept; ++n) {
            const double w = 2.0 * k_pi * tone / rate * static_cast<double>(n);
            in[2 * n]      = std::cos(w);
            in[2 * n + 1]  = std::sin(w);
        }
        pair_of                 stage(design_of<pair_of>(std::array<double, 1>{before}, rate, ramp));
        typename pair_of::state st{};
        catenae::no_workspace   none{};
        stage.reset(st);
        const catenae::span<const double> from(in);
        const catenae::span<double>       to(out);
        stage.run(st, none, from.first(2 * settle), to);
        stage.set_design(design_of<pair_of>(std::array<double, 1>{after}, rate, ramp));
        stage.run(st, none, from.subspan(2 * settle), to.subspan(4 * settle));
        sum.resize(kept + 1);
        for (std::size_t n = 0; n <= kept; ++n) {
            const double* const f = &out[4 * (settle - 1 + n)];
            sum[n]                = {f[0] + f[2], f[1] + f[3]};
        }
    }


    std::vector<double> tones_to_nyquist(double rate) {
        std::vector<double> tones;
        for (int i = 0; i < 160; ++i) {
            tones.push_back(20.0 * std::pow(0.45 * rate / 20.0, i / 160.0));
        }
        for (int i = 0; i < 80; ++i) {
            tones.push_back(rate * (0.45 + 0.05 * i / 80.0));
        }
        return tones;
    }


    template <std::size_t Order>
    heard by_tones(double before, double after, double rate, std::uint32_t ramp) {
        heard                              found{};
        std::vector<std::array<double, 2>> sum;
        const auto                         play = [&](double tone) {
            under_a_tone<Order>(before, after, rate, ramp, tone, ramp + k_after, sum);
            double here = 0.0;
            for (const auto& v : sum) {
                here = std::max(here, std::hypot(v[0], v[1]));
            }
            if (here > found.most) {
                found.most = here;
                found.tone = tone;
            }
            if (tone <= 20000.0) {
                found.to_20 = std::max(found.to_20, here);
            }
        };
        const std::vector<double> tones = tones_to_nyquist(rate);
        for (const double tone : tones) {
            play(tone);
        }
        const auto   at    = std::find(tones.begin(), tones.end(), found.tone);
        const double below = at == tones.begin() ? *at : *(at - 1);
        const double above = at + 1 == tones.end() ? rate / 2.0 : *(at + 1);
        for (int i = 1; i < 60; ++i) {
            play(below + (above - below) * i / 60.0);
        }
        return found;
    }


    // --- A. Two bands, by the old corner ------------------------------------------------------------

    constexpr std::array<std::uint32_t, 4> k_ramps = {0, 64, 480, 4800};

    /// The goals a move is tried to, in hertz, and at each the loudest of them.
    constexpr std::array<double, 10> k_goals = {10.0,   30.0,   100.0,  300.0,  700.0,
                                                1000.0, 1500.0, 3000.0, 8000.0, 16000.0};

    template <std::size_t Order>
    void by_old_corner(double before, double rate) {
        std::printf("   LR%zu %6.0f %6.0f  %5.1f", Order, rate, before, std::tan(k_pi * before / rate));
        for (const std::uint32_t ramp : {0U, 64U, 480U}) {
            loudest most{};
            double  to = 0.0;
            for (const double after : k_goals) {
                if (after >= before) {
                    continue;
                }
                const loudest got = any_input<2, Order>({before}, {after}, rate, ramp);
                if (got.sum > most.sum) {
                    most.sum = got.sum;
                    to       = after;
                }
                most.band = std::max(most.band, got.band);
            }
            std::printf("  | %6.2f %6.2f %6.0f", most.sum, most.band, to);
        }
        std::printf("\n");
        std::fflush(stdout);
    }

    void section_a() {
        std::printf(
            "A. Two bands, one move of the corner down, under any input within full scale: the largest the sum\n"
            "   and a band of the float stage come to, over goals of 10, 30, 100, 300, 700, 1000, 1500, 3000,\n"
            "   8000 and 16000 Hz under the old corner, and the goal the sum's was at. g is the old corner's.\n\n");
        const auto lr4 = at_rest<2, 4>({1000.0}, 48000.0);
        const auto lr8 = at_rest<2, 8>({1000.0}, 48000.0);
        std::printf("   at rest at 1000 Hz, 48 kHz: LR4 the sum %.2f, a band %.2f; LR8 %.2f and %.2f\n\n", lr4[0],
                    lr4[1], lr8[0], lr8[1]);
        std::printf("                              a step: sum, band, to |  64 frames            |  480 frames\n");
        std::printf("         rate    from      g\n");
        for (const double rate : {44100.0, 48000.0, 96000.0}) {
            for (const double before : {1000.0, 5000.0, 10000.0, 15000.0, 18000.0, 20000.0, 21000.0, 22000.0, 23000.0,
                                        30000.0, 40000.0, 45000.0}) {
                if (before < k_top * rate) {
                    by_old_corner<4>(before, rate);
                }
            }
            by_old_corner<4>(k_top * rate, rate);
        }
        for (const double rate : {44100.0, 48000.0, 96000.0}) {
            for (const double before : {1000.0, 5000.0, 10000.0, 15000.0, 18000.0, 20000.0, 21000.0, 22000.0, 23000.0,
                                        30000.0, 40000.0, 45000.0}) {
                if (before < k_top * rate) {
                    by_old_corner<8>(before, rate);
                }
            }
            by_old_corner<8>(k_top * rate, rate);
        }
        std::printf("\n");
    }


    // --- B. Upward, and every order -----------------------------------------------------------------

    template <std::size_t Order>
    void one_order(double before, double after) {
        std::printf("   order %2zu %6.0f to %5.0f Hz", Order, before, after);
        for (const std::uint32_t ramp : {0U, 64U, 480U}) {
            const loudest got = any_input<2, Order>({before}, {after}, 48000.0, ramp);
            std::printf("  | %6.2f %6.2f", got.sum, got.band);
        }
        const auto rest = at_rest<2, Order>({after}, 48000.0);
        std::printf("  | %6.2f %6.2f\n", rest[0], rest[1]);
        std::fflush(stdout);
    }

    template <std::size_t... I>
    void every_order(double before, double after, std::index_sequence<I...>) {
        (one_order<I + 1>(before, after), ...);
    }

    void section_b() {
        std::printf(
            "B. The same of two bands at every order, from the highest corner and from 20 kHz to 1 kHz, and upward\n"
            "   from 1 kHz to the highest, at 48 kHz: the sum and a band, by a step, 64 and 480 frames, and at\n"
            "   rest at the new design\n\n");
        every_order(23520.0, 1000.0, std::make_index_sequence<16>{});
        every_order(20000.0, 1000.0, std::make_index_sequence<16>{});
        one_order<4>(1000.0, 23520.0);
        one_order<8>(1000.0, 23520.0);
        one_order<4>(1000.0, 20000.0);
        one_order<8>(1000.0, 20000.0);
        one_order<4>(100.0, 23520.0);
        one_order<8>(100.0, 23520.0);
        std::printf("\n");
    }


    // --- C. More bands -------------------------------------------------------------------------------

    template <std::size_t Bands, std::size_t Order>
    void many_bands(double top, double rate) {
        // Where the old corners end below the top one, as a fraction of it, and where the new ones are.
        constexpr std::array<double, 6>                k_lows = {0.05, 0.1, 0.25, 0.5, 0.8, 0.98};
        constexpr std::array<std::array<double, 2>, 6> k_to   = {
            {{5.0, 50.0}, {30.0, 300.0}, {100.0, 1000.0}, {300.0, 3000.0}, {40.0, 80.0}, {600.0, 1200.0}}};
        // 5 Hz is under the lowest corner a `float` crossover takes at 96 kHz.
        auto goals = k_to;
        for (auto& to : goals) {
            to[0] = std::max(to[0], 1.0e-4 * rate);
        }
        std::printf("   %2zu bands LR%zu, %6.0f, top %5.0f", Bands, Order, rate, top);
        for (const std::uint32_t ramp : {0U, 64U, 480U}) {
            loudest               most{};
            std::array<double, 3> where{};
            for (const double low : k_lows) {
                for (const auto& to : goals) {
                    // A step's largest is in its first frames; the ramps' follow them.
                    const loudest got =
                        any_input<Bands, Order>(spread<Bands>(low * top, top), spread<Bands>(to[0], to[1]), rate, ramp,
                                                ramp == 0 ? 120 : 200, 1.0e-7);
                    if (got.sum > most.sum) {
                        most.sum = got.sum;
                        where    = {low * top, to[0], to[1]};
                    }
                    most.band = std::max(most.band, got.band);
                }
            }
            std::printf(" | %7.1f %7.1f (%5.0f to %3.0f..%4.0f)", most.sum, most.band, where[0], where[1], where[2]);
        }
        std::array<double, 2> rest{};
        for (const auto& to : goals) {
            const auto here = at_rest<Bands, Order>(spread<Bands>(to[0], to[1]), rate);
            rest            = {std::max(rest[0], here[0]), std::max(rest[1], here[1])};
        }
        std::printf(" | %5.1f %5.1f\n", rest[0], rest[1]);
        std::fflush(stdout);
    }

    template <std::size_t Order>
    void section_c_of() {
        for (const double top : {10000.0, 20000.0, 23520.0}) {
            many_bands<3, Order>(top, 48000.0);
            many_bands<4, Order>(top, 48000.0);
            many_bands<6, Order>(top, 48000.0);
            many_bands<10, Order>(top, 48000.0);
        }
        for (const double top : {20000.0, 21609.0}) {
            many_bands<4, Order>(top, 44100.0);
            many_bands<10, Order>(top, 44100.0);
        }
        for (const double top : {20000.0, 47040.0}) {
            many_bands<4, Order>(top, 96000.0);
            many_bands<10, Order>(top, 96000.0);
        }
    }

    void section_c() {
        std::printf(
            "C. More bands, their corners evenly in the logarithm up to the top one named: the largest sum\n"
            "   and band under any input over 36 moves, and not the largest of any corners, which I climbs to;\n"
            "   the moves are from the lowest corner at 0.05, 0.1, 0.25, 0.5, 0.8 and 0.98 of the top to 5..50,\n"
            "   30..300, 100..1000, 300..3000, 40..80 and 600..1200 Hz; by a step, 64 and 480 frames, with the old\n"
            "   lowest corner and the new range the sum's was at; and at rest, the most of the new designs. At 96 kHz\n"
            "   the first new range is from 9.6 Hz, the least a `float` crossover takes.\n\n");
        section_c_of<4>();
        section_c_of<8>();
        std::printf("\n");
    }


    // --- D. Tones ------------------------------------------------------------------------------------

    template <std::size_t Order>
    void tones_of(double before, double rate) {
        std::printf("   LR%zu %6.0f %6.0f", Order, rate, before);
        for (const std::uint32_t ramp : {0U, 64U, 480U}) {
            heard  most{};
            double to = 0.0;
            for (const double after : {100.0, 300.0, 1000.0, 3000.0}) {
                const heard got = by_tones<Order>(before, after, rate, ramp);
                if (got.most > most.most) {
                    most.most = got.most;
                    most.tone = got.tone;
                    to        = after;
                }
                most.to_20 = std::max(most.to_20, got.to_20);
            }
            std::printf(" | %6.2f at %5.0f Hz (to %4.0f) %6.2f", most.most, most.tone, to, most.to_20);
        }
        std::printf("\n");
        std::fflush(stdout);
    }

    void section_d() {
        std::printf(
            "D. Two bands under a tone of peak 1, every phase and tones to Nyquist, moved to 100, 300, 1000 and 3000\n"
            "   Hz: the sum's largest, its tone and its goal, and the largest by a tone of 20 kHz or lower; by a\n"
            "   step, 64 and 480 frames (the double stage)\n\n");
        for (const double rate : {44100.0, 48000.0, 96000.0}) {
            for (const double before : {8000.0, 15000.0, 20000.0, k_top * rate}) {
                tones_of<4>(before, rate);
                tones_of<8>(before, rate);
            }
        }
        std::printf("\n");
    }


    // --- E. The click --------------------------------------------------------------------------------

    template <std::size_t Order>
    void click(double before, double after, double tone) {
        for (const std::uint32_t ramp : k_ramps) {
            std::vector<std::array<double, 2>> sum;
            under_a_tone<Order>(before, after, 48000.0, ramp, tone, ramp + 9600, sum);
            double jump  = 0.0;
            double peak  = 0.0;
            double least = 1.0e9;
            double low   = 1.0e9;
            for (std::size_t n = 1; n < sum.size(); ++n) {
                jump = std::max(jump, std::hypot(sum[n][0] - sum[n - 1][0], sum[n][1] - sum[n - 1][1]));
                peak = std::max(peak, std::hypot(sum[n][0], sum[n][1]));
            }
            for (int p = 0; p < 96; ++p) {
                const double c  = std::cos(k_pi * p / 96.0);
                const double s  = std::sin(k_pi * p / 96.0);
                double       j  = 0.0;
                double       pk = 0.0;
                for (std::size_t n = 1; n < sum.size(); ++n) {
                    const double now = c * sum[n][0] + s * sum[n][1];
                    j                = std::max(j, std::fabs(now - c * sum[n - 1][0] - s * sum[n - 1][1]));
                    pk               = std::max(pk, std::fabs(now));
                }
                least = std::min(least, j);
                low   = std::min(low, pk);
            }
            std::printf(
                "   LR%zu %5.0f to %4.0f Hz under %4.0f Hz, %4u frames: the jump %.4f to %.4f by the phase, the "
                "largest sum %.2f to %.2f\n",
                Order, before, after, tone, ramp, least, jump, low, peak);
        }
        std::printf("      a tone of peak 1 steps by %.4f a frame at rest\n", 2.0 * std::sin(k_pi * tone / 48000.0));
    }

    void section_e() {
        std::printf(
            "E. The click: the largest step between two frames of the sum of two bands under a tone of peak 1, from\n"
            "   the phase it is least at to the one it is largest at, and the largest the sum is\n\n");
        click<4>(500.0, 2000.0, 1000.0);
        click<4>(40.0, 8000.0, 50.0);
        click<4>(8000.0, 200.0, 1000.0);
        click<8>(8000.0, 200.0, 1000.0);
        std::printf("\n");
    }


    // --- F. A knob -----------------------------------------------------------------------------------

    /// A design every `every` frames, the corner from `low` to `high` and back, `seconds` each way.
    template <std::size_t Order>
    void knob(double low, double high, double seconds, std::size_t every, std::uint32_t ramp, double rate) {
        using pair_of                                    = stage_of<double, 2, 2, Order>;
        const std::size_t                          steps = static_cast<std::size_t>(seconds * rate) / every;
        std::vector<typename pair_of::design_type> designs;
        for (std::size_t i = 0; i <= 2 * steps; ++i) {
            const double along = static_cast<double>(i <= steps ? i : 2 * steps - i) / static_cast<double>(steps);
            designs.push_back(design_of<pair_of>(std::array<double, 1>{low * std::pow(high / low, along)}, rate, ramp));
        }
        double                most  = 0.0;
        double                where = 0.0;
        double                to_20 = 0.0;
        std::vector<double>   in(2 * every);
        std::vector<double>   out(4 * every);
        catenae::no_workspace none{};
        const std::size_t     settle = 8192 / every;
        for (int t = 0; t < 120; ++t) {
            const double tone =
                t < 90 ? 20.0 * std::pow(0.45 * rate / 20.0, t / 90.0) : rate * (0.45 + 0.05 * (t - 90) / 30.0);
            pair_of                 stage(designs.front());
            typename pair_of::state st{};
            stage.reset(st);
            std::size_t n = 0;
            for (std::size_t call = 0; call < settle + designs.size() + settle; ++call) {
                if (call >= settle && call < settle + designs.size()) {
                    stage.set_design(designs[call - settle]);
                }
                for (std::size_t f = 0; f < every; ++f, ++n) {
                    const double w = 2.0 * k_pi * tone / rate * static_cast<double>(n);
                    in[2 * f]      = std::cos(w);
                    in[2 * f + 1]  = std::sin(w);
                }
                stage.run(st, none, in, out);
                for (std::size_t f = 0; call >= settle && f < every; ++f) {
                    const double sum = std::hypot(out[4 * f] + out[4 * f + 2], out[4 * f + 1] + out[4 * f + 3]);
                    if (sum > most) {
                        most  = sum;
                        where = tone;
                    }
                    if (tone <= 20000.0) {
                        to_20 = std::max(to_20, sum);
                    }
                }
            }
        }
        std::printf(
            "   LR%zu at %5.0f, %4.0f to %5.0f Hz in %.1f s, every %4zu frames, ramp %4u: %5.2f at %5.0f Hz, by "
            "tones to 20 kHz %5.2f\n",
            Order, rate, low, high, seconds, every, ramp, most, where, to_20);
        std::fflush(stdout);
    }

    void section_f() {
        std::printf(
            "F. A knob turned up and back under a tone of peak 1, every phase, 120 tones to Nyquist, two bands: the\n"
            "   largest sum, by how often a design is set and over how many frames each is reached\n\n");
        for (const double rate : {48000.0, 44100.0}) {
            for (const std::uint32_t ramp : {0U, 64U}) {
                knob<4>(200.0, 4000.0, 1.0, 64, ramp, rate);
                knob<8>(200.0, 4000.0, 1.0, 64, ramp, rate);
                knob<4>(1000.0, 20000.0, 1.0, 64, ramp, rate);
                knob<8>(1000.0, 20000.0, 1.0, 64, ramp, rate);
                knob<4>(1000.0, 20000.0, 0.2, 64, ramp, rate);
                knob<8>(1000.0, 20000.0, 0.2, 64, ramp, rate);
            }
            for (const std::uint32_t ramp : {0U, 64U, 512U}) {
                knob<4>(200.0, 4000.0, 1.0, 512, ramp, rate);
                knob<8>(200.0, 4000.0, 1.0, 512, ramp, rate);
                knob<4>(1000.0, 20000.0, 1.0, 512, ramp, rate);
                knob<8>(1000.0, 20000.0, 1.0, 512, ramp, rate);
                knob<4>(1000.0, 20000.0, 0.2, 512, ramp, rate);
                knob<8>(1000.0, 20000.0, 0.2, 512, ramp, rate);
                knob<4>(1000.0, k_top * rate, 1.0, 512, ramp, rate);
                knob<8>(1000.0, k_top * rate, 1.0, 512, ramp, rate);
            }
        }
        std::printf("\n");
    }


    // --- G. Convergence, and silence -----------------------------------------------------------------

    template <std::size_t Order>
    void again(double before, double after, double rate, std::uint32_t ramp) {
        const loudest got  = any_input<2, Order>({before}, {after}, rate, ramp);
        const loudest more = any_input<2, Order>({before}, {after}, rate, ramp, 4 * k_after, k_left * 1.0e-3);
        std::printf(
            "   order %2zu %5.0f to %4.0f Hz at %5.0f over %3u: worked %.6f at frame %4zu from %5zu frames of memory, and "
            "%.6f at frame %4zu from %5zu; silent from the move %.2f\n",
            Order, before, after, rate, ramp, got.worked, got.at, got.memory, more.worked, more.at, more.memory,
            got.silent);
    }

    void section_g() {
        std::printf(
            "G. Rows of A, and moves like H's largest, worked again with four times the frames after the ramp and\n"
            "   the memory followed to 1e-13 of its largest, in double; and what the sum comes to where the input\n"
            "   stops at the move\n\n");
        for (const std::uint32_t ramp : {0U, 64U, 480U}) {
            again<4>(23520.0, 1000.0, 48000.0, ramp);
            again<8>(23520.0, 1000.0, 48000.0, ramp);
            again<4>(20000.0, 1000.0, 48000.0, ramp);
            again<8>(20000.0, 1000.0, 48000.0, ramp);
            again<8>(k_top * 44100.0, 300.0, 44100.0, ramp);
            again<8>(10000.0, 1000.0, 48000.0, ramp);
        }
        again<8>(k_top * 32000.0, 100.0, 32000.0, 64);
        for (const double to : {4.42, 20.0, 1000.0}) {
            again<10>(20000.0, to, 44100.0, 64);
            again<15>(20000.0, to, 44100.0, 64);
            again<7>(k_top * 44100.0, to, 44100.0, 480);
            again<15>(k_top * 44100.0, to, 44100.0, 480);
        }
        std::printf("\n");
    }


    // --- H. The two lengths, by the corner's fraction of the rate --------------------------------------

    /// One old corner moved over every goal: the largest sum, and the largest there is over what the louder
    /// of the two filters gives at rest, where it is met and its goal.
    struct class_of {
        double loud    = 0.0;
        double loud_to = 0.0;
        double loud_of = 0.0; ///< the louder rest at the loudest
        double over    = 0.0;
        double over_to = 0.0;
        double over_of = 0.0; ///< the old corner of the largest ratio
        double from    = 0.0; ///< the old corner of the loudest
    };

    /// Goals over the whole range a `float` crossover takes, evenly in the logarithm, and then finer about
    /// the loudest and about the largest ratio.
    template <std::size_t Order>
    void over_the_goals(double before, std::uint32_t ramp, class_of& most) {
        constexpr double rate  = 48000.0;
        constexpr double k_low = 1.0001e-4;
        const double     old   = at_rest<2, Order>({before * rate}, rate)[0];
        const auto       at    = [&](double to) {
            if (std::fabs(to / before - 1.0) < 1.0e-4) {
                return;
            }
            const double got = any_input<2, Order>({before * rate}, {to * rate}, rate, ramp, k_after, 1.0e-8).sum;
            const double rest = std::max(old, at_rest<2, Order>({to * rate}, rate)[0]);
            if (got > most.loud) {
                most.loud    = got;
                most.loud_to = to;
                most.loud_of = rest;
                most.from    = before;
            }
            if (got / rest > most.over) {
                most.over    = got / rest;
                most.over_to = to;
                most.over_of = before;
            }
        };
        const double step = std::pow(k_top / k_low, 1.0 / 24.0);
        for (int i = 0; i <= 24; ++i) {
            at(std::min(k_low * std::pow(step, i), k_top));
        }
        const double about = !(most.over_of < before) && !(most.over_of > before) ? most.over_to : 0.0;
        for (int i = -4; about > 0.0 && i <= 4; ++i) {
            if (i != 0) {
                at(std::min(std::max(about * std::pow(step, i / 5.0), k_low), k_top));
            }
        }
    }

    template <std::size_t Order>
    void lengths_of() {
        const auto by = [](std::initializer_list<double> corners, std::uint32_t ramp) {
            class_of most{};
            for (const double before : corners) {
                over_the_goals<Order>(before, ramp, most);
            }
            std::printf(" | %6.2f (%5.2f) %.4f to %.5f, %4.2f %.4f to %.5f", most.loud, most.loud_of, most.from,
                        most.loud_to, most.over, most.over_of, most.over_to);
        };
        std::printf("   %2zu", Order);
        by({0.25, 0.35, 0.4, 20000.0 / 48000.0}, 64);
        by({0.43, 0.44, 20000.0 / 44100.0}, 64);
        by({0.46, 0.475, 0.485, k_top}, 64);
        by({0.46, 0.475, 0.485, k_top}, 480);
        std::printf("\n");
        std::fflush(stdout);
    }

    template <std::size_t... I>
    void lengths_of_every(std::index_sequence<I...>) {
        (lengths_of<I + 1>(), ...);
    }

    void section_h() {
        std::printf(
            "H. The two lengths, two bands, at every order, by the old corner as a fraction of the rate, which is\n"
            "   all that a rate changes: a corner to 0.4167, 20 kHz at 48 kHz, one to 0.4535, 20 kHz at 44.1, and\n"
            "   one to 0.49. Under any input, over goals from 0.0001 of the rate to 0.49, up and down, 25 evenly in\n"
            "   the logarithm and 8 more about the largest ratio: the largest sum and in brackets the louder of its\n"
            "   two filters at rest, from where to where; then the largest ratio of the two, from where to where\n\n"
            "   order  64 frames, a corner to 0.4167               | 64 frames, one from 0.43 to 0.4535"
            "           | 64 frames, one above it                       | 480 frames, one above it\n");
        lengths_of_every(std::make_index_sequence<16>{});
        std::printf("\n   The same at other rates, on the float stage:\n");
        for (const double rate : {16000.0, 32000.0}) {
            const auto lr4 = any_input<2, 4>({k_top * rate}, {100.0}, rate, 64);
            const auto lr8 = any_input<2, 8>({k_top * rate}, {100.0}, rate, 64);
            std::printf("   %.0f Hz, 64 frames from %.0f to 100 Hz: LR4 %.2f, LR8 %.2f\n", rate, k_top * rate, lr4.sum,
                        lr8.sum);
            const auto lr4_480 = any_input<2, 4>({k_top * rate}, {100.0}, rate, 480);
            const auto lr8_480 = any_input<2, 8>({k_top * rate}, {100.0}, rate, 480);
            std::printf("   %.0f Hz, 480 frames: LR4 %.2f, LR8 %.2f\n", rate, lr4_480.sum, lr8_480.sum);
        }
        std::printf("\n");
    }


    // --- I. Many bands, climbed -------------------------------------------------------------------------

    template <std::size_t Bands>
    struct layouts {
        std::array<double, Bands - 1> from; ///< the logarithm of each old corner, cycles per sample, ascending
        std::array<double, Bands - 1> to;   ///< of each new one
    };

    /// Ascending, no two nearer than one part in 50,000, all from `low` to `high`.
    template <std::size_t N>
    void put_in_order(std::array<double, N>& x, double low, double high) {
        constexpr double nearest = 2.0e-5;
        std::sort(x.begin(), x.end());
        for (std::size_t i = 0; i < N; ++i) {
            const double least = i == 0 ? low : x[i - 1] + nearest;
            x[i]               = std::max(x[i], least);
        }
        for (std::size_t i = N; i-- > 0;) {
            x[i] = std::min(x[i], i + 1 == N ? high : x[i + 1] - nearest);
        }
    }

    /// Climbs over every corner, the old ones from 0.0001 of the rate to `top` and the new ones to 0.49: each
    /// from the best of some draws of one kind, by steps in the logarithm that widen on a gain and narrow on
    /// none.
    template <std::size_t Bands, std::size_t Order>
    void climbed(double top, double rate, std::uint32_t ramp, int climbs, int tries) {
        constexpr std::size_t N      = Bands - 1;
        const double          low    = std::log(1.0001e-4);
        const double          high   = std::log(top / rate);
        const double          to_top = std::log(k_top);
        std::mt19937_64       draw(11 * Bands + Order);
        const auto            uniform = [&](double a, double b) {
            return a + (b - a) * std::uniform_real_distribution<double>()(draw);
        };
        std::normal_distribution<double> normal;
        const auto                       in_hertz = [&](const std::array<double, N>& x) {
            hertz<Bands> hz{};
            for (std::size_t i = 0; i < N; ++i) {
                hz[i] = std::exp(x[i]) * rate;
            }
            return hz;
        };
        const auto cost = [&](layouts<Bands>& x, std::size_t oldest) {
            put_in_order(x.from, low, high);
            put_in_order(x.to, low, to_top);
            return any_input<Bands, Order>(in_hertz(x.from), in_hertz(x.to), rate, ramp, 240, 1.0e-4, extent::sum_alone,
                                           oldest)
                .worked;
        };
        const auto climb = [&](layouts<Bands>& x, double& most, int steps, double length, std::size_t oldest) {
            for (int i = 0; i < steps; ++i) {
                layouts<Bands> y = x;
                for (std::size_t s = 0; s < N; ++s) {
                    if (uniform(0.0, 1.0) < 0.4) {
                        // Finer near the top, where the memory follows the corner's `g`.
                        y.from[s] = high - (high - y.from[s] + 1.0e-5) * std::exp(length * normal(draw));
                    }
                    if (uniform(0.0, 1.0) < 0.4) {
                        y.to[s] += length * normal(draw);
                    }
                }
                if (uniform(0.0, 1.0) < 0.3) {
                    const double by = length * normal(draw);
                    for (double& v : y.to) {
                        v += by;
                    }
                }
                if (uniform(0.0, 1.0) < 0.3) {
                    // A corner put beside another or at an end of the range, where the loudest layouts have them.
                    auto&      side = uniform(0.0, 1.0) < 0.5 ? y.from : y.to;
                    const auto s    = static_cast<std::size_t>(uniform(0.0, static_cast<double>(N) - 1.0e-9));
                    const auto by   = static_cast<std::size_t>(uniform(0.0, static_cast<double>(N) - 1.0e-9));
                    side[s]         = s != by ? side[by] : (uniform(0.0, 1.0) < 0.5 ? low : to_top);
                }
                const double got = cost(y, oldest);
                length           = std::min(std::max(got > most ? length * 1.5 : length * 0.95, 0.005), 2.0);
                if (got > most) {
                    most = got;
                    x    = y;
                }
            }
        };
        // Ten bands are climbed on the newest part of their memory, for its cost; what the best comes to is not.
        const std::size_t   oldest = Bands > 4 ? 16384 : k_whole;
        std::vector<double> tops;
        layouts<Bands>      best{};
        double              best_top = 0.0;
        for (int c = 0; c < climbs; ++c) {
            // Four kinds of draw, a climb from the best of each: every corner evenly in the logarithm, the old ones
            // near the top or over the range; some old ones at the top and some new ones at the lowest corner, the
            // rest strewn; and all strewn.
            layouts<Bands> x{};
            double         most = 0.0;
            for (int i = 0; i < tries / 4; ++i) {
                layouts<Bands> y{};
                const double   reach =
                    c % 4 == 0 ? std::exp(uniform(std::log(1.0e-4), std::log(high - low))) : uniform(0.5, high - low);
                const double goal  = uniform(low, to_top);
                const double wide  = std::exp(uniform(std::log(1.0e-3), std::log(6.0)));
                const auto   crowd = static_cast<std::size_t>(uniform(1.0, static_cast<double>(N) + 0.999));
                const auto   under = static_cast<std::size_t>(uniform(0.0, static_cast<double>(N) + 0.999));
                for (std::size_t s = 0; s < N; ++s) {
                    const double along = N == 1 ? 1.0 : static_cast<double>(s) / static_cast<double>(N - 1);
                    y.from[s]          = high - reach * (1.0 - along);
                    y.to[s]            = goal + wide * along;
                    if (c % 4 >= 2) {
                        y.from[s] = uniform(low - 1.0, high + 1.0);
                        y.to[s]   = uniform(low - 1.0, to_top + 1.0);
                    }
                    if (c % 4 == 2) {
                        y.from[s] = s + crowd >= N ? high : y.from[s];
                        y.to[s]   = s < under ? low : goal;
                    }
                }
                const double got = cost(y, oldest);
                if (got > most) {
                    most = got;
                    x    = y;
                }
            }
            climb(x, most, tries, 0.5, oldest);
            tops.push_back(most);
            if (most > best_top) {
                best_top = most;
                best     = x;
            }
        }
        std::sort(tops.rbegin(), tops.rend());
        best_top = cost(best, k_whole);
        climb(best, best_top, tries / 5, 0.1, k_whole);
        const auto from = in_hertz(best.from);
        const auto to   = in_hertz(best.to);
        const auto full = any_input<Bands, Order>(from, to, rate, ramp, 800, 1.0e-9);
        std::printf("   %2zu bands LR%zu, %5.0f, top %5.0f, %3u frames: %6.2f, a band %6.2f, frame %4zu; the climbs",
                    Bands, Order, rate, top, ramp, full.sum, full.band, full.at);
        for (const double t : tops) {
            std::printf(" %.2f", t);
        }
        std::printf("; at rest %.2f and %.2f\n      from", at_rest<Bands, Order>(from, rate)[0],
                    at_rest<Bands, Order>(to, rate)[0]);
        for (const double hz : from) {
            std::printf(" %.1f", hz);
        }
        std::printf("\n      to  ");
        for (const double hz : to) {
            std::printf(" %.1f", hz);
        }
        std::printf("\n");
        std::fflush(stdout);
    }

    template <std::size_t Bands, std::size_t Order>
    void climbs_of(int climbs, int tries) {
        climbed<Bands, Order>(20000.0, 48000.0, 64, climbs, tries);
        climbed<Bands, Order>(20000.0, 44100.0, 64, climbs, tries);
        climbed<Bands, Order>(20000.0, 48000.0, 480, climbs, tries);
        climbed<Bands, Order>(20000.0, 44100.0, 480, climbs, tries);
        climbed<Bands, Order>(k_top * 48000.0, 48000.0, 480, climbs, tries);
    }

    /// From how far down 64 frames are too few for more than two bands: the lower tops.
    void lower_tops() {
        std::printf("\n   The same from lower tops, over 64 frames\n\n");
        climbed<3, 8>(10000.0, 48000.0, 64, 12, 500);
        climbed<3, 8>(20000.0, 48000.0, 64, 12, 500);
        climbed<3, 8>(20000.0, 44100.0, 64, 12, 500);
        climbed<4, 8>(10000.0, 48000.0, 64, 12, 500);
        climbed<10, 4>(10000.0, 48000.0, 64, 4, 600);
        climbed<10, 8>(10000.0, 48000.0, 64, 4, 600);
        climbed<10, 8>(15000.0, 48000.0, 64, 4, 600);
    }

    void section_i() {
        std::printf(
            "I. Many bands, any corners: the largest sum under any input that climbs over every old corner and every\n"
            "   new one end on, the old ones from 0.0001 of the rate to the top one named and the new ones to 0.49.\n"
            "   The best climb goes on a little, and its move is worked whole, its input played through the float\n"
            "   stage; beside it each climb's end, the best first, and the two filters at rest. The most found, and\n"
            "   not a bound.\n\n");
    }

} // namespace


int main(int argc, char** argv) {
#if defined(__SSE__)
    _mm_setcsr(_mm_getcsr() | 0x8040U); // subnormals flushed, as the library assumes
#endif
    const std::string wanted = argc > 1 ? argv[1] : "ABCDEFGHIJKLM";
    const auto        asked  = [&](char section) { return wanted.find(section) != std::string::npos; };
    if (asked('A')) {
        std::printf(
            "A crossover whose design moves, over the whole range of corners it takes: 0.49 of the rate at most.\n\n");
        section_a();
    }
    if (asked('B')) {
        section_b();
    }
    if (asked('C')) {
        section_c();
    }
    if (asked('D')) {
        section_d();
    }
    if (asked('E')) {
        section_e();
    }
    if (asked('F')) {
        section_f();
    }
    if (asked('G')) {
        section_g();
    }
    if (asked('H')) {
        section_h();
    }
    // The climbs' five parts, their own letters so that they run side by side.
    if (asked('I')) {
        section_i();
        climbs_of<4, 4>(12, 500);
    }
    if (asked('J')) {
        climbs_of<4, 8>(12, 500);
    }
    if (asked('K')) {
        climbs_of<10, 4>(4, 600);
    }
    if (asked('L')) {
        climbs_of<10, 8>(4, 600);
    }
    if (asked('M')) {
        lower_tops();
    }
    return 0;
}
