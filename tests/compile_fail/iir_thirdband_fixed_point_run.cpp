// Copyright 2026 Timothy Place
//
// A q31 recursive third-band run: its contract is declared (D47), and its fixed-point arithmetic,
// the third guard bit and the mean of three, is not written yet (PLAN.md 10, CT).
// Verifies CAT-IIR-THIRDBAND-003.
// Expect: a recursive third-band runs in float and double

#include <array>
#include <cstddef>
#include <cstdint>

#include "catenae/iir_thirdband.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using stage_t = catenae::iir_up3<float, 1>;
    using v_t     = float;
#else
    using stage_t = catenae::iir_up3<catenae::q31, 1>;
    using v_t     = std::int32_t;
#endif

    std::size_t ran(stage_t::state& st, std::array<v_t, 2>& in, std::array<v_t, 6>& out) noexcept;

    std::size_t ran(stage_t::state& st, std::array<v_t, 2>& in, std::array<v_t, 6>& out) noexcept {
        const stage_t         stage{};
        catenae::no_workspace ws{};
        return stage.run(st, ws, catenae::span<const v_t>(in), catenae::span<v_t>(out));
    }

} // namespace cf
