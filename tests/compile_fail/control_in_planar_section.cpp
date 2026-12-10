// Copyright 2026 Timothy Place
//
// A stage with a control in a planar section's mono chain: the section carries no control.
// @relation(CAT-PLANAR-004, CAT-CONTROL-008, scope=line)
// Expect: catenae: planar_section<> carries no control: give the stage the port's channels

#include "catenae/gain.h"
#include "catenae/planar_section.h"
#include "catenae_fixtures/controlled.h"

#ifdef CATENAE_CF_CONTROL
using mono_t = catenae::gain<float, 1>;
constexpr mono_t k_mono{1.0f, 0};
#else
using mono_t = catenae_fixtures::swept<1>;
constexpr mono_t k_mono{};
#endif
constexpr auto k_section = catenae::planar_section<2, mono_t>{k_mono};

static_assert(sizeof(k_section) != 0, "the section is formed");
