// Copyright 2026 Timothy Place
//
// A mailbox of the design of a bank whose table is past 512 bytes: the design is a view, and the table,
// which owns its words, is what crosses.
// @relation(CAT-MAILBOX-004, CAT-FILTER-BANK-DESIGN-018, scope=line)
// Expect: catenae: a mailbox carries a value that owns what it refers to, not one that holds a view

#include "catenae/filter_bank_design.h"
#include "catenae/mailbox.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using posted = catenae::filter_bank_table<float, 31>;
#else
    using posted = catenae::filter_bank_design<float, 31>;
#endif
    static_assert(sizeof(catenae::mailbox<posted>) > 0, "the type is formed");

} // namespace cf
