// Copyright 2026 Timothy Place
//
// The latency ahead of a type that names one stage of the chain and is held by a tap with no
// name: refused as the lookup of a stage is, in latency_before's own words and once. With the
// tap named, the type finds the stage it names.
// @relation(CAT-CHAIN-023, CAT-TAP-005, scope=line)
// Expect: catenae: latency_before<T>\(\): T is the type or the name of one stage of this chain, and an.*holder a name

#include "catenae/delay.h"
#include "catenae/named.h"
#include "catenae/peak_meter.h"
#include "catenae/tap.h"

using meter_t = catenae::peak_meter<float, 1, 48>;
struct probe;

#ifdef CATENAE_CF_CONTROL
constexpr auto k_chain = catenae::delay<float, 1, 3>{} | catenae::name<probe>(catenae::tap{meter_t{}})
                         | catenae::name<meter_t>(catenae::delay<float, 1, 4>{});
#else
constexpr auto k_chain =
    catenae::delay<float, 1, 3>{} | catenae::tap{meter_t{}} | catenae::name<meter_t>(catenae::delay<float, 1, 4>{});
#endif

float ahead() noexcept;


float ahead() noexcept {
    return k_chain.latency_before<meter_t>().nominal;
}
