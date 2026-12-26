// Copyright 2026 Timothy Place
//
// stage<Name>() where one member is named Name and a steady<> holds another stage of that name.

#include "shapes.h"


int main() {
    const auto c = catenae::name<first>(k_gain) | steady(catenae::name<first>(delay_t{}));
    return static_cast<int>(sizeof(c.stage<first>()));
}
