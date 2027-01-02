/// @file rows_survey.cpp
/// @brief The wide runs behind a caller's own rows: where the band read everywhere is floored, how near the
/// rows' scan comes to a dense search, what the biquad's guard lets through, and the round trip.
///
///   catenae_rows_survey floor                   the floor, over the library's own designs
///   catenae_rows_survey cascades COUNT SEED     COUNT cascades of each of three kinds
///   catenae_rows_survey sections COUNT SEED     COUNT single rows, poles and zeros drawn apart
///   catenae_rows_survey guard COUNT SEED        COUNT rows of two real poles, one far under the format's lowest
///   catenae_rows_survey trip COUNT SEED         the rows of COUNT specs a format, given back
///   catenae_rows_survey near COUNT SEED         COUNT rows a format and decade, their poles near the circle
///   catenae_rows_survey between COUNT SEED      what the search passes the points by, of designers' cascades
///   catenae_rows_survey joints COUNT SEED       COUNT q31 cascades of two to five, each joint's peak searched
///   catenae_rows_survey tails COUNT SEED        COUNT double designs, their tails by the search alone
///
/// `floor` takes each design of a grid of specs and, for floors from none to 1e-4 of the largest
/// power gain, reads the deviation its words state beside a dense search of the same design in
/// `double`, everywhere and with no floor. A floor is right where no format's words state much more
/// than the exact design's deviation, and none states less. `cascades` and `sections` read random
/// sections by the designers' scan (`latency_scan.h`) and by the rows' (`rows_scan.h`), each beside
/// a dense search: 200 points to the octave from 1e-5 to 1e5 of the tangent, and 400 either side of
/// each corner over four of its widths. `guard` makes each row in `double` and in `float` and reads
/// the two designs' gains, 96 points to the octave, where the `double` one's is within 40 dB of its
/// largest, and a tenth as many q31 cascades of two the same way. `trip` returns 1 where rows that are
/// made give another design than their spec's, and `joints` where a joint of a cascade's words peaks
/// past 4 full scales; it prints the same of one row, which can.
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

    /// The largest gain over the band's floor of a point that departs further than `stated` and a
    /// twentieth: of a resonance the scan left out, its top's.
    double top_left_out(span<const cd::s_section<double>> sections, double nominal, double fraction, double stated) {
        double most = std::fmax(cd::scan_power(sections, cd::k_scan_dc<double>),
                                cd::scan_power(sections, cd::k_scan_nyquist<double>));
        double top  = 0.0;
        for (const double x : dense_points<double>(sections, 1.0035)) {
            const auto read = cd::scan_read(sections, cd::scan_point(x));
            most            = std::fmax(most, read.power);
            if (std::fabs(read.delay - nominal) > 1.05 * stated) {
                top = std::fmax(top, read.power);
            }
        }
        return top / (fraction * most);
    }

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
        const double short_of = static_cast<double>(by_rows.deviation) / dense;
        rows.add(short_of);
        if (sections.size() > 1 && short_of < 0.95) {
            std::printf(
                "  a tie: %.4f of the dense search's, its top at %.6f of the band's floor\n", short_of,
                top_left_out(sections, cd::scan_delay(sections, at), fraction, static_cast<double>(by_rows.deviation)));
        }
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

        // And rows of the state-variable filter in float, their mixes drawn too.
        shortfall svfs;
        draw      e(seed);
        for (int i = 0; i < count; ++i) {
            const auto word = [&e](double low, double high) { return static_cast<float>(e.between(low, high)); };
            const auto k    = static_cast<float>(e.octaves(0.0101, 15.9));
            const auto g    = static_cast<float>(e.octaves(3.4e-4, 2980.0));
            std::array<float, 5> row{g, k, 1.0f, 0.0f, 0.0f};
            switch (i % 3) {
            case 0:
                row[2] = word(-2.0, 2.0);
                row[3] = word(-2.0, 2.0);
                row[4] = word(-2.0, 2.0);
                break;
            case 1:
                row[3] = k * word(-0.9, 3.0);
                break;
            default:
                row[2] = static_cast<float>(e.below(2));
                row[3] = static_cast<float>(e.below(2));
                row[4] = static_cast<float>(e.below(2));
                break;
            }
            const auto band   = e.below(2) == 0 ? latency_band::passband : latency_band::everywhere;
            const auto design = svf_design<float, 1>::from_rows({{row}, 0.0f, band, 0});
            if (!design) {
                continue;
            }
            const std::array<double, 5> wide{static_cast<double>(row[0]), static_cast<double>(row[1]),
                                             static_cast<double>(row[2]), static_cast<double>(row[3]),
                                             static_cast<double>(row[4])};
            const auto section = cd::section_of_svf<double, double>(wide, cd::svf_derived(wide[0], wide[1]));
            const span<const cd::s_section<double>> one(&section, 1);
            const double dense = dense_deviation<double>(one, cd::scan_delay(one, cd::k_scan_dc<double>),
                                                         cd::rows_fraction<double>(band), 1.0035);
            if (dense > 1e-3) {
                svfs.add(static_cast<double>(design->latency().deviation) / dense);
            }
        }
        std::printf("one row of the state-variable filter in float, its mixes drawn\n");
        svfs.show("the rows' scan");
        return 0;
    }

    // --- Poles near the circle ------------------------------------------------------------------

    /// A row whose poles are complex, 1 less their radius log-even in a decade from `low`.
    std::array<double, 5> row_near(draw& d, double low) {
        const double margin = d.octaves(low, 10.0 * low);
        const double radius = 1.0 - margin;
        const double angle  = d.between(0.02, 3.1);
        const double gain   = d.below(2) == 0 ? margin : d.octaves(0.05, 1.0);
        const double zero   = d.below(3) == 0 ? 0.0 : d.between(0.9, 1.0) * radius;
        return {gain, -2.0 * gain * zero * std::cos(angle), gain * zero * zero, -2.0 * radius * std::cos(angle),
                radius * radius};
    }

    template <typename S, std::size_t K>
    void near_of(const char* what, int count, std::uint64_t seed) {
        std::printf("%s\n", what);
        for (int decade = -9; decade < -4; ++decade) {
            draw      d(seed + static_cast<std::uint64_t>(-decade));
            shortfall rows;
            for (int i = 0; i < count; ++i) {
                catenae::biquad_rows<K> given;
                for (std::array<double, 5>& row : given.rows) {
                    row = row_near(d, std::pow(10.0, decade));
                }
                given.band        = i % 2 == 0 ? latency_band::everywhere : latency_band::passband;
                const auto design = biquad_design<S, K>::from_rows(given);
                if (!design) {
                    continue;
                }
                const auto   sections = sections_of(*design);
                const auto   all      = span<const cd::s_section<double>>(sections.data(), K);
                const double dense    = dense_deviation<double>(all, cd::scan_delay(all, cd::k_scan_dc<double>),
                                                                cd::rows_fraction<double>(given.band), 1.05);
                rows.add(static_cast<double>(design->latency().deviation) / dense);
            }
            std::array<char, 40> name{};
            std::snprintf(name.data(), name.size(), "1e%d to 1e%d", decade, decade + 1);
            rows.show(name.data());
        }
    }

    int survey_near(int count, std::uint64_t seed) {
        std::printf("the deviation stated beside a dense search, by 1 less the poles' radius\n");
        near_of<double, 1>("one section, double", count, seed);
        near_of<float, 1>("one section, float", count, seed);
        near_of<catenae::q31, 1>("one section, q31", count, seed);
        near_of<catenae::q15, 1>("one section, q15", count, seed);
        near_of<catenae::q31, 2>("two sections, q31", count, seed);
        near_of<double, 2>("two sections, double", count, seed);
        return 0;
    }

    // --- What the search finds past the points --------------------------------------------------

    /// What the walk between the points finds over what it finds at them, and the largest met.
    struct passed {
        double most  = 0.0;
        double f     = 0.0;
        double q     = 0.0;
        int    count = 0;

        template <typename R, std::size_t K>
        void add(const std::array<cd::s_section<R>, K>& sections, double reference, latency_band band, double f_at,
                 double q_at) {
            const span<const cd::s_section<R>> all(sections.data(), K);
            std::array<cd::scan_marks, K>      marks;
            cd::scan_mark(all, marks.data());
            cd::rows_band<R> read = {cd::scan_delay(all, cd::response_point_of(static_cast<R>(reference))), R{0}, R{0},
                                     R{0}, static_cast<R>(cd::rows_closeness(marks.data(), K))};
            cd::rows_walked<K, R>(all, marks.data(), cd::rows_fraction<R>(band), read);
            const double over =
                read.worst > R{0} ? static_cast<double>(read.between) / static_cast<double>(read.worst) : 0.0;
            ++count;
            if (over > most) {
                most = over;
                f    = f_at;
                q    = q_at;
            }
        }

        void show(const char* what) const {
            std::printf("  %-34s %7d: at most %.5f of the points', at %.6g, %.4g\n", what, count, most, f, q);
        }
    };

    template <std::size_t Order>
    void between_butterworths(int count, std::uint64_t seed, const char* what) {
        draw   d(seed);
        passed t;
        for (int i = 0; i < count; ++i) {
            const double f      = d.octaves(1e-5, 0.4999);
            const auto   design = catenae::butterworth_design<double, Order>::from_spec({f});
            if (design) {
                t.add(sections_of(*design), 0.0, latency_band::passband, f, 0.0);
            }
        }
        t.show(what);
    }

    template <typename S, std::size_t K>
    void between_svfs(int count, std::uint64_t seed, const char* what) {
        constexpr std::array<svf_response, 5> k_cascaded{svf_response::lowpass, svf_response::highpass,
                                                         svf_response::bandpass, svf_response::allpass,
                                                         svf_response::morph};
        draw                                  d(seed);
        passed                                t;
        for (int i = 0; i < count; ++i) {
            svf_spec<S>  spec;
            const double f         = d.octaves(1e-4, 0.4999);
            const double resonance = d.unit();
            spec.response          = k_cascaded[d.below(5)];
            spec.frequency         = static_cast<S>(f);
            spec.resonance         = static_cast<S>(resonance);
            spec.position          = static_cast<S>(d.unit());
            const auto design      = svf_design<S, K>::from_spec(spec);
            if (design) {
                const asked at = asked_of(spec);
                t.add(svf_sections_of(*design), at.reference, at.band, f, resonance);
            }
        }
        t.show(what);
    }

    int survey_between(int count, std::uint64_t seed) {
        std::printf("the largest departure found between the points, over the points' own (cutoff, resonance)\n");
        between_butterworths<4>(count, seed, "Butterworths of 4, double");
        between_butterworths<8>(count, seed, "Butterworths of 8, double");
        between_butterworths<16>(count, seed, "Butterworths of 16, double");
        between_svfs<double, 2>(count, seed, "svf of 2, double");
        between_svfs<double, 4>(count, seed, "svf of 4, double");
        between_svfs<float, 2>(count, seed, "svf of 2, float");
        between_svfs<float, 4>(count, seed, "svf of 4, float");
        return 0;
    }

    // --- The joints of a fixed-point cascade ----------------------------------------------------

    /// The largest gain of each partial cascade of the words, over the dense search's points.
    double largest_joint(span<const cd::s_section<double>> sections) {
        std::vector<double> xs   = dense_points<double>(sections, 1.02);
        double              most = 0.0;
        for (std::size_t k = 1; k <= sections.size(); ++k) {
            const span<const cd::s_section<double>> partial(sections.data(), k);
            most = std::fmax(most, cd::scan_power(partial, cd::k_scan_dc<double>));
            most = std::fmax(most, cd::scan_power(partial, cd::k_scan_nyquist<double>));
            for (const double x : xs) {
                most = std::fmax(most, cd::scan_power(partial, cd::scan_point(x)));
            }
        }
        return std::sqrt(most);
    }

    /// A row of a cascade whose joints are searched: a cookbook section at a Q from `least` to `most`,
    /// half of them within an octave or four of the lowest frequency, its numerator at a level under 1.
    /// False where the designer refuses it.
    bool drawn_joint(draw& d, double least, double most, std::array<double, 5>& row) {
        biquad_spec spec;
        spec.response      = d.below(3) == 0 ? static_cast<biquad_response>(d.below(9)) : biquad_response::peaking;
        spec.frequency     = d.octaves(1.05e-4, d.below(2) == 0 ? 2e-3 : 0.45);
        spec.q             = d.octaves(least, most);
        spec.gain_db       = d.between(-24.0, 24.0);
        const auto section = biquad_design<double>::from_spec(spec);
        const auto level   = d.octaves(0.13, 1.0);
        if (!section) {
            return false;
        }
        row = section->table()[0];
        for (std::size_t j = 0; j < 3; ++j) {
            row[j] *= level;
        }
        return true;
    }

    /// The joints of COUNT q31 cascades of K: how many have one that peaks past 4 full scales.
    template <std::size_t K>
    int joints_of(int count, std::uint64_t seed, double least, double most) {
        draw   d(seed);
        int    made  = 0;
        int    past  = 0;
        double worst = 0.0;
        for (int i = 0; i < count; ++i) {
            catenae::biquad_rows<K> given;
            bool                    ok = true;
            for (std::array<double, 5>& row : given.rows) {
                ok = drawn_joint(d, least, most, row) && ok;
            }
            const auto design = biquad_design<catenae::q31, K>::from_rows(given);
            if (!ok || !design) {
                continue;
            }
            ++made;
            const auto   sections = sections_of(*design);
            const double joint    = largest_joint(span<const cd::s_section<double>>(sections.data(), K));
            past += joint > 4.0 ? 1 : 0;
            worst = std::fmax(worst, joint);
        }
        std::printf("  %zu to a cascade, Q %g to %g: %d of %d made; a joint past 4 full scales in %d, the largest "
                    "%.4f\n",
                    K, least, most, made, count, past, worst);
        return past;
    }

    int survey_joints(int count, std::uint64_t seed) {
        std::printf("the largest gain at a joint of a q31 design's words, by a dense search\n");
        int past = joints_of<3>(count, seed, 0.08, 4.0);
        past += joints_of<3>(count, seed, 4.0, 20000.0);
        past += joints_of<2>(count, seed, 4.0, 20000.0);
        past += joints_of<5>(count / 3, seed, 0.3, 100.0);
        // One row is held as from_spec() holds its section, and is no part of what is asked here.
        static_cast<void>(joints_of<1>(count, seed, 0.08, 1000.0));
        static_cast<void>(joints_of<1>(count, seed, 1000.0, 20000.0));
        return past == 0 ? 0 : 1;
    }

    // --- The double designs' exact tails --------------------------------------------------------

    int survey_tails(int count, std::uint64_t seed) {
        draw        d(seed);
        int         made  = 0;
        int         moved = 0;
        double      part  = 0.0;
        std::size_t most  = 0;
        for (int i = 0; i < count; ++i) {
            const biquad_spec spec{static_cast<biquad_response>(d.below(9)), d.octaves(1e-5, 0.4999),
                                   d.octaves(0.05, 100.0), d.between(-30.0, 30.0)};
            const auto        design = biquad_design<double>::from_spec(spec);
            if (!design) {
                continue;
            }
            ++made;
            const std::size_t stated = design->tail_frames();
            const std::size_t alone  = cd::exact_tail_frames<double, 1>(design->table());
            if (alone < stated) {
                ++moved;
                part = std::fmax(part, 1.0 - static_cast<double>(alone) / static_cast<double>(stated));
                most = stated - alone > most ? stated - alone : most;
            }
        }
        std::printf("%d double cookbook designs: the search alone short of the slowest pole's decay in %d, by at most "
                    "%.2f %% and %llu frames\n",
                    made, moved, 100.0 * part, static_cast<unsigned long long>(most));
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
    template <typename Wide, typename Narrow>
    double apart_db(const Wide& wide, const Narrow& narrow, double corner) {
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

    /// q31 cascades of two cookbook sections, the first at a low corner, its numerator scaled to a peak of 1.
    void guard_of_cascades(int count, std::uint64_t seed) {
        draw                       d(seed);
        int                        made  = 0;
        int                        far   = 0;
        double                     worst = 0.0;
        std::array<biquad_spec, 2> at{};
        for (int i = 0; i < count; ++i) {
            std::array<biquad_spec, 2> specs{};
            catenae::biquad_rows<2>    given;
            bool                       ok = true;
            for (std::size_t s = 0; s < 2; ++s) {
                specs[s]        = {static_cast<biquad_response>(d.below(9)), d.octaves(1e-4, s == 0 ? 1e-3 : 0.45),
                                   d.octaves(0.1, 100.0), d.between(-12.0, 12.0)};
                const auto wide = biquad_design<double>::from_spec(specs[s]);
                ok              = ok && wide;
                if (wide) {
                    given.rows[s] = wide->table()[0];
                }
            }
            const auto wide = biquad_design<double, 2>::from_rows(given);
            const auto held = biquad_design<catenae::q31, 2>::from_rows(given);
            if (!ok || !wide || !held) {
                continue;
            }
            ++made;
            const double db = apart_db(*wide, *held, specs[0].frequency);
            far += db > 3.0 ? 1 : 0;
            if (db > worst) {
                worst = db;
                at    = specs;
            }
        }
        std::printf("%d q31 cascades of two, the first at 1e-4 to 1e-3, Q 0.1 to 100: over 3 dB from their rows %d, "
                    "the worst %.2f dB, response %d at %.4g, Q %.4g, before %d at %.4g, Q %.4g\n",
                    made, far, worst, static_cast<int>(at[0].response), at[0].frequency, at[0].q,
                    static_cast<int>(at[1].response), at[1].frequency, at[1].q);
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
        guard_of_cascades(count / 10, seed);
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
            // A cascade is damped by its resonance and one section by its Q.
            const double resonance = K > 1 ? d.unit() * (i % 2 == 0 ? 0.1 : 1.0) : 0.0;
            const auto   spec =
                svf_spec_of<S>(response, f, q, g, position).with_resonance(static_cast<cd::svf_real_t<S>>(resonance));
            const auto design = svf_design<S, K>::from_spec(spec);
            const auto exact  = svf_design<words, K>::from_spec(
                svf_spec_of<words>(response, f, q, g, position).with_resonance(static_cast<words>(resonance)));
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
        ok = trip_svf<float, 3>("float, 3", count, seed) && ok;
        ok = trip_svf<float, 4>("float, 4", count, seed) && ok;
        ok = trip_svf<catenae::q15, 1>("q15, 1", count, seed) && ok;
        ok = trip_svf<catenae::q31, 1>("q31, 1", count / 4, seed) && ok;
        ok = trip_svf<catenae::q4_27, 2>("Q4.27, 2", count / 4, seed) && ok;
        ok = trip_svf<catenae::q15, 3>("q15, 3", count, seed) && ok;
        ok = trip_svf<catenae::q15, 4>("q15, 4", count, seed) && ok;
        ok = trip_svf<catenae::q31, 4>("q31, 4", count / 4, seed) && ok;
        ok = trip_svf<catenae::q4_27, 4>("Q4.27, 4", count / 4, seed) && ok;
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
    if (std::strcmp(mode, "near") == 0) {
        return survey_near(count, seed);
    }
    if (std::strcmp(mode, "between") == 0) {
        return survey_between(count, seed);
    }
    if (std::strcmp(mode, "joints") == 0) {
        return survey_joints(count, seed);
    }
    if (std::strcmp(mode, "tails") == 0) {
        return survey_tails(count, seed);
    }
    std::printf(
        "usage: catenae_rows_survey floor | cascades | sections | guard | trip | near | between | joints | tails "
        "[COUNT [SEED]]\n");
    return 2;
}
