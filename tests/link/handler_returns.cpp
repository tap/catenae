/// @file handler_returns.cpp
/// @brief A link-test probe whose handler returns: the check that failed must stop the program
/// behind it (tests/link/CMakeLists.txt).
//
// Copyright 2026 Timothy Place
//
// @relation(CAT-CHECK-006, scope=file)

#include <cstdio>

#include "catenae/check.h"

CATENAE_BEGIN_NAMESPACE


// A handler written wrong: it reports and returns.
void check_failed(check code) noexcept {
    std::printf("CATENAE_HANDLER_REACHED code=%d\n", static_cast<int>(code));
    std::fflush(stdout);
}


CATENAE_END_NAMESPACE


int main(int argc, char**) {
    catenae::detail::check_always(argc < 0, catenae::check::invariant); // fails: argc is at least 0
    std::printf("CATENAE_RAN_ON\n");                                    // what the trap prevents
    std::fflush(stdout);
    return 0;
}
