// Copyright 2026 Timothy Place

/// @file support.h
/// @brief What the audit's programs share: signals, a crossover's designs from hertz, and the worst
/// input within full scale of a crossover whose design moves.
///
/// Throwaway (docs/sketches/multiband/audit).

#ifndef SKETCH_AUDIT_SUPPORT_H
#define SKETCH_AUDIT_SUPPORT_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <vector>

#include <xmmintrin.h>

#include "catenae/catenae.h"
#include "sketch/crossover.h"

namespace audit {

    constexpr double k_pi = 3.14159265358979323846;


    /// Subnormals flushed on this thread, as the library assumes (AOU-008).
    inline void flush_to_zero() {
        _mm_setcsr(_mm_getcsr() | 0x8040U);
    }


    /// N corners evenly in the logarithm from `low` to `high`, in hertz.
    template <std::size_t N>
    std::array<double, N> spread(double low, double high) {
        std::array<double, N> hz{};
        for (std::size_t i = 0; i < N; ++i) {
            hz[i] = N == 1 ? low : low * std::pow(high / low, static_cast<double>(i) / static_cast<double>(N - 1));
        }
        return hz;
    }


    /// A crossover's spec from corners in hertz.
    template <typename S, std::size_t Edges>
    sketch::crossover_spec<S, Edges + 1> spec_of(const std::array<double, Edges>& hz, double rate) {
        sketch::crossover_spec<S, Edges + 1> spec{};
        for (std::size_t i = 0; i < Edges; ++i) {
            spec.frequency[i] = static_cast<S>(hz[i] / rate);
        }
        return spec;
    }


    /// A moving crossover's design from corners in hertz; the program stops where it is refused.
    template <typename X, std::size_t Edges>
    typename X::design_type design_of(const std::array<double, Edges>& hz, double rate, std::uint32_t ramp) {
        using value = typename X::input_port::value_type;
        return X::design_type::from_spec(spec_of<value>(hz, rate), ramp).value();
    }


    /// The largest a crossover's sum and a band of it can be after one change of design, by the input
    /// within full scale that makes each so: the response to an impulse at every frame before and after
    /// the change gives the signs, in the sketch's `double` stage, and the signs are then played through
    /// its `float` stage, whose output is what is returned. A search over the frames kept, so what is
    /// found is a lower bound of the largest and is reached.
    struct loudest {
        double sum;
        double band;
    };

    template <std::size_t Bands, std::size_t Order>
    loudest worst_input(const std::array<double, Bands - 1>& before, const std::array<double, Bands - 1>& after,
                        double rate, std::uint32_t ramp, std::size_t settle = 1000) {
        constexpr std::size_t ways = 8;
        using exact                = sketch::crossover<double, ways, Bands, Order, sketch::redesign::ramps>;
        using played               = sketch::crossover<float, 1, Bands, Order, sketch::redesign::ramps>;
        const std::size_t kept     = ramp + 48;
        const std::size_t frames   = settle + kept;
        const auto        first    = design_of<exact>(before, rate, ramp);
        const auto        second   = design_of<exact>(after, rate, ramp);

        // response[(at * heads + head) * frames + m]: what an impulse at frame m gives a head (a band, or
        // the sum) `at` frames after the change.
        constexpr std::size_t       heads = Bands + 1;
        std::vector<float>          response(kept * heads * frames, 0.0F);
        std::vector<double>         in(frames * ways);
        std::vector<double>         out(frames * ways * Bands);
        catenae::no_workspace       none{};
        const catenae::span<double> to(out);
        for (std::size_t m = 0; m < frames; m += ways) {
            const std::size_t from = m < settle ? m : settle;
            std::fill(in.begin(), in.end(), 0.0);
            for (std::size_t w = 0; w < ways && m + w < frames; ++w) {
                in[(m + w - from) * ways + w] = 1.0;
            }
            exact                 stage(first);
            typename exact::state state{};
            stage.reset(state);
            const catenae::span<const double> all(in);
            if (from < settle) {
                stage.run(state, none, all.first((settle - from) * ways), to);
            }
            stage.set_design(second);
            stage.run(state, none, all.subspan((settle - from) * ways, kept * ways), to);
            for (std::size_t at = 0; at < kept; ++at) {
                for (std::size_t w = 0; w < ways && m + w < frames; ++w) {
                    double sum = 0.0;
                    for (std::size_t b = 0; b < Bands; ++b) {
                        const double v                              = out[(at * Bands + b) * ways + w];
                        response[(at * heads + b) * frames + m + w] = static_cast<float>(v);
                        sum += v;
                    }
                    response[(at * heads + Bands) * frames + m + w] = static_cast<float>(sum);
                }
            }
        }

        double      best[2]  = {0.0, 0.0};
        std::size_t where[2] = {0, 0};
        for (std::size_t row = 0; row < kept * heads; ++row) {
            double total = 0.0;
            for (std::size_t m = 0; m < frames; ++m) {
                total += static_cast<double>(std::fabs(response[row * frames + m]));
            }
            const std::size_t of = row % heads == Bands ? 0 : 1;
            if (total > best[of]) {
                best[of]  = total;
                where[of] = row;
            }
        }

        const auto old_design = design_of<played>(before, rate, ramp);
        const auto new_design = design_of<played>(after, rate, ramp);
        double     got[2]     = {0.0, 0.0};
        for (std::size_t of = 0; of < 2; ++of) {
            const std::size_t  row  = where[of];
            const std::size_t  last = settle + row / heads + 1;
            std::vector<float> signs(last);
            for (std::size_t m = 0; m < last; ++m) {
                signs[m] = response[row * frames + m] < 0.0F ? -1.0F : 1.0F;
            }
            std::vector<float>     bands(last * Bands);
            played                 stage(old_design);
            typename played::state state{};
            stage.reset(state);
            const catenae::span<const float> all(signs);
            stage.run(state, none, all.first(settle), bands);
            stage.set_design(new_design);
            stage.run(state, none, all.subspan(settle), bands);
            const std::size_t end = (row / heads) * Bands;
            double            sum = 0.0;
            for (std::size_t b = 0; b < Bands; ++b) {
                sum += static_cast<double>(bands[end + b]);
            }
            got[of] = std::fabs(of == 0 ? sum : static_cast<double>(bands[end + row % heads]));
        }
        return {got[0], got[1]};
    }

} // namespace audit

#endif // SKETCH_AUDIT_SUPPORT_H
