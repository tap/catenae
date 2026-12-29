// Copyright 2026 Timothy Place

/// @file trap.cpp
/// @brief The sketch's check handler: a failed check prints its code and stops.

#include <cstdio>
#include <cstdlib>

#include "catenae/check.h"
#include "catenae/namespace.h"

CATENAE_BEGIN_NAMESPACE


void check_failed(check code) noexcept {
    std::printf("a check failed: %u\n", static_cast<unsigned>(code));
    std::abort();
}


CATENAE_END_NAMESPACE
