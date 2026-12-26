// Copyright 2026 Timothy Place
//
// A steady of a stage beside a steady of another that is named by that stage's type, whose control
// a call's control of the type reaches: the type finds both steadys. With the first named, it
// finds the second.
// @relation(CAT-STEADY-007, CAT-CHAIN-016, scope=line)
// Expect: catenae: stage<T>\(\): this chain has more than one stage of type T, named T, or holding a T

#include "catenae/chain.h"
#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae/steady.h"
#include "catenae_fixtures/controlled.h"

using gain_t  = catenae::gain<float, 2>;
using swept_t = catenae_fixtures::swept<2>;
struct first;

const void* found() noexcept;


const void* found() noexcept {
#ifdef CATENAE_CF_CONTROL
    static constexpr auto k_chain =
        catenae::name<first>(catenae::steady(gain_t{0.5f, 0})) | catenae::steady(catenae::name<gain_t>(swept_t{}));
#else
    static constexpr auto k_chain =
        catenae::steady(gain_t{0.5f, 0}) | catenae::steady(catenae::name<gain_t>(swept_t{}));
#endif
    return &k_chain.stage<gain_t>();
}
