// Copyright 2026 Timothy Place
//
// A backing by the whole type of the holder.

#include "shapes.h"


int main() {
    std::vector<float> a(64);
    reset(catenae::chain(steady(lag())), catenae::backing<steady<lag_t>>(a));
    return 0;
}
