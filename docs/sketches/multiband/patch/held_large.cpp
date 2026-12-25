// Copyright 2026 Timothy Place
//
// What follows its members in size besides a chain: a feedback delay around a loop past 512 bytes and,
// with SKETCH_FILTER, catedyn's compressor around a detector's filter past them. SKETCH_HELD says what the
// loop or the filter is. prove_d54.sh compiles it over the library as it is and over the patched copy.

#include "../holder/compile_fail/cf_large.h"
#include "catenae/chain.h"
#include "catenae/feedback_delay.h"
#include "catenae/parallel.h"
#include "catenae/steady.h"
#include "sketch/each_band.h"
#ifdef SKETCH_FILTER
#include "catedyn/compressor.h"
#endif

using most = cf_large::table<512>; // as large as a stage may be
using over = cf_large::table<516>;

#if SKETCH_HELD == 1
using held = sketch::each_band<most, most>;
#elif SKETCH_HELD == 2
using held = catenae::parallel<most, most>;
#elif SKETCH_HELD == 3
using held = catenae::parallel<catenae::steady<catenae::chain<most, most>>, most>;
#elif SKETCH_HELD == 4
using held = sketch::each_band<over, most>;
#endif

#ifdef SKETCH_FILTER
using stage = catedyn::compressor<float, 2, catedyn::detect::input<held>>;
#else
using stage = catenae::feedback_delay<float, 2, catenae::delay_read::linear, held>;
#endif
static_assert(catenae::stage_traits<stage>::input_group == 1, "a stage");
