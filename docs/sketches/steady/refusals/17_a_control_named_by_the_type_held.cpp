// Copyright 2026 Timothy Place
//
// stage<T>() where a control named T reaches another stage.

#include "shapes.h"


int main() {
    const auto c = steady(k_gain) | steady(catenae::name<gain_t>(swept_t{}));
    return static_cast<int>(sizeof(c.stage<gain_t>()));
}
