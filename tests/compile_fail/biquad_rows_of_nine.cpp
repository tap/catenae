// Copyright 2026 Timothy Place
//
// A caller's own biquad sections are 1 to 8 of them, as a design's are.
// @relation(CAT-BIQUAD-ROWS-001, scope=line)
// Expect: catenae: biquad_rows holds 1 to 8 sections

#include "catenae/biquad_rows.h"

#ifdef CATENAE_CF_CONTROL
constexpr catenae::biquad_rows<8> k_rows{};
#else
constexpr catenae::biquad_rows<9> k_rows{};
#endif

static_assert(k_rows.band == catenae::latency_band::everywhere, "used");
