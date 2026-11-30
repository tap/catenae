/// @file test_rational_matrix.cpp
/// @brief The coverage matrix's rows within a family, pinned with catenae's own types
/// (CAT-RATIONAL-CHAIN-002), and the chains' design divisors (CAT-RATIONAL-CHAIN-001).
// Copyright 2026 Timothy Place and the catenae contributors
#include <array>
#include <cstddef>
#include <cstdint>
#include <tuple>
#include <type_traits>
#include <utility>

#include <gtest/gtest.h>

#include "catenae/profile.h"
#include "catenae/rational_chain.h"
#include "rational_matrix_rows.h"

namespace {

    namespace m = catenae_test::rational_matrix;
    using catenae::ratio_t;

    constexpr std::size_t row_count = sizeof m::rows / sizeof m::rows[0];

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

    /// Stage K of a row's chain at a tier as catenae's ratio, and its divisor: variable templates,
    /// so a pack of K expands in a template argument list on every compiler (MSVC expands no pack
    /// inside a function call there).
    template <std::size_t Row, bool Tier120, std::size_t K>
    constexpr std::uint32_t stage_up = stage_at<Row, Tier120>(K).up;
    template <std::size_t Row, bool Tier120, std::size_t K>
    constexpr std::uint32_t stage_down = stage_at<Row, Tier120>(K).down;
    template <std::size_t Row, bool Tier120, std::size_t K>
    constexpr std::uint32_t stage_divisor = stage_at<Row, Tier120>(K).divisor;
    template <std::size_t Row, bool Tier120, std::size_t K>
    using stage_ratio = ratio_t<stage_up<Row, Tier120, K>, stage_down<Row, Tier120, K>>;

    /// A row's chain at a tier, built from its ratios in catenae's types; and the row's divisors.
    template <std::size_t Row, bool Tier120, typename Profile, typename Index>
    struct row_chain;
    template <std::size_t Row, bool Tier120, typename Profile, std::size_t... K>
    struct row_chain<Row, Tier120, Profile, std::index_sequence<K...>> {
        using rates = catenae::detail::rational_chain_rates<stage_ratio<Row, Tier120, K>...>;
        using type  = catenae::basic_rational_chain<double, 1, Profile, stage_ratio<Row, Tier120, K>...>;
        static constexpr std::array<std::uint32_t, sizeof...(K)> divisors = {{stage_divisor<Row, Tier120, K>...}};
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

    /// The 25 named chains, as the families they are.
    template <template <typename, std::size_t, typename> class F>
    struct named {};
    using named_chains =
        std::tuple<named<catenae::basic_up2_ratio3over2>, named<catenae::basic_up2_up2>, named<catenae::basic_up2_up3>,
                   named<catenae::basic_up2_up4>, named<catenae::basic_up3_up4>, named<catenae::basic_up2_up6>,
                   named<catenae::basic_up2_up4_up2>, named<catenae::basic_up2_up8>, named<catenae::basic_up2_up3_up4>,
                   named<catenae::basic_up2_up4_up4>, named<catenae::basic_up3_up4_up4>,
                   named<catenae::basic_up2_up6_up4>, named<catenae::basic_up2_ratio4over3>,
                   named<catenae::basic_ratio3over4_down2>, named<catenae::basic_down2_down2>,
                   named<catenae::basic_down3_down2>, named<catenae::basic_down4_down2>,
                   named<catenae::basic_down4_down3>, named<catenae::basic_down6_down2>,
                   named<catenae::basic_down2_down4_down2>, named<catenae::basic_down8_down2>,
                   named<catenae::basic_down4_down3_down2>, named<catenae::basic_down4_down4_down2>,
                   named<catenae::basic_down4_down4_down3>, named<catenae::basic_down4_down6_down2>>;
    constexpr std::size_t named_count = std::tuple_size<named_chains>::value;

    /// Which named chain a chain is, or named_count when none.
    template <typename Chain, typename Profile, typename Named>
    struct which_named;
    template <typename Chain, typename Profile, template <typename, std::size_t, typename> class... F>
    struct which_named<Chain, Profile, std::tuple<named<F>...>> {
        static constexpr std::size_t value() {
            constexpr std::array<bool, sizeof...(F)> is = {{std::is_same<Chain, F<double, 1, Profile>>::value...}};
            for (std::size_t i = 0; i < is.size(); ++i) {
                if (is[i]) {
                    return i;
                }
            }
            return sizeof...(F);
        }
    };

    /// What catenae's own types give for one tier of one row at one profile.
    struct measured {
        catenae::ratio               rate;     ///< the chain's ratio
        fraction                     macs;     ///< its MACs per output frame per channel
        catenae::ratio               latency;  ///< its exact latency in output frames
        std::size_t                  stages;   ///< its stages
        std::array<std::uint32_t, 3> divisors; ///< each stage's design divisor
        std::size_t                  named;    ///< which named chain it is, named_count when none
    };

    template <std::size_t Row, bool Tier120, typename Profile>
    constexpr measured measure() {
        using rc    = row_chain_at<Row, Tier120, Profile>;
        using chain = typename rc::type;
        measured       out{chain::rate_ratio,    cost_of<chain>::macs(),
                     chain::exact_latency, stages_of<Row, Tier120>(),
                           {{0, 0, 0}},          which_named<chain, Profile, named_chains>::value()};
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

    // Verifies CAT-RATIONAL-CHAIN-002.
    TEST(rational_matrix, EveryRowWithinAFamilyIsSampleRateTaps) {
        static_assert(row_count == 92, "the matrix's rows within a family");
        std::array<bool, named_count> used{};
        for (std::size_t profile = 0; profile < 4; ++profile) {
            for (std::size_t i = 0; i < row_count; ++i) {
                const m::row&   r     = m::rows[i];
                const measured& got   = k_measured[profile * row_count + i];
                const m::stage* want  = profile == 3 ? r.tier120 : r.tier70;
                const auto      ratio = catenae::reduce(catenae::ratio{r.dst_hz, r.src_hz});
                EXPECT_EQ(got.rate.up, ratio.up) << r.src_hz << " -> " << r.dst_hz;
                EXPECT_EQ(got.rate.down, ratio.down) << r.src_hz << " -> " << r.dst_hz;
                for (std::size_t k = 0; k < got.stages; ++k) {
                    EXPECT_EQ(got.divisors[k], want[k].divisor) << r.src_hz << " -> " << r.dst_hz << ", stage " << k;
                }
                EXPECT_EQ(got.macs.num, r.at[profile].macs_num) << r.src_hz << " -> " << r.dst_hz << " at " << profile;
                EXPECT_EQ(got.macs.den, r.at[profile].macs_den) << r.src_hz << " -> " << r.dst_hz << " at " << profile;
                EXPECT_EQ(got.latency.up, r.at[profile].latency_num)
                    << r.src_hz << " -> " << r.dst_hz << " at " << profile;
                EXPECT_EQ(got.latency.down, r.at[profile].latency_den)
                    << r.src_hz << " -> " << r.dst_hz << " at " << profile;
                if (got.stages > 1) {
                    EXPECT_LT(got.named, named_count) << r.src_hz << " -> " << r.dst_hz << " is not a named chain";
                    if (got.named < named_count) {
                        used[got.named] = true;
                    }
                }
            }
        }
        for (std::size_t i = 0; i < named_count; ++i) {
            EXPECT_TRUE(used[i]) << "named chain " << i << " is no row's";
        }
    }

    // Verifies CAT-RATIONAL-CHAIN-001.
    TEST(rational_matrix, EachStageIsDesignedAtItsOwnRate) {
        // 3/4 then 1/2: the rates 1, 3/4, 3/8; the first stage's lower rate is 2 times the lowest.
        constexpr auto a = catenae::detail::rational_chain_rates<ratio_t<3, 4>, ratio_t<1, 2>>::divisors();
        static_assert(a[0] == 2 && a[1] == 1, "ratio3over4_down2's divisors");
        // 3/2 then 1/2: the rates 1, 3/2, 3/4; 1 over 3/4 is 4/3, rounded down to 1.
        constexpr auto b = catenae::detail::rational_chain_rates<ratio_t<3, 2>, ratio_t<1, 2>>::divisors();
        static_assert(b[0] == 1 && b[1] == 1, "a quotient that is no 2^a 3^b rounds down");
        // Up by 3 then 4 then 4: each stage further from the lowest rate is shorter.
        constexpr auto c =
            catenae::detail::rational_chain_rates<ratio_t<3, 1>, ratio_t<4, 1>, ratio_t<4, 1>>::divisors();
        static_assert(c[0] == 1 && c[1] == 3 && c[2] == 12, "up3_up4_up4's divisors");
        static_assert(
            std::is_same<catenae::up3_up4_up4<2>, catenae::chain<catenae::up3<2>, catenae::up4<2, catenae::economy, 3>,
                                                                 catenae::up4<2, catenae::economy, 12>>>::value,
            "a named chain is the chain of its stages at their divisors");
        static_assert(
            std::is_same<catenae::down_by16_transparent<2>, catenae::down8_down2<2, catenae::transparent>>::value,
            "a _transparent intent defaults to transparent");
        static_assert(
            std::is_same<catenae::up_by16<1, catenae::balanced>, catenae::up2_up4_up2<1, catenae::balanced>>::value,
            "an intent is its chain at any profile");
        SUCCEED();
    }

} // namespace
