/// @file test_tap_reset.cpp
/// @brief tap's reset over a large state (include/catenae/tap.h), as a compiler that optimizes nothing builds it.
//
// Copyright 2026 Timothy Place
//
// A source of its own, since what it holds the reset to is its frame and not its answer: a reset
// assigned from a temporary writes the same zeros, through a second state on the stack where Clang
// does not optimize. So Clang builds this file at -O0 with a frame larger than half the state an
// error (tests/CMakeLists.txt). GCC writes such an assignment in place at any level.

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>

#include <gtest/gtest.h>

#include "catenae/tap.h"

namespace {

    /// An analyzer that rests at zero over a state of 16 KB: its last 4096 frames.
    class recorder {
      public:
        using input_port                           = catenae::port<float, 1>;
        using result_type                          = float;
        static constexpr std::size_t hop_frames    = 1;
        static constexpr std::size_t window_frames = 1;
        static constexpr bool        rests_at_zero = true;

        struct state {
            std::array<float, 4096> kept;
            std::uint32_t           ready;
        };

        void analyze(state& st, catenae::span<const float> in) const noexcept {
            for (const float x : in) {
                st.kept[st.ready % st.kept.size()] = x;
                ++st.ready;
            }
        }

        float result(const state& st) const noexcept {
            return st.ready == 0 ? 0.0f : st.kept[(st.ready - 1) % st.kept.size()];
        }

        std::uint32_t results_ready(const state& st) const noexcept {
            return st.ready;
        }
    };

} // namespace


namespace catenae {

    template <>
    struct is_analyzer<recorder> : std::true_type {};

} // namespace catenae


namespace {

    // @relation(CAT-TAP-007, scope=function)
    TEST(tap_reset, WritesALargeStateInPlace) {
        using record_tap = catenae::tap<1, recorder>;
        static_assert(sizeof(record_tap::state) == 16388, "twice the frame tests/CMakeLists.txt allows");
        const record_tap t{};
        auto             st = std::make_unique<record_tap::state>();
        std::memset(st.get(), 0x5A, sizeof(record_tap::state));
        t.reset(*st);
        const auto* const bytes = reinterpret_cast<const unsigned char*>(st.get());
        std::size_t       left  = 0;
        for (std::size_t i = 0; i < sizeof(record_tap::state); ++i) {
            left += bytes[i] == 0 ? 0u : 1u;
        }
        EXPECT_EQ(left, 0u);
        const std::array<float, 2> in{0.25f, -0.5f};
        std::array<float, 2>       out{};
        catenae::no_workspace      ws{};
        EXPECT_EQ(t.run(*st, ws, in, out), 2u);
        EXPECT_EQ(t.results_ready(*st), 2u);
        EXPECT_EQ(t.result(*st), -0.5f);
    }

} // namespace
