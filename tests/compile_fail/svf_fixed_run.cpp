// Copyright 2026 Timothy Place
//
// A fixed-point svf has its type and no run() yet: the call does not compile, and says why.
// The float stage is the control.
// @relation(CAT-SVF-021, scope=line)
// Expect: svf runs in float and double

#include <array>

#include "catenae/svf.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    using sample = float;
#else
    using sample = catenae::q31;
#endif
    using filter = catenae::svf<sample, 1>;

    inline std::size_t run_once(const filter& stage, filter::state& st) noexcept {
        catenae::no_workspace                     ws{};
        std::array<catenae::storage_t<sample>, 8> buffer{};
        return stage.run(st, ws, catenae::span<const catenae::storage_t<sample>>(buffer),
                         catenae::span<catenae::storage_t<sample>>(buffer));
    }

} // namespace cf


static_assert(catenae::stage_traits<cf::filter>::opted_in, "a stage in either format");
