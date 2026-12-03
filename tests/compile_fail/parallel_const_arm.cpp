// Copyright 2026 Timothy Place and the catenae contributors
// A parallel written with the const type of a constant arm: parallel{a, b} deduces the arm's own.
// Verifies CAT-CHAIN-017.
// Expect: catenae: a stage that another holds is named by its own type
#include <type_traits>

#include "catenae/delay.h"
#include "catenae/gain.h"
#include "catenae/parallel.h"

namespace cf {
    constexpr catenae::delay<float, 1, 4> k_late{};
#ifdef CATENAE_CF_CONTROL
    using arm = std::remove_const_t<decltype(k_late)>;
#else
    using arm = decltype(k_late);
#endif
    using arms_t = catenae::parallel<arm, catenae::gain<float, 1>>;
} // namespace cf

static_assert(sizeof(cf::arms_t) != 0, "a parallel");
