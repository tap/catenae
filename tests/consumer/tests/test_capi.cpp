/// @file test_capi.cpp
/// @brief The outside library's C ABI against its own chains: an event sent through its entry.
//
// Copyright 2026 Timothy Place

#include <array>
#include <cstddef>
#include <cstring>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/delay.h"
#include "outside/trim.h"
#include "outside_c.h"

namespace {

    using line = catenae::delay<float, 2, 1>;

    /// A call of 8 frames, 2 values each, through the entry `delayed`.
    std::array<float, 16> through_entry(const void* configuration, std::size_t configuration_size, void* state,
                                        std::size_t state_size, void* workspace, std::size_t workspace_size,
                                        const std::array<float, 16>& in) {
        std::array<float, 16> out{};
        std::size_t           written = 0;
        EXPECT_EQ(outside_c_delayed_process(configuration, configuration_size, state, state_size, workspace,
                                            workspace_size, in.data(), in.size(), out.data(), out.size(), &written),
                  CATENAE_C_OK);
        EXPECT_EQ(written, out.size());
        return out;
    }

    // An event sent through its entry acts on the state as the same event does on the C++ chain:
    // the output after it is the chain's, bit for bit, and it is the output the event makes, the
    // line's held frame gone. A configuration or a state that is not the entry's is a status.
    // @relation(CAT-CAPI-012, scope=function)
    TEST(outside_capi, AnEventIsItsChainsEvent) {
        catenae_c_layout layout{};
        outside_c_delayed_layout(&layout);
        CATENAE_C_STORAGE(outside_c_, delayed, configuration, configuration);
        CATENAE_C_STORAGE(outside_c_, delayed, state, state);
        CATENAE_C_STORAGE(outside_c_, delayed, workspace, workspace);
        ASSERT_EQ(outside_c_delayed_configuration_copy(configuration, layout.configuration_size), CATENAE_C_OK);
        ASSERT_EQ(outside_c_delayed_init(configuration, layout.configuration_size, state, sizeof state), CATENAE_C_OK);

        const auto                          chain = catenae::chain(outside::trim<2>{32}) | line{};
        catenae::memory_of<decltype(chain)> memory{};
        chain.reset(memory.state);

        std::array<float, 16> in{};
        for (std::size_t i = 0; i < in.size(); ++i) {
            in[i] = 0.125f * static_cast<float>(i + 1);
        }
        std::array<float, 16> expect{};
        for (int call = 0; call < 3; ++call) {
            if (call == 2) {
                ASSERT_EQ(outside_c_delayed_clear(configuration, layout.configuration_size, state, sizeof state),
                          CATENAE_C_OK);
                decltype(chain)::stage_state<line>(memory.state) = {};
            }
            const auto out = through_entry(configuration, layout.configuration_size, state, sizeof state, workspace,
                                           sizeof workspace, in);
            chain.process(memory, in, expect);
            EXPECT_EQ(std::memcmp(out.data(), expect.data(), sizeof out), 0) << "call " << call;
            const float held = call == 1 ? 0.5f * in[14] : 0.0f;
            EXPECT_EQ(out[0], held) << "call " << call;
            EXPECT_EQ(out[1], call == 1 ? 0.5f * in[15] : 0.0f) << "call " << call;
        }

        EXPECT_EQ(outside_c_delayed_clear(configuration, layout.configuration_size + 1, state, sizeof state),
                  CATENAE_C_WRONG_SIZE);
        EXPECT_EQ(outside_c_delayed_clear(configuration, layout.configuration_size, state, layout.state_size - 1),
                  CATENAE_C_WRONG_SIZE);
        EXPECT_EQ(outside_c_delayed_clear(configuration, layout.configuration_size, nullptr, sizeof state),
                  CATENAE_C_NULL);
        EXPECT_EQ(outside_c_delayed_clear(nullptr, layout.configuration_size, state, sizeof state), CATENAE_C_NULL);
    }

} // namespace
