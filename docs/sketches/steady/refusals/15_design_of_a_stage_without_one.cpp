// Copyright 2026 Timothy Place
//
// apply_design<T>() where the stage held has no design.

#include "shapes.h"


int main() {
    auto c = catenae::chain(steady(region_t{}));
    catenae::apply_design<region_t>(c, 1);
    return 0;
}
