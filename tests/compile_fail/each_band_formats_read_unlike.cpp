// Copyright 2026 Timothy Place
//
// Bands that read two sample formats and write one.
// @relation(CAT-EACH-BAND-003, scope=line)
// Expect: catenae: each_band<>'s bands read one sample format and one layout
// Never: catenae: each_band<>( |'s bands (are|run|write))

#include "catenae/convert.h"
#include "catenae/each_band.h"
#include "catenae/gain.h"

#ifdef CATENAE_CF_CONTROL
using unlike = catenae::convert<catenae::q31, float, 2>;
#else
using unlike = catenae::gain<float, 1>;
#endif
using like = catenae::convert<catenae::q31, float, 1>;
static_assert(catenae::each_band<like, unlike, like>::bands == 3, "the type is formed");
