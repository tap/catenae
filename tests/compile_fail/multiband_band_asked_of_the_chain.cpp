// Copyright 2026 Timothy Place
//
// A band's name asked of the multiband, a chain: its lookup reads the chain's own stages and ends at the
// holder, so a band is two hops away, as the control goes.
// @relation(CAT-MULTIBAND-007, CAT-EACH-BAND-009, scope=line)
// Expect: catenae: stage<T>\(\): this chain has no stage of type T, none named T

#include "catenae/gain.h"
#include "catenae/multiband.h"
#include "catenae/named.h"

namespace cf {

    struct low;
    struct high;
    using split = catenae::crossover<float, 2, 2>;
    using trim  = catenae::gain<float, 2>;
    using bands = catenae::multiband<split, catenae::named<low, trim>, catenae::named<high, trim>>;

    inline void louder(bands& chain) {
#ifdef CATENAE_CF_CONTROL
        catenae::apply_design<low>(catenae::stage<1>(chain), trim::design_type{2.0f, 0});
#else
        catenae::apply_design<low>(chain, trim::design_type{2.0f, 0});
#endif
    }

} // namespace cf
