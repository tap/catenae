// Copyright 2026 Timothy Place and the catenae contributors
// An emit of two channels over a tone of one: an emit's channel count is its generator's port's.
// Verifies CAT-EMIT-002.
// Expect: catenae: an emit's channel count is its generator's port's
#include "catenae/emit.h"
#include "catenae/tone.h"

namespace cf {
#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_channels = 1;
#else
    constexpr std::size_t k_channels = 2;
#endif
    using emit_t = catenae::emit<k_channels, catenae::tone<float, 1>>;
} // namespace cf

static_assert(catenae::stage_traits<cf::emit_t>::opted_in, "a stage");
