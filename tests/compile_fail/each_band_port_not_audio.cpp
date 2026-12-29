// Copyright 2026 Timothy Place
//
// Bands that read a wire format, whose bytes are no channels to split.
// @relation(CAT-EACH-BAND-003, scope=line)
// Expect: catenae: each_band<> splits the channels of an audio port

#include "catenae/each_band.h"
#include "catenae/gain.h"
#include "catenae/unpack.h"
#include "catenae/wire.h"

#ifdef CATENAE_CF_CONTROL
using band = catenae::gain<float, 1>;
#else
using band = catenae::unpack<catenae::wire::s16le, 1>;
#endif
using trim = catenae::gain<float, 1>;
static_assert(catenae::each_band<trim, band, trim>::bands == 3, "the type is formed");
