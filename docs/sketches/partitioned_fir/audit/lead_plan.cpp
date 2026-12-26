// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/audit): what a designer references of the transform by
// how it reaches its plan. LEAD_PLAN 0: the hop's constant plan, fft_plan<float>::of<2 Hop>(), as a
// header template over the hop has it (the sketch's designer). LEAD_PLAN 1: a plan of a length
// known when it runs, fft_plan<float>, which is all a function in a compiled unit, with no hop in
// its type, can hold. checks.sh lists the library's symbols each object leaves undefined.

#include "lead.h"

using bin = catenae::complex<float>;

#if LEAD_PLAN == 0
void lead_transform(bin* frame) noexcept {
    constexpr auto plan = catenae::fft_plan<float>::of<1024>();
    plan.forward(catenae::span<bin, 513>(frame, 513));
}
#else
void lead_transform(const catenae::fft_plan<float>& plan, bin* frame) noexcept {
    plan.forward(catenae::span<bin>(frame, 513));
}
#endif
