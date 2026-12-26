// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/third): the audio thread's callback over the third
// header's stage and the exchange's one call, written as a guide's page would show it: the bare
// stage, and the stage inside steady inside a chain. two_threads3.cpp and terms3.cpp run these
// functions and no other form of them; README.md quotes them.
//
// THIRD_CALLBACK chooses what is written around the stage's run:
//   0  the form: the exchange's member, designs.take_into(stage, state), and then the run
//   1  the same by the function of the namespace over the exchange as it stands (take_into.h)
//   2  a mistake: the member, and then the caller's own release()
//   3  the member, the run, and then the earlier form's tail: release() once the stage has settled
//   4  the caller's own take() ahead of the member
//   5  the caller's own take() after the member
//   6  the member twice
//   7  the member after the run and not before

#ifndef CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_THIRD_CALLBACKS3_H
#define CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_THIRD_CALLBACKS3_H

#include "together3.h"

namespace third {


    /// One callback of the bare stage: `stage`, `state` and `workspace` are the audio thread's,
    /// `designs` is where the control thread posts. @return the frames written.
    template <typename Stage>
    std::size_t callback(Stage& stage, typename Stage::state& state, typename Stage::workspace& workspace,
                         exchange_type& designs, catenae::span<const float> in, catenae::span<float> out) noexcept {
#if THIRD_CALLBACK == 0
        designs.take_into(stage, state);
        return stage.run(state, workspace, in, out);
#elif THIRD_CALLBACK == 1
        sketch3::take_into(designs, stage, state);
        return stage.run(state, workspace, in, out);
#elif THIRD_CALLBACK == 2
        designs.take_into(stage, state);
        designs.release();
        return stage.run(state, workspace, in, out);
#elif THIRD_CALLBACK == 3
        designs.take_into(stage, state);
        const std::size_t written = stage.run(state, workspace, in, out);
        if (stage.settled(state)) {
            designs.release();
        }
        return written;
#elif THIRD_CALLBACK == 4
        designs.take([&](const design_type& arrived) noexcept { stage.set_design(arrived); });
        designs.take_into(stage, state);
        return stage.run(state, workspace, in, out);
#elif THIRD_CALLBACK == 5
        designs.take_into(stage, state);
        designs.take([&](const design_type& arrived) noexcept { stage.set_design(arrived); });
        return stage.run(state, workspace, in, out);
#elif THIRD_CALLBACK == 6
        designs.take_into(stage, state);
        designs.take_into(stage, state);
        return stage.run(state, workspace, in, out);
#else
        const std::size_t written = stage.run(state, workspace, in, out);
        designs.take_into(stage, state);
        return written;
#endif
    }


    /// One callback of a chain that holds `steady<Stage>`: the chain and its memory are the audio
    /// thread's. The stage is reached through the `steady` that holds it, and its state through
    /// that `steady`'s part of the chain's state, as ../together found. @return the frames written.
    template <typename Stage, typename Chain>
    std::size_t callback(Chain& chain, catenae::memory_of<Chain>& memory, exchange_type& designs,
                         catenae::span<const float> in, catenae::span<float> out) noexcept {
        using held        = catenae::steady<Stage>;
        Stage&      stage = catenae::stage<held>(chain).inner();
        const auto& state = held::inner_state(Chain::template stage_state<held>(memory.state));
#if THIRD_CALLBACK == 0
        designs.take_into(stage, state);
        return chain.process(memory, in, out);
#elif THIRD_CALLBACK == 1
        sketch3::take_into(designs, stage, state);
        return chain.process(memory, in, out);
#elif THIRD_CALLBACK == 2
        designs.take_into(stage, state);
        designs.release();
        return chain.process(memory, in, out);
#elif THIRD_CALLBACK == 3
        designs.take_into(stage, state);
        const std::size_t written = chain.process(memory, in, out);
        if (stage.settled(state)) {
            designs.release();
        }
        return written;
#elif THIRD_CALLBACK == 4
        designs.take([&](const design_type& arrived) noexcept { stage.set_design(arrived); });
        designs.take_into(stage, state);
        return chain.process(memory, in, out);
#elif THIRD_CALLBACK == 5
        designs.take_into(stage, state);
        designs.take([&](const design_type& arrived) noexcept { stage.set_design(arrived); });
        return chain.process(memory, in, out);
#elif THIRD_CALLBACK == 6
        designs.take_into(stage, state);
        designs.take_into(stage, state);
        return chain.process(memory, in, out);
#else
        const std::size_t written = chain.process(memory, in, out);
        designs.take_into(stage, state);
        return written;
#endif
    }


} // namespace third

#endif // CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_THIRD_CALLBACKS3_H
