// Copyright 2026 Timothy Place
//
// A band looked up by a type that names one band and that an unnamed tap in another holds.
// Expect: sketch: stage<T>..: T is the type or the name of one band of this each_band<>, and an emit, overlay, steady
// or tap

#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae/peak_meter.h"
#include "catenae/tap.h"
#include "sketch/each_band.h"

namespace cf {

    using meter = catenae::peak_meter<float, 1, 48>;
    using trim  = catenae::gain<float, 1>;
#ifdef SKETCH_CF_CONTROL
    using pair = sketch::each_band<catenae::named<meter, trim>, trim>;
#else
    using pair = sketch::each_band<catenae::named<meter, trim>, catenae::tap<1, meter>>;
#endif

    auto& found(pair& p) {
        return p.stage<meter>();
    }

} // namespace cf
