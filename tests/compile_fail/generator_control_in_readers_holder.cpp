// Copyright 2026 Timothy Place
//
// A holder of the reader's own, written before controls, around a generator with a control: its
// type forms, and the generate it makes, of two arguments, does not compile.
// @relation(CAT-GENERATOR-004, scope=line)
// Expect: no matching (member )?function for call to|too few arguments to function call|does not take 2 arguments

#include "catenae/span.h"
#include "catenae_fixtures/controlled.h"

/// A holder that writes what it holds twice as loud.
template <typename Inner>
struct louder {
    Inner inner;

    template <typename State>
    void generate(State& st, catenae::span<float> out) const noexcept {
        inner.generate(st, out);
        for (float& v : out) {
            v *= 2.0f;
        }
    }
};

#ifdef CATENAE_CF_CONTROL
using inner_t = catenae_fixtures::counter<1>;
#else
using inner_t = catenae_fixtures::leveled<1>;
#endif
constexpr louder<inner_t> k_louder{inner_t{}};

void call(inner_t::state& st, catenae::span<float> out) noexcept;


void call(inner_t::state& st, catenae::span<float> out) noexcept {
    k_louder.generate(st, out);
}
