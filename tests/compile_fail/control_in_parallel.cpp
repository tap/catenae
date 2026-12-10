// Copyright 2026 Timothy Place
//
// A stage with a control as an arm of parallel: a parallel carries no control.
// @relation(CAT-PARALLEL-005, CAT-CONTROL-008, scope=line)
// Expect: catenae: parallel<> carries no control: give the stage the branches' channels

#include "catenae/gain.h"
#include "catenae/parallel.h"
#include "catenae_fixtures/controlled.h"

#ifdef CATENAE_CF_CONTROL
using arm_t = catenae::gain<float, 1>;
constexpr arm_t k_arm{1.0f, 0};
#else
using arm_t = catenae_fixtures::swept<1>;
constexpr arm_t k_arm{};
#endif
constexpr auto k_par = catenae::parallel<arm_t, catenae::gain<float, 1>>{k_arm, catenae::gain<float, 1>{1.0f, 0}};

static_assert(sizeof(k_par) != 0, "the parallel is formed");
