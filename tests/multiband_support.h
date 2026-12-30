/// @file multiband_support.h
/// @brief What the multiband's batteries share beyond the holder's: a splitter from outside the
/// library, a shaper for a band, a dry signal beside a multiband and inside its bands, and a chain's
/// response held against the one its crossover has in exact arithmetic.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_TESTS_MULTIBAND_SUPPORT_H
#define CATENAE_TESTS_MULTIBAND_SUPPORT_H

#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/band_sum.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/each_band.h"
#include "catenae/gain.h"
#include "catenae/map.h"
#include "catenae/mix.h"
#include "catenae/multiband.h"
#include "catenae/parallel.h"
#include "catenae/splits_into_bands.h"
#include "catenae/stage.h"
#include "crossover_support.h"
#include "each_band_support.h"

namespace multiband_support {

    /// A splitter of an author's own: band 0 is a quarter of its input and band 1 the rest of it.
    template <std::size_t Ch>
    class shares : public catenae::one_to_one_immediate {
      public:
        using input_port                    = catenae::port<float, Ch>;
        using output_port                   = catenae::port<float, 2 * Ch>;
        using workspace                     = catenae::no_workspace;
        static constexpr bool is_in_place   = false;
        static constexpr bool rests_at_zero = true;

        struct state {};

        std::size_t run(state&, workspace&, catenae::span<const float> in, catenae::span<float> out) const noexcept {
            const std::size_t frames = in.size() / Ch;
            for (std::size_t f = 0; f < frames; ++f) {
                for (std::size_t c = 0; c < Ch; ++c) {
                    const float part         = 0.25f * in[f * Ch + c];
                    out[f * 2 * Ch + c]      = part;
                    out[f * 2 * Ch + Ch + c] = in[f * Ch + c] - part;
                }
            }
            return frames;
        }
    };

    /// One that says it writes two bands and writes three channels for each of its input's.
    class boaster : public catenae::one_to_one_immediate {
      public:
        using input_port                    = catenae::port<float, 2>;
        using output_port                   = catenae::port<float, 6>;
        using workspace                     = catenae::no_workspace;
        static constexpr bool is_in_place   = false;
        static constexpr bool rests_at_zero = true;

        struct state {};

        std::size_t run(state&, workspace&, catenae::span<const float> in, catenae::span<float> out) const noexcept {
            for (std::size_t i = 0; i < out.size(); ++i) {
                out[i] = in[i / 6 * 2 + i % 2];
            }
            return in.size() / 2;
        }
    };

    /// The ports of a splitter whose signal is spectra and not audio; only its type is asked about.
    struct of_spectra {
        using input_port  = catenae::spectrum<float, 1, 9>;
        using output_port = catenae::spectrum<float, 2, 9>;
    };

    /// The ports of a splitter that says it writes `Bands` bands; only its type is asked about too.
    template <typename In, typename Out, std::size_t Bands>
    struct claims {
        using input_port  = In;
        using output_port = Out;
    };

} // namespace multiband_support


namespace catenae {

    template <std::size_t Ch>
    struct is_stage<multiband_support::shares<Ch>> : std::true_type {};

    template <std::size_t Ch>
    struct splits_into_bands<multiband_support::shares<Ch>> : std::integral_constant<std::size_t, 2> {};

    template <>
    struct is_stage<multiband_support::boaster> : std::true_type {};

    template <>
    struct splits_into_bands<multiband_support::boaster> : std::integral_constant<std::size_t, 2> {};

    template <>
    struct is_stage<multiband_support::of_spectra> : std::true_type {};

    template <>
    struct splits_into_bands<multiband_support::of_spectra> : std::integral_constant<std::size_t, 2> {};

    template <typename In, typename Out, std::size_t Bands>
    struct is_stage<multiband_support::claims<In, Out, Bands>> : std::true_type {};

    template <typename In, typename Out, std::size_t Bands>
    struct splits_into_bands<multiband_support::claims<In, Out, Bands>> : std::integral_constant<std::size_t, Bands> {};

} // namespace catenae


namespace multiband_support {

    using catenae::operator|;
    using each_band_support::level;

    /// A type as a stage's is written, with no reference and no const.
    template <typename T>
    using plain = std::remove_const_t<std::remove_reference_t<T>>;

    /// How many stages a chain is written of.
    template <typename C>
    inline constexpr std::size_t stages_in = 0;

    template <typename... Stages>
    inline constexpr std::size_t stages_in<catenae::chain<Stages...>> = sizeof...(Stages);

    /// A curve that bends, x / (1 + |x|): a stage that is not linear, with no maths library in it.
    template <typename S>
    struct bend {
        constexpr S operator()(S x) const noexcept {
            return x / (S{1} + (x < S{0} ? -x : x));
        }
    };

    /// The same in Q4.27, rounded toward zero.
    template <>
    struct bend<catenae::q4_27> {
        constexpr std::int32_t operator()(std::int32_t x) const noexcept {
            constexpr std::int64_t one  = 134217728;
            const std::int64_t     wide = x;
            return static_cast<std::int32_t>(wide * one / (one + (wide < 0 ? -wide : wide)));
        }
    };

    /// A shaper for a band.
    template <typename S, std::size_t Ch>
    using shaper = catenae::map<S, Ch, bend<S>>;

    template <typename S, std::size_t Ch>
    constexpr shaper<S, Ch> shaped() noexcept {
        return shaper<S, Ch>{bend<S>{}};
    }

    // --- A dry signal, three ways ----------------------------------------------------------------

    /// `Copies` copies of `Ch` channels side by side.
    template <typename S, std::size_t Ch, std::size_t Copies>
    constexpr catenae::mix<S, Ch, Copies * Ch> copies() {
        std::array<S, Copies * Ch * Ch> m{};
        for (std::size_t o = 0; o < Copies * Ch; ++o) {
            m[o * Ch + o % Ch] = S{1};
        }
        return catenae::mix<S, Ch, Copies * Ch>(m, 0);
    }

    /// The sum of two sets of `Ch` channels, the first at `dry` and the second at `wet`.
    template <typename S, std::size_t Ch>
    constexpr catenae::mix<S, 2 * Ch, Ch> blend(double dry, double wet) {
        std::array<S, 2 * Ch * Ch> m{};
        for (std::size_t o = 0; o < Ch; ++o) {
            m[o * 2 * Ch + o]      = static_cast<S>(dry);
            m[o * 2 * Ch + Ch + o] = static_cast<S>(wet);
        }
        return catenae::mix<S, 2 * Ch, Ch>(m, 0);
    }

    /// The input at `dry` beside the whole multiband at `wet`: what cancels wherever the crossovers'
    /// all-passes together turn the phase by an odd count of half turns.
    template <typename S, std::size_t Ch, typename Multiband>
    constexpr auto dry_beside(const Multiband& multiband, double dry, double wet) {
        const auto arms =
            catenae::parallel<catenae::gain<S, Ch>, Multiband, catenae::align::by_caller>(level<S, Ch>(1.0), multiband);
        return copies<S, Ch, 2>() | arms | blend<S, Ch>(dry, wet);
    }

    /// A band's own stage beside that band as the crossover made it, and their blend: both arms have the
    /// band's phase, and `parallel` holds the dry one back by the stage's latency.
    template <typename S, std::size_t Ch, typename Stage>
    constexpr auto with_dry(const Stage& stage, double dry, double wet) {
        return copies<S, Ch, 2>() | catenae::parallel<catenae::gain<S, Ch>, Stage>(level<S, Ch>(1.0), stage)
               | blend<S, Ch>(dry, wet);
    }

    // --- A response against exact arithmetic -----------------------------------------------------

    /// How long an impulse response is taken for: the slowest pole of any crossover here has decayed by
    /// more than 400 dB, so what is left out is under a double's rounding.
    constexpr std::size_t response_frames = 4096;

    /// The grid: 24 points to the octave from 20 Hz to 22 kHz, 1 kHz among them.
    constexpr int first_point = -135;
    constexpr int last_point  = 107;

    inline double hertz_at(int point) {
        return 1000.0 * std::exp2(static_cast<double>(point) / 24.0);
    }

    /// A frequency in hertz as the closed form takes it, in cycles per sample.
    inline long double cycles(double hz) {
        return static_cast<long double>(hz) / static_cast<long double>(crossover_support::rate);
    }

    /// Every band's response at `hz` in exact arithmetic, the lowest first. Out of line: inlined, GCC 13
    /// warns of a null pointer in the vector it makes.
    CATENAE_NOINLINE inline std::vector<crossover_support::complex_long>
    bands_at(const crossover_support::closed_form& exact, double hz) {
        return exact.bands(cycles(hz));
    }

    /// What a delay of `frames` frames makes of `hz`.
    inline crossover_support::complex_long later_by(double frames, double hz) {
        return std::polar(1.0L, -2.0L * crossover_support::pi_long * static_cast<long double>(frames) * cycles(hz));
    }

    /// The least and the most of a magnitude over the grid, and where the least is.
    struct extremes {
        double least; ///< dB
        double at;    ///< its frequency, in hertz
        double most;  ///< dB
    };

    /// Holds a chain's impulse response against `exact`, a function of a frequency in hertz that gives the
    /// complex response the chain has in exact arithmetic: over the grid, every point on a host and every
    /// fifth on a board, and wherever the least is. Returns what the least and the most are.
    template <typename Exact>
    extremes follows(const std::vector<double>& heard, Exact exact, double tolerance) {
        using crossover_support::complex_long;
        using crossover_support::decibels;
        const auto error = [&](double hz) {
            const std::complex<double> got  = each_band_support::response(heard, hz);
            const complex_long         want = exact(hz);
            return std::abs(got
                            - std::complex<double>(static_cast<double>(want.real()), static_cast<double>(want.imag())));
        };
        extremes found{1.0e9, 0.0, -1.0e9};
        for (int k = first_point; k <= last_point; ++k) {
            const double hz = hertz_at(k);
            const double db = decibels(static_cast<double>(std::abs(exact(hz))));
            if (db < found.least) {
                found.least = db;
                found.at    = hz;
            }
            found.most = db > found.most ? db : found.most;
            if ((k - first_point) % crossover_support::sized(1, 5) == 0) {
                EXPECT_LT(error(hz), tolerance) << hz << " Hz";
            }
        }
        EXPECT_LT(error(found.at), tolerance) << found.at << " Hz, where the least is";
        return found;
    }

} // namespace multiband_support

#endif // CATENAE_TESTS_MULTIBAND_SUPPORT_H
