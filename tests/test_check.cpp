/// @file test_check.cpp
/// @brief The checks' contract (include/catenae/check.h).
//
// Copyright 2026 Timothy Place

#include <cstdint>
#include <type_traits>

#include <gtest/gtest.h>

#include "catenae/check.h"
#include "catenae_test/check_trap.h"

namespace outside {

    /// A stage of an author's own, in a namespace that is not catenae's: its caller's buffer by
    /// check_always, its own promise by check_audit.
    constexpr void takes(int frames, int room, int level) noexcept {
        catenae::check_always(room >= frames, catenae::check::output_too_small);
        catenae::check_audit(level >= 0, catenae::check::invariant);
    }

    constexpr int taken(int frames, int room, int level) noexcept {
        takes(frames, room, level);
        return frames;
    }

} // namespace outside


namespace {

    using catenae::check;

    constexpr int passes_always(int value) noexcept {
        catenae::check_always(value >= 0, check::invariant);
        return value;
    }

    constexpr int passes_audit(int value) noexcept {
        catenae::check_audit(value >= 0, check::invariant);
        return value;
    }

    // @relation(CAT-CHECK-001, scope=function)
    TEST(check, FailedCheckReachesTheHandlerWithItsCode) {
        CATENAE_EXPECT_CHECK(check::output_too_small, catenae::check_always(false, check::output_too_small));
        CATENAE_EXPECT_CHECK(check::expected_empty, catenae::check_always(false, check::expected_empty));
        CATENAE_EXPECT_NO_CHECK(catenae::check_always(true, check::output_too_small));
        static_assert(std::is_same<decltype(&catenae::check_failed), void (*)(check) noexcept>::value,
                      "check_failed takes a code and is noexcept");
    }

    // @relation(CAT-CHECK-002, scope=function)
    TEST(check, AuditChecksRunOnlyAtTheAuditLevel) {
        if constexpr (catenae::detail::k_audit_level) {
            CATENAE_EXPECT_CHECK(check::invariant, catenae::check_audit(false, check::invariant));
        }
        else {
            CATENAE_EXPECT_NO_CHECK(catenae::check_audit(false, check::invariant));
        }
        CATENAE_EXPECT_NO_CHECK(catenae::check_audit(true, check::invariant));
        EXPECT_EQ(catenae::detail::k_audit_level, CATENAE_CHECKS == CATENAE_CHECKS_AUDIT);
    }

    // A check that holds is a constant expression; one that fails does not compile
    // (tests/compile_fail/check_in_constant.cpp).
    // @relation(CAT-CHECK-003, scope=function)
    TEST(check, PassingCheckIsAConstantExpression) {
        static_assert(passes_always(3) == 3, "check_always that holds evaluates at compile time");
        static_assert(passes_audit(3) == 3, "check_audit that holds evaluates at compile time");
        EXPECT_EQ(passes_always(4), 4);
    }

    // Both checks are public, and an author outside the library writes a stage's in them.
    // @relation(CAT-CHECK-007, scope=function)
    TEST(check, AnAuthorOutsideTheLibraryWritesBothChecks) {
        static_assert(outside::taken(4, 4, 0) == 4, "both hold in a constant expression");
        CATENAE_EXPECT_NO_CHECK(outside::takes(4, 4, 0));
        CATENAE_EXPECT_CHECK(check::output_too_small, outside::takes(4, 3, 0));
        if constexpr (CATENAE_CHECKS == CATENAE_CHECKS_AUDIT) {
            CATENAE_EXPECT_CHECK(check::invariant, outside::takes(4, 4, -1));
        }
        else {
            CATENAE_EXPECT_NO_CHECK(outside::takes(4, 4, -1));
        }
    }

    // The condition is an argument: a boundary build drops the test, not the expression.
    // @relation(CAT-CHECK-007, scope=function)
    TEST(check, AnAuditChecksConditionIsEvaluatedAtEitherLevel) {
        int evaluated = 0;
        CATENAE_EXPECT_NO_CHECK(catenae::check_audit((++evaluated, true), check::invariant));
        CATENAE_EXPECT_NO_CHECK(catenae::check_always((++evaluated, true), check::invariant));
        EXPECT_EQ(evaluated, 2);
    }

    // The numbers an integrator's handler switches on.
    // @relation(CAT-CHECK-005, scope=function)
    TEST(check, CodesAreStableNumbers) {
        static_assert(std::is_same<std::underlying_type_t<check>, std::uint8_t>::value, "a code is one byte");
        EXPECT_EQ(static_cast<int>(check::input_not_whole_frames), 1);
        EXPECT_EQ(static_cast<int>(check::output_too_small), 2);
        EXPECT_EQ(static_cast<int>(check::flush_output_too_small), 3);
        EXPECT_EQ(static_cast<int>(check::push_too_large), 4);
        EXPECT_EQ(static_cast<int>(check::pull_too_large), 5);
        EXPECT_EQ(static_cast<int>(check::request_too_large), 6);
        EXPECT_EQ(static_cast<int>(check::fft_frame_size), 7);
        EXPECT_EQ(static_cast<int>(check::fft_scratch_size), 8);
        EXPECT_EQ(static_cast<int>(check::fft_backend_setup), 9);
        EXPECT_EQ(static_cast<int>(check::control_length), 10);
        EXPECT_EQ(static_cast<int>(check::key_length), 11);
        EXPECT_EQ(static_cast<int>(check::backing_length), 12);
        EXPECT_EQ(static_cast<int>(check::call_above_latency), 13);
        EXPECT_EQ(static_cast<int>(check::argument_out_of_range), 14);
        EXPECT_EQ(static_cast<int>(check::expected_empty), 32);
        EXPECT_EQ(static_cast<int>(check::expected_not_error), 33);
        EXPECT_EQ(static_cast<int>(check::table_rejected), 34);
        EXPECT_EQ(static_cast<int>(check::index_out_of_range), 64);
        EXPECT_EQ(static_cast<int>(check::invariant), 65);
        EXPECT_EQ(static_cast<int>(check::outputs_exceeded), 66);
        EXPECT_EQ(static_cast<int>(check::state_not_reset), 67);
        EXPECT_EQ(static_cast<int>(check::fifo_short), 68);
        EXPECT_EQ(static_cast<int>(check::fifo_over), 69);
        EXPECT_EQ(static_cast<int>(check::pull_above_staging), 70);
        EXPECT_EQ(static_cast<int>(check::flush_to_zero), 71);
        EXPECT_EQ(static_cast<int>(check::buffers_overlap), 72);
        EXPECT_EQ(static_cast<int>(check::backing_changed), 73);
    }

} // namespace
