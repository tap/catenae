// Copyright 2026 Timothy Place
//
// A band looked up by what an unnamed steady holds, where a backing of that name is another band's.
// Expect: sketch: stage<T>..: an emit, overlay, steady or tap without a name holds a T, or a stage named T, and a
// backing named T is another

#include "catenae/chain.h"
#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae/steady.h"
#include "catenae_fixtures/backed.h"
#include "sketch/each_band.h"

namespace cf {

    using catenae::operator|;

    struct wanted;
    using line = catenae_fixtures::lagged<float, 1>;
    using trim = catenae::gain<float, 1>;
    using far  = decltype(std::declval<const trim&>() | std::declval<const catenae::named<wanted, line>&>());
#ifdef SKETCH_CF_CONTROL
    using pair = sketch::each_band_by_caller<catenae::steady<catenae::named<wanted, trim>>, trim>;
#else
    using pair = sketch::each_band_by_caller<catenae::steady<catenae::named<wanted, trim>>, far>;
#endif

    auto& found(pair& p) {
        return p.stage<wanted>();
    }

} // namespace cf
