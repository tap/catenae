// Copyright 2026 Timothy Place
//
// An emit reached by its generator's type, beside a steady over a stage named by that type, one
// with no backing, control or key: each holds what answers to it. With the emit named, the type
// finds the steady.
// @relation(CAT-STEADY-007, CAT-EMIT-005, CAT-CHAIN-016, scope=line)
// Expect: catenae: stage<T>\(\): this chain has more than one stage of type T, named T, or holding a T or a stage

#include "catenae/chain.h"
#include "catenae/emit.h"
#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae/steady.h"
#include "catenae/tone.h"

using tone_t = catenae::tone<float, 2>;
using gain_t = catenae::gain<float, 2>;
struct first;

const void* found() noexcept;


const void* found() noexcept {
#ifdef CATENAE_CF_CONTROL
    static constexpr auto k_chain = catenae::name<first>(catenae::emit{tone_t{0.01, 0.5f}})
                                    | catenae::steady(catenae::name<tone_t>(gain_t{0.5f, 0}));
#else
    static constexpr auto k_chain =
        catenae::emit{tone_t{0.01, 0.5f}} | catenae::steady(catenae::name<tone_t>(gain_t{0.5f, 0}));
#endif
    return &k_chain.stage<tone_t>();
}
