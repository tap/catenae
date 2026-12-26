// Copyright 2026 Timothy Place
//
// Case 53 with the inner steady<> named.

#include "shapes.h"


int main() {
    const auto c = delay_t{} | steady(catenae::name<gain_t>(swept_t{}) | catenae::name<first>(steady(k_gain)));
    return static_cast<int>(c.latency_before<gain_t>().nominal) - 7;
}
