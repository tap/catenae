// Copyright 2026 Timothy Place
//
// A single stage of 516 bytes, alone or in a band: refused by the library as it is and by a copy with
// d54.patch, in the same words (prove_d54.sh). With SKETCH_CF_CONTROL it is of 512, and compiles.

#include "../holder/compile_fail/cf_large.h"
#include "sketch/each_band.h"

#ifdef SKETCH_CF_CONTROL
using table = cf_large::table<512>;
#else
using table = cf_large::table<516>;
#endif

#ifdef SKETCH_IN_A_BAND
static_assert(catenae::stage_traits<sketch::each_band<table, table>>::input_group == 1, "in a band");
#else
static_assert(catenae::stage_traits<table>::input_group == 1, "alone");
#endif
