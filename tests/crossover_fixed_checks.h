/// @file crossover_fixed_checks.h
/// @brief What the two batteries of the crossover in Q4.27 ask alike of a shape: both forms beside the
/// model, the words of a design, what is left after each tail and in silence, a move or a list of them
/// played on its worst input, the bands beside the same words in double, and their phases and gains.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_TESTS_CROSSOVER_FIXED_CHECKS_H
#define CATENAE_TESTS_CROSSOVER_FIXED_CHECKS_H

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/crossover.h"
#include "catenae/stage.h"
#include "crossover_fixed_support.h"
#include "crossover_support.h"

namespace crossover_fixed_checks {

    using catenae::crossover;
    using catenae::crossover_design;
    using catenae::crossover_spec;
    using catenae::q4_27;
    using catenae::redesign;
    using catenae::svf_numbers;
    using crossover_fixed_support::account;
    using crossover_fixed_support::kernel;
    using crossover_fixed_support::linear;
    using crossover_fixed_support::moves;
    using crossover_fixed_support::pair_of;
    using crossover_fixed_support::pair_words;
    using crossover_fixed_support::section_words;
    using crossover_fixed_support::watched;
    using crossover_fixed_support::weights_at_rest;
    using crossover_fixed_support::weights_of;
    using crossover_fixed_support::words_of;
    using crossover_support::closed_form;
    using crossover_support::decibels;
    using crossover_support::filter_of;
    using crossover_support::layout;
    using crossover_support::noise;
    using crossover_support::noise_of;
    using crossover_support::rate;
    using crossover_support::rig;
    using crossover_support::sized;
    using crossover_support::spec_of;

    using wide_gs = std::vector<std::int64_t>;

    inline constexpr std::int32_t format_least = std::numeric_limits<std::int32_t>::min();
    inline constexpr std::int32_t format_most  = std::numeric_limits<std::int32_t>::max();
    inline constexpr std::int32_t peak_one     = std::int32_t{1} << 27U; ///< 1.0 in Q4.27
    inline constexpr std::int32_t g_low        = 21083;                  ///< the lowest corner's `g`, in Q5.26
    inline constexpr std::int32_t g_high       = 2135440768;             ///< the highest corner's

    /// A count as newlib's printf takes it, which reads no %zu.
    inline unsigned long count(std::size_t n) {
        return static_cast<unsigned long>(n);
    }

    template <std::size_t Bands>
    using gs_of = std::array<std::int32_t, Bands - 1>;

    template <std::size_t N>
    wide_gs wide_of(const std::array<std::int32_t, N>& g) {
        return wide_gs(g.begin(), g.end());
    }

    template <std::size_t Bands>
    gs_of<Bands> narrowed(const wide_gs& g) {
        gs_of<Bands> out{};
        std::transform(g.begin(), g.end(), out.begin(), [](std::int64_t v) { return static_cast<std::int32_t>(v); });
        return out;
    }

    /// The design of a table of these words, whose numbers no test here reads.
    template <std::size_t Order, std::size_t N>
    crossover_design<q4_27, N + 1, Order> table_of(const std::array<std::int32_t, N>& g) {
        return crossover_design<q4_27, N + 1, Order>::from_table(g, svf_numbers{0.0f, 0.0f, 0, 0, 0.0f});
    }

    // --- The model -------------------------------------------------------------------------------

    /// Words drawn over the range: evenly in the logarithm, or crowded at either end of it.
    template <std::size_t Bands>
    gs_of<Bands> drawn(noise& source) {
        const double where = source.next();
        gs_of<Bands> g{};
        for (std::int32_t& word : g) {
            const double u = 0.5 * (source.next() + 1.0);
            if (where < -0.6) {
                word = g_low + static_cast<std::int32_t>(u * 40.0);
            }
            else if (where > 0.6) {
                word = g_high - static_cast<std::int32_t>(u * 40000.0);
            }
            else {
                word = static_cast<std::int32_t>(21083.0 * std::pow(2135440768.0 / 21083.0, u));
            }
        }
        std::sort(g.begin(), g.end());
        for (std::size_t s = 1; s < g.size(); ++s) {
            g[s] = std::max(g[s], g[s - 1] + 1); // a table's ascend
        }
        return g;
    }

    /// `frames` frames of input of a kind the source draws: noise that fills the format, its two ends by
    /// turns or at random, one of them held, or silence.
    inline std::vector<std::int32_t> input_of(noise& source, std::size_t values) {
        std::vector<std::int32_t> in(values);
        const double              kind = source.next();
        const std::int32_t        held = source.next() < 0.0 ? format_least : format_most;
        std::size_t               i    = 0;
        for (std::int32_t& v : in) {
            const double u = source.next();
            if (kind < -0.4) {
                v = static_cast<std::int32_t>(u * 2147483647.0);
            }
            else if (kind < 0.0) {
                v = u < 0.0 ? format_least : format_most;
            }
            else if (kind < 0.4) {
                v = i / 2 % 2 == 0 ? format_least : format_most; // the memory of a corner near Nyquist grows with it
            }
            else {
                v = kind < 0.7 ? held : 0;
            }
            ++i;
        }
        return in;
    }

    /// A value of memory anywhere within its limit, the larger ones more often than the smaller.
    inline std::int64_t within_the_limit(noise& source) {
        const double u = source.next();
        return static_cast<std::int64_t>(6485183463413514240.0 * (u < 0.0 ? -std::sqrt(-u) : std::sqrt(u)));
    }

    /// The memory of a stage's channel against the model's, in values that differ.
    template <typename Memory>
    std::size_t differing_memory(const Memory& ic, const kernel& model) {
        std::size_t wrong = 0;
        for (std::size_t s = 0; s < model.memories.size(); ++s) {
            wrong += ic[2 * s] != model.memories[s].ic1 ? 1U : 0U;
            wrong += ic[2 * s + 1] != model.memories[s].ic2 ? 1U : 0U;
        }
        return wrong + (ic.size() == 2 * model.memories.size() ? 0U : 1U);
    }

    /// Memory a move from the top leaves, up to a state's limit, the same in both forms and their models.
    template <typename Steps, typename Ramps>
    void fill_the_memory(noise& source, Steps& steps, Ramps& ramps, std::vector<kernel>& stepped,
                         std::vector<kernel>& ramped) {
        for (std::size_t c = 0; c < stepped.size(); ++c) {
            for (std::size_t s = 0; s < stepped[c].memories.size(); ++s) {
                const crossover_fixed_support::memory<std::int64_t> any = {within_the_limit(source),
                                                                           within_the_limit(source)};
                stepped[c].memories[s]                                  = any;
                ramped[c].memories[s]                                   = any;
                steps.ic[c][2 * s]                                      = any.ic1;
                steps.ic[c][2 * s + 1]                                  = any.ic2;
                ramps.ic[c][2 * s]                                      = any.ic1;
                ramps.ic[c][2 * s + 1]                                  = any.ic2;
            }
        }
    }

    /// One frame of `in` through each channel's model: how many of the stage's samples, from `out` on, are
    /// not its.
    template <std::size_t Bands>
    std::size_t differing_bands(std::vector<kernel>& models, const std::vector<section_words>& words,
                                const std::int32_t* in, const std::int32_t* out) {
        std::size_t wrong = 0;
        for (std::size_t c = 0; c < models.size(); ++c) {
            std::array<std::int32_t, Bands> want{};
            models[c].frame(words, in[c], want.data());
            for (std::size_t band = 0; band < Bands; ++band) {
                wrong += out[band * models.size() + c] != want[band] ? 1U : 0U;
            }
        }
        return wrong;
    }

    /// Both forms of one shape beside the model over `segments` calls, a new design before most of them
    /// and each call of a length of its own; what the model passed is added to `met`.
    template <std::size_t Ch, std::size_t Bands, std::size_t Order>
    void is_the_model(std::uint32_t seed, int segments, account& met) {
        SCOPED_TRACE(::testing::Message() << Ch << " channels, " << Bands << " bands, order " << Order);
        using filter = crossover_design<q4_27, Bands, Order>;
        noise                                                    source(seed);
        gs_of<Bands>                                             g = drawn<Bands>(source);
        rig<crossover<q4_27, Ch, Bands, Order, redesign::steps>> steps(table_of<Order>(g));
        rig<crossover<q4_27, Ch, Bands, Order, redesign::ramps>> ramps(table_of<Order>(g));
        std::vector<kernel>                                      stepped(Ch, kernel(Order, Bands));
        std::vector<kernel>                                      ramped(Ch, kernel(Order, Bands));
        crossover_fixed_support::ramp                            law(wide_of(g));
        std::uint32_t                                            length = 0;
        std::vector<section_words>                               still  = words_of(Order, wide_of(g));
        std::size_t                                              wrong  = 0;
        for (int i = 0; i < segments; ++i) {
            if (source.next() > -0.6) {
                constexpr std::array<std::uint32_t, 6> lengths = {0, 1, 2, 37, 500, 1U << 25U};
                g                                              = drawn<Bands>(source);
                length            = lengths[static_cast<std::size_t>(3.0 * (source.next() + 1.0)) % lengths.size()];
                const filter goal = table_of<Order>(g);
                steps.set(goal);
                ramps.set(goal, length);
                still = words_of(Order, wide_of(g));
            }
            if (source.next() > 0.4) {
                fill_the_memory(source, steps.st, ramps.st, stepped, ramped);
            }
            const auto                      frames = static_cast<std::size_t>(80.0 * (source.next() + 1.0));
            const std::vector<std::int32_t> in     = input_of(source, frames * Ch);
            const std::vector<std::int32_t> a      = steps.run(in);
            const std::vector<std::int32_t> b      = ramps.run(in);
            for (std::size_t f = 0; f < frames; ++f) {
                const std::vector<section_words> moving = words_of(Order, law.next(wide_of(g), length));
                wrong += differing_bands<Bands>(stepped, still, &in[f * Ch], &a[f * Bands * Ch]);
                wrong += differing_bands<Bands>(ramped, moving, &in[f * Ch], &b[f * Bands * Ch]);
            }
            for (std::size_t c = 0; c < Ch; ++c) {
                wrong += differing_memory(steps.st.ic[c], stepped[c]) + differing_memory(ramps.st.ic[c], ramped[c]);
            }
            for (std::size_t s = 0; s < Bands - 1 && frames > 0; ++s) {
                wrong += ramps.st.goal[s] != law.goal[s] ? 1U : 0U;
            }
            wrong += frames > 0 && ramps.st.remaining != law.left ? 1U : 0U;
            ASSERT_EQ(wrong, 0U) << "in call " << i;
        }
        for (const std::vector<kernel>* form : {&stepped, &ramped}) {
            for (const kernel& k : *form) {
                met.words += k.met.words;
                met.states += k.met.states;
                met.joints += k.met.joints;
                met.bands += k.met.bands;
            }
        }
    }
    // --- A design ------------------------------------------------------------------------------

    /// The words of a made design against the requirement's: each `g` the tangent of its corner in float,
    /// rounded to Q5.26, and each pair's `a1` and `a2` from that word in integers.
    template <std::size_t Bands, std::size_t Order>
    void words_are_the_requirements(const crossover_spec<q4_27, Bands>& spec) {
        const auto design = filter_of<q4_27, Bands, Order>(spec);
        const auto ks     = crossover_fixed_support::ks_of(Order);
        for (std::size_t s = 0; s + 1 < Bands; ++s) {
            const std::int64_t g = design.words()[s][0];
            const long double  exact =
                std::tan(crossover_support::pi_long * static_cast<long double>(spec.frequency[s]));
            const double off = std::fabs(static_cast<double>(static_cast<long double>(g) - exact * 67108864.0L));
            // The word's own half, and what a float tangent of a float angle is off by.
            EXPECT_LE(off, 0.5 + 4e-7 * static_cast<double>(g) * (1.0 + static_cast<double>(exact * exact) / 8.0))
                << spec.frequency[s];
            EXPECT_EQ(design.words()[s].size(), 1 + 2 * ks.size());
            for (std::size_t i = 0; i < ks.size(); ++i) {
                const pair_words want = pair_of(g, ks[i]);
                EXPECT_EQ(design.words()[s][1 + 2 * i], want.a1) << g << ", pair " << i;
                EXPECT_EQ(design.words()[s][2 + 2 * i], want.a2) << g << ", pair " << i;
            }
        }
    }

    /// A default spec's design at one shape: made, and its numbers usable, the residue
    /// `residue` last bits.
    template <std::size_t Bands, std::size_t Order>
    void default_is_made(float residue = 0.0f) {
        const auto  made = filter_of<q4_27, Bands, Order>(crossover_spec<q4_27, Bands>{});
        const auto  real = filter_of<float, Bands, Order>(crossover_spec<float, Bands>{});
        const auto  tail = static_cast<double>(made.practical_tail_frames());
        const float held = made.flush_residue() * 134217728.0f;
        EXPECT_NEAR(tail, static_cast<double>(real.practical_tail_frames()), 1.0 + 1e-3 * tail);
        EXPECT_LE(made.practical_tail_frames(), made.tail_frames());
        EXPECT_LT(made.tail_frames(), 100000U);
        EXPECT_EQ(held, residue) << Bands << " bands, order " << Order;
    }

    /// The most any band of an impulse's response is, from the practical tail on, of its peak: the most of
    /// it is a last bit or two, so the impulse fills the format.
    template <std::size_t Bands, std::size_t Order>
    double after_the_practical_tail(layout which) {
        const auto                                              design = filter_of<q4_27, Bands, Order>(which);
        rig<crossover<q4_27, 1, Bands, Order, redesign::steps>> mine(design);
        std::array<std::int32_t, Bands>                         first{};
        mine.run(&format_most, 1, first.data());
        std::int64_t peak = 0;
        std::int64_t left = 0;
        for (const std::int32_t v : first) {
            peak = std::max(peak, std::abs(std::int64_t{v}));
        }
        const std::size_t               before = Bands * (design.practical_tail_frames() - 1U);
        const std::vector<std::int32_t> out =
            mine.run(std::vector<std::int32_t>(design.practical_tail_frames() + 2000U, 0));
        for (std::size_t i = 0; i < out.size(); ++i) {
            std::int64_t& where = i < before ? peak : left;
            where               = std::max(where, std::abs(std::int64_t{out[i]}));
        }
        return static_cast<double>(left) / static_cast<double>(peak);
    }

    /// The largest magnitude of any band's integer in the 512 frames after a stage's exact tail of
    /// silence, from a memory drawn anywhere within its limit; and whether the design's residue holds it.
    template <std::size_t Bands, std::size_t Order>
    std::int64_t after_the_tail(const crossover_design<q4_27, Bands, Order>& design, std::uint32_t seed) {
        rig<crossover<q4_27, 1, Bands, Order, redesign::steps>> mine(design);
        noise                                                   source(seed);
        for (std::int64_t& v : mine.st.ic[0]) {
            v = within_the_limit(source);
        }
        mine.hold(0, design.tail_frames());
        std::int64_t largest = 0;
        for (const std::int32_t v : mine.run(std::vector<std::int32_t>(512, 0))) {
            largest = std::max(largest, std::abs(std::int64_t{v}));
        }
        EXPECT_LE(static_cast<double>(largest), static_cast<double>(design.flush_residue()) * 134217728.0)
            << Bands << " bands, order " << Order;
        return largest;
    }

    /// A design at corners of these fractions of the rate.
    template <std::size_t Bands, std::size_t Order>
    crossover_design<q4_27, Bands, Order> at_fractions(const std::array<float, Bands - 1>& f) {
        return filter_of<q4_27, Bands, Order>(crossover_spec<q4_27, Bands>{f});
    }

    /// The latency a design states, of the words the stage runs, against its bands' closed form.
    template <std::size_t Bands, std::size_t Order>
    void latency_is_the_closed_forms(const crossover_design<q4_27, Bands, Order>& design) {
        const closed_form exact(design);
        const double      at_dc = static_cast<double>(exact.delay_at(0.0L));
        double            most  = std::fabs(static_cast<double>(exact.delay_at(1e7L)) - at_dc);
        for (const long double g : exact.g()) {
            for (int j = -8; j <= 8; ++j) {
                const long double t = g * std::exp2(0.25L * static_cast<long double>(j));
                most                = std::max(most, std::fabs(static_cast<double>(exact.delay_at(t)) - at_dc));
            }
        }
        EXPECT_NEAR(static_cast<double>(design.latency().nominal), at_dc, 1e-5 * at_dc);
        EXPECT_NEAR(static_cast<double>(design.latency().deviation), most, 4e-5 * most);
    }

    // --- Silence -------------------------------------------------------------------------------

    /// A crossover of either form with no input from memory anywhere within its limit, its corners new
    /// before every `every`-th frame, reached over `ramp_frames`: the most the first section's energy
    /// is of the frame before's, and what is left in the bands after `frames` frames.
    template <typename Stage>
    void in_silence(std::size_t every, std::uint32_t ramp_frames, std::size_t frames, double& rises,
                    std::int64_t& left) {
        using form = crossover_support::shape_of<Stage>;
        noise      source(71);
        const auto next = [&source] { return table_of<form::order>(drawn<form::bands>(source)); };
        rig<Stage> mine(next());
        for (std::int64_t& v : mine.st.ic[0]) {
            v = within_the_limit(source);
        }
        const auto energy = [&mine] {
            const auto a = static_cast<double>(mine.st.ic[0][0]);
            const auto b = static_cast<double>(mine.st.ic[0][1]);
            return a * a + b * b;
        };
        const std::int32_t                    nothing = 0;
        std::array<std::int32_t, form::bands> out{};
        double                                before = energy();
        for (std::size_t n = 0; n < frames; ++n) {
            if (n % every == 0) {
                mine.set(next(), ramp_frames);
            }
            mine.run(&nothing, 1, out.data());
            const double now = energy();
            if (before > 1e20) { // above some thousands of the memory's last bits, whose roundings are its own
                rises = std::max(rises, now / before);
            }
            before = now;
        }
        for (const std::int32_t v : out) {
            left = std::max(left, std::abs(std::int64_t{v}));
        }
    }

    // --- Moves ---------------------------------------------------------------------------------

    /// What a move is played on: the input's signs from the weights of one value of one frame, at `peak`,
    /// and then silence.
    struct played {
        double      worst;      ///< what the weights say the value comes to for an input of 1.0, unheld
        account     met;        ///< what the model passed
        std::size_t wrong  = 0; ///< how many of the stage's samples are not the model's
        std::size_t off    = 0; ///< how many are more than 0.1 % of a full scale off the same words unheld
        std::size_t last   = 0; ///< the last frame that is, from the move on
        std::size_t turned = 0; ///< how many of those are of the other sign, as a value that wrapped is

        /// One sample of frame `f`, beside the model's and what the words unheld make.
        void take(std::size_t f, std::int32_t sample, std::int32_t want, double unheld) {
            const double is    = static_cast<double>(sample) / 134217728.0;
            const double ought = std::min(std::max(unheld, -16.0), 16.0);
            wrong += sample != want ? 1U : 0U;
            if (std::fabs(is - ought) > 0.016) {
                ++off;
                last = f;
                turned += is * ought < 0.0 && std::fabs(is) > 15.9 ? 1U : 0U;
            }
        }
    };

    /// A list of designs through the stage of `Form`, the model and the same words unheld in double, each
    /// design set in one step but where `ramp_frames` is not 0, on the input whose signs are the weights',
    /// at `peak`; `after` frames of silence follow it.
    template <std::size_t Bands, std::size_t Order, redesign Form>
    played play_on(const std::vector<double>& weights, const moves& designs, std::int32_t peak, std::size_t after,
                   std::uint32_t ramp_frames) {
        rig<crossover<q4_27, 1, Bands, Order, Form>> mine(table_of<Order>(narrowed<Bands>(designs.g.front())));
        kernel                                       model(Order, Bands);
        linear                                       free(Order, Bands);
        crossover_fixed_support::ramp                law(designs.g.front());
        std::vector<section_words>                   words = words_of(Order, designs.g.front());
        played                                       out{0.0, {}};
        for (const double w : weights) {
            out.worst += std::fabs(w);
        }
        for (std::size_t f = 0; f < weights.size() + after; ++f) {
            const wide_gs& goal = designs.at(f);
            if (f > 0 && goal != designs.at(f - 1)) {
                mine.set(table_of<Order>(narrowed<Bands>(goal)), ramp_frames);
            }
            const wide_gs was = law.now;
            if (law.next(goal, ramp_frames) != was) {
                words = words_of(Order, law.now);
            }
            const std::int32_t              x = f < weights.size() ? (weights[f] < 0.0 ? -peak : peak) : 0;
            std::array<std::int32_t, Bands> bands{};
            std::array<std::int32_t, Bands> want{};
            std::array<double, Bands>       unheld{};
            mine.run(&x, 1, bands.data());
            model.frame(words, x, want.data());
            free.frame(words, static_cast<double>(x) / 134217728.0, unheld.data());
            for (std::size_t b = 0; b < Bands; ++b) {
                out.take(f, bands[b], want[b], unheld[b]);
            }
        }
        out.met  = model.met;
        out.last = out.last > designs.frames.front() ? out.last - designs.frames.front() : 0;
        return out;
    }

    /// The same on the input that is worst for `what` in frame `at`, each design taken as one step.
    template <std::size_t Bands, std::size_t Order, redesign Form>
    played play(const moves& designs, watched what, std::size_t at, std::int32_t peak, std::size_t after = 0,
                std::uint32_t ramp_frames = 0) {
        return play_on<Bands, Order, Form>(designs.g.size() == 1 ? weights_at_rest(Order, designs.g.front(), what, at)
                                                                 : weights_of(designs, what, at),
                                           designs, peak, after, ramp_frames);
    }

    /// One move over `ramp_frames` on the input within 1.0 that is worst for `what` in frame `at` of that
    /// ramp, or after it: every frame's words are a design of their own. Hosted alone.
    template <std::size_t Bands, std::size_t Order>
    played ramped_on_its_worst(const moves& move, watched what, std::size_t at, std::uint32_t ramp_frames,
                               std::size_t after) {
        moves                         each = {Order, {move.g[0]}, {move.frames[0]}};
        crossover_fixed_support::ramp law(move.g[0]);
        for (std::uint32_t f = 0; f < ramp_frames; ++f) {
            each.g.push_back(law.next(move.g[1], ramp_frames));
            each.frames.push_back(1);
        }
        return play_on<Bands, Order, redesign::ramps>(weights_of(each, what, move.frames[0] + at), move, peak_one,
                                                      after, ramp_frames);
    }

    inline void say(const char* what, const played& p) {
        std::printf("[ crossover fixed ] %s: %.2f by its weights; met a state of %.1f and a joint of %.1f, held %lu "
                    "and %lu times, and a band %lu times at its port; %lu samples are off, the last %lu frames after "
                    "the first move\n",
                    what, p.worst, p.met.most_state, p.met.most_joint, count(p.met.states), count(p.met.joints),
                    count(p.met.bands), count(p.off), count(p.last));
    }

    /// Every corner crowded at the highest, and at the lowest but the last crossover's, which is `last`.
    inline wide_gs crowded_at_the_top(std::size_t splits) {
        wide_gs g(splits);
        for (std::size_t s = 0; s < splits; ++s) {
            g[s] = g_high - 6400 * static_cast<std::int64_t>(splits - 1 - s);
        }
        return g;
    }

    inline wide_gs crowded_at_the_bottom(std::size_t splits, std::int64_t last) {
        wide_gs g(splits);
        for (std::size_t s = 0; s < splits; ++s) {
            g[s] = g_low + static_cast<std::int64_t>(s);
        }
        g.back() = last;
        return g;
    }

    // --- Against double ------------------------------------------------------------------------

    /// How far a crossover's bands, and their sum, stand from the same words in double over the same
    /// input, nothing there rounded, in last bits of the sample: the most of any frame.
    struct strayed {
        double band = 0.0;
        double sum  = 0.0;
    };

    /// White noise within 1.0 at rest at `from` for `frames` frames, over a ramp to `to` and at rest there.
    template <std::size_t Bands, std::size_t Order>
    strayed from_double(const gs_of<Bands>& from, const gs_of<Bands>& to, std::uint32_t ramp_frames,
                        std::size_t frames) {
        rig<crossover<q4_27, 1, Bands, Order>> mine(table_of<Order>(from));
        linear                                 theirs(Order, Bands);
        crossover_fixed_support::ramp          law(wide_of(from));
        std::vector<section_words>             words = words_of(Order, wide_of(from));
        const std::vector<std::int32_t>        in    = noise_of<q4_27>(2 * frames, 79, 1.0);
        strayed                                out;
        for (std::size_t n = 0; n < in.size(); ++n) {
            if (n == frames) {
                mine.set(table_of<Order>(to), ramp_frames);
            }
            const wide_gs was = law.now;
            if (law.next(n < frames ? wide_of(from) : wide_of(to), ramp_frames) != was) {
                words = words_of(Order, law.now);
            }
            std::array<std::int32_t, Bands> bands{};
            std::array<double, Bands>       exact{};
            mine.run(&in[n], 1, bands.data());
            theirs.frame(words, static_cast<double>(in[n]), exact.data());
            double sum = 0.0;
            for (std::size_t b = 0; b < Bands; ++b) {
                const double error = static_cast<double>(bands[b]) - exact[b];
                out.band           = std::max(out.band, std::fabs(error));
                sum += error;
            }
            out.sum = std::max(out.sum, std::fabs(sum));
        }
        return out;
    }

    // --- Phases and gains ----------------------------------------------------------------------

    /// The most a crossover's sum is from its input's level, in dB, and a band from its closed form, over the
    /// tones taken.
    struct flatness {
        double level = 0.0;
        double off   = 0.0;

        template <std::size_t Bands, std::size_t Order>
        void take(const crossover_design<q4_27, Bands, Order>& design, double nu) {
            const closed_form exact(design);
            const auto        gains = crossover_support::tone_gains(design, nu, sized<std::size_t>(30000, 8000),
                                                                    sized<std::size_t>(12000, 4800));
            const auto        want  = exact.bands(static_cast<long double>(nu));
            level                   = std::max(level, std::fabs(decibels(std::abs(gains[want.size()]))));
            for (std::size_t b = 0; b < want.size(); ++b) {
                off = std::max(off, std::abs(gains[b] - std::complex<double>(want[b])));
            }
        }
    };

    /// The largest angle between two neighbouring bands of four at the frequency they cross at, in degrees;
    /// and where their crossovers are far apart, each of the two 6.02 dB down there.
    template <std::size_t Order>
    double angle_at_the_crossings(layout which) {
        const auto spec   = spec_of<q4_27, 4>(which);
        const auto design = filter_of<q4_27, 4, Order>(spec);
        double     far    = 0.0;
        for (std::size_t s = 0; s < 3; ++s) {
            const auto gains =
                crossover_support::tone_gains(design, static_cast<double>(spec.frequency[s]),
                                              sized<std::size_t>(30000, 8000), sized<std::size_t>(12000, 6000));
            far = std::max(far, std::fabs(std::arg(gains[s + 1] / gains[s])) * 180.0 / crossover_support::pi);
            if (which == layout::wide) {
                EXPECT_NEAR(decibels(std::abs(gains[s])), -6.02, 0.002) << Order << ", crossover " << s;
                EXPECT_NEAR(decibels(std::abs(gains[s + 1])), -6.02, 0.002) << Order << ", crossover " << s;
            }
        }
        return far;
    }

    /// The least and the most level, in dB, of four bands an octave apart from 250 Hz added at every choice
    /// of the gains `a` and `b` but the two that are alike, over tones from 20 Hz to 23.9 kHz.
    template <std::size_t Order>
    std::array<double, 2> levels_at_gains(double a, double b) {
        const auto            design = filter_of<q4_27, 4, Order>(spec_of<q4_27, 4>({250.0, 500.0, 1000.0}));
        const std::size_t     tones  = sized<std::size_t>(40, 4);
        std::array<double, 2> got    = {1e9, -1e9};
        for (std::size_t t = 0; t < tones; ++t) {
            const double nu = 20.0 * std::pow(1195.0, static_cast<double>(t) / static_cast<double>(tones - 1)) / rate;
            const auto   gains = crossover_support::tone_gains(design, nu, 8000, sized<std::size_t>(12000, 4800));
            for (unsigned choice = 1; choice < 15; ++choice) {
                std::complex<double> sum = 0.0;
                for (unsigned i = 0; i < 4; ++i) {
                    sum += gains[i] * (((choice >> i) & 1U) != 0U ? b : a);
                }
                const double level = decibels(std::max(std::abs(sum), 1e-300));
                got                = {std::min(got[0], level), std::max(got[1], level)};
            }
        }
        return got;
    }

    /// The range of the sum of four bands with each at 0 or 12 dB, `raised`, and at 0 dB or muted, `muted`,
    /// within the least and the largest gain.
    inline void gains_are_the_sums_bounds(std::size_t order, const std::array<double, 2>& raised,
                                          const std::array<double, 2>& muted) {
        std::printf("[ crossover fixed ] each band at 0 or 12 dB, 4 bands, order %lu: the sum from %+.7f to %+.7f "
                    "dB; some muted, to %+.7f\n",
                    count(order), raised[0], raised[1], muted[1]);
        EXPECT_GE(raised[0], -1e-5);
        EXPECT_LE(raised[1], 12.0 + 1e-5);
        EXPECT_LE(muted[1], 1e-5);
        EXPECT_LT(raised[0], 0.1); // the bounds are reached, not idle
        EXPECT_GT(raised[1], 11.9);
        EXPECT_LT(muted[0], -20.0);
    }

} // namespace crossover_fixed_checks

#endif // CATENAE_TESTS_CROSSOVER_FIXED_CHECKS_H
