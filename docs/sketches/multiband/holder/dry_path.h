// Copyright 2026 Timothy Place

/// @file dry_path.h
/// @brief Parallel compression over a multiband, three ways: the dry signal beside the whole of it,
/// which nulls, a dry `gain` beside the stage inside each band, and the unprocessed bands' own sum.
///
/// Throwaway (docs/sketches/multiband).

#ifndef SKETCH_HOLDER_DRY_PATH_H
#define SKETCH_HOLDER_DRY_PATH_H

#include "multiband_support.h"

namespace holder_test {

    using catenae::operator|;

    /// `Copies` copies of `Ch` channels side by side.
    template <typename S, std::size_t Ch, std::size_t Copies>
    constexpr catenae::mix<S, Ch, Copies * Ch> copies() {
        std::array<S, Copies * Ch * Ch> m{};
        for (std::size_t o = 0; o < Copies * Ch; ++o) {
            m[o * Ch + o % Ch] = S{1};
        }
        return catenae::mix<S, Ch, Copies * Ch>(m, 0);
    }

    /// The sum of two sets of `Ch` channels, the first at `a` and the second at `b`.
    template <typename S, std::size_t Ch>
    constexpr catenae::mix<S, 2 * Ch, Ch> blend(double a, double b) {
        std::array<S, 2 * Ch * Ch> m{};
        for (std::size_t o = 0; o < Ch; ++o) {
            m[o * 2 * Ch + o]      = static_cast<S>(a);
            m[o * 2 * Ch + Ch + o] = static_cast<S>(b);
        }
        return catenae::mix<S, 2 * Ch, Ch>(m, 0);
    }

    // The naive way: the input at `dry` beside the whole multiband at `wet`. The bands' sum is the input
    // through an all-pass, so the two arms cancel where that turns the phase by an odd count of half turns:
    // at the crossover for two bands at LR4, and elsewhere in general.
    template <typename S, std::size_t Ch, typename Multiband>
    constexpr auto dry_beside(const Multiband& multiband, double dry, double wet) {
        const auto arms =
            catenae::parallel<catenae::gain<S, Ch>, Multiband, catenae::align::by_caller>(level<S, Ch>(1.0), multiband);
        return copies<S, Ch, 2>() | arms | blend<S, Ch>(dry, wet);
    }

    // The way to write it: in each band, a dry `gain` beside the band's own stage, and their blend. The
    // dry signal is the band as the crossover made it, so both arms have its phase. `parallel` holds the
    // dry arm back by the stage's latency where it has one.
    template <typename S, std::size_t Ch, typename Stage>
    constexpr auto with_dry(const Stage& stage, double dry, double wet) {
        return copies<S, Ch, 2>() | catenae::parallel<catenae::gain<S, Ch>, Stage>(level<S, Ch>(1.0), stage)
               | blend<S, Ch>(dry, wet);
    }

    // The same sound from one split and one blend: the crossover's bands copied, one copy summed as it is
    // and the other through the stages.
    template <typename S, std::size_t Ch, typename Crossover, typename... Stages>
    constexpr auto dry_bands_sum(const Crossover& crossover, double dry, double wet, const Stages&... stages) {
        constexpr std::size_t bands = sizeof...(Stages);
        using sum                   = sketch::band_sum<S, Ch, bands>;
        const auto processed        = sketch::each_band<Stages...>(stages...) | sum{};
        using processed_t           = std::remove_const_t<decltype(processed)>;
        return crossover | copies<S, bands * Ch, 2>() | sketch::each_band<sum, processed_t>(sum{}, processed)
               | blend<S, Ch>(dry, wet);
    }

} // namespace holder_test

#endif // SKETCH_HOLDER_DRY_PATH_H
