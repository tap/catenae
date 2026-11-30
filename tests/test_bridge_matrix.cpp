/// @file test_bridge_matrix.cpp
/// @brief The coverage matrix's rows through bridge, pinned with catenae's own types
/// (CAT-BRIDGE-CHAIN-002), and the chains' design divisors (CAT-BRIDGE-CHAIN-001).
// Copyright 2026 Timothy Place and the catenae contributors
#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>

#include <gtest/gtest.h>

#include "bridge_matrix_rows.h"
#include "catenae/bridge_chain.h"
#include "catenae/profile.h"

namespace {

    namespace m = catenae_test::bridge_matrix;
    using catenae::ratio_t;

    constexpr std::size_t row_count = sizeof m::rows / sizeof m::rows[0];
    constexpr std::size_t most      = sizeof m::rows[0].tier70 / sizeof m::rows[0].tier70[0];

    /// An exact fraction, reduced.
    struct fraction {
        std::uint64_t num; ///< the numerator
        std::uint64_t den; ///< the denominator
    };

    constexpr std::uint64_t gcd(std::uint64_t a, std::uint64_t b) {
        while (b != 0) {
            const std::uint64_t t = a % b;
            a                     = b;
            b                     = t;
        }
        return a;
    }

    constexpr fraction reduced(std::uint64_t num, std::uint64_t den) {
        const std::uint64_t g = gcd(num, den) == 0 ? 1 : gcd(num, den);
        return {num / g, den / g};
    }

    constexpr fraction plus(fraction a, fraction b) {
        return reduced(a.num * b.den + b.num * a.den, a.den * b.den);
    }

    constexpr fraction times(fraction a, fraction b) {
        return reduced(a.num * b.num, a.den * b.den);
    }

    /// Stage k of a row's chain at a tier, and how many it has.
    template <std::size_t Row, bool Tier120>
    constexpr m::stage stage_at(std::size_t k) {
        return Tier120 ? m::rows[Row].tier120[k] : m::rows[Row].tier70[k];
    }
    template <std::size_t Row, bool Tier120>
    constexpr std::size_t stages_of() {
        return Tier120 ? m::rows[Row].tier120_stages : m::rows[Row].tier70_stages;
    }

    /// Stage K of a row's chain at a tier as catenae's ratio (variable templates, so a pack of K
    /// expands in a template argument list on every compiler).
    template <std::size_t Row, bool Tier120, std::size_t K>
    constexpr std::uint32_t stage_up = stage_at<Row, Tier120>(K).up;
    template <std::size_t Row, bool Tier120, std::size_t K>
    constexpr std::uint32_t stage_down = stage_at<Row, Tier120>(K).down;
    template <std::size_t Row, bool Tier120, std::size_t K>
    using stage_ratio = ratio_t<stage_up<Row, Tier120, K>, stage_down<Row, Tier120, K>>;

    /// A row's chain at a tier, built from its ratios in catenae's types.
    template <std::size_t Row, bool Tier120, typename Profile, typename Index>
    struct row_chain;
    template <std::size_t Row, bool Tier120, typename Profile, std::size_t... K>
    struct row_chain<Row, Tier120, Profile, std::index_sequence<K...>> {
        using rates = catenae::detail::bridge_chain_rates<stage_ratio<Row, Tier120, K>...>;
        using type  = catenae::basic_bridge_chain<double, 1, Profile, stage_ratio<Row, Tier120, K>...>;
    };
    template <std::size_t Row, bool Tier120, typename Profile>
    using row_chain_at = row_chain<Row, Tier120, Profile, std::make_index_sequence<stages_of<Row, Tier120>()>>;

    /// A chain's MACs per output frame per channel: each stage's multiplies per output, carried to
    /// the chain's output rate, summed (SampleRateTap's macs_per_output_exact).
    template <typename Chain>
    struct cost_of;
    template <typename... Ss>
    struct cost_of<catenae::chain<Ss...>> {
        static constexpr fraction macs() {
            constexpr std::size_t                   n     = sizeof...(Ss);
            constexpr std::array<std::uint64_t, n>  each  = {{Ss::macs_per_superblock()...}};
            constexpr std::array<catenae::ratio, n> ratio = {{Ss::rate_ratio...}};
            std::array<fraction, n + 1>             rate{};
            rate[0] = fraction{1, 1};
            for (std::size_t i = 0; i < n; ++i) {
                rate[i + 1] = times(rate[i], fraction{ratio[i].up, ratio[i].down});
            }
            fraction total{0, 1};
            for (std::size_t i = 0; i < n; ++i) {
                const fraction per_output = reduced(each[i], ratio[i].up == 1 ? 1 : ratio[i].up);
                total = plus(total, times(per_output, times(rate[i + 1], fraction{rate[n].den, rate[n].num})));
            }
            return total;
        }
    };

    /// What catenae's own types give for one tier of one row at one profile.
    struct measured {
        catenae::ratio                                          rate;     ///< the chain's ratio
        fraction                                                macs;     ///< MACs per output frame per channel
        catenae::ratio                                          latency;  ///< its exact latency in output frames
        std::size_t                                             stages;   ///< its stages
        std::array<catenae::detail::bridge_chain_divisor, most> divisors; ///< each stage's design divisor
    };

    template <std::size_t Row, bool Tier120, typename Profile>
    constexpr measured measure() {
        using rc    = row_chain_at<Row, Tier120, Profile>;
        using chain = typename rc::type;
        measured out{chain::rate_ratio, cost_of<chain>::macs(), chain::exact_latency, stages_of<Row, Tier120>(), {}};
        constexpr auto d = rc::rates::divisors();
        for (std::size_t k = 0; k < d.size(); ++k) {
            out.divisors[k] = d[k];
        }
        return out;
    }

    /// Every row's four, computed when the battery compiles: super_economy, economy and balanced on
    /// the 70 dB tier's chain, transparent on the 120 dB tier's.
    template <std::size_t... Row>
    constexpr std::array<measured, 4 * sizeof...(Row)> measure_all(std::index_sequence<Row...>) {
        return {{measure<Row, false, catenae::super_economy>()..., measure<Row, false, catenae::economy>()...,
                 measure<Row, false, catenae::balanced>()..., measure<Row, true, catenae::transparent>()...}};
    }
    constexpr std::array<measured, 4 * row_count> k_measured = measure_all(std::make_index_sequence<row_count>{});

    /// Whether a chain's bridge runs where the row says: entering it at 48 kHz times 2^K going down
    /// or 44.1 kHz times 2^K going up; and whether its output is at least twice the chain's (the flag).
    struct bridge_place {
        bool at_rate;  ///< the rates its K names
        bool at_twice; ///< its output at least twice the chain's
    };

    bridge_place place_of(const m::row& r, const m::stage* chain, std::size_t stages) {
        std::uint64_t num = r.src_hz;
        std::uint64_t den = 1;
        bridge_place  out{false, false};
        for (std::size_t k = 0; k < stages; ++k) {
            const m::stage& s = chain[k];
            if (s.divisor_num == 0) {
                const std::uint64_t in_hz = (s.up == 147 ? 48000u : 44100u) << s.rate_scale;
                out.at_rate               = num == in_hz * den;
                // Its output, num L / (den M), against twice the chain's.
                out.at_twice = num * s.up >= 2u * r.dst_hz * den * s.down;
            }
            const fraction next = reduced(num * s.up, den * s.down);
            num                 = next.num;
            den                 = next.den;
        }
        return out;
    }

    // Verifies CAT-BRIDGE-CHAIN-002.
    TEST(bridge_matrix, EveryRowThroughBridgeIsSampleRateTaps) {
        static_assert(row_count == 90, "the matrix's rows through bridge");
        std::size_t flagged = 0;
        for (std::size_t profile = 0; profile < 4; ++profile) {
            for (std::size_t i = 0; i < row_count; ++i) {
                const m::row&   r      = m::rows[i];
                const measured& got    = k_measured[profile * row_count + i];
                const m::stage* want   = profile == 3 ? r.tier120 : r.tier70;
                const auto      ratio  = catenae::reduce(catenae::ratio{r.dst_hz, r.src_hz});
                const auto      placed = place_of(r, want, got.stages);
                EXPECT_EQ(got.rate.up, ratio.up) << r.src_hz << " -> " << r.dst_hz;
                EXPECT_EQ(got.rate.down, ratio.down) << r.src_hz << " -> " << r.dst_hz;
                for (std::size_t k = 0; k < got.stages; ++k) {
                    EXPECT_EQ(got.divisors[k].num, want[k].divisor_num)
                        << r.src_hz << " -> " << r.dst_hz << ", stage " << k;
                    EXPECT_EQ(got.divisors[k].den, want[k].divisor_den)
                        << r.src_hz << " -> " << r.dst_hz << ", stage " << k;
                }
                EXPECT_EQ(got.macs.num, r.at[profile].macs_num) << r.src_hz << " -> " << r.dst_hz << " at " << profile;
                EXPECT_EQ(got.macs.den, r.at[profile].macs_den) << r.src_hz << " -> " << r.dst_hz << " at " << profile;
                EXPECT_EQ(got.latency.up, r.at[profile].latency_num)
                    << r.src_hz << " -> " << r.dst_hz << " at " << profile;
                EXPECT_EQ(got.latency.down, r.at[profile].latency_den)
                    << r.src_hz << " -> " << r.dst_hz << " at " << profile;
                EXPECT_TRUE(placed.at_rate) << r.src_hz << " -> " << r.dst_hz << ": bridge at its K";
                EXPECT_EQ(placed.at_twice, r.flagged) << r.src_hz << " -> " << r.dst_hz << ": the flag";
                flagged += profile == 1 && r.flagged ? 1u : 0u;
            }
        }
        EXPECT_EQ(flagged, 38u);
    }

    // Verifies CAT-BRIDGE-CHAIN-001.
    TEST(bridge_matrix, EachRationalStageIsDesignedAtItsOwnRate) {
        // 48 to 44.1 to 88.2 kHz: the up2 runs at 44.1 kHz under the 48 kHz end, 147/160.
        constexpr auto a = catenae::detail::bridge_chain_rates<ratio_t<147, 160>, ratio_t<2, 1>>::divisors();
        static_assert(a[0].num == 0 && a[1].num == 147 && a[1].den == 160, "the stage below the lower end");
        // 8 kHz up to 88.2 kHz: the last up2 runs at 44.1 kHz, 5.51 times the lower end, rounded down.
        constexpr auto b = catenae::detail::bridge_chain_rates<ratio_t<2, 1>, ratio_t<3, 1>, ratio_t<147, 160>,
                                                               ratio_t<2, 1>>::divisors();
        static_assert(b[0].num == 1 && b[1].num == 2 && b[2].num == 0 && b[3].num == 4 && b[3].den == 1,
                      "a quotient that is no 2^a 3^b rounds down to one");
        // The lower end, not the lowest rate: 48 kHz is the end, though the chain dips to 44.1.
        static_assert(
            std::is_same<
                catenae::bridge_chain<2, catenae::economy, ratio_t<147, 160>, ratio_t<2, 1>>,
                catenae::chain<catenae::bridge_to_44k1<2>,
                               catenae::resample<2, ratio_t<2, 1>, catenae::nyquist_design<2, 13, 70>>>>::value,
            "the stage at 147/160 runs the profile's design there");
        static_assert(std::is_same<catenae::bridge_chain_q15<1, catenae::transparent, ratio_t<1, 2>, ratio_t<160, 147>>,
                                   catenae::chain<catenae::basic_resample<catenae::q15, 1, ratio_t<1, 2>,
                                                                          catenae::nyquist_design<2, 44, 120>>,
                                                  catenae::bridge_to_48k_q15<1, catenae::transparent>>>::value,
                      "going up, the stage before bridge at 147/160");
        SUCCEED();
    }

} // namespace
