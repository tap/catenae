// Copyright 2026 Timothy Place

/// @file trap.cpp
/// @brief The sketch's check handler: a failed check prints its code and stops.

#include <cstdio>
#include <cstdlib>

#include "catenae/check.h"
#include "catenae/namespace.h"

CATENAE_BEGIN_NAMESPACE


// The library's declaration withholds [[noreturn]] on purpose.
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wmissing-noreturn" // DEV-019
#endif
void check_failed(check code) noexcept {
    std::printf("a check failed: %u\n", static_cast<unsigned>(code));
    std::abort();
}
#if defined(__clang__)
#pragma clang diagnostic pop
#endif


CATENAE_END_NAMESPACE
