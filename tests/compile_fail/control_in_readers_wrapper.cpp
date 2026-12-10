// Copyright 2026 Timothy Place
//
// A wrapper of the reader's own, written before controls, around a stage with a control: its
// type forms, and the run it makes, of four arguments, does not compile.
// @relation(CAT-CONTROL-006, scope=line)
// Expect: no matching (member )?function for call to|too few arguments to function call|does not take 4 arguments

#include <cstddef>
#include <type_traits>

#include "catenae/gain.h"
#include "catenae_fixtures/controlled.h"

/// A wrapper that runs what it holds twice as loud.
template <typename Inner>
struct louder {
    Inner inner;

    template <typename State, typename Workspace, typename In, typename Out>
    std::size_t run(State& st, Workspace& ws, In in, Out out) const noexcept {
        const std::size_t n = inner.run(st, ws, in, out);
        for (float& v : out) {
            v *= 2.0f;
        }
        return n;
    }
};

#ifdef CATENAE_CF_CONTROL
using inner_t = catenae::gain<float, 1>;
constexpr louder<inner_t> k_louder{inner_t{1.0f, 0}};
#else
using inner_t = catenae_fixtures::swept<1>;
constexpr louder<inner_t> k_louder{inner_t{}};
#endif

std::size_t call(catenae::state_of<inner_t>& st, catenae::workspace_of<inner_t>& ws, catenae::span<const float> in,
                 catenae::span<float> out) noexcept;


std::size_t call(catenae::state_of<inner_t>& st, catenae::workspace_of<inner_t>& ws, catenae::span<const float> in,
                 catenae::span<float> out) noexcept {
    return k_louder.run(st, ws, in, out);
}
