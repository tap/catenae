// Copyright 2026 Timothy Place and the catenae contributors
// A chain written with a const stage's type as a member: decltype of a constexpr stage is const.
// Verifies CAT-CHAIN-017.
// Expect: catenae: a stage that another holds is named by its own type
#include <type_traits>

#include "catenae/chain.h"
#include "catenae/gain.h"

namespace cf {
    constexpr catenae::gain<float, 1> k_level{1.0f, 0};
#ifdef CATENAE_CF_CONTROL
    using member = std::remove_const_t<decltype(k_level)>;
#else
    using member = decltype(k_level);
#endif
    using chain_t = catenae::chain<member>;
} // namespace cf

static_assert(cf::chain_t::input_group == 1, "a chain of one");
