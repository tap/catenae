// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/second): the revised stage's reset and run, compiled
// out of line for a core, so that its object's undefined symbols are the runtime routines the
// stage itself reaches for (arm.sh lists them with nm -u). ARM_SPREAD is the frames the older terms
// are spread over, ARM_FADE 1 for exchange::fade; SKETCH2_SHARE_STEPPED chooses the share.

#include "partitioned_fir_sketch2.h"

#ifndef ARM_SPREAD
#define ARM_SPREAD 63
#endif
#ifndef ARM_FADE
#define ARM_FADE 0
#endif

namespace sketch2_arm {

    using stage_t = sketch2::partitioned_fir<float, 2, 2, 64, ARM_SPREAD,
                                             ARM_FADE != 0 ? sketch2::exchange::fade : sketch2::exchange::step>;

    void        reset(const stage_t& stage, stage_t::state& st, catenae::span<stage_t::backing_value> ring) noexcept;
    std::size_t run(const stage_t& stage, stage_t::state& st, stage_t::workspace& ws, catenae::span<const float> in,
                    catenae::span<float> out) noexcept;
    void        set(stage_t& stage, const stage_t::design_type& design) noexcept;

    void reset(const stage_t& stage, stage_t::state& st, catenae::span<stage_t::backing_value> ring) noexcept {
        stage.reset(st, ring);
    }

    std::size_t run(const stage_t& stage, stage_t::state& st, stage_t::workspace& ws, catenae::span<const float> in,
                    catenae::span<float> out) noexcept {
        return stage.run(st, ws, in, out);
    }

    void set(stage_t& stage, const stage_t::design_type& design) noexcept {
        stage.set_design(design);
    }

} // namespace sketch2_arm
