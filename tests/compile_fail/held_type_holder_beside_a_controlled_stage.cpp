// Copyright 2026 Timothy Place
//
// An emit with no name reached by its generator's type, where a call's control of that type
// reaches another stage, one named by it inside a holder: the type would be one stage to a call
// and another to the lookup, so the lookup is refused. With the emit named, it is found by its
// name, and the type is the stage the control reaches.
// @relation(CAT-CHAIN-016, CAT-CONTROL-003, CAT-EMIT-005, scope=line)
// Expect: catenae: stage<T>\(\): an emit, overlay, steady or tap without a name holds a T.*a control or a key.*a name

#include "catenae/delay.h"
#include "catenae/emit.h"
#include "catenae/named.h"
#include "catenae_fixtures/controlled.h"

using counter_t = catenae_fixtures::counter<1>;
using swept_t   = catenae_fixtures::swept<1>;
struct source;

#ifdef CATENAE_CF_CONTROL
constexpr auto k_chain = catenae::name<source>(catenae::emit{counter_t{}})
                         | catenae::with_chunk<64>(catenae::delay<float, 1, 7>{} | catenae::name<counter_t>(swept_t{}));

const void* found() noexcept;


const void* found() noexcept {
    return &k_chain.stage<source>();
}
#else
constexpr auto k_chain = catenae::emit{counter_t{}}
                         | catenae::with_chunk<64>(catenae::delay<float, 1, 7>{} | catenae::name<counter_t>(swept_t{}));

const void* found() noexcept;


const void* found() noexcept {
    return &k_chain.stage<counter_t>();
}
#endif
