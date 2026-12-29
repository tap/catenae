// Copyright 2026 Timothy Place
//
// The crossover asked of a multiband by `decltype` of the constant it was made from: a const type, which no
// stage of the chain has.
// @relation(CAT-MULTIBAND-007, scope=line)
// Expect: catenae: stage<T>\(\): this chain has no stage of type T, none named T

#include <type_traits>

#include "catenae/gain.h"
#include "catenae/multiband.h"

namespace cf {

    using split = catenae::crossover<float, 2, 2>;
    using trim  = catenae::gain<float, 2>;

    inline void widen(catenae::multiband<split, trim, trim>& bands, const split& made,
                      const split::design_type& wider) {
        const auto crossover = made;
        static_cast<void>(crossover);
#ifdef CATENAE_CF_CONTROL
        catenae::apply_design<std::remove_const_t<decltype(crossover)>>(bands, wider);
#else
        catenae::apply_design<decltype(crossover)>(bands, wider);
#endif
    }

} // namespace cf
