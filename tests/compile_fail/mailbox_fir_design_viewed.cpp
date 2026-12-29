// Copyright 2026 Timothy Place
//
// A mailbox of a float FIR design of 129 taps, against one of 128: the longer design is a pointer to
// the caller's table, which the poster could write while the taker runs through it.
// @relation(CAT-FIR-DESIGN-003, CAT-MAILBOX-004, scope=line)
// Expect: catenae: a mailbox carries a value that owns what it refers to, not one that holds a view

#include "catenae/fir_design.h"
#include "catenae/mailbox.h"

#ifdef CATENAE_CF_CONTROL
using posted_t = catenae::fir_design<float, 128>;
#else
using posted_t = catenae::fir_design<float, 129>;
#endif

catenae::mailbox<posted_t>& responses() noexcept;


catenae::mailbox<posted_t>& responses() noexcept {
    static catenae::mailbox<posted_t> box;
    return box;
}
