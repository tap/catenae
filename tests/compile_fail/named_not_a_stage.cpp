// Copyright 2026 Timothy Place and the catenae contributors
// A name given to a type that is not a stage.
// Verifies CAT-NAMED-003.
// Expect: catenae: named<Name, Stage> names a stage
#include "catenae/gain.h"
#include "catenae/named.h"

namespace cf {
    struct plain {};
#ifdef CATENAE_CF_CONTROL
    using what = catenae::gain<float, 1>;
#else
    using what = plain;
#endif
    using named_t = catenae::named<struct some_name, what>;
} // namespace cf

static_assert(sizeof(cf::named_t) != 0, "a named stage");
