/// @file test_compiler.cpp
/// @brief The compiler-extension header's contract (include/catenae/compiler.h).
//
// Copyright 2026 Timothy Place

#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>

#if defined(CATENAE_TEST_THREADS)
#include <thread>
#endif

#include <gtest/gtest.h>

#include "catenae/compiler.h"
#include "catenae/sample_format.h"
#include "catenae_test/floating_point.h"

namespace {

    /// Plain storage around a shared word, as a junction's state holds one.
    struct shared_words {
        std::uint32_t published; // the producer's word: the round it has written
        std::uint32_t acked;     // the consumer's word: the round it has read
        std::uint32_t payload[64];
    };

    // A static of plain storage, written with {}, is constant-initialized: in .bss, with no
    // start-up code. One that is not does not compile (tests/compile_fail/constinit_dynamic.cpp).
    CATENAE_CONSTINIT shared_words g_words{};

    // @relation(CAT-COMPILER-001, scope=function)
    TEST(compiler, ConstinitAcceptsPlainStorage) {
        static_assert(std::is_trivially_default_constructible<shared_words>::value, "plain storage");
        EXPECT_EQ(g_words.published, 0u);
        EXPECT_EQ(g_words.payload[63], 0u);
    }

    // @relation(CAT-COMPILER-002, scope=function)
    TEST(compiler, AtomicOperationsActOnAPlainWord) {
        using namespace catenae::detail;
        std::uint32_t word = 0;
        atomic_store_relaxed(word, 5);
        EXPECT_EQ(atomic_load_relaxed(word), 5u);
        atomic_store_release(word, 6);
        EXPECT_EQ(atomic_load_acquire(word), 6u);
        EXPECT_EQ(atomic_exchange_acq_rel(word, 9), 6u);
        EXPECT_EQ(word, 9u);
        EXPECT_EQ(atomic_fetch_add_relaxed(word, 4294967295u), 9u); // wraps, as unsigned arithmetic
        EXPECT_EQ(word, 8u);
    }

    // @relation(CAT-COMPILER-003, scope=function)
    TEST(compiler, LoadsAndStoresActOnAPlainFloat) {
        using namespace catenae::detail;

        struct report_words {
            float         ppm;
            std::uint32_t count;
        };

        static_assert(std::is_trivially_default_constructible<report_words>::value, "plain storage");
        report_words words{};
        atomic_store_relaxed(words.ppm, -123.25f);
        EXPECT_EQ(atomic_load_relaxed(words.ppm), -123.25f);
        atomic_store_release(words.ppm, 1.0e-30f);
        EXPECT_EQ(atomic_load_acquire(words.ppm), 1.0e-30f);
        // Every bit pattern goes through, a NaN's payload and a negative zero's sign included.
        for (const std::uint32_t bits : {0x7FC00001u, 0x80000000u, 0x00000001u, 0xFF800000u}) {
            float value;
            std::memcpy(&value, &bits, sizeof value);
            atomic_store_relaxed(words.ppm, value);
            const float   back = atomic_load_relaxed(words.ppm);
            std::uint32_t seen = 0;
            std::memcpy(&seen, &back, sizeof seen);
            EXPECT_EQ(seen, bits);
        }
        EXPECT_EQ(words.count, 0u);
    }

#if defined(CATENAE_TEST_THREADS)
    // Release and acquire order the payload before the word, across two threads, under the thread
    // sanitizer's leg as well as natively.
    // @relation(CAT-COMPILER-002, scope=function)
    TEST(compiler, ReleaseAndAcquirePublishAcrossThreads) {
        shared_words            words{};
        constexpr std::uint32_t rounds = 2000;
        std::thread             producer([&words] {
            for (std::uint32_t round = 1; round <= rounds; ++round) {
                while (catenae::detail::atomic_load_acquire(words.acked) != round - 1) {
                }
                for (std::uint32_t& v : words.payload) {
                    v = round;
                }
                catenae::detail::atomic_store_release(words.published, round);
            }
        });
        std::uint32_t           wrong = 0;
        for (std::uint32_t round = 1; round <= rounds; ++round) {
            while (catenae::detail::atomic_load_acquire(words.published) != round) {
            }
            for (const std::uint32_t v : words.payload) {
                wrong += v == round ? 0u : 1u;
            }
            catenae::detail::atomic_store_release(words.acked, round);
        }
        producer.join();
        EXPECT_EQ(wrong, 0u);
    }
#endif

    /// x times a half, read through memory so the product is computed at run time.
    float halved(float x) {
        volatile float v = x;
        return v * 0.5f;
    }

    // @relation(CAT-COMPILER-004, scope=function)
    TEST(compiler, TheFlushToZeroBitIsReadAndGovernsSubnormals) {
        const std::uint64_t before = catenae::detail::floating_point_control();
        EXPECT_TRUE(catenae::flush_to_zero_as_stated<float>());       // the battery set the build's at start-up
        EXPECT_EQ(catenae::detail::floating_point_control(), before); // reading writes nothing
        const float tiny = std::numeric_limits<float>::min();
        {
            const catenae_test::flush_to_zero_scope on(true);
            EXPECT_EQ(catenae::detail::subnormals_flushed<float>(), catenae::detail::k_subnormal_control<float>);
            if constexpr (catenae::detail::k_subnormal_control<float>) {
                EXPECT_FALSE(halved(tiny) > 0.0f); // a subnormal result, flushed
            }
        }
        {
            const catenae_test::flush_to_zero_scope off(false);
            EXPECT_FALSE(catenae::detail::subnormals_flushed<float>());
            EXPECT_TRUE(halved(tiny) > 0.0f); // gradual underflow
        }
        // The scopes restored the setting (the arithmetic may have raised a sticky status flag).
        const std::uint64_t bits = catenae::detail::k_flush_to_zero_bits;
        EXPECT_EQ(catenae::detail::floating_point_control() & bits, before & bits);
    }

    // On a thread with the build's setting, on one with the other, and for a type no bit governs.
    // @relation(CAT-COMPILER-005, scope=function)
    TEST(compiler, WhetherTheFlushToZeroSettingIsTheBuildsIsRead) {
        const catenae_test::flush_to_zero_scope same(CATENAE_FLUSH_TO_ZERO != 0);
        const std::uint64_t                     before = catenae::detail::floating_point_control();
        EXPECT_TRUE(catenae::flush_to_zero_as_stated<float>());
        EXPECT_TRUE(catenae::flush_to_zero_as_stated<double>());
        EXPECT_TRUE(catenae::flush_to_zero_as_stated<catenae::q31>());
        EXPECT_EQ(catenae::detail::floating_point_control(), before);
        const catenae_test::flush_to_zero_scope other(CATENAE_FLUSH_TO_ZERO == 0);
        EXPECT_EQ(catenae::flush_to_zero_as_stated<float>(), !catenae::detail::k_subnormal_control<float>);
        EXPECT_EQ(catenae::flush_to_zero_as_stated<double>(), !catenae::detail::k_subnormal_control<double>);
        EXPECT_TRUE(catenae::flush_to_zero_as_stated<catenae::q31>());
    }

#if defined(CATENAE_FP_CONTROL_X86_64)
    // MXCSR has two bits, and one of them alone is neither of the build's two statements: with
    // FTZ set and DAZ clear, and with DAZ set and FTZ clear, the answer is no, whichever the build
    // states. The register is written here, as a host writes it, and put back before anything is
    // judged.
    // @relation(CAT-COMPILER-005, scope=function)
    TEST(compiler, OneOfMxcsrsTwoBitsAloneIsNotTheBuildsSetting) {
        constexpr unsigned int ftz    = 0x8000u;
        constexpr unsigned int daz    = 0x0040u;
        const unsigned int     before = _mm_getcsr();
        const unsigned int     clear  = before & ~(ftz | daz);
        _mm_setcsr(clear | ftz);
        const bool ftz_alone_float  = catenae::flush_to_zero_as_stated<float>();
        const bool ftz_alone_double = catenae::flush_to_zero_as_stated<double>();
        const bool ftz_alone_fixed  = catenae::flush_to_zero_as_stated<catenae::q31>();
        _mm_setcsr(clear | daz);
        const bool daz_alone_float  = catenae::flush_to_zero_as_stated<float>();
        const bool daz_alone_double = catenae::flush_to_zero_as_stated<double>();
        const bool daz_alone_fixed  = catenae::flush_to_zero_as_stated<catenae::q31>();
        _mm_setcsr(before);
        EXPECT_FALSE(ftz_alone_float);
        EXPECT_FALSE(ftz_alone_double);
        EXPECT_TRUE(ftz_alone_fixed); // no bit governs it
        EXPECT_FALSE(daz_alone_float);
        EXPECT_FALSE(daz_alone_double);
        EXPECT_TRUE(daz_alone_fixed);
        EXPECT_EQ(_mm_getcsr(), before);
    }
#endif

} // namespace
