// Copyright 2026 Timothy Place
//
// A call of a fixed-point agc's run: its contract is declared, and its arithmetic arrives with its
// integers.
// @relation(CAT-AGC-031, scope=file)
// Expect: a fixed-point agc arrives with its integer arithmetic

#include "catenae/agc.h"

namespace cf {

    using stage = catenae::agc<catenae::q31, 1>;

    static_assert(catenae::stage_traits<stage>::opted_in, "the contract is declared");

#ifndef CATENAE_CF_CONTROL
    inline std::size_t run(const stage& s, stage::state& st, stage::workspace& ws, catenae::span<const std::int32_t> in,
                           catenae::span<std::int32_t> out) {
        return s.run(st, ws, in, out);
    }
#endif

} // namespace cf
