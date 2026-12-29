/// @file splits_into_bands.h
/// @brief `splits_into_bands<T>`: how many bands of its input's channels a stage writes side by side,
/// and 0 for a stage that writes none.
///
/// A stage that splits its input into bands says so here, and nothing is inferred: a count of bands
/// and a product of widths would also be two mono stages widened to stereo and laid side by side,
/// whose sum is left plus right on both sides. Its output's channels are then its input's, band by
/// band from the lowest, channel c of band b being channel `b * Ch + c`. The library's own say it
/// each in its own header, and a `named` of one is one too. A stage outside the library says it by a
/// specialisation, as it says `is_stage`:
///
///     template <>
///     struct catenae::splits_into_bands<my_split> : std::integral_constant<std::size_t, 3> {};
///
/// A chain does not say it, whatever it ends in: its bands are joined to what follows with `|`.
///
/// | Contract      |                                                                                       |
/// |---------------|---------------------------------------------------------------------------------------|
/// | Value         | the count of bands, the stage's output being that many times its input's channels     |
/// | By default    | 0: the stage writes no bands                                                          |
/// | Says it       | `crossover` and `filter_bank`, and an outside stage by a specialisation               |
/// | Follows       | `named<Name, Stage>` is what its stage is; a const type is the type                   |
/// | Layout        | band b's channel c is channel `b * Ch + c`, the lowest band first                     |
///
/// Its requirements, @reqref{CAT-SPLITS-INTO-BANDS-001} to @reqref{CAT-SPLITS-INTO-BANDS-005}, are
/// in `requirements/splits_into_bands.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_SPLITS_INTO_BANDS_H
#define CATENAE_SPLITS_INTO_BANDS_H

#include <cstddef>
#include <type_traits>

#include "catenae/fwd.h"
#include "catenae/named.h"
#include "catenae/namespace.h"

CATENAE_BEGIN_NAMESPACE


/// How many bands T writes side by side; 0 for a stage that writes none.
template <typename T>
struct splits_into_bands : std::integral_constant<std::size_t, 0> {};

template <typename T>
struct splits_into_bands<const T> : splits_into_bands<T> {};

template <typename Name, typename Stage>
struct splits_into_bands<named<Name, Stage>> : splits_into_bands<Stage> {};


CATENAE_END_NAMESPACE

#endif // CATENAE_SPLITS_INTO_BANDS_H
