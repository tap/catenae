// Copyright 2026 Timothy Place
//
// A Q4.27 gain applied to a 64-bit sample: the product would not fit, and the log domain refuses
// the type.
// @relation(CAT-LOG-DOMAIN-008, scope=line)
// Expect: catenae: apply_q4_27 takes a signed integer sample of 32 bits at most

#include <cstdint>

#include "catenae/log_domain.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using sample = std::int32_t;
#else
    using sample = std::int64_t;
#endif

    constexpr sample k_applied = catenae::apply_q4_27(sample{1000}, catenae::one_q4_27);

} // namespace cf


static_assert(cf::k_applied == 1000, "at unity it is the sample");
