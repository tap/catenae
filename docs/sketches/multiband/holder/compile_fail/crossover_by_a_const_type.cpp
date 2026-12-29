// Copyright 2026 Timothy Place
//
// The crossover asked for by `decltype` of the constant it was made from: a const type, which catenae's
// lookup finds no stage of.
// Expect: catenae: stage<T>..: this chain has no stage of type T, none named T

#include "catenae/gain.h"
#include "sketch/multiband.h"

namespace cf {

    using split = sketch::crossover<float, 2, 3>;
    using trim  = catenae::gain<float, 2>;

    void move(sketch::multiband<split, trim, trim, trim>& mb, const split& made, const split::design_type& wider) {
        const auto x = made;
#ifdef SKETCH_CF_CONTROL
        static_cast<void>(x);
        catenae::apply_design<std::remove_const_t<decltype(x)>>(mb, wider);
#else
        catenae::apply_design<decltype(x)>(mb, wider);
#endif
    }

} // namespace cf
