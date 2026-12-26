// Copyright 2026 Timothy Place
//
// A named stage under a second name, by the inner one.

#include "shapes.h"


int main() {
    std::vector<float> a(64);
    reset(catenae::chain(catenae::name<first>(catenae::name<second>(lag()))),
          catenae::backing<second>(a));
    return 0;
}
