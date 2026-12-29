// Copyright 2026 Timothy Place

/// @file splits_into_bands.h
/// @brief `splits_into_bands<T>`: how many bands of its input's channels a stage writes side by side,
/// and 0 for a stage that writes no bands.
///
/// Throwaway (docs/sketches/multiband). A multiband's first part is a stage that says so, and nothing
/// is inferred: a count of bands and a product of widths would also be two mono stages widened to
/// stereo and laid side by side, whose sum is left plus right on both sides. A stage of a caller's own
/// that splits its input says it by a specialisation, as it says `is_stage`:
///
///     template <...> struct sketch::splits_into_bands<my_split<...>> : std::integral_constant<std::size_t, 3> {};
///
/// Its output's channels are then its input's, band by band from the lowest: channel c of band b is
/// channel b Ch + c. The crossover and the filter bank say it, and a `named` of either is one too. A
/// chain does not, whatever it ends in: its bands are joined with `|`, `chain | each_band{...} |
/// band_sum<...>{}`. In the library each stage's own header states it; here both stand below, declared
/// ahead of their headers, so that neither needs this one.

#ifndef SKETCH_SPLITS_INTO_BANDS_H
#define SKETCH_SPLITS_INTO_BANDS_H

#include <cstddef>
#include <type_traits>

#include "catenae/named.h"
#include "sketch/redesign.h"

namespace sketch {


    template <typename T>
    struct splits_into_bands : std::integral_constant<std::size_t, 0> {};

    template <typename T>
    struct splits_into_bands<const T> : splits_into_bands<T> {};

    template <typename Name, typename Stage>
    struct splits_into_bands<catenae::named<Name, Stage>> : splits_into_bands<Stage> {};


    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Order, redesign Redesign>
    class crossover;

    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections, redesign Redesign>
    class filter_bank;

    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Order, redesign Redesign>
    struct splits_into_bands<crossover<S, Ch, Bands, Order, Redesign>> : std::integral_constant<std::size_t, Bands> {};

    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections, redesign Redesign>
    struct splits_into_bands<filter_bank<S, Ch, Bands, Sections, Redesign>>
    : std::integral_constant<std::size_t, Bands> {};


} // namespace sketch

#endif // SKETCH_SPLITS_INTO_BANDS_H
