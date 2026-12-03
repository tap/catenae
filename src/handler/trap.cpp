/// @file trap.cpp
/// @brief A default check_failed that traps: link it when the system has no safe state of its own.
//
// Copyright 2026 Timothy Place
//
// Not part of the compiled core (PLAN.md section 3.4): the library defines no handler, and an
// integrator defines check_failed where their system enters its safe state. This file is the
// shipped default for the rest, the target catenae::trap_handler: it stops the program at
// once, with no message, since there are no strings in ROM.

#include "catenae/check.h"

CATENAE_BEGIN_NAMESPACE


// Clang's -Wmissing-noreturn suggests the attribute at a handler that does not return; the
// declaration withholds it on purpose (catenae/check.h, DEV-019).
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wmissing-noreturn" // DEV-019
#endif
void check_failed(check code) noexcept {
    static_cast<void>(code);
    CATENAE_TRAP();
}
#if defined(__clang__)
#pragma clang diagnostic pop
#endif


CATENAE_END_NAMESPACE
