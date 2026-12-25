// Copyright 2026 Timothy Place
//
// A span of fixed extent in and a std::array out, two values short of the 128 that up2 writes
// for 64 frames, played from a queue. The chain's process takes such a pair as views and checks
// it as it runs; play checks any two fixed extents by the compiler. Its control gives the output
// its 128 values, and returns the frames written, as process does of that pair.
// @relation(CAT-PLAY-001, scope=line)
// Expect: catenae: a fixed output extent holds max_outputs_for of the input extent

#include <array>
#include <cstddef>
#include <cstdint>

#include "catenae/play.h"
#include "catenae/resample.h"
#include "catenae/span.h"

namespace cf {

    using chain_t = decltype(catenae::chain(catenae::up2<float, 1>{}));
#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_values = 128;
#else
    constexpr std::size_t k_values = 126;
#endif

    inline std::size_t played(const chain_t& c, catenae::memory_of<chain_t>& m, catenae::span<const float, 64> in,
                              std::array<float, k_values>& out, catenae::sources<8>& src) {
        return catenae::play(c, m, in, out, src, 0u, [](const catenae::packet&, std::size_t) noexcept {});
    }

} // namespace cf
