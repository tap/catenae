/// @file check_failed.cpp
/// @brief Getting started's handler: what catenae calls when a call breaks one of its rules.
//
// Copyright 2026 Timothy Place

#include <cstdio>
#include <cstdlib>

#include <catenae/catenae.h>

// catenae's battery builds this file under Clang's every warning. -Wmissing-noreturn asks for an
// attribute the declaration withholds on purpose (catenae/check.h, DEV-019), and
// -Wdisabled-macro-expansion reports musl's stderr, a macro that names itself (DEV-021).
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wmissing-noreturn"         // DEV-019
#pragma clang diagnostic ignored "-Wdisabled-macro-expansion" // DEV-021
#endif
// ANCHOR: all
// catenae declares this function and leaves it to the program. It is called with the check that
// failed, whose codes are catenae/check.h's, and it must not return.
void catenae::check_failed(catenae::check code) noexcept {
    std::fprintf(stderr, "catenae: check %d failed; catenae/check.h says what each code means\n",
                 static_cast<int>(code));
    std::abort();
}


// ANCHOR_END: all
#if defined(__clang__)
#pragma clang diagnostic pop
#endif
