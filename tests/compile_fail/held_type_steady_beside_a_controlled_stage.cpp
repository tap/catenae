// Copyright 2026 Timothy Place
//
// A steady with no name reached by its configuration's type, where a call's control of that type
// reaches another stage, one named by it inside the chain another steady holds: the type would be
// one stage to a call and another to the lookup. With the first steady named, it is found by its
// name.
// @relation(CAT-STEADY-007, CAT-CHAIN-016, CAT-CONTROL-003, scope=line)
// Expect: catenae: stage<T>\(\): an emit, overlay, steady or tap without a name holds a T.*a control or a key.*a name

#include "catenae/chain.h"
#include "catenae/delay.h"
#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae/steady.h"
#include "catenae_fixtures/controlled.h"

using delay_t = catenae::delay<float, 2, 7>;
using gain_t  = catenae::gain<float, 2>;
using swept_t = catenae_fixtures::swept<2>;
struct first;

const void* found() noexcept;


const void* found() noexcept {
#ifdef CATENAE_CF_CONTROL
    static constexpr auto k_chain = catenae::name<first>(catenae::steady(gain_t{0.5f, 0}))
                                    | catenae::steady(delay_t{} | catenae::name<gain_t>(swept_t{}));
    return &k_chain.stage<first>();
#else
    static constexpr auto k_chain =
        catenae::steady(gain_t{0.5f, 0}) | catenae::steady(delay_t{} | catenae::name<gain_t>(swept_t{}));
    return &k_chain.stage<gain_t>();
#endif
}
