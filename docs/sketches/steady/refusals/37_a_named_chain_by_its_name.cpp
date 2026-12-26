// Copyright 2026 Timothy Place
//
// A named chain reset by its own name, over its one backing.

#include "shapes.h"


int main() {
    std::vector<float> a(64);
    reset(catenae::name<first>(k_gain | lag()), catenae::backing<first>(a));
    return 0;
}
