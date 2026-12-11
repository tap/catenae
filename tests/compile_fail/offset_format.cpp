// Copyright 2026 Timothy Place
//
// offset in a fixed format the library does not name: Q7.8 in 16 bits.
// @relation(CAT-OFFSET-003, scope=line)
// Expect: catenae: offset takes float, double, q15, q31, q4_27 or q7_24

#include "catenae/offset.h"

#ifdef CATENAE_CF_CONTROL
static_assert(catenae::stage_traits<catenae::offset<catenae::q7_24, 1>>::opted_in, "Q7.24");
#else
static_assert(catenae::stage_traits<catenae::offset<catenae::fixed<std::int16_t, 8>, 1>>::opted_in, "Q7.8");
#endif
