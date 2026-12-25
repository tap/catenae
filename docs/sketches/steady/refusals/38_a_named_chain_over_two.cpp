// Copyright 2026 Timothy Place
//
// A named chain of two backings reset by its own name.

#include "shapes.h"


int main() {
    std::vector<float> a(64);
    reset(catenae::name<first>(lag() | catenae::name<second>(lag())), catenae::backing<first>(a));
    return 0;
}
