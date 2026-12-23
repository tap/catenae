// Copyright 2026 Timothy Place
//
// @relation(CAT-SCHROEDER-005, scope=line)
// Expect: Schroeder delay outside the tail range

#include "catenae/schroeder_allpass.h"

constexpr std::size_t longest = 0xFFFFFFFFu / 288u;
#ifdef CATENAE_CF_CONTROL
using section = catenae::schroeder_allpass<float, 1, longest>;
#else
using section = catenae::schroeder_allpass<float, 1, longest + 1>;
#endif

static_assert(sizeof(section) > 0);
