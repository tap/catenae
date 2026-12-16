// Copyright 2026 Timothy Place
//
// A keyed stage in a planar section's mono chain: the section carries no key.
// @relation(CAT-CONTROL-016, scope=line)
// Expect: catenae: planar_section<> carries no key

#include "catenae/gain.h"
#include "catenae/planar_section.h"
#include "catenae_fixtures/keyed.h"

#ifdef CATENAE_CF_CONTROL
using mono_t = catenae::gain<float, 1>;
constexpr mono_t k_mono{1.0f, 0};
#else
using mono_t = catenae_fixtures::added<float, 1, 1>;
constexpr mono_t k_mono{};
#endif
constexpr auto k_section = catenae::planar_section<2, mono_t>{k_mono};

static_assert(sizeof(k_section) != 0, "the section is formed");
