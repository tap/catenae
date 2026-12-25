// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/together): the audio thread's callback, written as a
// guide's page would show it, in the shortest form the two sketched types allow: the bare stage,
// and the stage inside steady inside a chain. two_threads.cpp runs these functions and no other
// form of them; README.md quotes them.
//
// TOGETHER_CALLBACK chooses what is written between the callback's entry and the stage's run:
//   0  the guide's form: take, run, and release once the stage says it has settled
//   1  a mistake: release straight after the take, as the caller of a stage that steps does
//   2  a mistake: the stage asked whether it has settled before the take, and believed after it
//   3  the question asked ahead of the run, in one place with the take: sound, and the
//      acknowledgement of a fade leaves on the callback after the one that completes it
//   4  form 0 with the take held to a callback that begins a hop (the stage has gathered nothing
//      of one), so that a new design's older terms are spread as the old design's are

#ifndef CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_TOGETHER_CALLBACKS_H
#define CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_TOGETHER_CALLBACKS_H

#include "together.h"

#ifndef TOGETHER_CALLBACK
#define TOGETHER_CALLBACK 0
#endif

namespace together {


    /// One callback of the bare stage: `stage`, `state` and `workspace` are the audio thread's,
    /// `designs` is where the control thread posts. @return the frames written.
    template <typename Stage>
    std::size_t callback(Stage& stage, typename Stage::state& state, typename Stage::workspace& workspace,
                         sketch::exchange<typename Stage::design_type>& designs, catenae::span<const float> in,
                         catenae::span<float> out) noexcept {
        using design = typename Stage::design_type;
#if TOGETHER_CALLBACK == 0
        designs.take([&](const design& arrived) noexcept { stage.set_design(arrived); });
        const std::size_t written = stage.run(state, workspace, in, out);
        if (stage.settled(state)) {
            designs.release();
        }
        return written;
#elif TOGETHER_CALLBACK == 1
        designs.take([&](const design& arrived) noexcept { stage.set_design(arrived); });
        designs.release();
        return stage.run(state, workspace, in, out);
#elif TOGETHER_CALLBACK == 2
        const bool settled = stage.settled(state);
        designs.take([&](const design& arrived) noexcept { stage.set_design(arrived); });
        if (settled) {
            designs.release();
        }
        return stage.run(state, workspace, in, out);
#elif TOGETHER_CALLBACK == 3
        designs.take([&](const design& arrived) noexcept { stage.set_design(arrived); });
        if (stage.settled(state)) {
            designs.release();
        }
        return stage.run(state, workspace, in, out);
#else
        if (Stage::frames_needed(state, 1) == Stage::hop) {
            designs.take([&](const design& arrived) noexcept { stage.set_design(arrived); });
        }
        const std::size_t written = stage.run(state, workspace, in, out);
        if (stage.settled(state)) {
            designs.release();
        }
        return written;
#endif
    }


    /// One callback of a chain that holds `steady<Stage>`: the chain and its memory are the audio
    /// thread's. The stage is reached through the `steady` that holds it, and its state through
    /// that `steady`'s part of the chain's state: no lookup of the chain's finds either by the
    /// stage's own type (README.md). @return the frames written.
    template <typename Stage, typename Chain>
    std::size_t callback(Chain& chain, catenae::memory_of<Chain>& memory,
                         sketch::exchange<typename Stage::design_type>& designs, catenae::span<const float> in,
                         catenae::span<float> out) noexcept {
        using design = typename Stage::design_type;
        using held   = catenae::steady<Stage>;
#if TOGETHER_CALLBACK == 0
        designs.take([&](const design& arrived) noexcept { catenae::stage<held>(chain).inner().set_design(arrived); });
        const std::size_t written = chain.process(memory, in, out);
        if (catenae::stage<held>(chain).inner().settled(
                held::inner_state(Chain::template stage_state<held>(memory.state)))) {
            designs.release();
        }
        return written;
#elif TOGETHER_CALLBACK == 1
        designs.take([&](const design& arrived) noexcept { catenae::stage<held>(chain).inner().set_design(arrived); });
        designs.release();
        return chain.process(memory, in, out);
#elif TOGETHER_CALLBACK == 2
        const bool settled = catenae::stage<held>(chain).inner().settled(
            held::inner_state(Chain::template stage_state<held>(memory.state)));
        designs.take([&](const design& arrived) noexcept { catenae::stage<held>(chain).inner().set_design(arrived); });
        if (settled) {
            designs.release();
        }
        return chain.process(memory, in, out);
#elif TOGETHER_CALLBACK == 3
        designs.take([&](const design& arrived) noexcept { catenae::stage<held>(chain).inner().set_design(arrived); });
        if (catenae::stage<held>(chain).inner().settled(
                held::inner_state(Chain::template stage_state<held>(memory.state)))) {
            designs.release();
        }
        return chain.process(memory, in, out);
#else
        if (Stage::frames_needed(held::inner_state(Chain::template stage_state<held>(memory.state)), 1) == Stage::hop) {
            designs.take(
                [&](const design& arrived) noexcept { catenae::stage<held>(chain).inner().set_design(arrived); });
        }
        const std::size_t written = chain.process(memory, in, out);
        if (catenae::stage<held>(chain).inner().settled(
                held::inner_state(Chain::template stage_state<held>(memory.state)))) {
            designs.release();
        }
        return written;
#endif
    }


} // namespace together

#endif // CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_TOGETHER_CALLBACKS_H
