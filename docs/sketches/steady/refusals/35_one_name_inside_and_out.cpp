// Copyright 2026 Timothy Place
//
// A holder with the name of the one stage inside it that takes a backing.

#include "shapes.h"


int main() {
    std::vector<float> a(64);
    reset(catenae::chain(catenae::name<first>(steady(catenae::name<first>(lag())))),
          catenae::backing<first>(a));
    return 0;
}
