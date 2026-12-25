// Copyright 2026 Timothy Place
//
// Two named steady<>s of one stage type, each backing by a name.

#include "shapes.h"


int main() {
    std::vector<float> a(64);
    std::vector<float> b(64);
    reset(catenae::name<first>(steady(lag())) | catenae::name<second>(steady(lag())),
          catenae::backing<first>(a), catenae::backing<second>(b));
    return 0;
}
