/// @file rational_chain.h
/// @brief `rational_chain`: rational's stages in sequence at one profile, each designed at
/// its own rate; the coverage matrix's named chains and the chains by 4, 8 and 16 by intent.
///
/// | Contract   |                                                                              |
/// |------------|------------------------------------------------------------------------------|
/// | Type       | `rational_chain<S, Ch, Profile, Ratios...>` is the `chain<>` of              |
/// |            | `rational<S, Ch, R_i, Profile, d_i>` in order: a type, written by the        |
/// |            | caller (D13), never looked up from a pair of rates (D12)                     |
/// | Divisors   | d_i, stage i's design divisor: its lower rate over the chain's lowest, the   |
/// |            | largest 2^a 3^b at or below that quotient, computed when the type is formed; |
/// |            | a chain that needs one the profiles do not pin (1, 2, 3, 4, 6, 8, 12) does   |
/// |            | not compile, with `nyquist_at`'s message                                     |
/// | Profile    | the chain's: f_pass is the profile's at the chain's lowest rate, so a stage  |
/// |            | further from it is shorter; no default on the general form                   |
/// | Named      | the 25 chains of the coverage matrix's within-family rows at both attenuation |
/// |            | tiers, named by their stages in order; each a family as the stages are:      |
/// |            | `up2_up3<S, Ch, Profile = economy>`, in every format                         |
/// | By intent  | `down_by4` to `up_by16_transparent`: eight, each the coverage matrix's       |
/// |            | chain at its tier; `_transparent` the 120 dB tier's, at transparent unless   |
/// |            | named, where the tiers differ (by 16 alone); every one runs at every profile |
/// | Contract   | `chain<>`'s: the counts, the exact latency at the output rate, the flush     |
/// | Method     | SampleRateTap's rational/chain.h at 4496888 (NOTICE.md): `design_divisor`,   |
/// |            | `chain_rates` and the named chains                                           |
/// | Rationale  | D12, D13, D37, PLAN.md 3.3                                                   |
///
/// @req{CAT-RATIONAL-CHAIN-001} Each stage's design divisor is its lower rate over the chain's
/// lowest, rounded down to 2^a 3^b, and a chain whose divisor the profiles do not pin does not
/// compile, with the reason.
///
/// @req{CAT-RATIONAL-CHAIN-002} The named chains are the coverage matrix's: every within-family
/// row's chain at each tier is a single stage or one of the 25, and each row's ratio, divisors,
/// MACs per output and latency at every profile are the matrix's.
///
/// @req{CAT-RATIONAL-CHAIN-003} The 25 at every profile reproduce their pins: double, Q15 and Q31
/// bit for bit, its flush a prefix of the zero-padded run, Q4.27 Q31's words, and float within
/// its measured floor of double; and scipy's at economy, within their floors.
///
/// @req{CAT-RATIONAL-CHAIN-004} On tones, the chain of every within-family row of the coverage
/// matrix at every profile, in float and double: every image and alias of a passband tone, and
/// each of a stopband tone that lands in the passband, is at or below -A beside a passband tone
/// at unity, A the profile's 70 or 120 dB (what a stopband tone leaves between the passband's
/// edge and the output's Nyquist frequency is unspecified), and a passband tone's gain is within
/// 0.01 dB a stage of unity, 0.0001 dB a stage at transparent.
///
/// @req{CAT-RATIONAL-CHAIN-005} A chain down by 4, 8 or 16, a transform pair and the chain back
/// up delay by the whole chain's exact latency, a whole number of frames: a change of zero added
/// to the input so delayed is the input bit for bit, and a tone removed at the low rate is at or
/// below -60 dB (-100 dB at transparent) at that delay, and only 2 sin(pi f / rate) of it a
/// frame either side.
///
/// @req{CAT-RATIONAL-CHAIN-006} A non-finite input reaches only its own channel and only the
/// outputs each stage's window covers in turn; every other output is the bits of a chain fed
/// finite samples in its place.
///
/// @req{CAT-RATIONAL-CHAIN-007} A constant comes out of a chain at its level, exactly in Q15,
/// Q31 and Q4.27; and on the reference noise at economy a Q15 chain is within 4e-4 of the double
/// chain, its RMS departure below -80 dBFS, and a Q31 chain within 1e-8.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_RATIONAL_CHAIN_H
#define CATENAE_RATIONAL_CHAIN_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

#include "catenae/chain.h"
#include "catenae/namespace.h"
#include "catenae/profile.h"
#include "catenae/ratio.h"
#include "catenae/resample.h"
#include "catenae/sample_format.h"

CATENAE_BEGIN_NAMESPACE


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
        using type = chain<rational<S, Ch, Rs, Profile, rational_chain_rates<Rs...>::divisors()[I]>...>;
    };

} // namespace detail


/// rational's stages at the ratios `Ratios`, in order, over `port<S, Ch>`, at
/// `Profile`, each designed at its own design divisor: a `chain<>`.
template <typename S, std::size_t Ch, typename Profile, typename... Ratios>
using rational_chain =
    typename detail::rational_chain_of<S, Ch, Profile, std::make_index_sequence<sizeof...(Ratios)>, Ratios...>::type;

// ---- The coverage matrix's chains, named by their stages ----

template <typename S, std::size_t Ch, typename Profile = economy>
using up2_ratio3over2 =
    rational_chain<S, Ch, Profile, ratio_t<2, 1>, ratio_t<3, 2>>; ///< 3/1 at 120 dB (one up3 at 70 dB)

template <typename S, std::size_t Ch, typename Profile = economy>
using up2_up2 = rational_chain<S, Ch, Profile, ratio_t<2, 1>, ratio_t<2, 1>>; ///< 4/1

template <typename S, std::size_t Ch, typename Profile = economy>
using up2_up3 = rational_chain<S, Ch, Profile, ratio_t<2, 1>, ratio_t<3, 1>>; ///< 6/1

template <typename S, std::size_t Ch, typename Profile = economy>
using up2_up4 = rational_chain<S, Ch, Profile, ratio_t<2, 1>, ratio_t<4, 1>>; ///< 8/1

template <typename S, std::size_t Ch, typename Profile = economy>
using up3_up4 = rational_chain<S, Ch, Profile, ratio_t<3, 1>, ratio_t<4, 1>>; ///< 12/1 at 70 dB

template <typename S, std::size_t Ch, typename Profile = economy>
using up2_up6 = rational_chain<S, Ch, Profile, ratio_t<2, 1>, ratio_t<6, 1>>; ///< 12/1 at 120 dB

template <typename S, std::size_t Ch, typename Profile = economy>
using up2_up4_up2 = rational_chain<S, Ch, Profile, ratio_t<2, 1>, ratio_t<4, 1>, ratio_t<2, 1>>; ///< 16/1 at 70 dB

template <typename S, std::size_t Ch, typename Profile = economy>
using up2_up8 = rational_chain<S, Ch, Profile, ratio_t<2, 1>, ratio_t<8, 1>>; ///< 16/1 at 120 dB

template <typename S, std::size_t Ch, typename Profile = economy>
using up2_up3_up4 = rational_chain<S, Ch, Profile, ratio_t<2, 1>, ratio_t<3, 1>, ratio_t<4, 1>>; ///< 24/1

template <typename S, std::size_t Ch, typename Profile = economy>
using up2_up4_up4 = rational_chain<S, Ch, Profile, ratio_t<2, 1>, ratio_t<4, 1>, ratio_t<4, 1>>; ///< 32/1

template <typename S, std::size_t Ch, typename Profile = economy>
using up3_up4_up4 = rational_chain<S, Ch, Profile, ratio_t<3, 1>, ratio_t<4, 1>, ratio_t<4, 1>>; ///< 48/1 at 70 dB

template <typename S, std::size_t Ch, typename Profile = economy>
using up2_up6_up4 = rational_chain<S, Ch, Profile, ratio_t<2, 1>, ratio_t<6, 1>, ratio_t<4, 1>>; ///< 48/1 at 120 dB

template <typename S, std::size_t Ch, typename Profile = economy>
using up2_ratio4over3 = rational_chain<S, Ch, Profile, ratio_t<2, 1>, ratio_t<4, 3>>; ///< 8/3

template <typename S, std::size_t Ch, typename Profile = economy>
using ratio3over4_down2 = rational_chain<S, Ch, Profile, ratio_t<3, 4>, ratio_t<1, 2>>; ///< 3/8

template <typename S, std::size_t Ch, typename Profile = economy>
using down2_down2 = rational_chain<S, Ch, Profile, ratio_t<1, 2>, ratio_t<1, 2>>; ///< 1/4

template <typename S, std::size_t Ch, typename Profile = economy>
using down3_down2 = rational_chain<S, Ch, Profile, ratio_t<1, 3>, ratio_t<1, 2>>; ///< 1/6

template <typename S, std::size_t Ch, typename Profile = economy>
using down4_down2 = rational_chain<S, Ch, Profile, ratio_t<1, 4>, ratio_t<1, 2>>; ///< 1/8

template <typename S, std::size_t Ch, typename Profile = economy>
using down4_down3 = rational_chain<S, Ch, Profile, ratio_t<1, 4>, ratio_t<1, 3>>; ///< 1/12 at 70 dB

template <typename S, std::size_t Ch, typename Profile = economy>
using down6_down2 = rational_chain<S, Ch, Profile, ratio_t<1, 6>, ratio_t<1, 2>>; ///< 1/12 at 120 dB

template <typename S, std::size_t Ch, typename Profile = economy>
using down2_down4_down2 =
    rational_chain<S, Ch, Profile, ratio_t<1, 2>, ratio_t<1, 4>, ratio_t<1, 2>>; ///< 1/16 at 70 dB

template <typename S, std::size_t Ch, typename Profile = economy>
using down8_down2 = rational_chain<S, Ch, Profile, ratio_t<1, 8>, ratio_t<1, 2>>; ///< 1/16 at 120 dB

template <typename S, std::size_t Ch, typename Profile = economy>
using down4_down3_down2 = rational_chain<S, Ch, Profile, ratio_t<1, 4>, ratio_t<1, 3>, ratio_t<1, 2>>; ///< 1/24

template <typename S, std::size_t Ch, typename Profile = economy>
using down4_down4_down2 = rational_chain<S, Ch, Profile, ratio_t<1, 4>, ratio_t<1, 4>, ratio_t<1, 2>>; ///< 1/32

template <typename S, std::size_t Ch, typename Profile = economy>
using down4_down4_down3 =
    rational_chain<S, Ch, Profile, ratio_t<1, 4>, ratio_t<1, 4>, ratio_t<1, 3>>; ///< 1/48 at 70 dB

template <typename S, std::size_t Ch, typename Profile = economy>
using down4_down6_down2 =
    rational_chain<S, Ch, Profile, ratio_t<1, 4>, ratio_t<1, 6>, ratio_t<1, 2>>; ///< 1/48 at 120 dB

// ---- By intent ----

template <typename S, std::size_t Ch, typename Profile = economy>
using down_by4 = down2_down2<S, Ch, Profile>; ///< 1/4 at both tiers: down2_down2

template <typename S, std::size_t Ch, typename Profile = economy>
using down_by8 = down4_down2<S, Ch, Profile>; ///< 1/8 at both tiers: down4_down2

template <typename S, std::size_t Ch, typename Profile = economy>
using down_by16 = down2_down4_down2<S, Ch, Profile>; ///< 1/16 at 70 dB: down2_down4_down2

template <typename S, std::size_t Ch, typename Profile = transparent>
using down_by16_transparent = down8_down2<S, Ch, Profile>; ///< 1/16 at 120 dB: down8_down2

template <typename S, std::size_t Ch, typename Profile = economy>
using up_by4 = up2_up2<S, Ch, Profile>; ///< 4/1 at both tiers: up2_up2

template <typename S, std::size_t Ch, typename Profile = economy>
using up_by8 = up2_up4<S, Ch, Profile>; ///< 8/1 at both tiers: up2_up4

template <typename S, std::size_t Ch, typename Profile = economy>
using up_by16 = up2_up4_up2<S, Ch, Profile>; ///< 16/1 at 70 dB: up2_up4_up2

template <typename S, std::size_t Ch, typename Profile = transparent>
using up_by16_transparent = up2_up8<S, Ch, Profile>; ///< 16/1 at 120 dB: up2_up8


CATENAE_END_NAMESPACE

#endif // CATENAE_RATIONAL_CHAIN_H
