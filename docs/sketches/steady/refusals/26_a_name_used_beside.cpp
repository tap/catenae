// Copyright 2026 Timothy Place
//
// A named steady<> beside a steady<> of a stage of that name.

#include "shapes.h"


int main() {
    std::vector<float> a(64);
    std::vector<float> b(64);
    reset(catenae::name<first>(steady(lag())) | steady(catenae::name<first>(lag())),
          catenae::backing<lag_t>(a), catenae::backing<first>(b));
    return 0;
}
