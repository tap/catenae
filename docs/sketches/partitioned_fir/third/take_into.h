// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/third): the audio thread's one call written the other
// way, a function of the namespace over the exchange as it stands (../exchange/exchange_sketch.h,
// not changed): what exchange_sketch3.h's member take_into() does, in the same order, by the
// exchange's public members alone.
//
//   sketch3::take_into(designs, stage, state)
//
// It asks of the stage what the member asks: settled(state) and set_design(design).

#ifndef CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_THIRD_TAKE_INTO_H
#define CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_THIRD_TAKE_INTO_H

#include "exchange_sketch.h"

namespace sketch3 {
    inline namespace CATENAE_CHECKS_NAMESPACE {


        /// The audio thread's whole part, once a callback, before the stage's run: if `stage` says
        /// its `state` will read the configuration's design alone, the generation last taken is
        /// released; then, if a design has arrived, it is set, and the answer is true. Never
        /// waits.
        template <typename T, typename Stage, typename State>
        bool take_into(sketch::exchange<T>& designs, Stage& stage, const State& state) noexcept {
            if (stage.settled(state)) {
                designs.release();
            }
            return designs.take([&stage](const T& arrived) noexcept { stage.set_design(arrived); });
        }


    } // namespace CATENAE_CHECKS_NAMESPACE
} // namespace sketch3

#endif // CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_THIRD_TAKE_INTO_H
