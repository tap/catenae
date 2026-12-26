// Copyright 2026 Timothy Place
//
// A steady<> made from what converts to a design.

#include "shapes.h"


int main() {
    struct near_design {
        operator gain_t::design_type() const noexcept {
            return {0.5f, 0};
        }
    };
    const near_design    d{};
    const steady<gain_t> s(d);
    return static_cast<int>(sizeof(s));
}
