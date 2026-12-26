// Copyright 2026 Timothy Place
//
// latency_before<T>() in that chain.

#include "shapes.h"


int main() {
    const auto c = k_gain | steady(k_gain);
    return static_cast<int>(c.latency_before<gain_t>().nominal);
}
