// Copyright 2026 Timothy Place
//
// A band's name asked of the chain: catenae's lookup reads a chain's own stages and ends at a holder, as it
// ends at a parallel, so a band is reached in two hops.
// Expect: catenae: stage<T>..: this chain has no stage of type T, none named T

#include "catenae/gain.h"
#include "catenae/named.h"
#include "sketch/multiband.h"

namespace cf {

    struct low;
    struct high;

    using trim  = catenae::gain<float, 2>;
    using split = sketch::crossover<float, 2, 2>;
    using mb    = sketch::multiband<split, catenae::named<low, trim>, catenae::named<high, trim>>;

    void louder(mb& m) {
#ifdef SKETCH_CF_CONTROL
        catenae::apply_design<low>(catenae::stage<1>(m), trim::design_type{2.0f, 0});
#else
        catenae::apply_design<low>(m, trim::design_type{2.0f, 0});
#endif
    }

} // namespace cf
