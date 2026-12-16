// The lead's check of the audit's finding on the check level (F3): a compiled function of a library
// outside catenae that holds an audit check, in a plain namespace, as carry.sh builds catedyn; and,
// with -DTAGGED, in an inline namespace named for the level, as catenae's own declarations are.
//
// Copyright 2026 Timothy Place

#include "catenae/check.h"
#include "catenae/narrow.h"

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

    int design_word(long v) noexcept {
        catenae::check_audit(v >= 0, catenae::check::invariant);
        return catenae::narrow<int>(v);
    }

#ifdef TAGGED
}
#endif
} // namespace outside
