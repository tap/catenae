// Copyright 2026 Timothy Place
//
// A buffer of fixed extent of 64 frames, played from a queue, with a control of fixed extent of
// 32 values: play refuses what the chain's process refuses, with the chain's message. Its control
// gives the control its 64 values.
// @relation(CAT-PLAY-001, scope=line)
// Expect: catenae: a control's length is the buffer's frames

#include <array>
#include <cstddef>
#include <cstdint>

#include "catenae/gain.h"
#include "catenae/play.h"
#include "catenae/unit.h"
#include "catenae_fixtures/controlled.h"

namespace cf {

    using swept_t = catenae_fixtures::swept<1>;
    using chain_t = decltype(catenae::gain<float, 1>{1.0f, 0} | swept_t{});
#ifdef CATENAE_CF_CONTROL
    constexpr std::size_t k_values = 64;
#else
    constexpr std::size_t k_values = 32;
#endif

    inline void played(const chain_t& c, catenae::memory_of<chain_t>& m, const std::array<float, 64>& in,
                       std::array<float, 64>& out, catenae::sources<8>& src, const std::array<float, k_values>& level) {
        catenae::play(
            c, m, in, out, src, 0u, [](const catenae::packet&, std::size_t) noexcept {},
            catenae::control<swept_t, catenae::unit::level>(level));
    }

} // namespace cf
