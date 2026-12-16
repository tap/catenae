/// @file calls_trim_word.cpp
/// @brief A link probe that calls the outside library's compiled function (CMakeLists.txt).
//
// Copyright 2026 Timothy Place
//
// Built at one check level and linked with the outside library's object built at the same level
// or at the other. At the same level it links; at the other the function is missing, its name
// carrying the probe's level, so an object built at boundary cannot run unchecked in an image
// built at audit.
// @relation(CAT-ABI-003, CAT-OUTSIDE-003, scope=line)

#include <cstdint>

#include "outside/trim.h"

// The handler an image defines: at audit the outside library's check references it. The probe
// is linked and never run, and every check traps behind its handler, so this one returns, as
// catenae's own probe of a handler that returns does (a body that stops would be one Clang asks
// to mark as not returning, where its declaration cannot be).
void catenae::check_failed(catenae::check code) noexcept {
    static_cast<void>(code);
}


int main(int argc, char**) {
    return outside::trim_word(static_cast<std::int64_t>(argc)) == argc ? 0 : 1;
}
