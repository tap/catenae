// Copyright 2026 Timothy Place
//
// Bands that read one sample format and write two.
// @relation(CAT-EACH-BAND-003, scope=line)
// Expect: catenae: each_band<>'s bands write one sample format and one layout
// Never: catenae: each_band<>( |'s bands (are|run|read))

#include "catenae/convert.h"
#include "catenae/each_band.h"
#include "catenae/gain.h"

#ifdef CATENAE_CF_CONTROL
using unlike = catenae::convert<float, catenae::q31, 2>;
#else
using unlike = catenae::gain<float, 1>;
#endif
using like = catenae::convert<float, catenae::q31, 1>;
static_assert(catenae::each_band<like, unlike, like>::bands == 3, "the type is formed");
