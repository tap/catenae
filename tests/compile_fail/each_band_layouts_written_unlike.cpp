// Copyright 2026 Timothy Place
//
// A band that writes its channels apart beside one that writes them in frames.
// @relation(CAT-EACH-BAND-003, scope=line)
// Expect: catenae: each_band<>'s bands write one sample format and one layout
// Never: catenae: each_band<>( |'s bands (are|run|read))

#include "catenae/each_band.h"
#include "catenae/gain.h"
#include "catenae/interleave.h"

#ifdef CATENAE_CF_CONTROL
using unlike = catenae::deinterleave<float, 1>;
#else
using unlike = catenae::gain<float, 1>;
#endif
using like = catenae::deinterleave<float, 2>;
static_assert(catenae::each_band<like, unlike, like>::bands == 3, "the type is formed");
