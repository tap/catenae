// The lead's check for the audit of docs/design/fft_lengths.md, finding 2: what make() links. Today's
// run-time fill (detail::fill_fft_tables, which fft_plan<float>::make calls for any n) against the
// same with section 4's fill at a length with a factor 3 or 5, as section 12's dispatch would make it.
// Built at -Os with -ffunction-sections; the sizes are of the functions each links.
//
// Copyright 2026 Timothy Place

#include "fft_plan.h"
#include "tables_any.h"

namespace cd = catenae::detail;

#if defined(AUDIT_DISPATCH)
__attribute__((noinline)) void fill(float* t, std::size_t n) {
    if (sketch::split(n).f > 1u) {
        sketch::fill_mixed(t, n);
    }
    else {
        cd::fill_fft_tables<float>(t, n);
    }
}
#else
__attribute__((noinline)) void fill(float* t, std::size_t n) {
    cd::fill_fft_tables<float>(t, n);
}
#endif

float       s_table[1 << 12];
std::size_t s_n = 512;

int main() {
    fill(s_table, s_n);
    return static_cast<int>(s_table[3]);
}
