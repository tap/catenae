/// @file test_redesign.cpp
/// @brief `redesign` (include/catenae/redesign.h): its two values, and that they make two types.
//
// Copyright 2026 Timothy Place

#include <cstdint>
#include <type_traits>

#include <gtest/gtest.h>

#include "catenae/redesign.h"

namespace {

    using catenae::redesign;

    /// What a stage written both ways is, less its audio: a template over the form.
    template <redesign Form>
    struct shaped {
        static constexpr bool ramps = Form == redesign::ramps;
    };

    // @relation(CAT-REDESIGN-001, scope=function)
    TEST(redesign, IsTwoFormsAndTwoTypes) {
        static_assert(std::is_enum<redesign>::value && !std::is_convertible<redesign, int>::value, "a scoped enum");
        static_assert(std::is_same<std::underlying_type_t<redesign>, std::uint8_t>::value, "of one byte");
        static_assert(redesign{} == redesign::steps && redesign::steps != redesign::ramps, "steps is its zero");
        static_assert(!std::is_same<shaped<redesign::steps>, shaped<redesign::ramps>>::value, "two types");
        static_assert(!shaped<redesign::steps>::ramps && shaped<redesign::ramps>::ramps, "each its own form");
        SUCCEED();
    }

} // namespace
