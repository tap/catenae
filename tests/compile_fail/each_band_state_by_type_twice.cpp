// Copyright 2026 Timothy Place
//
// A band's state asked for by a type two bands have.
// @relation(CAT-EACH-BAND-009, scope=line)
// Expect: catenae: stage<T>\(\): this each_band<> has more than one band of type T, named T, or holding a T

#include "catenae/delay.h"
#include "catenae/each_band.h"

namespace cf {

    using line = catenae::delay<float, 1, 3>;
#ifdef CATENAE_CF_CONTROL
    using held = catenae::each_band<line, catenae::delay<float, 1, 5>>;
#else
    using held = catenae::each_band<line, line>;
#endif

    inline const auto& line_of(const held::state& st) {
        return held::stage_state<line>(st);
    }

} // namespace cf
