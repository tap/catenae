// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/audit): the lead's programs' handler. It says which
// check failed and stops, so a check that fires is a line of the output.

#include <cstdio>
#include <cstdlib>

#include "catenae/check.h"

CATENAE_BEGIN_NAMESPACE


void check_failed(check code) noexcept {
    std::printf("check_failed(%d)\n", static_cast<int>(code));
    std::fflush(stdout);
    std::_Exit(70);
}


CATENAE_END_NAMESPACE
