/// @file rows_survey.cpp
/// @brief The wide runs behind a caller's own rows: where the band read everywhere is floored, how near the
/// rows' scan comes to a dense search, what the biquad's guard lets through, and the round trip.
///
///   catenae_rows_survey floor                   the floor, over the library's own designs
///   catenae_rows_survey cascades COUNT SEED     COUNT cascades of each of three kinds
///   catenae_rows_survey sections COUNT SEED     COUNT single rows, poles and zeros drawn apart
///   catenae_rows_survey guard COUNT SEED        COUNT rows of two real poles, one far under the format's lowest
///   catenae_rows_survey trip COUNT SEED         the rows of COUNT specs a format, given back
///
/// `floor` takes each design of a grid of specs and, for floors from none to 1e-4 of the largest
/// power gain, reads the deviation its words state beside a dense search of the same design in
/// `double`, everywhere and with no floor. A floor is right where no format's words state much more
/// than the exact design's deviation, and none states less. `cascades` and `sections` read random
/// sections by the designers' scan (`latency_scan.h`) and by the rows' (`rows_scan.h`), each beside
/// a dense search: 200 points to the octave from 1e-5 to 1e5 of the tangent, and 400 either side of
/// each corner over four of its widths. `guard` makes each row in `double` and in `float` and reads
/// the two designs' gains, 96 points to the octave, where the `double` one's is within 40 dB of its
/// largest. `trip` returns 1 where rows that are made give another design than their spec's.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <type_traits>
#include <vector>

#include "catenae/biquad_design.h"
#include "catenae/loudness_design.h"
#include "catenae/response.h"
#include "catenae/svf_design.h"
#include "rows_scan.h"

namespace {

    namespace cd = catenae::detail;
    using catenae::biquad_design;
    using catenae::biquad_response;
    using catenae::biquad_spec;
    using catenae::latency_band;
    using catenae::span;
    using catenae::svf_design;
    using catenae::svf_response;
    using catenae::svf_spec;

    constexpr double k_pi = 3.141592653589793238462643383279502884;

    /// A linear congruential draw, the same on every host.
    class draw {
      public:
        explicit draw(std::uint64_t seed)
        : m_word(seed * 2654435761U + 7) {}

        double unit() {
            m_word = m_word * 6364136223846793005U + 1442695040888963407U;
            return static_cast<double>(m_word >> 11U) / 9007199254740992.0;
        }

        double between(double low, double high) {
            return low + (high - low) * unit();
        }

        /// Log-evenly from `low` to `high`.
        double octaves(double low, double high) {
            return low * std::pow(high / low, unit());
        }

        unsigned below(unsigned count) {
            return static_cast<unsigned>(unit() * count);
        }

      private:
        std::uint64_t m_word;
    };

    // --- The dense search -----------------------------------------------------------------------

    template <typename R>
    std::vector<double> dense_points(span<const cd::s_section<R>> sections, double step) {
        std::vector<double> xs;
        for (double x = 1e-5; x < 1e5; x *= step) {
            xs.push_back(x);
        }
        for (const cd::s_section<R>& s : sections) {
            for (const cd::s_quadratic<R>& q : {s.n, s.d}) {
                const double product = static_cast<double>(q[0]) * static_cast<double>(q[2]);
                if (!(product > 0.0)) {
                    continue;
                }
                const double x0    = std::sqrt(static_cast<double>(q[0]) / static_cast<double>(q[2]));
                const double width = std::fmin(1.0, std::fabs(static_cast<double>(q[1])) / std::sqrt(product));
                for (int a = -400; a <= 400; ++a) {
                    xs.push_back(x0 * std::exp(width * a / 100.0));
                }
            }
        }
        return xs;
    }

    /// The largest departure from `nominal` over those points, DC and Nyquist, where the power gain
    /// is at least `fraction` of its largest over them.
    template <typename R>
    double dense_deviation(span<const cd::s_section<R>> sections, double nominal, double fraction, double step) {
        const std::vector<double>           xs = dense_points<R>(sections, step);
        std::vector<cd::section_reading<R>> read;
        double                              most = 0.0;
        const auto                          add  = [&](cd::response_point<R> at) {
            read.push_back(cd::scan_read(sections, at));
            most = std::fmax(most, static_cast<double>(read.back().power));
        };
        add(cd::k_scan_dc<R>);
        add(cd::k_scan_nyquist<R>);
        for (const double x : xs) {
            add(cd::scan_point(static_cast<R>(x)));
        }
        double worst = 0.0;
        for (const cd::section_reading<R>& r : read) {
            if (static_cast<double>(r.power) >= fraction * most) {
                worst = std::fmax(worst, std::fabs(static_cast<double>(r.delay) - nominal));
            }
        }
        return worst;
    }

    // --- What the designers read ----------------------------------------------------------------

    struct asked {
        double       reference;
        latency_band band;
    };

    asked asked_of(const biquad_spec& spec) {
        const cd::latency_reference at = cd::cookbook_reference(spec);
        return {at.frequency, at.everywhere ? latency_band::everywhere : latency_band::passband};
    }

    template <typename S>
    asked asked_of(const svf_spec<S>& spec) {
        const svf_response r     = spec.response;
        const bool         every = r == svf_response::allpass || r == svf_response::bell || r == svf_response::low_shelf
                           || r == svf_response::high_shelf;
        const bool corner =
            r == svf_response::bandpass || (r == svf_response::morph && static_cast<double>(spec.position) <= 0.5);
        return {r == svf_response::highpass ? 0.5 : (corner ? static_cast<double>(spec.frequency) : 0.0),
                every ? latency_band::everywhere : latency_band::passband};
    }

    /// A biquad design's sections as the scan reads them.
    template <typename S, std::size_t K>
    std::array<cd::s_section<double>, K> sections_of(const biquad_design<S, K>& design) {
        using word = typename biquad_design<S, K>::coefficient_type;
        std::array<cd::s_section<double>, K> out{};
        for (std::size_t k = 0; k < K; ++k) {
            out[k] = cd::section_of<double, word>(design.table()[k]);
        }
        return out;
    }

    template <typename S, std::size_t K>
    std::array<cd::s_section<cd::svf_real_t<S>>, K> svf_sections_of(const svf_design<S, K>& design) {
        using word = typename svf_design<S, K>::word_type;
        std::array<cd::s_section<cd::svf_real_t<S>>, K> out{};
        for (std::size_t k = 0; k < K; ++k) {
            out[k] = cd::section_of_svf<cd::svf_real_t<S>, word>(design.rows()[k], design.derived()[k]);
        }
        return out;
    }

    // --- The floor ------------------------------------------------------------------------------

    constexpr std::array<double, 8> k_floors{0.0, 1e-16, 1e-14, 1e-12, 1e-10, 1e-8, 1e-6, 1e-4};

    struct floors {
        int                                 designs = 0;
        std::array<int, k_floors.size()>    over{};
        std::array<int, k_floors.size()>    twice{};
        std::array<int, k_floors.size()>    under{};
        std::array<double, k_floors.size()> most{};
        std::array<double, k_floors.size()> least{};
    };

    /// `held`'s deviation by each floor, as a part of `exact`'s by a dense search with none.
    template <typename R, std::size_t K>
    void floor_of(floors& t, const std::array<cd::s_section<R>, K>& held,
                  const std::array<cd::s_section<double>, K>& exact, double reference) {
        const span<const cd::s_section<double>> wide(exact);
        const double                            nominal = cd::scan_delay(wide, cd::response_point_of(reference));
        const double                            dense   = dense_deviation<double>(wide, nominal, 0.0, 1.01);
        if (!(dense > 1e-3)) {
            return;
        }
        ++t.designs;
        for (std::size_t f = 0; f < k_floors.size(); ++f) {
            const catenae::stage_latency latency =
                cd::rows_scanned<K, R>(span<const cd::s_section<R>>(held),
                                       cd::response_point_of(static_cast<R>(reference)), static_cast<R>(k_floors[f]));
            const double ratio = static_cast<double>(latency.deviation) / dense;
            t.over[f] += ratio > 1.05 ? 1 : 0;
            t.twice[f] += ratio > 2.0 ? 1 : 0;
            t.under[f] += ratio < 0.95 ? 1 : 0;
            t.most[f]  = std::fmax(t.most[f], ratio);
            t.least[f] = t.designs == 1 ? ratio : std::fmin(t.least[f], ratio);
        }
    }

    void show(const char* what, const floors& t) {
        std::printf("%s: %d designs\n", what, t.designs);
        for (std::size_t f = 0; f < k_floors.size(); ++f) {
            std::printf("  floor %-5g  over 1.05: %4d  over 2: %4d  most %-10.5g  under 0.95: %4d  least %.5g\n",
                        k_floors[f], t.over[f], t.twice[f], t.most[f], t.under[f], t.least[f]);
        }
    }

    constexpr std::array<double, 19> k_grid_frequencies{1e-5, 3e-5, 1e-4, 3e-4, 1e-3, 3e-3, 0.01, 0.03, 0.05, 0.1,
                                                        0.15, 0.2,  0.25, 0.3,  0.35, 0.4,  0.45, 0.49, 0.499};
    constexpr std::array<double, 9>  k_grid_qs{0.1, 0.3, 0.5, 0.70710678, 1.0, 2.0, 4.0, 10.0, 40.0};
    constexpr std::array<double, 5>  k_grid_gains{-24.0, -6.0, -1.0, 3.0, 12.0};

    /// Every frequency and Q of the grid, and every gain for a response that reads one.
    template <typename Visit>
    void for_each_point(bool gained, Visit&& visit) {
        for (const double f : k_grid_frequencies) {
            for (const double q : k_grid_qs) {
                for (std::size_t g = 0; g < (gained ? k_grid_gains.size() : 1); ++g) {
                    visit(f, q, k_grid_gains[g]);
                }
            }
        }
    }

    template <typename S>
    void floor_of_cookbook(const char* what) {
        floors t;
        for (unsigned r = 0; r < 9; ++r) {
            const auto response = static_cast<biquad_response>(r);
            const bool gained   = response == biquad_response::peaking || response == biquad_response::low_shelf
                                || response == biquad_response::high_shelf;
            for_each_point(gained, [&](double f, double q, double g) {
                const biquad_spec spec{response, f, q, g};
                const auto        held  = biquad_design<S>::from_spec(spec);
                const auto        exact = biquad_design<double>::from_spec(spec);
                if (held && exact) {
                    floor_of<double, 1>(t, sections_of(*held), sections_of(*exact), asked_of(spec).reference);
                }
            });
        }
        show(what, t);
    }

    template <typename S, std::size_t Order>
    void floor_of_order(floors& t) {
        for (const double f : k_grid_frequencies) {
            const auto held  = catenae::butterworth_design<S, Order>::from_spec({f});
            const auto exact = catenae::butterworth_design<double, Order>::from_spec({f});
            if (held && exact) {
                floor_of<double, Order / 2>(t, sections_of<S, Order / 2>(*held), sections_of<double, Order / 2>(*exact),
                                            0.0);
            }
        }
    }

    template <typename S>
    void floor_of_butterworths(const char* what) {
        floors t;
        floor_of_order<S, 2>(t);
        floor_of_order<S, 4>(t);
        floor_of_order<S, 8>(t);
        floor_of_order<S, 16>(t);
        show(what, t);
    }

    template <typename S>
    svf_spec<S> svf_spec_of(svf_response response, double f, double q, double g, double position) {
        using real = cd::svf_real_t<S>;
        return svf_spec<S>{}
            .with_response(response)
            .with_frequency(static_cast<real>(f))
            .with_q(static_cast<real>(q))
            .with_gain_db(static_cast<real>(g))
            .with_position(static_cast<real>(position));
    }

    template <typename S, std::size_t K>
    void floor_of_svfs_of(floors& t) {
        for (unsigned r = 0; r < 10; ++r) {
            const auto response = static_cast<svf_response>(r);
            const bool gained   = response == svf_response::bell || response == svf_response::low_shelf
                                || response == svf_response::high_shelf || response == svf_response::morph;
            for_each_point(gained, [&](double f, double q, double g) {
                const double position = (g + 24.0) / 36.0;
                const auto   spec     = svf_spec_of<S>(response, f, q, g, position);
                const auto   held     = svf_design<S, K>::from_spec(spec);
                const auto   exact = svf_design<double, K>::from_spec(svf_spec_of<double>(response, f, q, g, position));
                if (held && exact) {
                    floor_of<cd::svf_real_t<S>, K>(t, svf_sections_of(*held), svf_sections_of(*exact),
                                                   asked_of(spec).reference);
                }
            });
        }
    }

    template <typename S>
    void floor_of_svfs(const char* what) {
        floors t;
        floor_of_svfs_of<S, 1>(t);
        floor_of_svfs_of<S, 2>(t);
        floor_of_svfs_of<S, 4>(t);
        show(what, t);
    }

    int survey_floor() {
        std::printf("the words' stated deviation as a part of the exact design's, by the band's floor (a power)\n");
        floor_of_cookbook<catenae::q31>("biquad, cookbook sections, q31 and Q4.27 alike");
        floor_of_cookbook<catenae::q15>("biquad, cookbook sections, q15");
        floor_of_cookbook<float>("biquad, cookbook sections, float");
        floor_of_cookbook<double>("biquad, cookbook sections, double");
        floor_of_butterworths<catenae::q31>("biquad, Butterworths of 2, 4, 8 and 16, q31");
        floor_of_butterworths<catenae::q15>("biquad, Butterworths, q15");
        floor_of_butterworths<float>("biquad, Butterworths, float");
        floor_of_butterworths<double>("biquad, Butterworths, double");
        floor_of_svfs<catenae::q31>("svf of 1, 2 and 4 sections, q31");
        floor_of_svfs<catenae::q15>("svf, q15");
        floor_of_svfs<catenae::q4_27>("svf, Q4.27");
        floor_of_svfs<float>("svf, float");
        floor_of_svfs<double>("svf, double");
        return 0;
    }

    // --- The scans beside a dense search --------------------------------------------------------

    struct shortfall {
        int                count = 0;
        std::array<int, 4> under{}; // 0.99, 0.95, 0.9 and 0.8
        double             least = 1.0;

        void add(double ratio) {
            constexpr std::array<double, 4> k_limits{0.99, 0.95, 0.9, 0.8};
            ++count;
            for (std::size_t i = 0; i < k_limits.size(); ++i) {
                under[i] += ratio < k_limits[i] ? 1 : 0;
            }
            least = std::fmin(least, ratio);
        }

        void show(const char* what) const {
            std::printf("  %-22s %7d: under 0.99 %5d, 0.95 %5d, 0.9 %5d, 0.8 %5d; least %.4f\n", what, count, under[0],
                        under[1], under[2], under[3], least);
        }
    };

    /// Both scans of some sections beside the dense search of them.
    void beside_dense(span<const cd::s_section<double>> sections, double reference, latency_band band,
                      shortfall& designers, shortfall& rows) {
        const auto   at       = cd::response_point_of(reference);
        const double fraction = cd::rows_fraction<double>(band);
        const double dense    = dense_deviation<double>(sections, cd::scan_delay(sections, at), fraction, 1.0035);
        if (!(dense > 0.0)) {
            return;
        }
        const auto by_designers = cd::scanned_latency<8, double>(sections, at, band == latency_band::everywhere);
        const auto by_rows      = cd::rows_scanned<8, double>(sections, at, fraction);
        designers.add(static_cast<double>(by_designers.deviation) / dense);
        rows.add(static_cast<double>(by_rows.deviation) / dense);
    }

    biquad_spec drawn_spec(draw& d, unsigned kind) {
        biquad_spec spec;
        spec.response  = kind == 1 ? static_cast<biquad_response>(d.below(9)) : biquad_response::peaking;
        spec.frequency = d.octaves(1e-3, 0.49);
        spec.q         = kind == 2 ? d.octaves(0.5, 50.0) : d.octaves(0.16, 31.0);
        spec.gain_db   = d.between(-18.0, 18.0);
        return spec;
    }

    /// The first `k` of eight sections drawn from a family's specs, one the designer refuses drawn again.
    std::array<cd::s_section<double>, 8> drawn_sections(draw& d, unsigned kind, std::size_t k) {
        std::array<cd::s_section<double>, 8> sections{};
        for (std::size_t j = 0; j < k;) {
            const auto design = biquad_design<double>::from_spec(drawn_spec(d, kind));
            if (design) {
                sections[j] = sections_of(*design)[0];
                ++j;
            }
        }
        return sections;
    }

    int survey_cascades(int count, std::uint64_t seed) {
        constexpr std::array<const char*, 3> k_names{"two bells", "two to four of any response", "two to eight bells"};
        for (unsigned kind = 0; kind < k_names.size(); ++kind) {
            draw      d(seed + kind);
            shortfall designers;
            shortfall rows;
            for (int i = 0; i < count; ++i) {
                const std::size_t                          k = kind == 0 ? 2U : 2U + d.below(kind == 1 ? 3U : 7U);
                const std::array<cd::s_section<double>, 8> sections = drawn_sections(d, kind, k);
                const double reference = i % 3 == 0 ? 0.0 : (i % 3 == 1 ? 0.5 : d.between(0.0, 0.5));
                beside_dense(span<const cd::s_section<double>>(sections.data(), k), reference,
                             i % 2 == 0 ? latency_band::passband : latency_band::everywhere, designers, rows);
            }
            std::printf("%s, seed %llu\n", k_names[kind], static_cast<unsigned long long>(seed));
            designers.show("the designers' scan");
            rows.show("the rows' scan");
        }
        return 0;
    }

    int survey_sections(int count, std::uint64_t seed) {
        draw      d(seed);
        shortfall designers;
        shortfall rows;
        for (int i = 0; i < count; ++i) {
            const double                 w  = d.octaves(2e-3 * k_pi, 0.98 * k_pi);
            const double                 q  = d.octaves(0.16, 31.0);
            const double                 wz = d.below(2) == 0 ? d.octaves(2e-3 * k_pi, 0.98 * k_pi)
                                                              : std::fmin(0.99 * k_pi, w * std::exp(d.between(-1.5, 1.5) / q));
            const double                 qz = d.octaves(0.16, 160.0) * (d.below(2) == 0 ? 1.0 : -1.0);
            const double                 al = 0.5 * std::sin(w) / q;
            const double                 az = 0.5 * std::sin(wz) / qz;
            const cd::biquad_row<double> row{(1.0 + az) / (1.0 + al), -2.0 * std::cos(wz) / (1.0 + al),
                                             (1.0 - az) / (1.0 + al), -2.0 * std::cos(w) / (1.0 + al),
                                             (1.0 - al) / (1.0 + al)};
            const cd::s_section<double>  section = cd::section_of<double, double>(row);
            beside_dense(span<const cd::s_section<double>>(&section, 1), d.below(2) == 0 ? 0.0 : 0.5,
                         i % 2 == 0 ? latency_band::passband : latency_band::everywhere, designers, rows);
        }
        std::printf("one row, its poles and zeros drawn apart, seed %llu\n", static_cast<unsigned long long>(seed));
        rows.show("the rows' scan");
        return 0;
    }

    // --- The guard ------------------------------------------------------------------------------

    template <typename Design>
    double gain_at(const Design& design, double f) {
        const auto h = catenae::response_at(design, f);
        return std::hypot(h.re, h.im);
    }

    /// The largest difference in dB of two designs' gains where the first's is within 40 dB of its
    /// largest, 96 points to the octave and the corner.
    double apart_db(const biquad_design<double>& wide, const biquad_design<float>& narrow, double corner) {
        std::vector<double> gains;
        std::vector<double> at{0.0, 0.5, corner};
        for (int j = -30 * 96; j <= 12 * 96; ++j) {
            at.push_back(std::atan(std::exp2(j / 96.0)) / k_pi);
        }
        double most = 0.0;
        for (const double f : at) {
            gains.push_back(gain_at(wide, f));
            most = std::fmax(most, gains.back());
        }
        double worst = 0.0;
        for (std::size_t j = 0; j < at.size(); ++j) {
            if (gains[j] >= 0.01 * most) {
                const double there = gain_at(narrow, at[j]);
                worst = std::fmax(worst, there > 0.0 ? std::fabs(20.0 * std::log10(there / gains[j])) : 400.0);
            }
        }
        return worst;
    }

    int survey_guard(int count, std::uint64_t seed) {
        const auto bell   = biquad_design<double>::from_spec({biquad_response::peaking, 1e-4, 2.0, 6.0});
        const auto narrow = biquad_design<float>::from_rows(catenae::biquad_rows<1>{}.with_rows(bell->table()));
        std::printf("a float bell of +6 dB at 1e-4, Q 2: %.3f dB from its rows\n", apart_db(*bell, *narrow, 1e-4));

        draw        c(seed);
        int         bells    = 0;
        int         far      = 0;
        double      furthest = 0.0;
        biquad_spec at;
        for (int i = 0; i < count / 10; ++i) {
            const biquad_spec spec{static_cast<biquad_response>(c.below(9)), c.octaves(1e-4, 1e-3),
                                   c.octaves(0.1, 100.0), c.between(-24.0, 24.0)};
            const auto        wide = biquad_design<double>::from_spec(spec);
            const auto        held =
                wide ? biquad_design<float>::from_rows({wide->table(), 0.0, latency_band::everywhere})
                            : catenae::expected<biquad_design<float>, catenae::status>(catenae::unexpected(wide.error()));
            if (!held) {
                continue;
            }
            ++bells;
            const double db = apart_db(*wide, *held, spec.frequency);
            far += db > 3.0 ? 1 : 0;
            if (db > furthest) {
                furthest = db;
                at       = spec;
            }
        }
        std::printf("%d cookbook sections at 1e-4 to 1e-3, Q 0.1 to 100, made in float: over 3 dB from their rows %d, "
                    "the worst %.2f dB, response %d at %.4g, Q %.4g, gain %.4g dB\n",
                    bells, far, furthest, static_cast<int>(at.response), at.frequency, at.q, at.gain_db);

        draw               d(seed);
        int                made    = 0;
        int                refused = 0;
        std::array<int, 3> past{};
        double             worst = 0.0;
        for (int i = 0; i < count; ++i) {
            // Two real poles by their tangents, one far under the lowest frequency, the geometric mean above it.
            const double                               p1     = d.octaves(1e-8, 3e-4);
            const double                               corner = d.octaves(3.2e-4, 3.2e-2);
            const double                               p2     = corner * corner / p1;
            const double                               d0     = (1.0 + p1) * (1.0 + p2);
            const double                               a1  = ((1.0 + p1) * (p2 - 1.0) + (p1 - 1.0) * (1.0 + p2)) / d0;
            const double                               a2  = (p1 - 1.0) * (p2 - 1.0) / d0;
            const double                               low = corner * corner / d0;
            const std::array<std::array<double, 5>, 3> kinds{{{low, 2.0 * low, low, a1, a2},
                                                              {1.0 / d0, -2.0 / d0, 1.0 / d0, a1, a2},
                                                              {p2 / d0, 0.0, -p2 / d0, a1, a2}}};
            const auto                                 rows = catenae::biquad_rows<1>{}
                                  .with_rows({kinds[static_cast<std::size_t>(i % 3)]})
                                  .with_reference_frequency(i % 3 == 1 ? 0.5 : 0.0);
            const auto wide = biquad_design<double>::from_rows(rows);
            const auto held = biquad_design<float>::from_rows(rows);
            if (!wide || !held) {
                ++refused;
                continue;
            }
            ++made;
            const double db = apart_db(*wide, *held, std::atan(corner) / k_pi);
            past[0] += db > 0.5 ? 1 : 0;
            past[1] += db > 1.593 ? 1 : 0;
            past[2] += db > 3.0 ? 1 : 0;
            worst = std::fmax(worst, db);
        }
        std::printf(
            "%d rows of two real poles, one under the lowest frequency: %d refused, by their tails, and %d made "
            "in float, over 0.5 dB from double %d, over 1.593 dB %d, over 3 dB %d, the worst %.2f dB\n",
            count, refused, made, past[0], past[1], past[2], worst);
        return 0;
    }

    // --- The round trip -------------------------------------------------------------------------

    struct trips {
        int made    = 0;
        int guarded = 0;
        int longer  = 0;
        int other   = 0;

        bool show(const char* what) const {
            std::printf("  %-28s %6d made; %4d refused by the guard, %4d by their tail; %d not the same\n", what, made,
                        guarded, longer, other);
            return other == 0;
        }
    };

    template <typename Design>
    bool same_numbers(const Design& a, const Design& b) {
        const catenae::stage_latency x = a.latency();
        const catenae::stage_latency y = b.latency();
        const float                  p = a.flush_residue();
        const float                  q = b.flush_residue();
        return std::memcmp(&x, &y, sizeof x) == 0 && std::memcmp(&p, &q, sizeof p) == 0
               && a.tail_frames() == b.tail_frames() && a.practical_tail_frames() == b.practical_tail_frames();
    }

    template <typename Design, typename Result>
    void trip(trips& t, const Design& spec, const Result& rows, bool same_words) {
        ++t.made;
        if (!rows) {
            const bool longer = spec.tail_frames() >= cd::k_rows_tail_limit;
            t.longer += longer ? 1 : 0;
            t.guarded += longer ? 0 : 1;
            return;
        }
        t.other += same_words && same_numbers(spec, *rows) ? 0 : 1;
    }

    template <typename S>
    bool trip_cookbook(const char* what, int count, std::uint64_t seed) {
        draw  d(seed);
        trips shelves;
        trips others;
        for (int i = 0; i < count; ++i) {
            const biquad_spec spec{static_cast<biquad_response>(d.below(9)), d.octaves(1e-5, 0.4999),
                                   d.octaves(0.05, 100.0), d.between(-30.0, 30.0)};
            const auto        design = biquad_design<S>::from_spec(spec);
            const auto        exact  = biquad_design<double>::from_spec(spec);
            if (!design || !exact) {
                continue;
            }
            const asked at   = asked_of(spec);
            const auto  back = biquad_design<S>::from_rows({exact->table(), at.reference, at.band});
            const bool  shelf =
                spec.response == biquad_response::low_shelf || spec.response == biquad_response::high_shelf;
            trip(shelf ? shelves : others, *design, back,
                 back && back->table() == design->table() && back->gain_shift() == design->gain_shift());
        }
        std::printf("%s\n", what);
        const bool ok = shelves.show("cookbook shelves");
        return others.show("the cookbook's others") && others.guarded == 0 && ok;
    }

    template <typename S, std::size_t K>
    bool trip_svf(const char* what, int count, std::uint64_t seed) {
        using words = std::conditional_t<std::is_same<S, double>::value, double, float>;
        draw  d(seed);
        trips t;
        for (int i = 0; i < count; ++i) {
            const auto   response = static_cast<svf_response>(d.below(10));
            const double f        = d.octaves(1e-5, 0.4999);
            const double q        = d.octaves(0.05, 100.0);
            const double g        = d.between(-30.0, 30.0);
            const double position = d.unit();
            const auto   spec     = svf_spec_of<S>(response, f, q, g, position);
            const auto   design   = svf_design<S, K>::from_spec(spec);
            const auto   exact    = svf_design<words, K>::from_spec(svf_spec_of<words>(response, f, q, g, position));
            if (!design || !exact) {
                continue;
            }
            const asked at = asked_of(spec);
            const auto  back =
                svf_design<S, K>::from_rows(catenae::svf_rows<S, K>{}
                                                .with_rows(exact->rows())
                                                .with_reference_frequency(static_cast<words>(at.reference))
                                                .with_band(at.band));
            trip(t, *design, back, back && back->rows() == design->rows() && back->derived() == design->derived());
        }
        return t.show(what) && t.guarded == 0;
    }

    int survey_trip(int count, std::uint64_t seed) {
        std::printf("from_spec()'s own rows given back\n");
        bool ok = trip_cookbook<double>("biquad, double", count, seed);
        ok      = trip_cookbook<float>("biquad, float", count, seed) && ok;
        ok      = trip_cookbook<catenae::q15>("biquad, q15", count, seed) && ok;
        ok      = trip_cookbook<catenae::q31>("biquad, q31", count, seed) && ok;
        ok      = trip_cookbook<catenae::q4_27>("biquad, Q4.27", count, seed) && ok;
        std::printf("svf\n");
        ok = trip_svf<double, 1>("double, 1 section", count, seed) && ok;
        ok = trip_svf<double, 4>("double, 4", count, seed) && ok;
        ok = trip_svf<float, 1>("float, 1", count, seed) && ok;
        ok = trip_svf<float, 2>("float, 2", count, seed) && ok;
        ok = trip_svf<float, 4>("float, 4", count, seed) && ok;
        ok = trip_svf<catenae::q15, 1>("q15, 1", count, seed) && ok;
        ok = trip_svf<catenae::q31, 1>("q31, 1", count / 4, seed) && ok;
        ok = trip_svf<catenae::q4_27, 2>("Q4.27, 2", count / 4, seed) && ok;
        return ok ? 0 : 1;
    }

} // namespace


int main(int argc, char** argv) {
    const char*         mode  = argc > 1 ? argv[1] : "";
    const int           count = argc > 2 ? std::atoi(argv[2]) : 1000;
    const std::uint64_t seed  = argc > 3 ? std::strtoull(argv[3], nullptr, 10) : 1;
    if (std::strcmp(mode, "floor") == 0) {
        return survey_floor();
    }
    if (std::strcmp(mode, "cascades") == 0) {
        return survey_cascades(count, seed);
    }
    if (std::strcmp(mode, "sections") == 0) {
        return survey_sections(count, seed);
    }
    if (std::strcmp(mode, "guard") == 0) {
        return survey_guard(count, seed);
    }
    if (std::strcmp(mode, "trip") == 0) {
        return survey_trip(count, seed);
    }
    std::printf("usage: catenae_rows_survey floor | cascades | sections | guard | trip [COUNT [SEED]]\n");
    return 2;
}
