// Copyright 2026 Timothy Place
//
// The latency ahead of a stage with a control, asked of the chain that holds its chain: the
// outer chain asks the inner one, where the type names that stage and a tap with no name holds
// one, so the inner chain refuses it. With the tap named, the outer chain has its answer.
// @relation(CAT-CHAIN-023, CAT-TAP-005, scope=line)
// Expect: catenae: latency_before<T>\(\): T is the type or the name of one stage of this chain, and an.*holder a name

#include "catenae/delay.h"
#include "catenae/named.h"
#include "catenae/peak_meter.h"
#include "catenae/tap.h"
#include "catenae_fixtures/controlled.h"

using meter_t = catenae::peak_meter<float, 1, 48>;
using swept_t = catenae_fixtures::swept<1>;
struct probe;

#ifdef CATENAE_CF_CONTROL
constexpr auto k_chain =
    catenae::delay<float, 1, 7>{}
    | catenae::with_chunk<4>(catenae::name<probe>(catenae::tap{meter_t{}}) | catenae::name<meter_t>(swept_t{}));
#else
constexpr auto k_chain =
    catenae::delay<float, 1, 7>{} | catenae::with_chunk<4>(catenae::tap{meter_t{}} | catenae::name<meter_t>(swept_t{}));
#endif

float ahead() noexcept;


float ahead() noexcept {
    return k_chain.latency_before<meter_t>().nominal;
}
