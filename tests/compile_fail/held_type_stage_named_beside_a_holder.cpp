// Copyright 2026 Timothy Place
//
// A stage reached by a type that names one stage of the chain and is held by an emit with no
// name: the type would find one by its name and the other by what it holds, and neither is
// preferred, so a name given beside a holder never takes its lookups unseen. With the emit
// named, the type finds the stage it names.
// @relation(CAT-CHAIN-016, CAT-EMIT-005, scope=line)
// Expect: catenae: stage<T>\(\): T is the type or the name of one stage of this chain, and an emit.*holder a name

#include "catenae/delay.h"
#include "catenae/emit.h"
#include "catenae/named.h"
#include "catenae/tone.h"

using tone_t = catenae::tone<float, 1>;
struct source;

#ifdef CATENAE_CF_CONTROL
constexpr auto k_chain =
    catenae::name<source>(catenae::emit{tone_t{0.01, 0.5f}}) | catenae::name<tone_t>(catenae::delay<float, 1, 4>{});
#else
constexpr auto k_chain = catenae::emit{tone_t{0.01, 0.5f}} | catenae::name<tone_t>(catenae::delay<float, 1, 4>{});
#endif

const void* found() noexcept;


const void* found() noexcept {
    return &k_chain.stage<tone_t>();
}
