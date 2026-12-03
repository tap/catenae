// Copyright 2026 Timothy Place and the catenae contributors
// An emit over a stage, which is not a generator: an emit holds a type that specialises is_generator.
// Verifies CAT-EMIT-002.
// Expect: catenae: an emit holds a generator
#include "catenae/emit.h"
#include "catenae/gain.h"
#include "catenae/noise.h"

namespace cf {
#ifdef CATENAE_CF_CONTROL
    using held_t = catenae::noise<float, 1>;
#else
    using held_t = catenae::gain<float, 1>;
#endif
    using emit_t = catenae::emit<1, held_t>;
} // namespace cf

static_assert(catenae::stage_traits<cf::emit_t>::opted_in, "a stage");
