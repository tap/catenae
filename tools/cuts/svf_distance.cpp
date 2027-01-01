/// @file svf_distance.cpp
/// @brief How far the words of an svf's cut stand from the Butterworth's formula, the most over corners a seed draws.
///
///   catenae_svf_distance CORNERS SEED
///
/// For each format it draws CORNERS corners for every order from 1 to 8 of four sections and both
/// responses, half of them within an octave of the range's ends, and reads each design's magnitude by
/// `response_at()` at twenty frequencies placed by its corner's tangent: first the designs `from_spec()` makes at
/// the corner (a 25th as many in fixed point, whose designs count their sums and their residue), then one design
/// over the format's range, its corner each of the draws given as a control. A line is the largest departure
/// and the design that made it, then each order's. What the requirements quote is `50000 1`; CTest's battery
/// takes a sample.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include "catenae/response.h"
#include "catenae/sample_format.h"
#include "catenae/svf_controlled_design.h"
#include "catenae/svf_design.h"
#include "cuts_support.h"
#include "svf_cuts_support.h"

namespace {

    using catenae::svf_response;
    using svf_cuts_support::cut;
    using svf_cuts_support::real_of;

    /// The largest departure there has been, and the design it is of.
    struct worst {
        double        most     = 0.0;
        std::uint32_t order    = 0;
        bool          highpass = false;
        double        corner   = 0.0;
        double        at       = 0.0;

        void take(const cuts_support::reading& r, std::uint32_t n, bool high, double c) {
            if (r.most > most) {
                *this = {r.most, n, high, c, r.at};
            }
        }
    };

    void say(const char* format, const char* what, const std::array<worst, 9>& own, long refused) {
        const worst& w =
            *std::max_element(own.begin(), own.end(), [](const worst& a, const worst& b) { return a.most < b.most; });
        std::printf("%-5s %-15s %.4g: order %u %s at %.17g, read at %.9g; refused %ld\n      by order, 1 to 8:", format,
                    what, w.most, static_cast<unsigned>(w.order), w.highpass ? "high-pass" : "low-pass", w.corner, w.at,
                    refused);
        for (std::size_t n = 1; n <= 8; ++n) {
            std::printf(" %.3g", own[n].most);
        }
        std::printf("\n");
        std::fflush(stdout);
    }

    /// How far a magnitude stands from the formula's, the largest gain 1: the most over frequencies placed by the
    /// corner's tangent, from DC to Nyquist. `at` reads a design's response at a frequency.
    template <typename At>
    cuts_support::reading from_the_formula(const At& at, std::uint32_t order, bool highpass, double corner) {
        cuts_support::reading r;
        const double          t = std::tan(cuts_support::k_pi * corner);
        for (const double ratio : {0.0, 0.01, 0.02, 0.1,  0.25, 0.5, 0.7, 0.8,  0.9,   0.95,
                                   1.0, 1.05, 1.1,  1.25, 1.4,  2.0, 4.0, 10.0, 100.0, 1e300}) {
            const double f    = ratio > 1e299 ? 0.5 : std::atan(ratio * t) / cuts_support::k_pi;
            const auto   h    = at(f);
            const double want = std::sqrt(cuts_support::butterworth_power(order, highpass, corner, f));
            const double off  = std::fabs(std::hypot(h.re, h.im) - want);
            if (off > r.most) {
                r = {off, f};
            }
        }
        return r;
    }

    /// One format's largest departures by order, designed and under a control, and what was refused.
    struct findings {
        std::array<worst, 9> designed{};
        std::array<worst, 9> controlled{};
        long                 refused  = 0;
        long                 no_range = 0;
    };

    /// The design made at a corner.
    template <typename S>
    void read_designed(real_of<S> corner, svf_response response, std::uint32_t order, findings& into) {
        const auto spec   = cut<S>(0.0, response, order).with_frequency(corner);
        const auto design = catenae::svf_design<S, 4>::from_spec(spec);
        if (!design.has_value()) {
            ++into.refused;
            return;
        }
        const bool   high = response == svf_response::highpass;
        const double at   = static_cast<double>(corner);
        const auto   read = [&design](double f) { return catenae::response_at(*design, f); };
        into.designed[order].take(from_the_formula(read, order, high, at), order, high, at);
    }

    /// One order and response at the corners drawn: a design at each, and one over the range with each as its control.
    template <typename S>
    void survey_cut(svf_response response, std::uint32_t order, long corners, std::uint64_t seed, findings& into) {
        const long   designs = catenae::format_traits<S>::is_fixed_point ? corners / 25 : corners;
        const double lowest  = static_cast<double>(catenae::svf_min_frequency<S>);
        const double highest = svf_cuts_support::highest_corner<S>(order);
        const bool   high    = response == svf_response::highpass;
        const auto   ranged  = catenae::svf_controlled_design<S, 4>::from_spec(
            cut<S>(0.01, response, order), {catenae::svf_min_frequency<S>, static_cast<real_of<S>>(highest)});
        into.no_range += ranged.has_value() ? 0 : 1;
        cuts_support::corner_source source(lowest, seed * 1000 + order);
        for (long i = 0; i < corners; ++i) {
            const double drawn  = source.next(); // mirrored toward Nyquist, which is here the highest corner
            const double within = drawn > 0.25 ? highest - ((0.5 - drawn) - lowest) : drawn;
            const auto   corner = static_cast<real_of<S>>(std::min(highest, std::max(lowest, within)));
            if (i < designs) {
                read_designed<S>(corner, response, order, into);
            }
            if (ranged.has_value()) {
                const auto   control = svf_cuts_support::control_of<S>(static_cast<double>(corner));
                const double asked   = svf_cuts_support::corner_of<S>(control);
                const auto   read    = [&ranged, control](double f) {
                    return catenae::response_at(*ranged, catenae::at_control(control), f);
                };
                into.controlled[order].take(from_the_formula(read, order, high, asked), order, high, asked);
            }
        }
    }

    template <typename S>
    void survey(const char* format, long corners, std::uint64_t seed) {
        findings found;
        for (std::uint32_t order = 1; order <= 8; ++order) {
            for (const svf_response response : svf_cuts_support::k_responses) {
                survey_cut<S>(response, order, corners, seed, found);
            }
        }
        say(format, "designed", found.designed, found.refused);
        say(format, "under a control", found.controlled, found.no_range);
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
    return 0;
}
