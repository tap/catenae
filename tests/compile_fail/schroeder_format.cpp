// Copyright 2026 Timothy Place
//
// @relation(CAT-SCHROEDER-005, scope=line)
// Expect: a Schroeder section needs float or double

#include "catenae/schroeder_allpass.h"

#ifdef CATENAE_CF_CONTROL
using section = catenae::schroeder_allpass<double, 1, 1>;
#else
using section = catenae::schroeder_allpass<int, 1, 1>;
#endif

static_assert(sizeof(section) > 0);
