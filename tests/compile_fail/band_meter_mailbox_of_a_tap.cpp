// Copyright 2026 Timothy Place
//
// A mailbox of a tap of a meter whose bank's table is past 512 bytes: the tap holds the view its meter
// does, and the table is what crosses.
// @relation(CAT-MAILBOX-004, CAT-TAP-008, CAT-BAND-METER-007, scope=line)
// Expect: catenae: a mailbox carries a value that owns what it refers to, not one that holds a view

#include "catenae/band_meter.h"
#include "catenae/mailbox.h"
#include "catenae/tap.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using meter = catenae::band_meter<float, 2, 10>;
#else
    using meter = catenae::band_meter<float, 2, 31>;
#endif
    static_assert(sizeof(catenae::mailbox<catenae::tap<2, meter>>) > 0, "the type is formed");

} // namespace cf
