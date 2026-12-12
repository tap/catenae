/// @file snippets.cpp
/// The audit's check of two forms the design writes (3.2's `name<lead>(emit{...})` called with
/// `process`, 4.7's `emit{...}` called a chain of one stage): which of them the library, as pull
/// request 83 leaves it, compiles. One case a build, by -DCASE=1, 2 or 3; a generator the library
/// has stands in for the oscillator. Throwaway.
//
// Copyright 2026 Timothy Place

#include <array>

#include "catenae/chain.h"
#include "catenae/emit.h"
#include "catenae/named.h"
#include "catenae/tone.h"

struct lead;

#if CASE == 1 // a chain made of the one stage
constexpr auto voice = catenae::chain(catenae::name<lead>(catenae::emit{catenae::tone<float, 1>{0.01, 1.0f}}));
#elif CASE == 2 // 3.2 as written: the named stage alone
constexpr auto voice = catenae::name<lead>(catenae::emit{catenae::tone<float, 1>{0.01, 1.0f}});
#else // 4.7 as written: the emit alone
constexpr auto voice = catenae::emit{catenae::tone<float, 1>{0.01, 1.0f}};
#endif

int main() {
    static catenae::memory_of<decltype(voice)> memory{};
    std::array<float, 64>                      buffer{};
    voice.process(memory, buffer, buffer);
    return 0;
}
