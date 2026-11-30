/// @file rational_chain.h
/// @brief `basic_rational_chain`: rational's stages in sequence at one profile, each designed at
/// its own rate; the coverage matrix's named chains and the chains by 4, 8 and 16 by intent.
///
/// | Contract   |                                                                              |
/// |------------|------------------------------------------------------------------------------|
/// | Type       | `basic_rational_chain<S, Ch, Profile, Ratios...>` is the `chain<>` of         |
/// |            | `basic_rational<S, Ch, R_i, Profile, d_i>` in order: a type, written by the  |
/// |            | caller (D13), never looked up from a pair of rates (D12)                      |
/// | Divisors   | d_i, stage i's design divisor: its lower rate over the chain's lowest, the    |
/// |            | largest 2^a 3^b at or below that quotient, computed when the type is formed;  |
/// |            | a chain that needs one the profiles do not pin (1, 2, 3, 4, 6, 8, 12) does    |
/// |            | not compile, with `nyquist_at`'s message                                     |
/// | Profile    | the chain's: f_pass is the profile's at the chain's lowest rate, so a stage  |
/// |            | further from it is shorter; no default on the general form                   |
/// | Named      | the 25 chains of the coverage matrix's within-family rows at both attenuation |
/// |            | tiers, named by their stages in order; each a family as the stages are:       |
/// |            | `basic_up2_up3<S, Ch, Profile = economy>`, `up2_up3<Ch, Profile>` in float,  |
/// |            | and `_f64`, `_q15`, `_q31`, `_q4_27`                                         |
/// | By intent  | `down_by4` to `up_by16_transparent`: SampleRateTap's eight, each the matrix's |
/// |            | chain at its tier; `_transparent` the 120 dB tier's, at transparent unless   |
/// |            | named, where the tiers differ (by 16 alone); every one runs at every profile |
/// | Contract   | `chain<>`'s: the counts, the exact latency at the output rate, the flush     |
/// | Method     | SampleRateTap's rational/chain.h at 4496888 (NOTICE.md): `design_divisor`,   |
/// |            | `chain_rates` and the named chains                                           |
/// | Rationale  | D12, D13, D37, PLAN.md 3.3                                                    |
///
/// @req{CAT-RATIONAL-CHAIN-001} Each stage's design divisor is its lower rate over the chain's
/// lowest, rounded down to 2^a 3^b, and a chain whose divisor the profiles do not pin does not
/// compile, with the reason.
/// @req{CAT-RATIONAL-CHAIN-002} The named chains are the coverage matrix's: every within-family
/// row's chain at each tier is a single stage or one of the 25, and each row's ratio, divisors,
/// MACs per output and latency at every profile are SampleRateTap's.
/// @req{CAT-RATIONAL-CHAIN-003} The 25 at every profile are SampleRateTap's chains: double, Q15 and
/// Q31 bit for bit, its flush a prefix of the zero-padded run, Q4.27 Q31's words, and float within
/// its measured floor of double; and scipy's at economy, within their floors.
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_RATIONAL_CHAIN_H
#define CATENAE_RATIONAL_CHAIN_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

#include "catenae/chain.h"
#include "catenae/detail/abi.h"
#include "catenae/profile.h"
#include "catenae/ratio.h"
#include "catenae/resample.h"
#include "catenae/sample_format.h"

namespace catenae {
    inline namespace CATENAE_ABI {
        namespace detail {

            /// A rate relative to the chain's input, exact.
            struct chain_rate {
                std::uint64_t num; ///< its numerator
                std::uint64_t den; ///< its denominator, never 0
            };

            /// a < b.
            constexpr bool rate_less(chain_rate a, chain_rate b) noexcept {
                return a.num * b.den < b.num * a.den;
            }

            /// a times up/down, reduced.
            constexpr chain_rate rate_times(chain_rate a, std::uint64_t up, std::uint64_t down) noexcept {
                const std::uint64_t num = a.num * up;
                const std::uint64_t den = a.den * down;
                const std::uint64_t g   = gcd(num, den);
                return {num / g, den / g};
            }

            /// The design divisor of a stage whose lower rate over the chain's lowest is q: the largest
            /// 2^a 3^b at or below q (q is at least 1, the lowest being the lowest).
            constexpr std::uint32_t design_divisor(chain_rate q) noexcept {
                std::uint64_t best = 1;
                for (std::uint64_t three = 1; three <= 27; three *= 3) {
                    for (std::uint64_t d = three; d * q.den <= q.num; d *= 2) {
                        best = d > best ? d : best;
                    }
                }
                return static_cast<std::uint32_t>(best);
            }

            /// The rates of a chain at the ratios Rs relative to its input, the lowest of them, and
            /// each stage's design divisor.
            template <typename... Rs>
            struct rational_chain_rates {
                static constexpr std::size_t k_stages = sizeof...(Rs); ///< the stages

                /// rates[i] before stage i, rates[k_stages] the output.
                static constexpr std::array<chain_rate, k_stages + 1> rates() noexcept {
                    constexpr std::array<std::uint64_t, k_stages> up   = {{Rs::up...}};
                    constexpr std::array<std::uint64_t, k_stages> down = {{Rs::down...}};
                    std::array<chain_rate, k_stages + 1>          r{};
                    r[0] = chain_rate{1, 1};
                    for (std::size_t i = 0; i < k_stages; ++i) {
                        r[i + 1] = rate_times(r[i], up[i], down[i]);
                    }
                    return r;
                }

                /// The chain's lowest rate.
                static constexpr chain_rate lowest() noexcept {
                    const std::array<chain_rate, k_stages + 1> r   = rates();
                    chain_rate                                 low = r[0];
                    for (const chain_rate x : r) {
                        low = rate_less(x, low) ? x : low;
                    }
                    return low;
                }

                /// Stage i's design divisor: its lower rate over the lowest, rounded down to 2^a 3^b.
                static constexpr std::array<std::uint32_t, k_stages> divisors() noexcept {
                    const std::array<chain_rate, k_stages + 1> r   = rates();
                    const chain_rate                           low = lowest();
                    std::array<std::uint32_t, k_stages>        d{};
                    for (std::size_t i = 0; i < k_stages; ++i) {
                        const chain_rate lower = rate_less(r[i], r[i + 1]) ? r[i] : r[i + 1];
                        d[i]                   = design_divisor(rate_times(lower, low.den, low.num));
                    }
                    return d;
                }
            };

            template <typename S, std::size_t Ch, typename Profile, typename Index, typename... Rs>
            struct rational_chain_of;
            template <typename S, std::size_t Ch, typename Profile, std::size_t... I, typename... Rs>
            struct rational_chain_of<S, Ch, Profile, std::index_sequence<I...>, Rs...> {
                static_assert(sizeof...(Rs) >= 1, "catenae: a rational chain has at least one stage");
                /// The chain: each stage at the profile and its design divisor.
                using type = chain<basic_rational<S, Ch, Rs, Profile, rational_chain_rates<Rs...>::divisors()[I]>...>;
            };

        } // namespace detail

        /// @brief rational's stages at the ratios `Ratios`, in order, over `port<S, Ch>`, at
        /// `Profile`, each designed at its own design divisor: a `chain<>`.
        template <typename S, std::size_t Ch, typename Profile, typename... Ratios>
        using basic_rational_chain =
            typename detail::rational_chain_of<S, Ch, Profile, std::make_index_sequence<sizeof...(Ratios)>,
                                               Ratios...>::type;
        template <std::size_t Ch, typename Profile, typename... Ratios>
        using rational_chain = basic_rational_chain<float, Ch, Profile, Ratios...>; ///< in float (D24)
        template <std::size_t Ch, typename Profile, typename... Ratios>
        using rational_chain_f64 = basic_rational_chain<double, Ch, Profile, Ratios...>; ///< in double
        template <std::size_t Ch, typename Profile, typename... Ratios>
        using rational_chain_q15 = basic_rational_chain<q15, Ch, Profile, Ratios...>; ///< in Q15
        template <std::size_t Ch, typename Profile, typename... Ratios>
        using rational_chain_q31 = basic_rational_chain<q31, Ch, Profile, Ratios...>; ///< in Q31
        template <std::size_t Ch, typename Profile, typename... Ratios>
        using rational_chain_q4_27 = basic_rational_chain<q4_27, Ch, Profile, Ratios...>; ///< in Q4.27

        // ---- The coverage matrix's chains, named by their stages ----

        template <typename S, std::size_t Ch, typename Profile = economy>
        using basic_up2_ratio3over2 =
            basic_rational_chain<S, Ch, Profile, ratio_t<2, 1>, ratio_t<3, 2>>; ///< 3/1 at 120 dB (one up3 at 70 dB)
        template <std::size_t Ch, typename Profile = economy>
        using up2_ratio3over2 = basic_up2_ratio3over2<float, Ch, Profile>; ///< in float
        template <std::size_t Ch, typename Profile = economy>
        using up2_ratio3over2_f64 = basic_up2_ratio3over2<double, Ch, Profile>; ///< in double
        template <std::size_t Ch, typename Profile = economy>
        using up2_ratio3over2_q15 = basic_up2_ratio3over2<q15, Ch, Profile>; ///< in Q15
        template <std::size_t Ch, typename Profile = economy>
        using up2_ratio3over2_q31 = basic_up2_ratio3over2<q31, Ch, Profile>; ///< in Q31
        template <std::size_t Ch, typename Profile = economy>
        using up2_ratio3over2_q4_27 = basic_up2_ratio3over2<q4_27, Ch, Profile>; ///< in Q4.27

        template <typename S, std::size_t Ch, typename Profile = economy>
        using basic_up2_up2 = basic_rational_chain<S, Ch, Profile, ratio_t<2, 1>, ratio_t<2, 1>>; ///< 4/1
        template <std::size_t Ch, typename Profile = economy>
        using up2_up2 = basic_up2_up2<float, Ch, Profile>; ///< in float
        template <std::size_t Ch, typename Profile = economy>
        using up2_up2_f64 = basic_up2_up2<double, Ch, Profile>; ///< in double
        template <std::size_t Ch, typename Profile = economy>
        using up2_up2_q15 = basic_up2_up2<q15, Ch, Profile>; ///< in Q15
        template <std::size_t Ch, typename Profile = economy>
        using up2_up2_q31 = basic_up2_up2<q31, Ch, Profile>; ///< in Q31
        template <std::size_t Ch, typename Profile = economy>
        using up2_up2_q4_27 = basic_up2_up2<q4_27, Ch, Profile>; ///< in Q4.27

        template <typename S, std::size_t Ch, typename Profile = economy>
        using basic_up2_up3 = basic_rational_chain<S, Ch, Profile, ratio_t<2, 1>, ratio_t<3, 1>>; ///< 6/1
        template <std::size_t Ch, typename Profile = economy>
        using up2_up3 = basic_up2_up3<float, Ch, Profile>; ///< in float
        template <std::size_t Ch, typename Profile = economy>
        using up2_up3_f64 = basic_up2_up3<double, Ch, Profile>; ///< in double
        template <std::size_t Ch, typename Profile = economy>
        using up2_up3_q15 = basic_up2_up3<q15, Ch, Profile>; ///< in Q15
        template <std::size_t Ch, typename Profile = economy>
        using up2_up3_q31 = basic_up2_up3<q31, Ch, Profile>; ///< in Q31
        template <std::size_t Ch, typename Profile = economy>
        using up2_up3_q4_27 = basic_up2_up3<q4_27, Ch, Profile>; ///< in Q4.27

        template <typename S, std::size_t Ch, typename Profile = economy>
        using basic_up2_up4 = basic_rational_chain<S, Ch, Profile, ratio_t<2, 1>, ratio_t<4, 1>>; ///< 8/1
        template <std::size_t Ch, typename Profile = economy>
        using up2_up4 = basic_up2_up4<float, Ch, Profile>; ///< in float
        template <std::size_t Ch, typename Profile = economy>
        using up2_up4_f64 = basic_up2_up4<double, Ch, Profile>; ///< in double
        template <std::size_t Ch, typename Profile = economy>
        using up2_up4_q15 = basic_up2_up4<q15, Ch, Profile>; ///< in Q15
        template <std::size_t Ch, typename Profile = economy>
        using up2_up4_q31 = basic_up2_up4<q31, Ch, Profile>; ///< in Q31
        template <std::size_t Ch, typename Profile = economy>
        using up2_up4_q4_27 = basic_up2_up4<q4_27, Ch, Profile>; ///< in Q4.27

        template <typename S, std::size_t Ch, typename Profile = economy>
        using basic_up3_up4 = basic_rational_chain<S, Ch, Profile, ratio_t<3, 1>, ratio_t<4, 1>>; ///< 12/1 at 70 dB
        template <std::size_t Ch, typename Profile = economy>
        using up3_up4 = basic_up3_up4<float, Ch, Profile>; ///< in float
        template <std::size_t Ch, typename Profile = economy>
        using up3_up4_f64 = basic_up3_up4<double, Ch, Profile>; ///< in double
        template <std::size_t Ch, typename Profile = economy>
        using up3_up4_q15 = basic_up3_up4<q15, Ch, Profile>; ///< in Q15
        template <std::size_t Ch, typename Profile = economy>
        using up3_up4_q31 = basic_up3_up4<q31, Ch, Profile>; ///< in Q31
        template <std::size_t Ch, typename Profile = economy>
        using up3_up4_q4_27 = basic_up3_up4<q4_27, Ch, Profile>; ///< in Q4.27

        template <typename S, std::size_t Ch, typename Profile = economy>
        using basic_up2_up6 = basic_rational_chain<S, Ch, Profile, ratio_t<2, 1>, ratio_t<6, 1>>; ///< 12/1 at 120 dB
        template <std::size_t Ch, typename Profile = economy>
        using up2_up6 = basic_up2_up6<float, Ch, Profile>; ///< in float
        template <std::size_t Ch, typename Profile = economy>
        using up2_up6_f64 = basic_up2_up6<double, Ch, Profile>; ///< in double
        template <std::size_t Ch, typename Profile = economy>
        using up2_up6_q15 = basic_up2_up6<q15, Ch, Profile>; ///< in Q15
        template <std::size_t Ch, typename Profile = economy>
        using up2_up6_q31 = basic_up2_up6<q31, Ch, Profile>; ///< in Q31
        template <std::size_t Ch, typename Profile = economy>
        using up2_up6_q4_27 = basic_up2_up6<q4_27, Ch, Profile>; ///< in Q4.27

        template <typename S, std::size_t Ch, typename Profile = economy>
        using basic_up2_up4_up2 =
            basic_rational_chain<S, Ch, Profile, ratio_t<2, 1>, ratio_t<4, 1>, ratio_t<2, 1>>; ///< 16/1 at 70 dB
        template <std::size_t Ch, typename Profile = economy>
        using up2_up4_up2 = basic_up2_up4_up2<float, Ch, Profile>; ///< in float
        template <std::size_t Ch, typename Profile = economy>
        using up2_up4_up2_f64 = basic_up2_up4_up2<double, Ch, Profile>; ///< in double
        template <std::size_t Ch, typename Profile = economy>
        using up2_up4_up2_q15 = basic_up2_up4_up2<q15, Ch, Profile>; ///< in Q15
        template <std::size_t Ch, typename Profile = economy>
        using up2_up4_up2_q31 = basic_up2_up4_up2<q31, Ch, Profile>; ///< in Q31
        template <std::size_t Ch, typename Profile = economy>
        using up2_up4_up2_q4_27 = basic_up2_up4_up2<q4_27, Ch, Profile>; ///< in Q4.27

        template <typename S, std::size_t Ch, typename Profile = economy>
        using basic_up2_up8 = basic_rational_chain<S, Ch, Profile, ratio_t<2, 1>, ratio_t<8, 1>>; ///< 16/1 at 120 dB
        template <std::size_t Ch, typename Profile = economy>
        using up2_up8 = basic_up2_up8<float, Ch, Profile>; ///< in float
        template <std::size_t Ch, typename Profile = economy>
        using up2_up8_f64 = basic_up2_up8<double, Ch, Profile>; ///< in double
        template <std::size_t Ch, typename Profile = economy>
        using up2_up8_q15 = basic_up2_up8<q15, Ch, Profile>; ///< in Q15
        template <std::size_t Ch, typename Profile = economy>
        using up2_up8_q31 = basic_up2_up8<q31, Ch, Profile>; ///< in Q31
        template <std::size_t Ch, typename Profile = economy>
        using up2_up8_q4_27 = basic_up2_up8<q4_27, Ch, Profile>; ///< in Q4.27

        template <typename S, std::size_t Ch, typename Profile = economy>
        using basic_up2_up3_up4 =
            basic_rational_chain<S, Ch, Profile, ratio_t<2, 1>, ratio_t<3, 1>, ratio_t<4, 1>>; ///< 24/1
        template <std::size_t Ch, typename Profile = economy>
        using up2_up3_up4 = basic_up2_up3_up4<float, Ch, Profile>; ///< in float
        template <std::size_t Ch, typename Profile = economy>
        using up2_up3_up4_f64 = basic_up2_up3_up4<double, Ch, Profile>; ///< in double
        template <std::size_t Ch, typename Profile = economy>
        using up2_up3_up4_q15 = basic_up2_up3_up4<q15, Ch, Profile>; ///< in Q15
        template <std::size_t Ch, typename Profile = economy>
        using up2_up3_up4_q31 = basic_up2_up3_up4<q31, Ch, Profile>; ///< in Q31
        template <std::size_t Ch, typename Profile = economy>
        using up2_up3_up4_q4_27 = basic_up2_up3_up4<q4_27, Ch, Profile>; ///< in Q4.27

        template <typename S, std::size_t Ch, typename Profile = economy>
        using basic_up2_up4_up4 =
            basic_rational_chain<S, Ch, Profile, ratio_t<2, 1>, ratio_t<4, 1>, ratio_t<4, 1>>; ///< 32/1
        template <std::size_t Ch, typename Profile = economy>
        using up2_up4_up4 = basic_up2_up4_up4<float, Ch, Profile>; ///< in float
        template <std::size_t Ch, typename Profile = economy>
        using up2_up4_up4_f64 = basic_up2_up4_up4<double, Ch, Profile>; ///< in double
        template <std::size_t Ch, typename Profile = economy>
        using up2_up4_up4_q15 = basic_up2_up4_up4<q15, Ch, Profile>; ///< in Q15
        template <std::size_t Ch, typename Profile = economy>
        using up2_up4_up4_q31 = basic_up2_up4_up4<q31, Ch, Profile>; ///< in Q31
        template <std::size_t Ch, typename Profile = economy>
        using up2_up4_up4_q4_27 = basic_up2_up4_up4<q4_27, Ch, Profile>; ///< in Q4.27

        template <typename S, std::size_t Ch, typename Profile = economy>
        using basic_up3_up4_up4 =
            basic_rational_chain<S, Ch, Profile, ratio_t<3, 1>, ratio_t<4, 1>, ratio_t<4, 1>>; ///< 48/1 at 70 dB
        template <std::size_t Ch, typename Profile = economy>
        using up3_up4_up4 = basic_up3_up4_up4<float, Ch, Profile>; ///< in float
        template <std::size_t Ch, typename Profile = economy>
        using up3_up4_up4_f64 = basic_up3_up4_up4<double, Ch, Profile>; ///< in double
        template <std::size_t Ch, typename Profile = economy>
        using up3_up4_up4_q15 = basic_up3_up4_up4<q15, Ch, Profile>; ///< in Q15
        template <std::size_t Ch, typename Profile = economy>
        using up3_up4_up4_q31 = basic_up3_up4_up4<q31, Ch, Profile>; ///< in Q31
        template <std::size_t Ch, typename Profile = economy>
        using up3_up4_up4_q4_27 = basic_up3_up4_up4<q4_27, Ch, Profile>; ///< in Q4.27

        template <typename S, std::size_t Ch, typename Profile = economy>
        using basic_up2_up6_up4 =
            basic_rational_chain<S, Ch, Profile, ratio_t<2, 1>, ratio_t<6, 1>, ratio_t<4, 1>>; ///< 48/1 at 120 dB
        template <std::size_t Ch, typename Profile = economy>
        using up2_up6_up4 = basic_up2_up6_up4<float, Ch, Profile>; ///< in float
        template <std::size_t Ch, typename Profile = economy>
        using up2_up6_up4_f64 = basic_up2_up6_up4<double, Ch, Profile>; ///< in double
        template <std::size_t Ch, typename Profile = economy>
        using up2_up6_up4_q15 = basic_up2_up6_up4<q15, Ch, Profile>; ///< in Q15
        template <std::size_t Ch, typename Profile = economy>
        using up2_up6_up4_q31 = basic_up2_up6_up4<q31, Ch, Profile>; ///< in Q31
        template <std::size_t Ch, typename Profile = economy>
        using up2_up6_up4_q4_27 = basic_up2_up6_up4<q4_27, Ch, Profile>; ///< in Q4.27

        template <typename S, std::size_t Ch, typename Profile = economy>
        using basic_up2_ratio4over3 = basic_rational_chain<S, Ch, Profile, ratio_t<2, 1>, ratio_t<4, 3>>; ///< 8/3
        template <std::size_t Ch, typename Profile = economy>
        using up2_ratio4over3 = basic_up2_ratio4over3<float, Ch, Profile>; ///< in float
        template <std::size_t Ch, typename Profile = economy>
        using up2_ratio4over3_f64 = basic_up2_ratio4over3<double, Ch, Profile>; ///< in double
        template <std::size_t Ch, typename Profile = economy>
        using up2_ratio4over3_q15 = basic_up2_ratio4over3<q15, Ch, Profile>; ///< in Q15
        template <std::size_t Ch, typename Profile = economy>
        using up2_ratio4over3_q31 = basic_up2_ratio4over3<q31, Ch, Profile>; ///< in Q31
        template <std::size_t Ch, typename Profile = economy>
        using up2_ratio4over3_q4_27 = basic_up2_ratio4over3<q4_27, Ch, Profile>; ///< in Q4.27

        template <typename S, std::size_t Ch, typename Profile = economy>
        using basic_ratio3over4_down2 = basic_rational_chain<S, Ch, Profile, ratio_t<3, 4>, ratio_t<1, 2>>; ///< 3/8
        template <std::size_t Ch, typename Profile = economy>
        using ratio3over4_down2 = basic_ratio3over4_down2<float, Ch, Profile>; ///< in float
        template <std::size_t Ch, typename Profile = economy>
        using ratio3over4_down2_f64 = basic_ratio3over4_down2<double, Ch, Profile>; ///< in double
        template <std::size_t Ch, typename Profile = economy>
        using ratio3over4_down2_q15 = basic_ratio3over4_down2<q15, Ch, Profile>; ///< in Q15
        template <std::size_t Ch, typename Profile = economy>
        using ratio3over4_down2_q31 = basic_ratio3over4_down2<q31, Ch, Profile>; ///< in Q31
        template <std::size_t Ch, typename Profile = economy>
        using ratio3over4_down2_q4_27 = basic_ratio3over4_down2<q4_27, Ch, Profile>; ///< in Q4.27

        template <typename S, std::size_t Ch, typename Profile = economy>
        using basic_down2_down2 = basic_rational_chain<S, Ch, Profile, ratio_t<1, 2>, ratio_t<1, 2>>; ///< 1/4
        template <std::size_t Ch, typename Profile = economy>
        using down2_down2 = basic_down2_down2<float, Ch, Profile>; ///< in float
        template <std::size_t Ch, typename Profile = economy>
        using down2_down2_f64 = basic_down2_down2<double, Ch, Profile>; ///< in double
        template <std::size_t Ch, typename Profile = economy>
        using down2_down2_q15 = basic_down2_down2<q15, Ch, Profile>; ///< in Q15
        template <std::size_t Ch, typename Profile = economy>
        using down2_down2_q31 = basic_down2_down2<q31, Ch, Profile>; ///< in Q31
        template <std::size_t Ch, typename Profile = economy>
        using down2_down2_q4_27 = basic_down2_down2<q4_27, Ch, Profile>; ///< in Q4.27

        template <typename S, std::size_t Ch, typename Profile = economy>
        using basic_down3_down2 = basic_rational_chain<S, Ch, Profile, ratio_t<1, 3>, ratio_t<1, 2>>; ///< 1/6
        template <std::size_t Ch, typename Profile = economy>
        using down3_down2 = basic_down3_down2<float, Ch, Profile>; ///< in float
        template <std::size_t Ch, typename Profile = economy>
        using down3_down2_f64 = basic_down3_down2<double, Ch, Profile>; ///< in double
        template <std::size_t Ch, typename Profile = economy>
        using down3_down2_q15 = basic_down3_down2<q15, Ch, Profile>; ///< in Q15
        template <std::size_t Ch, typename Profile = economy>
        using down3_down2_q31 = basic_down3_down2<q31, Ch, Profile>; ///< in Q31
        template <std::size_t Ch, typename Profile = economy>
        using down3_down2_q4_27 = basic_down3_down2<q4_27, Ch, Profile>; ///< in Q4.27

        template <typename S, std::size_t Ch, typename Profile = economy>
        using basic_down4_down2 = basic_rational_chain<S, Ch, Profile, ratio_t<1, 4>, ratio_t<1, 2>>; ///< 1/8
        template <std::size_t Ch, typename Profile = economy>
        using down4_down2 = basic_down4_down2<float, Ch, Profile>; ///< in float
        template <std::size_t Ch, typename Profile = economy>
        using down4_down2_f64 = basic_down4_down2<double, Ch, Profile>; ///< in double
        template <std::size_t Ch, typename Profile = economy>
        using down4_down2_q15 = basic_down4_down2<q15, Ch, Profile>; ///< in Q15
        template <std::size_t Ch, typename Profile = economy>
        using down4_down2_q31 = basic_down4_down2<q31, Ch, Profile>; ///< in Q31
        template <std::size_t Ch, typename Profile = economy>
        using down4_down2_q4_27 = basic_down4_down2<q4_27, Ch, Profile>; ///< in Q4.27

        template <typename S, std::size_t Ch, typename Profile = economy>
        using basic_down4_down3 = basic_rational_chain<S, Ch, Profile, ratio_t<1, 4>, ratio_t<1, 3>>; ///< 1/12 at 70 dB
        template <std::size_t Ch, typename Profile = economy>
        using down4_down3 = basic_down4_down3<float, Ch, Profile>; ///< in float
        template <std::size_t Ch, typename Profile = economy>
        using down4_down3_f64 = basic_down4_down3<double, Ch, Profile>; ///< in double
        template <std::size_t Ch, typename Profile = economy>
        using down4_down3_q15 = basic_down4_down3<q15, Ch, Profile>; ///< in Q15
        template <std::size_t Ch, typename Profile = economy>
        using down4_down3_q31 = basic_down4_down3<q31, Ch, Profile>; ///< in Q31
        template <std::size_t Ch, typename Profile = economy>
        using down4_down3_q4_27 = basic_down4_down3<q4_27, Ch, Profile>; ///< in Q4.27

        template <typename S, std::size_t Ch, typename Profile = economy>
        using basic_down6_down2 =
            basic_rational_chain<S, Ch, Profile, ratio_t<1, 6>, ratio_t<1, 2>>; ///< 1/12 at 120 dB
        template <std::size_t Ch, typename Profile = economy>
        using down6_down2 = basic_down6_down2<float, Ch, Profile>; ///< in float
        template <std::size_t Ch, typename Profile = economy>
        using down6_down2_f64 = basic_down6_down2<double, Ch, Profile>; ///< in double
        template <std::size_t Ch, typename Profile = economy>
        using down6_down2_q15 = basic_down6_down2<q15, Ch, Profile>; ///< in Q15
        template <std::size_t Ch, typename Profile = economy>
        using down6_down2_q31 = basic_down6_down2<q31, Ch, Profile>; ///< in Q31
        template <std::size_t Ch, typename Profile = economy>
        using down6_down2_q4_27 = basic_down6_down2<q4_27, Ch, Profile>; ///< in Q4.27

        template <typename S, std::size_t Ch, typename Profile = economy>
        using basic_down2_down4_down2 =
            basic_rational_chain<S, Ch, Profile, ratio_t<1, 2>, ratio_t<1, 4>, ratio_t<1, 2>>; ///< 1/16 at 70 dB
        template <std::size_t Ch, typename Profile = economy>
        using down2_down4_down2 = basic_down2_down4_down2<float, Ch, Profile>; ///< in float
        template <std::size_t Ch, typename Profile = economy>
        using down2_down4_down2_f64 = basic_down2_down4_down2<double, Ch, Profile>; ///< in double
        template <std::size_t Ch, typename Profile = economy>
        using down2_down4_down2_q15 = basic_down2_down4_down2<q15, Ch, Profile>; ///< in Q15
        template <std::size_t Ch, typename Profile = economy>
        using down2_down4_down2_q31 = basic_down2_down4_down2<q31, Ch, Profile>; ///< in Q31
        template <std::size_t Ch, typename Profile = economy>
        using down2_down4_down2_q4_27 = basic_down2_down4_down2<q4_27, Ch, Profile>; ///< in Q4.27

        template <typename S, std::size_t Ch, typename Profile = economy>
        using basic_down8_down2 =
            basic_rational_chain<S, Ch, Profile, ratio_t<1, 8>, ratio_t<1, 2>>; ///< 1/16 at 120 dB
        template <std::size_t Ch, typename Profile = economy>
        using down8_down2 = basic_down8_down2<float, Ch, Profile>; ///< in float
        template <std::size_t Ch, typename Profile = economy>
        using down8_down2_f64 = basic_down8_down2<double, Ch, Profile>; ///< in double
        template <std::size_t Ch, typename Profile = economy>
        using down8_down2_q15 = basic_down8_down2<q15, Ch, Profile>; ///< in Q15
        template <std::size_t Ch, typename Profile = economy>
        using down8_down2_q31 = basic_down8_down2<q31, Ch, Profile>; ///< in Q31
        template <std::size_t Ch, typename Profile = economy>
        using down8_down2_q4_27 = basic_down8_down2<q4_27, Ch, Profile>; ///< in Q4.27

        template <typename S, std::size_t Ch, typename Profile = economy>
        using basic_down4_down3_down2 =
            basic_rational_chain<S, Ch, Profile, ratio_t<1, 4>, ratio_t<1, 3>, ratio_t<1, 2>>; ///< 1/24
        template <std::size_t Ch, typename Profile = economy>
        using down4_down3_down2 = basic_down4_down3_down2<float, Ch, Profile>; ///< in float
        template <std::size_t Ch, typename Profile = economy>
        using down4_down3_down2_f64 = basic_down4_down3_down2<double, Ch, Profile>; ///< in double
        template <std::size_t Ch, typename Profile = economy>
        using down4_down3_down2_q15 = basic_down4_down3_down2<q15, Ch, Profile>; ///< in Q15
        template <std::size_t Ch, typename Profile = economy>
        using down4_down3_down2_q31 = basic_down4_down3_down2<q31, Ch, Profile>; ///< in Q31
        template <std::size_t Ch, typename Profile = economy>
        using down4_down3_down2_q4_27 = basic_down4_down3_down2<q4_27, Ch, Profile>; ///< in Q4.27

        template <typename S, std::size_t Ch, typename Profile = economy>
        using basic_down4_down4_down2 =
            basic_rational_chain<S, Ch, Profile, ratio_t<1, 4>, ratio_t<1, 4>, ratio_t<1, 2>>; ///< 1/32
        template <std::size_t Ch, typename Profile = economy>
        using down4_down4_down2 = basic_down4_down4_down2<float, Ch, Profile>; ///< in float
        template <std::size_t Ch, typename Profile = economy>
        using down4_down4_down2_f64 = basic_down4_down4_down2<double, Ch, Profile>; ///< in double
        template <std::size_t Ch, typename Profile = economy>
        using down4_down4_down2_q15 = basic_down4_down4_down2<q15, Ch, Profile>; ///< in Q15
        template <std::size_t Ch, typename Profile = economy>
        using down4_down4_down2_q31 = basic_down4_down4_down2<q31, Ch, Profile>; ///< in Q31
        template <std::size_t Ch, typename Profile = economy>
        using down4_down4_down2_q4_27 = basic_down4_down4_down2<q4_27, Ch, Profile>; ///< in Q4.27

        template <typename S, std::size_t Ch, typename Profile = economy>
        using basic_down4_down4_down3 =
            basic_rational_chain<S, Ch, Profile, ratio_t<1, 4>, ratio_t<1, 4>, ratio_t<1, 3>>; ///< 1/48 at 70 dB
        template <std::size_t Ch, typename Profile = economy>
        using down4_down4_down3 = basic_down4_down4_down3<float, Ch, Profile>; ///< in float
        template <std::size_t Ch, typename Profile = economy>
        using down4_down4_down3_f64 = basic_down4_down4_down3<double, Ch, Profile>; ///< in double
        template <std::size_t Ch, typename Profile = economy>
        using down4_down4_down3_q15 = basic_down4_down4_down3<q15, Ch, Profile>; ///< in Q15
        template <std::size_t Ch, typename Profile = economy>
        using down4_down4_down3_q31 = basic_down4_down4_down3<q31, Ch, Profile>; ///< in Q31
        template <std::size_t Ch, typename Profile = economy>
        using down4_down4_down3_q4_27 = basic_down4_down4_down3<q4_27, Ch, Profile>; ///< in Q4.27

        template <typename S, std::size_t Ch, typename Profile = economy>
        using basic_down4_down6_down2 =
            basic_rational_chain<S, Ch, Profile, ratio_t<1, 4>, ratio_t<1, 6>, ratio_t<1, 2>>; ///< 1/48 at 120 dB
        template <std::size_t Ch, typename Profile = economy>
        using down4_down6_down2 = basic_down4_down6_down2<float, Ch, Profile>; ///< in float
        template <std::size_t Ch, typename Profile = economy>
        using down4_down6_down2_f64 = basic_down4_down6_down2<double, Ch, Profile>; ///< in double
        template <std::size_t Ch, typename Profile = economy>
        using down4_down6_down2_q15 = basic_down4_down6_down2<q15, Ch, Profile>; ///< in Q15
        template <std::size_t Ch, typename Profile = economy>
        using down4_down6_down2_q31 = basic_down4_down6_down2<q31, Ch, Profile>; ///< in Q31
        template <std::size_t Ch, typename Profile = economy>
        using down4_down6_down2_q4_27 = basic_down4_down6_down2<q4_27, Ch, Profile>; ///< in Q4.27

        // ---- By intent ----

        template <typename S, std::size_t Ch, typename Profile = economy>
        using basic_down_by4 = basic_down2_down2<S, Ch, Profile>; ///< 1/4 at both tiers: down2_down2
        template <std::size_t Ch, typename Profile = economy>
        using down_by4 = basic_down_by4<float, Ch, Profile>; ///< in float
        template <std::size_t Ch, typename Profile = economy>
        using down_by4_f64 = basic_down_by4<double, Ch, Profile>; ///< in double
        template <std::size_t Ch, typename Profile = economy>
        using down_by4_q15 = basic_down_by4<q15, Ch, Profile>; ///< in Q15
        template <std::size_t Ch, typename Profile = economy>
        using down_by4_q31 = basic_down_by4<q31, Ch, Profile>; ///< in Q31
        template <std::size_t Ch, typename Profile = economy>
        using down_by4_q4_27 = basic_down_by4<q4_27, Ch, Profile>; ///< in Q4.27

        template <typename S, std::size_t Ch, typename Profile = economy>
        using basic_down_by8 = basic_down4_down2<S, Ch, Profile>; ///< 1/8 at both tiers: down4_down2
        template <std::size_t Ch, typename Profile = economy>
        using down_by8 = basic_down_by8<float, Ch, Profile>; ///< in float
        template <std::size_t Ch, typename Profile = economy>
        using down_by8_f64 = basic_down_by8<double, Ch, Profile>; ///< in double
        template <std::size_t Ch, typename Profile = economy>
        using down_by8_q15 = basic_down_by8<q15, Ch, Profile>; ///< in Q15
        template <std::size_t Ch, typename Profile = economy>
        using down_by8_q31 = basic_down_by8<q31, Ch, Profile>; ///< in Q31
        template <std::size_t Ch, typename Profile = economy>
        using down_by8_q4_27 = basic_down_by8<q4_27, Ch, Profile>; ///< in Q4.27

        template <typename S, std::size_t Ch, typename Profile = economy>
        using basic_down_by16 = basic_down2_down4_down2<S, Ch, Profile>; ///< 1/16 at 70 dB: down2_down4_down2
        template <std::size_t Ch, typename Profile = economy>
        using down_by16 = basic_down_by16<float, Ch, Profile>; ///< in float
        template <std::size_t Ch, typename Profile = economy>
        using down_by16_f64 = basic_down_by16<double, Ch, Profile>; ///< in double
        template <std::size_t Ch, typename Profile = economy>
        using down_by16_q15 = basic_down_by16<q15, Ch, Profile>; ///< in Q15
        template <std::size_t Ch, typename Profile = economy>
        using down_by16_q31 = basic_down_by16<q31, Ch, Profile>; ///< in Q31
        template <std::size_t Ch, typename Profile = economy>
        using down_by16_q4_27 = basic_down_by16<q4_27, Ch, Profile>; ///< in Q4.27

        template <typename S, std::size_t Ch, typename Profile = transparent>
        using basic_down_by16_transparent = basic_down8_down2<S, Ch, Profile>; ///< 1/16 at 120 dB: down8_down2
        template <std::size_t Ch, typename Profile = transparent>
        using down_by16_transparent = basic_down_by16_transparent<float, Ch, Profile>; ///< in float
        template <std::size_t Ch, typename Profile = transparent>
        using down_by16_transparent_f64 = basic_down_by16_transparent<double, Ch, Profile>; ///< in double
        template <std::size_t Ch, typename Profile = transparent>
        using down_by16_transparent_q15 = basic_down_by16_transparent<q15, Ch, Profile>; ///< in Q15
        template <std::size_t Ch, typename Profile = transparent>
        using down_by16_transparent_q31 = basic_down_by16_transparent<q31, Ch, Profile>; ///< in Q31
        template <std::size_t Ch, typename Profile = transparent>
        using down_by16_transparent_q4_27 = basic_down_by16_transparent<q4_27, Ch, Profile>; ///< in Q4.27

        template <typename S, std::size_t Ch, typename Profile = economy>
        using basic_up_by4 = basic_up2_up2<S, Ch, Profile>; ///< 4/1 at both tiers: up2_up2
        template <std::size_t Ch, typename Profile = economy>
        using up_by4 = basic_up_by4<float, Ch, Profile>; ///< in float
        template <std::size_t Ch, typename Profile = economy>
        using up_by4_f64 = basic_up_by4<double, Ch, Profile>; ///< in double
        template <std::size_t Ch, typename Profile = economy>
        using up_by4_q15 = basic_up_by4<q15, Ch, Profile>; ///< in Q15
        template <std::size_t Ch, typename Profile = economy>
        using up_by4_q31 = basic_up_by4<q31, Ch, Profile>; ///< in Q31
        template <std::size_t Ch, typename Profile = economy>
        using up_by4_q4_27 = basic_up_by4<q4_27, Ch, Profile>; ///< in Q4.27

        template <typename S, std::size_t Ch, typename Profile = economy>
        using basic_up_by8 = basic_up2_up4<S, Ch, Profile>; ///< 8/1 at both tiers: up2_up4
        template <std::size_t Ch, typename Profile = economy>
        using up_by8 = basic_up_by8<float, Ch, Profile>; ///< in float
        template <std::size_t Ch, typename Profile = economy>
        using up_by8_f64 = basic_up_by8<double, Ch, Profile>; ///< in double
        template <std::size_t Ch, typename Profile = economy>
        using up_by8_q15 = basic_up_by8<q15, Ch, Profile>; ///< in Q15
        template <std::size_t Ch, typename Profile = economy>
        using up_by8_q31 = basic_up_by8<q31, Ch, Profile>; ///< in Q31
        template <std::size_t Ch, typename Profile = economy>
        using up_by8_q4_27 = basic_up_by8<q4_27, Ch, Profile>; ///< in Q4.27

        template <typename S, std::size_t Ch, typename Profile = economy>
        using basic_up_by16 = basic_up2_up4_up2<S, Ch, Profile>; ///< 16/1 at 70 dB: up2_up4_up2
        template <std::size_t Ch, typename Profile = economy>
        using up_by16 = basic_up_by16<float, Ch, Profile>; ///< in float
        template <std::size_t Ch, typename Profile = economy>
        using up_by16_f64 = basic_up_by16<double, Ch, Profile>; ///< in double
        template <std::size_t Ch, typename Profile = economy>
        using up_by16_q15 = basic_up_by16<q15, Ch, Profile>; ///< in Q15
        template <std::size_t Ch, typename Profile = economy>
        using up_by16_q31 = basic_up_by16<q31, Ch, Profile>; ///< in Q31
        template <std::size_t Ch, typename Profile = economy>
        using up_by16_q4_27 = basic_up_by16<q4_27, Ch, Profile>; ///< in Q4.27

        template <typename S, std::size_t Ch, typename Profile = transparent>
        using basic_up_by16_transparent = basic_up2_up8<S, Ch, Profile>; ///< 16/1 at 120 dB: up2_up8
        template <std::size_t Ch, typename Profile = transparent>
        using up_by16_transparent = basic_up_by16_transparent<float, Ch, Profile>; ///< in float
        template <std::size_t Ch, typename Profile = transparent>
        using up_by16_transparent_f64 = basic_up_by16_transparent<double, Ch, Profile>; ///< in double
        template <std::size_t Ch, typename Profile = transparent>
        using up_by16_transparent_q15 = basic_up_by16_transparent<q15, Ch, Profile>; ///< in Q15
        template <std::size_t Ch, typename Profile = transparent>
        using up_by16_transparent_q31 = basic_up_by16_transparent<q31, Ch, Profile>; ///< in Q31
        template <std::size_t Ch, typename Profile = transparent>
        using up_by16_transparent_q4_27 = basic_up_by16_transparent<q4_27, Ch, Profile>; ///< in Q4.27

    } // namespace CATENAE_ABI
} // namespace catenae

#endif // CATENAE_RATIONAL_CHAIN_H
