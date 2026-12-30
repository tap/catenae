// Copyright 2026 Timothy Place
//
// An exchange of a design that owns what it refers to: a mailbox carries it, in fewer instructions.
// @relation(CAT-EXCHANGE-005, scope=line)
// Expect: catenae: an exchange carries a design that holds a view

#include "catenae/exchange.h"
#include "catenae/gain.h"
#include "catenae_fixtures/table_reader.h"

#ifdef CATENAE_CF_CONTROL
using posted_t = catenae_fixtures::table_design;
#else
using posted_t = catenae::gain_design<float>;
#endif

bool given_back(catenae::exchange<posted_t>& designs) noexcept;


bool given_back(catenae::exchange<posted_t>& designs) noexcept {
    return designs.retired(1u);
}
