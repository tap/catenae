// Copyright 2026 Timothy Place
//
// A steady with no name reached by its configuration's type, where a stage named by that type
// inside the chain another steady holds takes a control and a backing: both refuse the lookup, and
// the control's message is printed alone. With the first steady named, it is found by its name.
// @relation(CAT-STEADY-007, CAT-CHAIN-016, scope=line)
// Expect: catenae: stage<T>\(\): an emit, overlay, steady or tap without a name holds a T.*a control or a key.*a name
// Never: a backing named T is another

#include "catenae/chain.h"
#include "catenae/delay.h"
#include "catenae/feedback_delay.h"
#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae/steady.h"

using delay_t = catenae::delay<float, 2, 7>;
using gain_t  = catenae::gain<float, 2>;
using echo_t  = catenae::feedback_delay<float, 2, catenae::delay_read::linear, catenae::dc_blocker<float, 2>, 16,
                                        catenae::feedback_delay_control::frames>;
struct first;

float level(const echo_t& echo) noexcept;


float level(const echo_t& echo) noexcept {
#ifdef CATENAE_CF_CONTROL
    const auto c = catenae::name<first>(catenae::steady(gain_t{0.5f, 0}))
                   | catenae::steady(delay_t{} | catenae::name<gain_t>(echo));
    return c.stage<first>().inner().design().level;
#else
    const auto c = catenae::steady(gain_t{0.5f, 0}) | catenae::steady(delay_t{} | catenae::name<gain_t>(echo));
    return c.stage<gain_t>().inner().design().level;
#endif
}
