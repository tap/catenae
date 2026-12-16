/// @file test_queue.cpp
/// @brief queue's contract (include/catenae/queue.h).
//
// Copyright 2026 Timothy Place

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#if defined(CATENAE_TEST_THREADS)
#include <atomic>
#include <memory>
#include <thread>
#endif

#include <gtest/gtest.h>

#include "catenae/compiler.h"
#include "catenae/queue.h"
#include "catenae_test/audio_path.h"

namespace {

    using small_t = catenae::queue<std::uint32_t, 4>;

    // A static queue's state is plain storage, zero, in .bss: no start-up code and no reset.
    CATENAE_CONSTINIT small_t::state s_events{};

    static_assert(std::is_trivially_copyable<small_t>::value && std::is_empty<small_t>::value,
                  "a queue is an empty configuration");
    static_assert(std::is_trivially_default_constructible<small_t::state>::value
                      && std::is_standard_layout<small_t::state>::value,
                  "its state is a plain aggregate");
    static_assert(small_t::capacity == 4 && std::is_same<small_t::value_type, std::uint32_t>::value,
                  "it names its capacity and its item");

    /// Takes the front, which must be there, and pops it.
    std::uint32_t take(const small_t& q, small_t::state& st) {
        const std::uint32_t* front = q.front(st);
        EXPECT_NE(front, nullptr);
        const std::uint32_t item = front != nullptr ? *front : 0u;
        q.pop(st);
        return item;
    }

    // @relation(CAT-QUEUE-001, scope=function)
    TEST(queue, EveryItemInOrder) {
        const small_t q{};
        EXPECT_EQ(q.front(s_events), nullptr); // all zero is empty
        EXPECT_TRUE(q.push(s_events, 10u));
        EXPECT_TRUE(q.push(s_events, 11u));
        EXPECT_EQ(take(q, s_events), 10u);
        EXPECT_TRUE(q.push(s_events, 12u));
        EXPECT_EQ(take(q, s_events), 11u);
        EXPECT_EQ(take(q, s_events), 12u);
        EXPECT_EQ(q.front(s_events), nullptr);
        EXPECT_EQ(q.dropped(s_events), 0u);
    }

    // The front stays the same item, in the same slot, while the producer pushes behind it.
    // @relation(CAT-QUEUE-001, scope=function)
    TEST(queue, TheFrontStaysUntilPop) {
        const small_t  q{};
        small_t::state st{};
        EXPECT_TRUE(q.push(st, 1u));
        const std::uint32_t* first = q.front(st);
        ASSERT_NE(first, nullptr);
        EXPECT_TRUE(q.push(st, 2u));
        EXPECT_TRUE(q.push(st, 3u));
        EXPECT_TRUE(q.push(st, 4u));
        EXPECT_EQ(q.front(st), first);
        EXPECT_EQ(*first, 1u);
        q.pop(st);
        const std::uint32_t* second = q.front(st);
        ASSERT_NE(second, nullptr);
        EXPECT_EQ(second != nullptr ? *second : 0u, 2u);
    }

    // @relation(CAT-QUEUE-002, scope=function)
    TEST(queue, AFullQueueDropsTheArrivingItemAndCountsIt) {
        const small_t  q{};
        small_t::state st{};
        for (std::uint32_t i = 0; i < 4; ++i) {
            EXPECT_TRUE(q.push(st, i));
        }
        const std::array<std::uint32_t, 4> held = st.ring;
        EXPECT_FALSE(q.push(st, 99u)); // full: dropped, no slot written
        EXPECT_FALSE(q.push(st, 98u));
        EXPECT_EQ(st.ring, held);
        EXPECT_EQ(q.dropped(st), 2u);
        EXPECT_EQ(take(q, st), 0u);
        EXPECT_TRUE(q.push(st, 4u)); // room again
        for (std::uint32_t i = 1; i <= 4; ++i) {
            EXPECT_EQ(take(q, st), i);
        }
        EXPECT_EQ(q.front(st), nullptr);
        EXPECT_EQ(q.dropped(st), 2u); // nothing clears it
    }

    // The counts through 2^32: the items held are their difference and a slot a count's low bits.
    // @relation(CAT-QUEUE-004, scope=function)
    TEST(queue, TheCountsWrap) {
        const small_t  q{};
        small_t::state st{};
        st.head    = 0xFFFFFFFDu; // as if 2^32 - 3 items had passed through
        st.tail    = 0xFFFFFFFDu;
        st.dropped = 0xFFFFFFFFu;
        EXPECT_EQ(q.front(st), nullptr);
        for (std::uint32_t i = 0; i < 4; ++i) {
            EXPECT_TRUE(q.push(st, 20u + i)); // the head passes 2^32 here
        }
        EXPECT_EQ(st.head, 1u);
        EXPECT_FALSE(q.push(st, 0u)); // full across the wrap
        EXPECT_EQ(q.dropped(st), 0u); // its count wraps too
        for (std::uint32_t i = 0; i < 4; ++i) {
            EXPECT_EQ(take(q, st), 20u + i);
        }
        EXPECT_EQ(st.tail, 1u);
        EXPECT_EQ(q.front(st), nullptr);
    }

    // Every arrangement of pushes and takes against a count of what is held, many times round
    // the ring and through its counts' wrap.
    // @relation(CAT-QUEUE-001, CAT-QUEUE-002, CAT-QUEUE-004, scope=function)
    TEST(queue, AModelOfCountsAgrees) {
        const catenae::queue<std::uint32_t, 8>  q{};
        catenae::queue<std::uint32_t, 8>::state st{};
        st.head                = 0xFFFFF000u;
        st.tail                = 0xFFFFF000u;
        std::uint32_t next_in  = 0; // the next item pushed
        std::uint32_t next_out = 0; // the next item kept, as the consumer should see it
        std::uint32_t kept     = 0;
        std::uint32_t dropped  = 0;
        std::uint32_t lcg      = 12345u;
        for (std::uint32_t round = 0; round < 3000; ++round) {
            lcg                       = lcg * 1664525u + 1013904223u;
            const std::uint32_t push  = (lcg >> 24) % 11u;
            const std::uint32_t takes = (lcg >> 16) % 11u;
            for (std::uint32_t i = 0; i < push; ++i) {
                const bool full = kept - next_out == 8u;
                // An item carries the count of those kept before it, so a drop is seen as a gap.
                ASSERT_EQ(q.push(st, kept), !full);
                kept += full ? 0u : 1u;
                dropped += full ? 1u : 0u;
                ++next_in;
            }
            for (std::uint32_t i = 0; i < takes; ++i) {
                const std::uint32_t* front = q.front(st);
                if (next_out == kept) {
                    ASSERT_EQ(front, nullptr);
                    break;
                }
                ASSERT_NE(front, nullptr);
                ASSERT_EQ(*front, next_out);
                q.pop(st);
                ++next_out;
            }
        }
        EXPECT_EQ(q.dropped(st), dropped);
        EXPECT_EQ(kept + dropped, next_in);
        EXPECT_GT(dropped, 0u);
        EXPECT_LT(st.head, 0xFFFFF000u); // it passed through 2^32
    }

    /// An item that refers to storage it does not own and does not say so: `holds_view` is false
    /// for it, so a queue of it compiles.
    struct pointing {
        const float* level;
    };

    static_assert(!catenae::holds_view<pointing>::value, "it does not say it holds a view");

    // What arrives is the pointer, not what it points to: a write to the storage after the push is
    // what the consumer reads, and between two threads that is a race the compiler cannot see.
    // @relation(CAT-QUEUE-006, scope=function)
    TEST(queue, AReferenceArrivesNotWhatItRefersTo) {
        float                              storage = 0.25f;
        const catenae::queue<pointing, 2>  q{};
        catenae::queue<pointing, 2>::state st{};
        EXPECT_TRUE(q.push(st, pointing{&storage}));
        storage               = 0.5f; // after the push, before the take
        const pointing* front = q.front(st);
        ASSERT_NE(front, nullptr);
        EXPECT_EQ(front != nullptr ? *front->level : 0.0f, 0.5f);
    }

#if defined(CATENAE_TEST_THREADS)
    /// 64 bytes, every word the count of items the producer kept before it: a torn item has two
    /// different words, and an item lost or repeated is not the consumer's next.
    struct numbered {
        std::array<std::uint32_t, 16> words;
    };

    using threads_t = catenae::queue<numbered, 64>;

    /// The consumer's account of what it took: how many, how many torn, how many out of order.
    struct taken_account {
        std::uint32_t taken;
        std::uint32_t torn;
        std::uint32_t order;
    };

    /// Takes every item the queue holds, as the audio thread would, into `account`.
    void drain(const threads_t& q, threads_t::state& st, taken_account& account) {
        catenae_test::on_audio_path([&]() noexcept {
            for (const numbered* n = q.front(st); n != nullptr; n = q.front(st)) {
                for (const std::uint32_t w : n->words) {
                    account.torn += w == n->words[0] ? 0u : 1u;
                }
                account.order += n->words[0] == account.taken ? 0u : 1u;
                ++account.taken;
                q.pop(st);
            }
        });
    }

    /// The producer: `items` pushed, waiting for a new buffer every `pace`. Returns those kept.
    std::uint32_t produce(const threads_t& q, threads_t::state& st, const std::atomic<std::uint32_t>& buffers,
                          std::uint32_t items, std::uint32_t pace, std::uint32_t& waited) {
        std::uint32_t kept = 0;
        std::uint32_t seen = buffers.load();
        for (std::uint32_t i = 0; i < items; ++i) {
            if (i % pace == 0u) {
                std::uint32_t now = buffers.load();
                while (now == seen) {
                    std::this_thread::yield();
                    now = buffers.load();
                }
                ++waited;
                seen = now;
            }
            numbered n{};
            n.words.fill(kept);
            if (catenae_test::on_audio_path([&]() noexcept { return q.push(st, n); })) {
                ++kept;
            }
        }
        return kept;
    }

    // A million items from one thread into a queue of 64 while another takes them and publishes
    // buffers. The producer waits for a new buffer every thousand items, so the two threads overlap
    // over a thousand buffers whatever the machine's load, and the test fails unless they did and
    // more than 64 items were kept. Every item taken is whole and the next kept, and those kept and
    // those dropped add to a million, under the thread sanitizer's leg as well as natively.
    // @relation(CAT-QUEUE-003, CAT-QUEUE-001, CAT-QUEUE-002, scope=function)
    TEST(queue, TwoThreadsEveryItemWholeAndInOrder) {
        constexpr std::uint32_t items = 1000000;
        constexpr std::uint32_t pace  = 1000; // items pushed between two of the consumer's buffers
        const threads_t         q{};
        auto                    st = std::make_unique<threads_t::state>();
        *st                        = threads_t::state{};
        std::atomic<std::uint32_t> buffers{0};
        std::atomic<bool>          done{false};
        std::uint32_t              kept   = 0;
        std::uint32_t              waited = 0; // new buffers the producer found when it waited
        std::thread                producer([&] {
            kept = produce(q, *st, buffers, items, pace, waited);
            done.store(true);
        });
        taken_account              account{};
        while (!done.load()) {
            drain(q, *st, account);
            buffers.fetch_add(1u);
        }
        producer.join();
        drain(q, *st, account); // what the producer kept after the last look
        EXPECT_EQ(waited, items / pace);
        EXPECT_GT(kept, threads_t::capacity);
        EXPECT_EQ(account.taken, kept);
        EXPECT_EQ(kept + q.dropped(*st), items);
        EXPECT_EQ(account.torn, 0u);
        EXPECT_EQ(account.order, 0u);
    }
#endif

} // namespace
