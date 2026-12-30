// Copyright 2026 Timothy Place
//
// An exchange of one stage's designs and another stage: it has no `set_design()` of them.
// @relation(CAT-EXCHANGE-005, scope=line)
// Expect: catenae: the stage an exchange serves has set_design\(\) of the design it carries

#include "catenae/exchange.h"
#include "catenae/fft_fir.h"
#include "catenae_fixtures/table_reader.h"

namespace {

    using convolver = catenae::fft_fir<float, 1, 33, 64>;

#ifdef CATENAE_CF_CONTROL
    using posted_t = convolver::design_type;
#else
    using posted_t = catenae_fixtures::table_design;
#endif

} // namespace


bool taken(catenae::exchange<posted_t>& designs, convolver& stage, const convolver::state& state) noexcept;


bool taken(catenae::exchange<posted_t>& designs, convolver& stage, const convolver::state& state) noexcept {
    return designs.take_into(stage, state);
}
