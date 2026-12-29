// Copyright 2026 Timothy Place
//
// A steady with no name holds a stage named `wanted`, and in another band a chain holds a line named
// `wanted` whose backing a reset would give by that name: the lookup would find the one and the reset the
// other.
// @relation(CAT-EACH-BAND-009, scope=line)
// Expect: catenae: stage<T>\(\): an emit, overlay.*a backing named T is another band's of this each_band<>

#include "catenae/chain.h"
#include "catenae/each_band.h"
#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae/steady.h"
#include "catenae_fixtures/backed.h"

namespace cf {

    struct wanted;
    using trim   = catenae::gain<float, 1>;
    using line   = catenae_fixtures::lagged<float, 1>;
    using backed = catenae::chain<trim, catenae::named<wanted, line>>;
#ifdef CATENAE_CF_CONTROL
    using held = catenae::each_band_by_caller<catenae::steady<catenae::named<wanted, trim>>, trim>;
#else
    using held = catenae::each_band_by_caller<catenae::steady<catenae::named<wanted, trim>>, backed>;
#endif

    inline auto& found(held& bands) {
        return bands.stage<wanted>();
    }

} // namespace cf
