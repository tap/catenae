// The lead's check of F3: an image at the audit level that calls the outside library's function with
// a value its audit check refuses. Linked against the function built at the boundary level it
// shows whether the two levels link, and whether the check runs.
//
// Copyright 2026 Timothy Place

#include <cstdio>
#include <cstdlib>

#include "catenae/check.h"

#if CATENAE_CHECKS == CATENAE_CHECKS_AUDIT
#define OUTSIDE_LEVEL audit
#else
#define OUTSIDE_LEVEL boundary
#endif

namespace outside {
#ifdef TAGGED
inline namespace OUTSIDE_LEVEL {
#endif
    int design_word(long v) noexcept;
#ifdef TAGGED
}
#endif
} // namespace outside

void catenae::check_failed(catenae::check) noexcept {
    std::puts("the audit check ran and refused -1");
    std::exit(0);
}

int main(int argc, char**) {
    const int word = outside::design_word(-static_cast<long>(argc));
    std::printf("design_word(-1) returned %d: no check ran\n", word);
    return 0;
}
