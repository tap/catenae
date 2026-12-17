// Copyright 2026 Timothy Place
//
// A stage with a backing in a planar section's mono chain: one backing cannot bind its Ch states.
// @relation(CAT-CHAIN-031, scope=line)
// Expect: catenae: planar_section<> carries no backing

#include "catenae/gain.h"
#include "catenae/planar_section.h"
#include "catenae_fixtures/backed.h"

using lag_t = catenae_fixtures::lagged<float, 1>;

#ifdef CATENAE_CF_CONTROL
using mono_t             = catenae::gain<float, 1>;
constexpr auto k_section = catenae::planar_section<2, mono_t>{mono_t{1.0f, 0}};
#else
constexpr auto k_section = catenae::planar_section<2, lag_t>{lag_t({4, 8})};
#endif

static_assert(sizeof(k_section) != 0, "the section is formed");
