// Copyright 2026 Timothy Place
//
// One backing given twice, by the name of its holder and by its type.

#include "shapes.h"


int main() {
    std::vector<float> a(64);
    reset(catenae::chain(catenae::name<first>(steady(lag()))), catenae::backing<first>(a),
          catenae::backing<lag_t>(a));
    return 0;
}
