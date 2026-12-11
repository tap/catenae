// Copyright 2026 Timothy Place
//
// A compressor whose Detect is not a detect form: the one message that says so.
// @relation(CAT-DETECT-004, scope=line)
// Expect: Detect is a detect form

#include "catenae/compressor.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using form = catenae::detect::input<>;
#else
    using form = int;
#endif

    static_assert(sizeof(catenae::compressor<float, 2, form>) > 0, "the type is formed");

} // namespace cf
