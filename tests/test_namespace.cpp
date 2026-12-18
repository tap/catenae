/// @file test_namespace.cpp
/// @brief The check level's word and the FFT back ends' (namespace.h): what a library written on
/// catenae opens its inline namespaces with.
//
// Copyright 2026 Timothy Place
//
// That an object built at one level, or for one choice of back ends, does not link into an image
// built at the other or for another is the consumer's to show, in tests/consumer/link; here each
// word itself is checked against the build's.

#include <cstring>
#include <string>
#include <type_traits>

#include <gtest/gtest.h>

#include "catenae/fft.h"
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


        inline namespace CATENAE_FFT_NAMESPACE {

            constexpr int bins() noexcept {
                return 33;
            }

        } // namespace CATENAE_FFT_NAMESPACE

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


    // @relation(CAT-ABI-004, scope=function)
    TEST(abi, TheBackEndsWordIsTheTransformsInlineNamespace) {
        // The configuration is the level's word and the four back ends; the FFT's word is `fft`
        // and the same four.
        const char* const word          = CATENAE_TEST_SPELL(CATENAE_FFT_NAMESPACE);
        const char* const configuration = CATENAE_TEST_SPELL(CATENAE_CONFIGURATION);
        const char* const level         = CATENAE_TEST_SPELL(CATENAE_CHECKS_NAMESPACE);
        const std::string back_ends     = std::string(configuration).substr(std::strlen(level));
        EXPECT_EQ(std::string(word), "fft" + back_ends) << word;
        static_assert(std::is_same<catenae::CATENAE_CHECKS_NAMESPACE::CATENAE_FFT_NAMESPACE::fft_plan<float>,
                                   catenae::fft_plan<float>>::value,
                      "catenae's transforms are in the inline namespace the word names");
        static_assert(outside::CATENAE_CHECKS_NAMESPACE::CATENAE_FFT_NAMESPACE::bins() == outside::bins(),
                      "a namespace outside opened with both words is read without them");
    }

} // namespace
