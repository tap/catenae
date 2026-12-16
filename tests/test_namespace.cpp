/// @file test_namespace.cpp
/// @brief The check level's word (namespace.h): what a library written on catenae opens its
/// inline namespace with.
//
// Copyright 2026 Timothy Place
//
// That an object built at one level does not link into an image at the other is the consumer's
// to show, in tests/consumer/link; here the word itself is checked against the build's level.

#include <cstring>
#include <type_traits>

#include <gtest/gtest.h>

#include "catenae/gain.h"
#include "catenae/namespace.h"

// The word as text: a macro's value is pasted as written once the first expands it.
#define CATENAE_TEST_SPELL_INNER(word) #word
#define CATENAE_TEST_SPELL(word) CATENAE_TEST_SPELL_INNER(word)

namespace outside {

    inline namespace CATENAE_CHECKS_NAMESPACE {

        constexpr int answer() noexcept {
            return 42;
        }

    } // namespace CATENAE_CHECKS_NAMESPACE

} // namespace outside


namespace {

    // @relation(CAT-ABI-003, scope=function)
    TEST(abi, TheLevelsWordIsCatenaesInlineNamespace) {
        const char* const word  = CATENAE_TEST_SPELL(CATENAE_CHECKS_NAMESPACE);
        const char* const level = CATENAE_CHECKS == CATENAE_CHECKS_AUDIT ? "audit" : "boundary";
        EXPECT_EQ(std::strcmp(word, level), 0) << word;
        static_assert(std::is_same<catenae::CATENAE_CHECKS_NAMESPACE::gain<float, 1>, catenae::gain<float, 1>>::value,
                      "catenae's names are in the inline namespace the word names");
        static_assert(outside::CATENAE_CHECKS_NAMESPACE::answer() == outside::answer(),
                      "a namespace outside opened with the word is read without it");
    }

} // namespace
