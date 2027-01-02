// Copyright 2026 Timothy Place
//
// A Butterworth of order 17, past the 16 the designer makes: the message is the library's own, once for the
// designer and both stages, and the one for a design's count of sections is not printed after it.
// @relation(CAT-BIQUAD-DESIGN-016, scope=line)
// Expect: catenae: a Butterworth is of order 1 to 16
// Never: has 1 to 8 sections|no member|no type named|incomplete type|undeclared|not declared|no matching

#include "catenae/biquad.h"
#include "catenae/ramped_biquad.h"

namespace {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_order = 16;
#else
    constexpr std::size_t k_order = 17;
#endif

    constexpr std::size_t k_bytes =
        sizeof(catenae::butterworth<float, 2, k_order>) + sizeof(catenae::ramped_butterworth<catenae::q31, 1, k_order>);

} // namespace


bool butterworth_order_17(const catenae::butterworth_spec& spec);


bool butterworth_order_17(const catenae::butterworth_spec& spec) {
    return k_bytes != 0 && catenae::butterworth_design<float, k_order>::from_spec(spec).has_value();
}
