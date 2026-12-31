/// @file crossover_measures.h
/// @brief What the crossover's batteries measure alike at every order: whether a design's numbers can
/// be used, the corners of the range, a stated latency against the closed form's delay, what is left
/// after each tail, what a memory does in silence, and the range of a sum whose bands have gains.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_TESTS_CROSSOVER_MEASURES_H
#define CATENAE_TESTS_CROSSOVER_MEASURES_H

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
#include "catenae/crossover_design.h"
#include "catenae/svf_design.h"
#include "crossover_support.h"

namespace crossover_support {

    /// A count as printf takes it on every target.
    inline unsigned long printed(std::size_t n) {
        return static_cast<unsigned long>(n);
    }

    // --- A design's numbers ----------------------------------------------------------------------

    /// Whether the numbers of a design of `order` can be used: tails that are counts, the practical one the
    /// shorter, a residue near nothing and a latency, which at order 1, whose sum is the input, is none.
    inline ::testing::AssertionResult usable(const catenae::svf_numbers& n, std::size_t order) {
        const bool        delays = order == 1 ? !(n.nominal_latency > 0.0f) && !(n.latency_deviation > 0.0f)
                                              : n.nominal_latency > 0.0f && n.latency_deviation > 0.0f;
        const std::size_t most   = std::numeric_limits<std::size_t>::max();
        if (n.tail_frames < most && n.practical_tail_frames > 0 && n.practical_tail_frames < n.tail_frames
            && residue_of(n.flush_residue) > 0.0 && residue_of(n.flush_residue) < 1e-20 && delays
            && std::isfinite(n.nominal_latency) && std::isfinite(n.latency_deviation)) {
            return ::testing::AssertionSuccess();
        }
        return ::testing::AssertionFailure()
               << "tails " << n.tail_frames << " and " << n.practical_tail_frames << ", residue "
               << residue_of(n.flush_residue) << ", latency " << n.nominal_latency << " and " << n.latency_deviation;
    }

    /// The corners of a design of two bands from the lowest S takes to the highest: evenly in the
    /// logarithm, and then in that of the distance to Nyquist, from a tenth of the rate's half below it.
    template <typename S>
    std::vector<S> corners_of_the_range() {
        const int      steps = sized(400, 20);
        const double   low   = static_cast<double>(catenae::svf_min_frequency<S>);
        const double   high  = static_cast<double>(catenae::crossover_max_frequency<S>);
        std::vector<S> out;
        for (int i = 0; i <= steps; ++i) {
            out.push_back(static_cast<S>(low * std::pow(high / low, static_cast<double>(i) / steps)));
        }
        for (int i = 0; i < steps; ++i) {
            out.push_back(static_cast<S>(0.5 - 0.05 * std::pow((0.5 - high) / 0.05, static_cast<double>(i) / steps)));
        }
        out.front()                          = catenae::svf_min_frequency<S>;
        out[static_cast<std::size_t>(steps)] = catenae::crossover_max_frequency<S>;
        return out;
    }

    // --- The latency -----------------------------------------------------------------------------

    /// The largest departure from `at_dc` of a delay, a function of tan(w / 2), at the card's points:
    /// Nyquist, and each `g` times 2^(j / 4), j from -8 to 8.
    template <typename S, std::size_t Bands, std::size_t Order, typename Delay>
    double departure(const crossover_design<S, Bands, Order>& design, double at_dc, const Delay& delay) {
        double worst = std::fabs(delay(1e7) - at_dc);
        for (const S g : design.g()) {
            for (int j = -8; j <= 8; ++j) {
                worst = std::max(worst, std::fabs(delay(static_cast<double>(g) * std::exp2(0.25 * j)) - at_dc));
            }
        }
        return worst;
    }

    /// The impulse response of the bands' sum, `frames` frames of it, a buffer at a time.
    template <typename S, std::size_t Bands, std::size_t Order>
    std::vector<double> sum_impulse(const crossover_design<S, Bands, Order>& design, std::size_t frames) {
        constexpr std::size_t                               buffer = 256;
        rig<crossover<S, 1, Bands, Order, redesign::steps>> mine(design);
        std::vector<S>                                      in(buffer, S{0});
        std::vector<S>                                      out(buffer * Bands);
        std::vector<double>                                 h;
        h.reserve(frames);
        in[0] = S{1};
        while (h.size() < frames) {
            const std::size_t n = std::min(buffer, frames - h.size());
            mine.run(in.data(), n, out.data());
            for (std::size_t i = 0; i < n; ++i) {
                h.push_back(static_cast<double>(sum_of<Bands>(out.data() + i * Bands)));
            }
            in[0] = S{0};
        }
        return h;
    }

    /// The `double` design of a design's own `g`: the stage whose response is read to a double's digits.
    template <typename S, std::size_t Bands, std::size_t Order>
    crossover_design<double, Bands, Order> in_double(const crossover_design<S, Bands, Order>& design) {
        std::array<double, Bands - 1> g{};
        for (std::size_t s = 0; s + 1 < Bands; ++s) {
            g[s] = static_cast<double>(design.g()[s]);
        }
        return crossover_design<double, Bands, Order>::from_table(g, design.numbers());
    }

    /// The latency a design states against the closed form's delay, at DC and at the card's points.
    template <typename S, std::size_t Order, std::size_t Bands>
    void latency_is_the_closed_forms(const std::vector<double>& hertz) {
        const auto        design = filter_of<S, Bands, Order>(spec_of<S, Bands>(hertz));
        const closed_form exact(design);
        const auto        delay = [&exact](double t) {
            return static_cast<double>(exact.delay_at(static_cast<long double>(t)));
        };
        const double at_dc = delay(0.0);
        const double most  = departure(design, at_dc, delay);
        const double loose = sizeof(S) == sizeof(float) ? 1e-5 : 1e-6;
        EXPECT_NEAR(static_cast<double>(design.latency().nominal), at_dc, loose * at_dc + 1e-9)
            << Bands << " bands from " << hertz.front() << " Hz, order " << Order;
        EXPECT_NEAR(static_cast<double>(design.latency().deviation), most, 4.0 * loose * most + 1e-9)
            << Bands << " bands from " << hertz.front() << " Hz, order " << Order;
    }

    /// The most the delay of the sum of a design of `hertz` departs from its nominal from two octaves under
    /// the lowest corner to two over the highest, 64 points to the octave, and at Nyquist, over its reported
    /// deviation.
    template <std::size_t Bands, std::size_t Order>
    double past_the_deviation(const std::vector<double>& hertz) {
        const auto        design = filter_of<float, Bands, Order>(spec_of<float, Bands>(hertz));
        const closed_form exact(design);
        const long double at_dc   = exact.delay_at(0.0L);
        long double       most    = std::fabs(exact.delay_at(1.0e7L) - at_dc);
        const long double least   = exact.g().front() / 4.0L;
        const auto        octaves = std::log2(4.0L * exact.g().back() / least);
        for (int j = 0; j <= static_cast<int>(std::ceil(64.0L * octaves)); ++j) {
            most = std::max(most,
                            std::fabs(exact.delay_at(least * std::exp2(static_cast<long double>(j) / 64.0L)) - at_dc));
        }
        return static_cast<double>(most) / static_cast<double>(design.latency().deviation);
    }

    /// `corners` corners drawn from 20 Hz to 23 kHz, evenly in the logarithm, ascending.
    inline std::vector<double> drawn(noise& source, std::size_t corners) {
        std::vector<double> out(corners);
        for (double& hertz : out) {
            hertz = 20.0 * std::pow(1150.0, 0.5 * (source.next() + 1.0));
        }
        std::sort(out.begin(), out.end());
        return out;
    }

    // --- The tails -------------------------------------------------------------------------------

    /// How a crossover is excited before its tail.
    enum class excited : std::uint8_t { by_a_square, by_its_memory };

    /// The largest value of any band in the 512 frames after a crossover has run its exact tail of zero
    /// input, over the residue it states: from a square wave at full scale, or from a memory near the
    /// largest S holds, at which the sections still have room to feed one another.
    template <typename Stage>
    double after_the_tail(layout which, excited how, std::size_t& longest) {
        using form                  = shape_of<Stage>;
        using sample                = typename form::sample;
        constexpr std::size_t bands = form::bands;
        rig<Stage>            mine(filter_of<sample, bands, form::order>(which));
        if (how == excited::by_a_square) {
            for (int half = 0; half < 128; ++half) {
                mine.hold(half % 2 == 0 ? sample{1} : sample{-1}, 32);
            }
        }
        else {
            const sample big = std::numeric_limits<sample>::max() / sample(16777216);
            std::size_t  i   = 0;
            for (sample& value : mine.st.ic[0]) {
                value = static_cast<sample>(std::cos(0.7 * static_cast<double>(i))) * big;
                ++i;
            }
        }
        mine.hold(sample{0}, mine.stage.tail_frames());
        longest           = std::max(longest, mine.stage.tail_frames());
        const auto   left = mine.run(std::vector<sample>(512, sample{0}));
        const double most = residue_of(mine.stage.flush_residue());
        double       top  = 0.0;
        for (const sample value : left) {
            const double v = std::fabs(static_cast<double>(value));
            top            = std::max(top, std::isfinite(v) ? v / most : std::numeric_limits<double>::infinity());
        }
        return top;
    }

    /// The largest value of any band from the practical tail on, over the response's peak: `frames` past
    /// it are read.
    template <typename S, std::size_t Bands, std::size_t Order>
    double after_the_practical_tail(layout which) {
        constexpr std::size_t                               buffer = 256;
        const auto                                          design = filter_of<S, Bands, Order>(which);
        rig<crossover<S, 1, Bands, Order, redesign::steps>> mine(design);
        std::vector<S>                                      in(buffer, S{0});
        std::vector<S>                                      out(buffer * Bands);
        const std::size_t                                   tail = design.practical_tail_frames();
        double                                              peak = 0.0;
        double                                              left = 0.0;
        in[0]                                                    = S{1};
        EXPECT_LE(tail, design.tail_frames());
        for (std::size_t at = 0; at < tail + 2 * buffer; at += buffer) {
            mine.run(in.data(), buffer, out.data());
            in[0] = S{0};
            for (std::size_t i = 0; i < buffer * Bands; ++i) {
                const double v = std::fabs(static_cast<double>(out[i]));
                peak           = std::max(peak, v);
                left           = at + i / Bands >= tail ? std::max(left, v) : left;
            }
        }
        return left / peak;
    }

    /// A crossover's practical tail over the frames its impulse's response takes to fall 120 dB below its
    /// peak, in every band, its crossovers at `hertz`.
    template <std::size_t Bands, std::size_t Order>
    double tail_over_decay(const std::vector<double>& hertz, double stated, double measured) {
        const auto        design = filter_of<float, Bands, Order>(spec_of<float, Bands>(hertz));
        const std::size_t tail   = design.practical_tail_frames();
        rig<crossover<float, 1, Bands, Order, redesign::steps>> mine(design);
        std::vector<float>                                      peaks(tail + 64);
        std::array<float, Bands>                                out{};
        float                                                   peak = 0.0F;
        for (std::size_t n = 0; n < peaks.size(); ++n) {
            const float x = n == 0 ? 1.0F : 0.0F;
            mine.run(&x, 1, out.data());
            for (const float v : out) {
                peaks[n] = std::max(peaks[n], std::fabs(v));
            }
            peak = std::max(peak, peaks[n]);
        }
        std::size_t last = 0;
        for (std::size_t n = 0; n < peaks.size(); ++n) {
            last = static_cast<double>(peaks[n]) > 1.0e-6 * static_cast<double>(peak) ? n + 1 : last;
        }
        const double ratio = static_cast<double>(tail) / static_cast<double>(last);
        std::printf(
            "[ crossover ] limit, the practical tail: %lu bands, order %lu, %.1f to %.1f Hz: %lu frames for %lu, "
            "%.2f times\n",
            printed(Bands), printed(Order), hertz.front(), hertz.back(), printed(tail), printed(last), ratio);
        EXPECT_NEAR(static_cast<double>(tail), stated, 1.0 + 1.0e-4 * stated);
        EXPECT_NEAR(static_cast<double>(last), measured, 1.0 + 1.0e-3 * measured);
        return ratio;
    }

    template <std::size_t Bands, std::size_t Order>
    double tail_over_decay(layout which, double stated, double measured) {
        return tail_over_decay<Bands, Order>(hertz_of(which, Bands), stated, measured);
    }

    // --- Silence -------------------------------------------------------------------------------------

    /// The most the energy of a first section's memory came to of the frame before's, and the largest value
    /// of any band at the end.
    struct quiet {
        double most = 0.0;
        double left = 0.0;
    };

    /// `Stage` over 20,000 frames of silence, a design drawn over the whole range of corners before every
    /// `every`-th of them and reached over `ramp_frames`, from a memory drawn within `full` full scales.
    /// The first section's memory is two values, or one at an odd order, whose first section has one pole.
    template <typename Stage>
    void in_silence(std::size_t every, std::uint32_t ramp_frames, double full, quiet& found) {
        using form            = shape_of<Stage>;
        using sample          = typename form::sample;
        using filter          = typename form::filter;
        constexpr double low  = std::is_same<sample, float>::value ? 3.1416e-4 : 3.1416e-5;
        constexpr double high = 31.8;
        noise            source(83);
        const auto       drawn = [&source] {
            decltype(std::declval<const filter&>().g()) g{};
            for (sample& word : g) {
                word = static_cast<sample>(low * std::pow(high / low, 0.5 * (source.next() + 1.0)));
            }
            std::sort(g.begin(), g.end());
            for (std::size_t s = 1; s < g.size(); ++s) {
                g[s] = std::max(g[s], g[s - 1] * static_cast<sample>(1.0001));
            }
            return filter::from_table(g, {});
        };
        rig<Stage> mine(drawn());
        for (sample& word : mine.st.ic[0]) {
            word = static_cast<sample>(full * source.next());
        }
        const auto energy = [&mine] {
            constexpr bool even = form::order % 2 == 0;
            const double   a    = static_cast<double>(mine.st.ic[0][0]);
            const double   b = even ? static_cast<double>(mine.st.ic[0][even ? std::size_t{1} : std::size_t{0}]) : 0.0;
            return a * a + b * b;
        };
        std::array<sample, form::bands> out{};
        const sample                    nothing = sample{0};
        double                          before  = energy();
        for (std::size_t n = 0; n < 20000; ++n) {
            if (n % every == 0) {
                mine.set(drawn(), ramp_frames);
            }
            mine.run(&nothing, 1, out.data());
            const double now = energy();
            if (before > 1.0e-30) {
                found.most = std::max(found.most, now / before);
            }
            before = now;
        }
        for (const sample v : out) {
            found.left = std::max(found.left, std::fabs(static_cast<double>(v)));
        }
    }

    // --- Bands at gains --------------------------------------------------------------------------

    /// The range of a sum's level, in dB, over bands at gains.
    struct level_range {
        double low;  ///< the lowest
        double high; ///< the highest
    };

    /// The level of the sum of bands an octave apart with a gain on each, over 240 tones from 20 Hz to
    /// 23.9 kHz: every choice of `a` and `b` but the two that are all alike.
    template <std::size_t Bands, std::size_t Order>
    level_range summed_at_gains(const std::vector<std::array<std::complex<double>, Bands>>& bands, double a, double b) {
        level_range got{1e9, -1e9};
        for (std::size_t choice = 1; choice + 1 < (std::size_t{1} << Bands); ++choice) {
            for (const auto& at_tone : bands) {
                std::complex<double> sum = 0.0;
                for (std::size_t i = 0; i < Bands; ++i) {
                    sum += at_tone[i] * (((choice >> i) & 1U) != 0 ? b : a);
                }
                const double level = decibels(std::max(std::abs(sum), 1e-300));
                got                = {std::min(got.low, level), std::max(got.high, level)};
            }
        }
        return got;
    }

} // namespace crossover_support

#endif // CATENAE_TESTS_CROSSOVER_MEASURES_H
