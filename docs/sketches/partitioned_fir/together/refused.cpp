// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/together): what the public surface refuses of a caller
// who reaches the stage inside steady inside a chain, one case a compile, chosen by
// TOGETHER_REFUSED; refused.sh compiles each with both compilers and prints the first error of
// each. Case 0 is the control: what does compile, and is what callbacks.h writes.
//
//   0  the control: the stage reached through the steady that holds it
//   1  catenae::apply_design<Stage>(chain, design)             the stage's own type
//   2  catenae::stage<Stage>(chain)                            the same lookup, asked for the stage
//   3  Chain::stage_state<Stage>(state)                        and for its state
//   4  catenae::apply_design<steady<Stage>>(chain, design)     the holder has no set_design()
//   5  catenae::stage<steady<Stage>>(chain).settled(state)     nor the stage's question
//   6  steady{a stage of one channel in and two out} in a chain
//   7  a named steady: backing<Name>(ring) at the chain's reset
//   8  the control for 7: a named steady, its backing named by the stage's type, the stage reached
//      by the name

#include "catenae/named.h"

#include "together.h"

#ifndef TOGETHER_REFUSED
#define TOGETHER_REFUSED 0
#endif

namespace {

    using stage_type = together::convolver<192>;
    using held_type  = catenae::steady<stage_type>;
    struct reverb;

    void probe(const together::design_type& first, const together::design_type& next,
               catenae::span<together::bin_type> ring) noexcept {
#if TOGETHER_REFUSED <= 5
        auto chain       = catenae::chain(catenae::gain<float, 2>(0.5f, 0u)) | catenae::steady{stage_type(first)};
        using chain_type = decltype(chain);
        static catenae::memory_of<chain_type> memory;
        chain.reset(memory.state, catenae::backing<stage_type>(ring));
#endif
#if TOGETHER_REFUSED == 0
        catenae::stage<held_type>(chain).inner().set_design(next);
        const bool settled = catenae::stage<held_type>(chain).inner().settled(
            held_type::inner_state(chain_type::stage_state<held_type>(memory.state)));
        static_cast<void>(settled);
#elif TOGETHER_REFUSED == 1
        catenae::apply_design<stage_type>(chain, next);
#elif TOGETHER_REFUSED == 2
        catenae::stage<stage_type>(chain).set_design(next);
#elif TOGETHER_REFUSED == 3
        const bool settled = first.most_partitions() != 0u && &chain_type::stage_state<stage_type>(memory.state) != nullptr;
        static_cast<void>(settled);
        static_cast<void>(next);
#elif TOGETHER_REFUSED == 4
        catenae::apply_design<held_type>(chain, next);
#elif TOGETHER_REFUSED == 5
        const bool settled = catenae::stage<held_type>(chain).settled(chain_type::stage_state<held_type>(memory.state));
        static_cast<void>(settled);
        static_cast<void>(next);
#elif TOGETHER_REFUSED == 6
        using narrow_type = sketch2::partitioned_fir<float, 1, 2, together::k_hop, 192, sketch2::exchange::fade>;
        const auto made   = sketch2::partitioned_fir_design<float, 1, 2, together::k_hop>::from_spec(
            {}, catenae::span<together::bin_type>(), together::no_scratch());
        auto       chain  = catenae::chain(catenae::gain<float, 1>(0.5f, 0u)) | catenae::steady{narrow_type(*made)};
        static_cast<void>(chain);
        static_cast<void>(first);
        static_cast<void>(next);
        static_cast<void>(ring);
#elif TOGETHER_REFUSED == 7
        auto chain = catenae::chain(catenae::gain<float, 2>(0.5f, 0u))
                     | catenae::name<reverb>(catenae::steady{stage_type(first)});
        using chain_type = decltype(chain);
        static catenae::memory_of<chain_type> memory;
        chain.reset(memory.state, catenae::backing<reverb>(ring));
        static_cast<void>(next);
#else
        auto chain = catenae::chain(catenae::gain<float, 2>(0.5f, 0u))
                     | catenae::name<reverb>(catenae::steady{stage_type(first)});
        using chain_type = decltype(chain);
        static catenae::memory_of<chain_type> memory;
        chain.reset(memory.state, catenae::backing<stage_type>(ring));
        catenae::stage<reverb>(chain).inner().set_design(next);
        const bool settled = catenae::stage<reverb>(chain).inner().settled(
            held_type::inner_state(chain_type::stage_state<reverb>(memory.state)));
        static_cast<void>(settled);
#endif
    }

} // namespace

int main() {
    const together::design_type none = together::no_response();
    probe(none, none, catenae::span<together::bin_type>());
    return 0;
}
