// Copyright 2026 Timothy Place
//
// A name on a steady<> that holds no backing.

#include "shapes.h"


int main() {
    std::vector<float> a(64);
    reset(catenae::name<first>(steady(k_gain)) | lag(), catenae::backing<first>(a));
    return 0;
}
