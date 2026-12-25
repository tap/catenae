// Copyright 2026 Timothy Place
//
// steady<> of a stage that doubles the rate.

#include "shapes.h"


int main() {
    const steady<catenae_fixtures::up2_toy<1>> s{catenae_fixtures::up2_toy<1>{}};
    return static_cast<int>(sizeof(s));
}
