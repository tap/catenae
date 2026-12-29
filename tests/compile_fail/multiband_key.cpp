// Copyright 2026 Timothy Place
//
// A stage with a key in a band: a multiband carries no key.
// @relation(CAT-MULTIBAND-004, CAT-CONTROL-016, scope=line)
// Expect: catenae: a multiband carries no key: a stage in a band hears its own band alone
// Never: catenae: (each_band|one stage|a multiband( has| carries no control| aligns|'s))

#include "catenae/gain.h"
#include "catenae/multiband.h"
#include "catenae_fixtures/keyed.h"

namespace cf {

    using split = catenae::crossover<float, 2, 3>;
    using trim  = catenae::gain<float, 2>;

#ifdef CATENAE_CF_CONTROL
    static_assert(sizeof(catenae::multiband<split, trim, trim, trim>) != 0, "the type is formed");
#else
    static_assert(sizeof(catenae::multiband<split, trim, catenae_fixtures::added<float, 2, 1>, trim>) != 0,
                  "the type is formed");
#endif

} // namespace cf
