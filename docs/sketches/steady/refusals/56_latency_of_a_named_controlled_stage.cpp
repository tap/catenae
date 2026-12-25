// Copyright 2026 Timothy Place
//
// latency_before<T>() where the stage a control of T reaches is a member named T.

#include "shapes.h"


int main() {
    const auto c = steady(k_gain) | delay_t{} | catenae::name<gain_t>(swept_t{});
    return static_cast<int>(c.latency_before<gain_t>().nominal);
}
