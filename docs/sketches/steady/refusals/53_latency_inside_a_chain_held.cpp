// Copyright 2026 Timothy Place
//
// latency_before<T>() of a chain that holds the chain with the clash: a T and a holder of a T.

#include "shapes.h"


int main() {
    const auto c = delay_t{} | steady(catenae::name<gain_t>(swept_t{}) | steady(k_gain));
    return static_cast<int>(c.latency_before<gain_t>().nominal);
}
