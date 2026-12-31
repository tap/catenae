/// @file test_names_capi.cpp
/// @brief The C ABI definitions' own calls beside the outside library's functions of the same names.
//
// Copyright 2026 Timothy Place
//
// A library's manifest is defined by catenae's templates (catenae_c_definitions.h) over the
// library's own chains, so their calls are asked what test_names.cpp asks of the headers': each row's
// functions are formed here over a chain of this library's, beside its functions of the names those
// templates call (outside/names.h), and that they build is the test. Each is then called with no
// configuration, which it refuses.

#include <cstddef>
#include <cstdint>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/play.h"
#include "catenae_c_definitions.h"
#include "outside/scrub.h"
#include "outside/swell.h"
#include "outside/trim.h"

namespace {

    /// A swell behind a trim: a key and a control.
    struct swelled {
        using type      = decltype(catenae::chain(outside::trim<1>{32}, outside::swell<1>{}));
        using key_stage = outside::swell<1>;

        static std::size_t call(const type& c, catenae::state_of<type>& st, catenae::workspace_of<type>& ws,
                                catenae::span<const float> in, catenae::span<float> out, const float* key,
                                std::size_t key_values, const float* level, std::size_t level_values) noexcept {
            return c.process(
                st, ws, in, out, catenae::key<key_stage>(catenae::span<const float>(key, key_values)),
                catenae::control<key_stage, catenae::unit::level>(catenae::span<const float>(level, level_values)));
        }

        /// The same with its key silent, and the control alone from the caller.
        static std::size_t call(const type& c, catenae::state_of<type>& st, catenae::workspace_of<type>& ws,
                                catenae::span<const float> in, catenae::span<float> out, const float* level,
                                std::size_t level_values) noexcept {
            return call(c, st, ws, in, out, level, level_values, level, level_values);
        }
    };

    /// A line behind a trim: a backing.
    struct scrubbed {
        using type = decltype(catenae::chain(outside::trim<1>{32}, outside::scrub<1>{{4u, 1.0f, 0.0f, false}}));

        static void reset(const type& c, catenae::state_of<type>& st, float* line, std::size_t frames) noexcept {
            c.reset(st, catenae::backing<outside::scrub<1>>(catenae::span<float>(line, frames)));
        }
    };

    /// A trim played from a MIDI queue.
    struct played {
        using type = decltype(catenae::chain(outside::trim<1>{32}));

        template <typename Sources, typename Handle>
        static std::size_t play(const type& c, catenae::state_of<type>& st, catenae::workspace_of<type>& ws,
                                catenae::span<const float> in, catenae::span<float> out, Sources& src,
                                std::uint32_t ticks, const Handle& handle) noexcept {
            return catenae::play(c, st, ws, in, out, src, ticks, handle);
        }

        static void set_nothing(type&, float) noexcept {}
        static void read_nothing(const type&, const catenae::state_of<type>&, float*) noexcept {}
        static void send_nothing(const type&, catenae::state_of<type>&) noexcept {}
    };

    namespace c_abi = catenae_c_detail;

    // @relation(CAT-OUTSIDE-006, scope=function)
    TEST(outside_names, AChainRowsFunctionsAreTheDefinitions) {
        EXPECT_EQ((c_abi::set<played, float, &played::set_nothing>(nullptr, 0, 0.0f)), CATENAE_C_NULL);
        EXPECT_EQ((c_abi::read<played, float, 1, &played::read_nothing>(nullptr, 0, nullptr, 0, nullptr, 1)),
                  CATENAE_C_NULL);
        EXPECT_EQ((c_abi::send<played, &played::send_nothing>(nullptr, 0, nullptr, 0)), CATENAE_C_NULL);
        EXPECT_EQ(c_abi::process<played>(nullptr, 0, nullptr, 0, nullptr, 0, nullptr, 0, nullptr, 0, nullptr),
                  CATENAE_C_NULL);
        EXPECT_EQ(c_abi::outputs_for<played>(nullptr, 0, nullptr, 0, 0, nullptr), CATENAE_C_NULL);
        EXPECT_EQ(c_abi::chain_init<played>(nullptr, 0, nullptr, 0), CATENAE_C_NULL);
    }

    // @relation(CAT-OUTSIDE-006, scope=function)
    TEST(outside_names, AControlledAKeyedAndABackedRowsFunctionsAreTheDefinitions) {
        const float*      values = nullptr;
        float*            line   = nullptr;
        const std::size_t none   = 0;
        EXPECT_EQ(c_abi::process_controlled<swelled>(nullptr, 0, nullptr, 0, nullptr, 0, nullptr, 0, nullptr, 0,
                                                     nullptr, values, none),
                  CATENAE_C_NULL);
        EXPECT_EQ((c_abi::process_keyed<swelled, 1>(nullptr, 0, nullptr, 0, nullptr, 0, nullptr, 0, nullptr, 0, nullptr,
                                                    values, none, values, none)),
                  CATENAE_C_NULL);
        EXPECT_EQ(c_abi::init_backed<scrubbed>(nullptr, 0, nullptr, 0, line, none), CATENAE_C_NULL);
        EXPECT_EQ(c_abi::backing_sizes<scrubbed>(nullptr, 0, nullptr, 0), CATENAE_C_NULL);
    }

    // @relation(CAT-OUTSIDE-006, scope=function)
    TEST(outside_names, APlayedRowsFunctionsAreTheDefinitions) {
        EXPECT_EQ((c_abi::played_init<played, 4>(nullptr, 0, nullptr, 0, 1u, 1u, 1u)), CATENAE_C_NULL);
        EXPECT_EQ((c_abi::played_outputs_for<played, 4>(nullptr, 0, nullptr, 0, 0, nullptr)), CATENAE_C_NULL);
        EXPECT_EQ((c_abi::played_process<played, 4>(nullptr, 0, nullptr, 0, nullptr, 0, nullptr, 0, nullptr, 0, nullptr,
                                                    0u, nullptr, nullptr)),
                  CATENAE_C_NULL);
        EXPECT_EQ((c_abi::played_feed<played, 4>(nullptr, 0, nullptr, 0, nullptr, 0, 0u)), CATENAE_C_NULL);
        EXPECT_EQ((c_abi::played_push<played, 4>(nullptr, 0, nullptr, 0, nullptr, 0u)), CATENAE_C_NULL);
        EXPECT_EQ((c_abi::played_count<played, 4, true>(nullptr, 0, nullptr)), CATENAE_C_NULL);
    }

} // namespace
