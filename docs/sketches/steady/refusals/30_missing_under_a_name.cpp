// Copyright 2026 Timothy Place
//
// A named steady<> given no backing.

#include "shapes.h"


int main() {
    reset(catenae::chain(catenae::name<first>(steady(lag()))));
    return 0;
}
