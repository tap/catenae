// Copyright 2026 Timothy Place
//
// @relation(CAT-SCHROEDER-005, scope=line)
// Expect: Schroeder delay outside the tail range

#include "catenae/schroeder_allpass.h"

#ifdef CATENAE_CF_CONTROL
using section = catenae::schroeder_allpass<float, 1, 1>;
#else
using section = catenae::schroeder_allpass<float, 1, 0>;
#endif

static_assert(sizeof(section) > 0);
