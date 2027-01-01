/// @file design_distance.cpp
/// @brief How far the words of a Butterworth cut stand from its formula, the most over designs a seed draws.
///
///   catenae_cut_distance CORNERS SEED
///
/// For each format it draws CORNERS corners for every order from 1 to 16 and both responses, half of them
/// within an octave of the range's end, where the words round the most, and each half the time mirrored toward
/// Nyquist: once over the range the format takes, and once from 1e-3 of the rate to 1/2 less it. A design's
/// magnitude is read by `response_at()` at twenty frequencies placed by its corner's tangent, and the line
/// says the largest departure and the design that made it. For q15 and q31, whose rows are Q4.27's too, it
/// then says how far, in dB, a design stands from the double one over its passband: at the two ends of the
/// format's range, and over the draws. What the requirements quote is `50000 1` and `50000 2`, an hour or so
/// each on one core; CTest's battery takes a sample.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include "catenae/biquad_design.h"
#include "catenae/sample_format.h"
#include "cuts_support.h"

namespace {

    using catenae::butterworth_design;
    using catenae::butterworth_response;

    constexpr std::array<butterworth_response, 2> k_responses = {butterworth_response::lowpass,
                                                                 butterworth_response::highpass};

    /// The largest departure there has been, and the design it is of.
    struct worst {
        double      most     = 0.0;
        std::size_t order    = 0;
        bool        highpass = false;
        double      corner   = 0.0;
        double      at       = 0.0;

        void take(const cuts_support::reading& r, std::size_t n, bool high, double c) {
            if (r.most > most) {
                *this = {r.most, n, high, c, r.at};
            }
        }
    };

    void say(const char* format, const char* what, const worst& w) {
        std::printf("%-5s %-34s %.4g: order %zu %s at %.17g, read at %.9g\n", format, what, w.most, w.order,
                    w.highpass ? "high-pass" : "low-pass", w.corner, w.at);
        std::fflush(stdout);
    }

    /// The departures from the formula with the corner from `lowest` up, and the order's own largest.
    template <typename S>
    void from_formula(const char* format, const char* what, double lowest, long corners, std::uint64_t seed) {
        worst                  all;
        std::array<double, 17> by_order{};
        cuts_support::each_order<16>([&](auto n) {
            constexpr std::size_t       order = decltype(n)::value;
            worst                       own;
            cuts_support::corner_source source(lowest, seed * 1000 + order);
            for (long i = 0; i < corners; ++i) {
                const double corner = source.next();
                for (const butterworth_response response : k_responses) {
                    const auto design = butterworth_design<S, order>::from_spec({corner, response});
                    if (design.has_value()) {
                        const bool high = response == butterworth_response::highpass;
                        own.take(cuts_support::from_the_formula(*design, order, high, corner), order, high, corner);
                    }
                    else {
                        std::printf("refused: order %zu at %.17g\n", order, corner);
                    }
                }
            }
            by_order[order] = own.most;
            if (own.most > all.most) {
                all = own;
            }
        });
        say(format, what, all);
        std::printf("      by order, 1 to 16:");
        for (std::size_t n = 1; n <= 16; ++n) {
            std::printf(" %.2g", by_order[n]);
        }
        std::printf("\n");
    }

    /// dB from the double design over the passband, at the format's two ends and then over the draws.
    template <typename S>
    void from_double(const char* format, long corners, std::uint64_t seed) {
        const double           lowest = catenae::min_frequency<S>;
        worst                  ends;
        worst                  drawn;
        std::array<double, 17> by_order{};
        cuts_support::each_order<16>([&](auto n) {
            constexpr std::size_t       order = decltype(n)::value;
            cuts_support::corner_source source(lowest, seed * 1000 + order);
            const auto read = [](double corner, butterworth_response response, int steps, worst& into) {
                const auto fixed = butterworth_design<S, order>::from_spec({corner, response});
                const auto exact = butterworth_design<double, order>::from_spec({corner, response});
                if (!fixed.has_value() || !exact.has_value()) {
                    return 0.0;
                }
                const bool high = response == butterworth_response::highpass;
                const auto r    = cuts_support::decibels_between(*fixed, *exact, high, corner, steps);
                into.take(r, order, high, corner);
                return r.most;
            };
            for (const butterworth_response response : k_responses) {
                for (const double corner : {lowest, 0.5 - lowest}) {
                    by_order[order] = std::max(by_order[order], read(corner, response, 1024, ends));
                }
            }
            for (long i = 0; i < corners; ++i) {
                const double corner = source.next();
                for (const butterworth_response response : k_responses) {
                    static_cast<void>(read(corner, response, 20, drawn));
                }
            }
        });
        say(format, "dB from double at its two ends", ends);
        std::printf("      by order, 1 to 16:");
        for (std::size_t n = 1; n <= 16; ++n) {
            std::printf(" %.4f", by_order[n]);
        }
        std::printf("\n");
        say(format, "dB from double anywhere", drawn);
    }

    template <typename S>
    void survey(const char* format, long corners, std::uint64_t seed) {
        from_formula<S>(format, "from its lowest corner", catenae::min_frequency<S>, corners, seed);
        if (catenae::min_frequency<S> < 1e-3) {
            from_formula<S>(format, "from 1e-3 of the rate", 1e-3, corners, seed);
        }
    }

} // namespace


int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: %s CORNERS SEED\n", argv[0]);
        return 2;
    }
    const long corners = std::strtol(argv[1], nullptr, 10);
    const auto seed    = static_cast<std::uint64_t>(std::strtoull(argv[2], nullptr, 10));
    survey<float>("float", corners, seed);
    survey<double>("f64", corners, seed);
    survey<catenae::q15>("q15", corners, seed);
    survey<catenae::q31>("q31", corners, seed);
    from_double<catenae::q15>("q15", corners, seed);
    from_double<catenae::q31>("q31", corners, seed);
    return 0;
}
