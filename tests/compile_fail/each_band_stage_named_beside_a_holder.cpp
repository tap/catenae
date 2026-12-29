// Copyright 2026 Timothy Place
//
// A band named by an analyzer's type beside a tap with no name that holds that analyzer: the type would
// find both, so neither is preferred.
// @relation(CAT-EACH-BAND-009, scope=line)
// Expect: catenae: stage<T>\(\): T is the type or the name of one band of this each_band<>.*give the holder a name

#include "catenae/each_band.h"
#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae/peak_meter.h"
#include "catenae/tap.h"

namespace cf {

    using meter = catenae::peak_meter<float, 1, 48>;
    using trim  = catenae::gain<float, 1>;
    struct high;
#ifdef CATENAE_CF_CONTROL
    using tapped = catenae::named<high, catenae::tap<1, meter>>;
#else
    using tapped = catenae::tap<1, meter>;
#endif
    using held = catenae::each_band<catenae::named<meter, trim>, tapped>;

    inline auto& found(held& bands) {
        return bands.stage<meter>();
    }

} // namespace cf
