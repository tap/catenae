// Copyright 2026 Timothy Place
//
// A state-variable filter of five sections, by its design: the message is the library's own.
// @relation(CAT-SVF-DESIGN-035, scope=line)
// Expect: catenae: an svf design has 1, 2, 3 or 4 sections
// Never: no member|no type named|incomplete type|undeclared|not declared|no matching

#include "catenae/svf_design.h"

namespace {

#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_sections = 4;
#else
    constexpr std::size_t k_sections = 5;
#endif

} // namespace


bool svf_sections_5(const catenae::svf_spec<float>& spec);


bool svf_sections_5(const catenae::svf_spec<float>& spec) {
    return catenae::svf_design<float, k_sections>::from_spec(spec).has_value();
}
