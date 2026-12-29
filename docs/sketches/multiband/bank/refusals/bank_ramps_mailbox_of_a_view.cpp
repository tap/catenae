// Copyright 2026 Timothy Place

// A mailbox of a ramping form's design that views a table: the table itself is what crosses.
// Expect: a mailbox carries a value that owns what it refers to, not one that holds a view

#include "catenae/mailbox.h"
#include "sketch/filter_bank.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using carried_t = sketch::ramped_filter_bank_design<float, 10, 1>;
#else
    using carried_t = sketch::ramped_filter_bank_design<float, 31, 3>;
#endif

    static_assert(sizeof(catenae::mailbox<carried_t>) > 0, "the type is formed");

} // namespace cf
