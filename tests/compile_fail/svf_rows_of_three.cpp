// Copyright 2026 Timothy Place
//
// A caller's own sections of the state-variable filter are as many as a design's: 1, 2 or 4.
// @relation(CAT-SVF-ROWS-001, scope=line)
// Expect: catenae: svf_rows holds 1, 2 or 4 sections

#include "catenae/svf_rows.h"

#ifdef CATENAE_CF_CONTROL
constexpr catenae::svf_rows<float, 4> k_rows{};
#else
constexpr catenae::svf_rows<float, 3> k_rows{};
#endif

static_assert(k_rows.band == catenae::latency_band::everywhere, "used");
