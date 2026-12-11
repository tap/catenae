// Copyright 2026 Timothy Place
//
// A call whose expected is ignored: a warning, so an error under catenae's sets.
// @relation(CAT-EXPECTED-004, scope=line)
// Expect: ignoring return(ed)? value|discarding return value

#include "catenae/expected.h"

namespace cf {

    catenae::expected<int, catenae::status> from_spec(int v) noexcept;
    void                                    discard_expected(int v) noexcept;

} // namespace cf


catenae::expected<int, catenae::status> cf::from_spec(int v) noexcept {
    return v;
}


void cf::discard_expected(int v) noexcept {
#ifdef CATENAE_CF_CONTROL
    static_cast<void>(from_spec(v));
#else
    from_spec(v);
#endif
}
