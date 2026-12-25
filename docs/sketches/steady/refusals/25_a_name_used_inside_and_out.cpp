// Copyright 2026 Timothy Place
//
// A holder with the name of one of the two stages inside it.

#include "shapes.h"


int main() {
    std::vector<float> a(64);
    std::vector<float> b(64);
    const auto         pair = catenae::name<first>(lag()) | lag();
    reset(catenae::chain(catenae::name<first>(pair)), catenae::backing<first>(a),
          catenae::backing<lag_t>(b));
    return 0;
}
