/// @file bridge_chain.h
/// @brief `basic_bridge_chain`: a chain across the two rate families, one bridge stage among
/// rational's, each rational stage designed at its own rate.
///
/// | Contract   |                                                                              |
/// |------------|------------------------------------------------------------------------------|
/// | Type       | `basic_bridge_chain<S, Ch, Profile, Ratios...>` is the `chain<>` of its       |
/// |            | stages in order: `basic_bridge<S, Ch, R_i, Profile>` for the one ratio of     |
/// |            | 160/147 or 147/160, `basic_rational<S, Ch, R_i, Profile, d_i>` for the rest;  |
/// |            | a type, written by the caller (D13), never looked up from a pair of rates (D12) |
/// | Divisors   | r_min, the lower of the chain's input and output rates; d_i, stage i's lower  |
/// |            | rate over r_min: the largest 2^a 3^b at or below it when it is 1 or more     |
/// |            | (exact within a family, a relaxation across), or the fraction itself below 1, |
/// |            | which a stage at bridge's 44.1 kHz side under a 48 kHz r_min makes 147/160:   |
/// |            | that stage runs the profile's design at 147/160 (`detail/rational_pins.h`)   |
/// |            | Computed when the type is formed; a divisor the profiles do not pin does not  |
/// |            | compile                                                                       |
/// | Profile    | the chain's: f_pass is the profile's at r_min; bridge runs its own design of |
/// |            | the profile; no default on the general form                                  |
/// | Contract   | `chain<>`'s: the counts, the exact latency at the output rate, the flush     |
/// | Method     | SampleRateTap's coverage rule (rational/tools/coverage/matrix.py at 4496888,  |
/// |            | `divisor`; NOTICE.md), whose chains through bridge its tests build           |
/// | Rationale  | D12, D13, D37, PLAN.md 3.3                                                    |
///
/// @req{CAT-BRIDGE-CHAIN-001} Each rational stage's design divisor is SampleRateTap's: its lower
/// rate over the lower of the chain's ends, rounded down to 2^a 3^b at or above 1 and 147/160
/// below; a chain without exactly one bridge, or whose divisor the profiles do not pin, does not
/// compile, with the reason.
/// @req{CAT-BRIDGE-CHAIN-002} Every row of the coverage matrix through bridge is a chain of this
/// form at each tier, and its ratio, divisors, MACs per output and latency at every profile are
/// SampleRateTap's.
/// @req{CAT-BRIDGE-CHAIN-003} At every profile the rows' chains are SampleRateTap's: double, Q15 and
/// Q31 bit for bit, its flush a prefix of the zero-padded run, Q4.27 Q31's words, and float within
/// its measured floor of double.
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_BRIDGE_CHAIN_H
#define CATENAE_BRIDGE_CHAIN_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

#include "catenae/bridge.h"
#include "catenae/chain.h"
#include "catenae/detail/abi.h"
#include "catenae/detail/rational_pins.h"
#include "catenae/profile.h"
#include "catenae/ratio.h"
#include "catenae/rational_chain.h"
#include "catenae/resample.h"
#include "catenae/sample_format.h"

namespace catenae {
    inline namespace CATENAE_ABI {
        namespace detail {

            /// Whether a ratio is bridge's.
            template <typename R>
            inline constexpr bool k_is_bridge_ratio =
                (R::up == 160 && R::down == 147) || (R::up == 147 && R::down == 160);

            /// What a stage of a chain through bridge is.
            enum class bridge_chain_kind {
                bridge,      ///< the bridge stage
                rational,    ///< a rational stage at a whole design divisor
                bridge_rate, ///< a rational stage at 147/160
                unpinned     ///< a rational stage at a fraction no profile pins
            };

            /// A stage's design divisor, num/den in lowest terms.
            struct bridge_chain_divisor {
                std::uint64_t num; ///< its numerator
                std::uint64_t den; ///< its denominator
            };

            /// The rates of a chain at the ratios Rs relative to its input, the lower of its ends,
            /// and each stage's design divisor (SampleRateTap's coverage rule).
            template <typename... Rs>
            struct bridge_chain_rates {
                static constexpr std::size_t k_stages = sizeof...(Rs); ///< the stages
                static constexpr std::size_t k_bridges =
                    (std::size_t{0} + ... + (k_is_bridge_ratio<Rs> ? std::size_t{1} : std::size_t{0}));

                /// r_min: the lower of the input and the output.
                static constexpr chain_rate lower_end() noexcept {
                    const std::array<chain_rate, k_stages + 1> r = rational_chain_rates<Rs...>::rates();
                    return rate_less(r[k_stages], r[0]) ? r[k_stages] : r[0];
                }

                /// Stage i's design divisor: its lower rate over r_min, rounded down to 2^a 3^b at or
                /// above 1, itself below; 0/1 for the bridge.
                static constexpr std::array<bridge_chain_divisor, k_stages> divisors() noexcept {
                    constexpr std::array<bool, k_stages>       bridge = {{k_is_bridge_ratio<Rs>...}};
                    const std::array<chain_rate, k_stages + 1> r      = rational_chain_rates<Rs...>::rates();
                    const chain_rate                           low    = lower_end();
                    std::array<bridge_chain_divisor, k_stages> d{};
                    for (std::size_t i = 0; i < k_stages; ++i) {
                        const chain_rate lower = rate_less(r[i], r[i + 1]) ? r[i] : r[i + 1];
                        const chain_rate q     = rate_times(lower, low.den, low.num);
                        if (bridge[i]) {
                            d[i] = {0, 1};
                        }
                        else if (q.num < q.den) {
                            d[i] = {q.num, q.den};
                        }
                        else {
                            d[i] = {design_divisor(q), 1};
                        }
                    }
                    return d;
                }

                /// What stage i is.
                static constexpr bridge_chain_kind kind(std::size_t i) noexcept {
                    constexpr std::array<bool, k_stages> bridge = {{k_is_bridge_ratio<Rs>...}};
                    const bridge_chain_divisor           d      = divisors()[i];
                    if (bridge[i]) {
                        return bridge_chain_kind::bridge;
                    }
                    if (d.den == 1) {
                        return bridge_chain_kind::rational;
                    }
                    return d.num == 147 && d.den == 160 ? bridge_chain_kind::bridge_rate : bridge_chain_kind::unpinned;
                }
            };

            template <typename Profile, std::size_t Band>
            inline constexpr bool k_no_bridge_rate_pin = false;

            /// The design a profile pins for a band at the divisor 147/160.
            template <typename Profile, std::size_t Band>
            struct nyquist_bridge_rate_pin {
                /// m, the taps per branch the profile pins there; 0 when it pins none.
                static constexpr std::size_t k_taps_per_branch =
                    rational_bridge_rate_m(profile_pins<Profile>::value, Band);
                static_assert(k_taps_per_branch != 0,
                              "catenae: the profile pins no design at this band at 147/160: the "
                              "bands are 2, 3, 4, 6 and 8");
                /// The design.
                using type = typename pinned_design<k_taps_per_branch != 0, Band, k_taps_per_branch,
                                                    Profile::attenuation_db>::type;
            };

            template <bridge_chain_kind Kind, typename S, std::size_t Ch, typename Profile, typename R,
                      std::uint64_t Num>
            struct bridge_chain_stage {
                static_assert(Kind != bridge_chain_kind::unpinned,
                              "catenae: a stage of a chain through bridge runs below the lower of the chain's ends "
                              "by a fraction other than 147/160, which no profile pins");
                using type = void; ///< no stage: the assertion says why
            };
            template <typename S, std::size_t Ch, typename Profile, typename R, std::uint64_t Num>
            struct bridge_chain_stage<bridge_chain_kind::bridge, S, Ch, Profile, R, Num> {
                using type = basic_bridge<S, Ch, R, Profile>; ///< the bridge
            };
            template <typename S, std::size_t Ch, typename Profile, typename R, std::uint64_t Num>
            struct bridge_chain_stage<bridge_chain_kind::rational, S, Ch, Profile, R, Num> {
                using type = basic_rational<S, Ch, R, Profile, static_cast<std::uint32_t>(Num)>; ///< at Num
            };
            template <typename S, std::size_t Ch, typename Profile, typename R, std::uint64_t Num>
            struct bridge_chain_stage<bridge_chain_kind::bridge_rate, S, Ch, Profile, R, Num> {
                /// At 147/160: the profile's design of the ratio's band there.
                using type = basic_resample<
                    S, Ch, R, typename nyquist_bridge_rate_pin<Profile, (R::up > R::down ? R::up : R::down)>::type>;
            };

            template <typename S, std::size_t Ch, typename Profile, typename Index, typename... Rs>
            struct bridge_chain_of;
            template <typename S, std::size_t Ch, typename Profile, std::size_t... I, typename... Rs>
            struct bridge_chain_of<S, Ch, Profile, std::index_sequence<I...>, Rs...> {
                using rates = bridge_chain_rates<Rs...>;
                static_assert(rates::k_bridges == 1, "catenae: a chain through bridge has exactly one bridge stage, "
                                                     "ratio_t<160, 147> or ratio_t<147, 160>");
                static_assert(is_profile_v<Profile>,
                              "catenae: a profile is super_economy, economy, balanced or transparent");
                /// The chain: each stage at the profile, the rational ones at their design divisors.
                using type = chain<
                    typename bridge_chain_stage<rates::kind(I), S, Ch, Profile, Rs, rates::divisors()[I].num>::type...>;
            };

        } // namespace detail

        /// @brief A chain across the families at the ratios `Ratios`, in order, one of them bridge's,
        /// over `port<S, Ch>` at `Profile`, each rational stage at its own design divisor: a `chain<>`.
        template <typename S, std::size_t Ch, typename Profile, typename... Ratios>
        using basic_bridge_chain =
            typename detail::bridge_chain_of<S, Ch, Profile, std::make_index_sequence<sizeof...(Ratios)>,
                                             Ratios...>::type;
        template <std::size_t Ch, typename Profile, typename... Ratios>
        using bridge_chain = basic_bridge_chain<float, Ch, Profile, Ratios...>; ///< in float (D24)
        template <std::size_t Ch, typename Profile, typename... Ratios>
        using bridge_chain_f64 = basic_bridge_chain<double, Ch, Profile, Ratios...>; ///< in double
        template <std::size_t Ch, typename Profile, typename... Ratios>
        using bridge_chain_q15 = basic_bridge_chain<q15, Ch, Profile, Ratios...>; ///< in Q15
        template <std::size_t Ch, typename Profile, typename... Ratios>
        using bridge_chain_q31 = basic_bridge_chain<q31, Ch, Profile, Ratios...>; ///< in Q31
        template <std::size_t Ch, typename Profile, typename... Ratios>
        using bridge_chain_q4_27 = basic_bridge_chain<q4_27, Ch, Profile, Ratios...>; ///< in Q4.27

    } // namespace CATENAE_ABI
} // namespace catenae

#endif // CATENAE_BRIDGE_CHAIN_H
