// Copyright 2026 Timothy Place
//
// latency_before<T>() through a named steady<> of a T that has a control: the entry is the T's.

#include "shapes.h"


int main() {
    const auto c = delay_t{} | catenae::name<first>(steady(swept_t{}));
    return static_cast<int>(c.latency_before<swept_t>().nominal) - 7;
}
