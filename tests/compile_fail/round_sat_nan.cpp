// Copyright 2026 Timothy Place
//
// round_sat of a NaN, evaluated while a constant is: its conversion to an integer type is not
// defined, and GCC and Clang refuse it as a constant (MSVC's evaluation of it is not pinned).
// Compilers: GNU Clang AppleClang
// @relation(CAT-NARROW-002, scope=file)
// Expect: overflow in constant expression|produces a NaN|outside the range of representable values

#include <cstdint>
#include <limits>

#include "catenae/narrow.h"


#ifdef CATENAE_CF_CONTROL
static_assert(catenae::round_sat<std::int16_t>(2.5) == 3, "a finite value, rounded half away from zero");
#else
static_assert(catenae::round_sat<std::int16_t>(std::numeric_limits<double>::quiet_NaN()) == 0, "a NaN");
#endif
