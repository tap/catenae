/// @file test_queue.cpp
/// @brief queue's contract (include/catenae/queue.h).
//
// Copyright 2026 Timothy Place

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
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

    using wide_t = catenae::queue<std::uint32_t, 65536>;

    // A queue of 2^16 items, 256 KB of plain storage in .bss: more than a test's stack holds on the
    // bare-metal legs.
    CATENAE_CONSTINIT wide_t::state s_wide{};

    /// Item n of the wide queue's test: a word that names n and is not n, so an item out of its
    /// place is seen.
    constexpr std::uint32_t wide_item(std::uint32_t n) noexcept {
        return n * 2654435761u + 0x9E3779B9u;
    }

    // A queue whose capacity is 2^16, filled, and two more pushed. The items held are the difference
    // of the two counts as 32-bit words: a full test made on the counts' low 16 bits takes this
    // queue's full for empty, and writes the next push over the oldest item, or its empty for full,
    // and keeps nothing. The counts start 2^15 below 2^32, so the fill passes the low 16 bits' wrap
    // and the counts' own. Each expected word is the test's: item n is `wide_item(n)`, and its slot
    // the low 16 bits of the count the test started from plus n.
    // @relation(CAT-QUEUE-002, CAT-QUEUE-004, scope=function)
    TEST(queue, AQueueOf65536ItemsFillsAndDropsTheNext) {
        constexpr std::uint32_t capacity = 65536;
        constexpr std::uint32_t start    = 0xFFFF8000u;
        const wide_t            q{};
        s_wide.head    = start; // the ring is written whole below, so only the counts are set
        s_wide.tail    = start;
        s_wide.dropped = 0u;
        EXPECT_EQ(q.front(s_wide), nullptr);
        std::uint32_t kept = 0;
        for (std::uint32_t n = 0; n < capacity; ++n) {
            kept += q.push(s_wide, wide_item(n)) ? 1u : 0u;
        }
        EXPECT_EQ(kept, capacity); // every one found room
        EXPECT_EQ(q.dropped(s_wide), 0u);
        EXPECT_EQ(s_wide.head, 0x00008000u);                   // 2^16 past the start, through 2^32
        EXPECT_FALSE(q.push(s_wide, wide_item(capacity)));     // full: dropped and counted
        EXPECT_FALSE(q.push(s_wide, wide_item(capacity + 1))); // and again
        EXPECT_EQ(q.dropped(s_wide), 2u);
        EXPECT_EQ(s_wide.head, 0x00008000u);
        std::uint32_t moved = 0; // slots that do not hold the item pushed into them: a drop writes none
        for (std::uint32_t n = 0; n < capacity; ++n) {
            moved += s_wide.ring[(start + n) & 0xFFFFu] == wide_item(n) ? 0u : 1u;
        }
        EXPECT_EQ(moved, 0u);
        std::uint32_t taken = 0;
        std::uint32_t order = 0; // items taken that are not the next pushed
        for (const std::uint32_t* front = q.front(s_wide); front != nullptr && taken < 2u * capacity;
             front                      = q.front(s_wide)) {
            order += *front == wide_item(taken) ? 0u : 1u;
            ++taken;
            q.pop(s_wide);
        }
        EXPECT_EQ(taken, capacity); // the 2^16 kept, and neither of the two dropped
        EXPECT_EQ(order, 0u);
        EXPECT_EQ(s_wide.tail, 0x00008000u);
        EXPECT_TRUE(q.push(s_wide, 7u)); // room again
        const std::uint32_t* last = q.front(s_wide);
        ASSERT_NE(last, nullptr);
        EXPECT_EQ(last != nullptr ? *last : 0u, 7u);
        EXPECT_EQ(q.dropped(s_wide), 2u); // nothing clears it
    }

    // A `pop` follows a `front` that gave an item, once for that item, and nothing checks it at
    // either check level. Where the queue holds nothing, the count of items taken passes the count
    // kept: the next item pushed is kept, by its return and the producer's count, and `front` never
    // gives it. Where the queue holds an item the consumer has not read, that item is gone unread.
    // @relation(CAT-QUEUE-007, scope=function)
    TEST(queue, APopThatNoFrontGaveAnItemFor) {
        const small_t  q{};
        small_t::state st{};
        ASSERT_EQ(q.front(st), nullptr);
        q.pop(st); // no front gave an item
        EXPECT_EQ(st.tail - st.head, 1u);
        EXPECT_TRUE(q.push(st, 7u)); // kept
        EXPECT_EQ(st.head, 1u);
        EXPECT_EQ(q.dropped(st), 0u);
        EXPECT_EQ(q.front(st), nullptr); // and never seen
        EXPECT_TRUE(q.push(st, 8u));
        EXPECT_EQ(take(q, st), 8u); // the items after it are taken as they were pushed
        EXPECT_EQ(q.front(st), nullptr);

        small_t::state held{};
        EXPECT_TRUE(q.push(held, 1u));
        EXPECT_TRUE(q.push(held, 2u));
        EXPECT_TRUE(q.push(held, 3u));
        EXPECT_EQ(take(q, held), 1u);
        q.pop(held); // a second pop for one front: 2 is gone unread
        EXPECT_EQ(take(q, held), 3u);
        EXPECT_EQ(q.front(held), nullptr);
        EXPECT_EQ(q.dropped(held), 0u);
    }

    /// A piece of a message of several items: which message, and whether it starts it, continues
    /// it or ends it.
    constexpr std::uint32_t piece(std::uint32_t message, std::uint32_t part) noexcept {
        return message * 16u + part;
    }

    constexpr std::uint32_t k_start    = 1;
    constexpr std::uint32_t k_continue = 2;
    constexpr std::uint32_t k_end      = 3;

    // A full queue drops the end of message 1 and the start of message 2, and the consumer takes a
    // start, three continues and an end with nothing between them: well formed, and neither message.
    // The count of drops moved when the drops happened, before either end of that sequence was
    // handled, so it reads the same at its start and at its end. Read at each item while that item
    // is the front, and the first reading compared with 0, it was seen to move at the item before
    // the sequence's start, which is within the queue's capacity of it.
    // @relation(CAT-QUEUE-008, scope=function)
    TEST(queue, AFullQueueCanSpliceTwoMessages) {
        const small_t  q{};
        small_t::state st{};
        // What the handler sees: each item taken, and the count of drops read as it is handled.
        std::array<std::uint32_t, 6> taken{};
        std::array<std::uint32_t, 6> drops{};
        std::size_t                  n      = 0;
        const auto                   handle = [&] {
            const std::uint32_t* front = q.front(st);
            ASSERT_NE(front, nullptr);
            ASSERT_LT(n, taken.size());
            taken[n]   = front != nullptr ? *front : 0u;
            drops[n++] = q.dropped(st);
            q.pop(st);
        };
        EXPECT_EQ(q.dropped(st), 0u);                  // a queue at rest: nothing dropped
        EXPECT_TRUE(q.push(st, piece(0, k_end)));      // the message before ends
        EXPECT_TRUE(q.push(st, piece(1, k_start)));    // message 1: its start,
        EXPECT_TRUE(q.push(st, piece(1, k_continue))); // a continue,
        EXPECT_TRUE(q.push(st, piece(1, k_continue))); // another, and the queue is full
        EXPECT_FALSE(q.push(st, piece(1, k_end)));     // its end is dropped,
        EXPECT_FALSE(q.push(st, piece(2, k_start)));   // and message 2's start
        handle();                                      // the consumer takes one: room for one
        EXPECT_TRUE(q.push(st, piece(2, k_continue))); // message 2 continues
        handle();
        EXPECT_TRUE(q.push(st, piece(2, k_end))); // and ends
        handle();
        handle();
        handle();
        handle();
        EXPECT_EQ(q.front(st), nullptr);
        ASSERT_EQ(n, 6u);

        // The parts taken after the end of the message before: a start, three continues and an end,
        // as one message's are, the first three of message 1 and the last two of message 2.
        const std::array<std::uint32_t, 6> expected{piece(0, k_end),      piece(1, k_start),    piece(1, k_continue),
                                                    piece(1, k_continue), piece(2, k_continue), piece(2, k_end)};
        EXPECT_EQ(taken, expected);
        EXPECT_EQ(taken[1] % 16u, k_start);
        EXPECT_EQ(taken[5] % 16u, k_end);
        EXPECT_NE(taken[1] / 16u, taken[5] / 16u); // its start and its end are of two messages

        EXPECT_EQ(drops[1], drops[5]); // read at its start and at its end, the count is the same
        // Where the consumer saw the count differ from its reading at the item before, or at its
        // first item from 0, and where the sequence in doubt starts: that item or one of the
        // capacity less one taken after it.
        std::size_t moved_at  = taken.size();
        std::size_t starts_at = taken.size();
        for (std::size_t i = taken.size(); i-- > 0;) {
            moved_at  = drops[i] != (i == 0 ? 0u : drops[i - 1]) ? i : moved_at;
            starts_at = taken[i] % 16u == k_start ? i : starts_at;
        }
        EXPECT_EQ(moved_at, 0u);
        EXPECT_EQ(drops[moved_at], 2u);
        EXPECT_GE(starts_at, moved_at);
        EXPECT_LT(starts_at - moved_at, small_t::capacity);
    }

    /// What a consumer that gathers messages keeps: the count of drops it last read, the items
    /// within which a start is in doubt, and the sequence it is gathering.
    struct gatherer {
        std::uint32_t window;      ///< the items a move of the count puts in doubt, that item the first
        std::uint32_t handled;     ///< items handled so far
        std::uint32_t last_drops;  ///< the count of drops as it last read it: 0 before its first item
        std::uint32_t doubt_until; ///< a start among the items before this one is in doubt
        bool          gathering;   ///< a start was taken and no end yet
        bool          doubted;     ///< the sequence being gathered is in doubt
        bool          genuine;     ///< its pieces so far are one message's, in order
        std::uint32_t message;     ///< the message its start was of
        std::uint32_t next;        ///< the piece that message has next
        std::uint32_t start_drops; ///< the count of drops read at its start
        std::uint32_t whole;       ///< well-formed sequences that were a message the producer sent
        std::uint32_t trusted;     ///< of those, the ones not in doubt
        std::uint32_t spliced;     ///< well-formed sequences that were no message
        std::uint32_t missed;      ///< of those, the ones not in doubt: the rule's failures
        std::uint32_t same_count;  ///< of those, the ones whose start and end read one count of drops
    };

    /// An item of a message of several: the message's number above its low byte, the piece's index
    /// in bits 4 to 7 and the message's count of pieces in bits 0 to 3.
    constexpr std::uint32_t part(std::uint32_t message, std::uint32_t index, std::uint32_t pieces) noexcept {
        return (message << 8u) | (index << 4u) | pieces;
    }

    /// One item handled by the rule of CAT-QUEUE-008, with the count of drops read for it: where
    /// the count differs from the reading at the item before, or at the first item from the
    /// gatherer's own start, what is being gathered is in doubt, and so is a sequence that starts
    /// at this item or among the window's items after it.
    void gather(gatherer& g, std::uint32_t item, std::uint32_t drops) {
        if (drops != g.last_drops) {
            g.last_drops  = drops;
            g.doubt_until = g.handled + g.window; // this item and those of the window after it
            g.doubted     = true;                 // and what is being gathered
        }
        const std::uint32_t message = item >> 8u;
        const std::uint32_t index   = (item >> 4u) & 15u;
        const std::uint32_t pieces  = item & 15u;
        if (index == 0u) { // a start: what was being gathered had no end, and is seen to be broken
            g.gathering   = true;
            g.doubted     = g.handled < g.doubt_until;
            g.genuine     = true;
            g.message     = message;
            g.next        = 1u;
            g.start_drops = drops;
        }
        else if (g.gathering) {
            g.genuine = g.genuine && message == g.message && index == g.next;
            g.next    = index + 1u;
            if (index + 1u == pieces) { // an end: the sequence is well formed
                g.whole += g.genuine ? 1u : 0u;
                g.trusted += g.genuine && !g.doubted ? 1u : 0u;
                g.spliced += g.genuine ? 0u : 1u;
                g.missed += !g.genuine && !g.doubted ? 1u : 0u;
                g.same_count += !g.genuine && drops == g.start_drops ? 1u : 0u;
                g.gathering = false;
            }
        }
        ++g.handled;
    }

    /// The rule at three windows: one item short of the capacity, the capacity, and one item more.
    struct windows {
        gatherer shorter;
        gatherer rule;
        gatherer wider;
    };

    /// The three, each taking `base` for the count of drops before its first item: 0 is the count
    /// of a queue at rest.
    windows windows_from(std::uint32_t base) noexcept {
        windows w{};
        w.shorter.window     = small_t::capacity - 1u;
        w.rule.window        = small_t::capacity;
        w.wider.window       = small_t::capacity + 1u;
        w.shorter.last_drops = base;
        w.rule.last_drops    = base;
        w.wider.last_drops   = base;
        return w;
    }

    void gather(windows& w, std::uint32_t item, std::uint32_t drops) {
        gather(w.shorter, item, drops);
        gather(w.rule, item, drops);
        gather(w.wider, item, drops);
    }

    /// The front, which must be there, handled with the count of drops read while it is the front,
    /// and then popped: the order of CAT-QUEUE-008's rule, and the order a handler of `play` has.
    void handle_at_the_front(const small_t& q, small_t::state& st, windows& w) {
        const std::uint32_t* front = q.front(st);
        ASSERT_NE(front, nullptr);
        gather(w, front != nullptr ? *front : 0u, q.dropped(st));
        q.pop(st);
    }

    /// The front, which must be there, popped and then handled with the count read after its pop.
    void handle_after_the_pop(const small_t& q, small_t::state& st, windows& w) {
        const std::uint32_t item = take(q, st);
        gather(w, item, q.dropped(st));
    }

    /// When a consumer reads the count of drops for an item.
    enum class reading { at_the_front, after_the_pop };

    /// What a run of arrangements gave: the pushes that found no room, and the rule at each window.
    struct arranged {
        std::uint32_t dropped;
        windows       seen;
    };

    /// The producer of the arrangements: the message it is pushing, the piece it pushes next and
    /// that message's count of pieces, two to five.
    struct pusher {
        std::uint32_t message;
        std::uint32_t index;
        std::uint32_t pieces;
    };

    /// Pushes the producer's next piece, kept or not, and returns how many found no room, 0 or 1.
    /// `lcg` chooses the next message's count of pieces.
    std::uint32_t push_next(const small_t& q, small_t::state& st, pusher& p, std::uint32_t lcg) {
        const bool kept = q.push(st, part(p.message, p.index, p.pieces));
        if (++p.index == p.pieces) {
            ++p.message;
            p.index  = 0;
            p.pieces = 2u + (lcg >> 12u) % 4u;
        }
        return kept ? 0u : 1u;
    }

    /// The consumer of the arrangements: which of its three steps is next, and the front it read.
    struct taker {
        std::uint32_t step; ///< 0 the front, then the count of drops and the pop in its order
        std::uint32_t item;
    };

    /// One step of the consumer: the front, or, once it has one, the count of drops and the pop
    /// in the order `order` names, the item handed to `w` with the count read for it.
    void take_step(const small_t& q, small_t::state& st, taker& c, reading order, windows& w) {
        if (c.step == 0u) {
            const std::uint32_t* front = q.front(st);
            c.item                     = front != nullptr ? *front : 0u;
            c.step                     = front != nullptr ? 1u : 0u;
            return;
        }
        if ((c.step == 1u) == (order == reading::at_the_front)) {
            gather(w, c.item, q.dropped(st));
        }
        else {
            q.pop(st);
        }
        c.step = c.step == 1u ? 2u : 0u;
    }

    /// Many arrangements of one producer and one consumer over a queue of 4. The producer pushes
    /// messages of two to five pieces, a piece the queue has no room for lost. The consumer takes
    /// each item in three steps that fall anywhere among the pushes: the front, then the count of
    /// drops and the pop in the order `order` names. The two sides are fast and slow by turns, so
    /// the queue fills and empties.
    arranged arrange(reading order, std::uint32_t rounds) {
        const small_t  q{};
        small_t::state st{};
        arranged       a{0u, windows_from(0u)};
        pusher         producer{0u, 0u, 3u};
        taker          consumer{0u, 0u};
        std::uint32_t  lcg = 2463534242u;
        for (std::uint32_t round = 0; round < rounds; ++round) {
            lcg = lcg * 1664525u + 1013904223u;
            // The producer's share of the steps, by turns of 64 rounds: 7/8, 1/2, 1/8, 1/2.
            const std::uint32_t turn  = (round / 64u) % 4u;
            const std::uint32_t share = turn == 0u ? 224u : turn == 2u ? 32u : 128u;
            if ((lcg >> 24u) < share) {
                a.dropped += push_next(q, st, producer, lcg);
            }
            else {
                take_step(q, st, consumer, order, a.seen);
            }
        }
        EXPECT_EQ(q.dropped(st), a.dropped);
        return a;
    }

    // The bound of CAT-QUEUE-008 over many arrangements, the count of drops read at each item while
    // it is the front, before its pop, and the first reading compared with 0. Every sequence the
    // consumer gathers that is well formed and is no message the producer sent was in doubt by the
    // rule: the count was seen to differ while it was gathered, or at an item no more than the
    // capacity less one before its start. The run has such sequences, and messages the rule trusts,
    // or it shows nothing. Two weaker rules run beside it and each trusts a sequence that is no
    // message: a window one item shorter, and the count read at a sequence's start and again at its
    // end, which can be the same.
    // @relation(CAT-QUEUE-008, scope=function)
    TEST(queue, ASplicedMessageIsWithinTheCapacityOfTheMoveSeen) {
        const arranged  a       = arrange(reading::at_the_front, 400000u);
        const gatherer& rule    = a.seen.rule;
        const gatherer& shorter = a.seen.shorter;
        EXPECT_GT(a.dropped, 1000u);
        EXPECT_GT(rule.spliced, 100u);  // the run made what the rule is for,
        EXPECT_GT(rule.trusted, 100u);  // and messages the rule lets through
        EXPECT_EQ(rule.missed, 0u);     // no spliced sequence was trusted
        EXPECT_GT(shorter.missed, 0u);  // a window one item shorter trusts one
        EXPECT_GT(rule.same_count, 0u); // and so does the count read at its start and at its end
        EXPECT_EQ(shorter.spliced, rule.spliced);
        std::printf(
            "[ measured ] a queue of 4, %u pieces dropped: %u spliced sequences, %u trusted by the rule, %u by a "
            "window one item shorter, %u by one count at their start and end; %u whole, %u trusted\n",
            static_cast<unsigned>(a.dropped), static_cast<unsigned>(rule.spliced), static_cast<unsigned>(rule.missed),
            static_cast<unsigned>(shorter.missed), static_cast<unsigned>(rule.same_count),
            static_cast<unsigned>(rule.whole), static_cast<unsigned>(rule.trusted));
    }

    // The same arrangements with the count read after each item's pop. The producer can then fill
    // the queue behind one more item before the reading is made, so the rule's window, that item
    // and the capacity less one after it, trusts a sequence that is no message; a window one item
    // wider trusts none.
    // @relation(CAT-QUEUE-008, scope=function)
    TEST(queue, ACountReadAfterThePopDoubtsOneItemMoreOverManyArrangements) {
        const arranged a = arrange(reading::after_the_pop, 400000u);
        EXPECT_GT(a.dropped, 1000u);
        EXPECT_GT(a.seen.wider.spliced, 100u);
        EXPECT_GT(a.seen.wider.trusted, 100u);
        EXPECT_GT(a.seen.rule.missed, 0u);  // the rule's window is one item short of it
        EXPECT_EQ(a.seen.wider.missed, 0u); // and one item more is enough
        std::printf(
            "[ measured ] a queue of 4, the count read after the pop, %u pieces dropped: %u spliced sequences, %u "
            "trusted by a window of the capacity, %u by one item more; %u whole, %u trusted\n",
            static_cast<unsigned>(a.dropped), static_cast<unsigned>(a.seen.wider.spliced),
            static_cast<unsigned>(a.seen.rule.missed), static_cast<unsigned>(a.seen.wider.missed),
            static_cast<unsigned>(a.seen.wider.whole), static_cast<unsigned>(a.seen.wider.trusted));
    }

    /// The producer's pushes of the splice below, into a queue the consumer has taken message 0's
    /// start from: message 0's end, message 1 whole and message 2's start, which fill it, and then
    /// message 2's end and message 3's start, which find no room. `passed` is added to the count
    /// of drops before those two, as if that many more had been dropped there.
    void push_a_splice(const small_t& q, small_t::state& st, std::uint32_t passed) {
        EXPECT_TRUE(q.push(st, part(0, 1, 2))); // message 0 ends
        EXPECT_TRUE(q.push(st, part(1, 0, 2))); // message 1, whole
        EXPECT_TRUE(q.push(st, part(1, 1, 2)));
        EXPECT_TRUE(q.push(st, part(2, 0, 2))); // message 2 starts, and the queue is full
        st.dropped += passed;
        EXPECT_FALSE(q.push(st, part(2, 1, 2))); // its end is dropped,
        EXPECT_FALSE(q.push(st, part(3, 0, 2))); // and message 3's start
    }

    /// The rule's three windows over one splice in a queue of 4, the count read at each item while
    /// it is the front. Items 0 to 5 are message 0's two, message 1's two, message 2's start and
    /// message 3's end; the count is seen to differ at item 1, the first taken after the drops.
    windows a_splice_read_at_the_front(std::uint32_t passed) {
        const small_t  q{};
        small_t::state st{};
        windows        w = windows_from(0u);
        EXPECT_TRUE(q.push(st, part(0, 0, 2)));
        handle_at_the_front(q, st, w); // item 0, read before the drops
        push_a_splice(q, st, passed);
        handle_at_the_front(q, st, w);          // item 1: room for one
        EXPECT_TRUE(q.push(st, part(3, 1, 2))); // message 3 ends
        for (std::uint32_t i = 2; i < 6; ++i) {
            handle_at_the_front(q, st, w);
        }
        EXPECT_EQ(q.front(st), nullptr);
        return w;
    }

    // The rule as CAT-QUEUE-008 words it, on one splice: the count is read at each item while it is
    // the front, before its pop. It differs at item 1, and the sequence that is no message starts
    // at item 4, the last of the capacity less one after it: the rule doubts it, and a window one
    // item shorter trusts it, so the bound is the least that holds. The two whole messages are in
    // doubt too, the first being gathered when the count differed and the second starting in the
    // window: the rule says where a splice can be, not which sequence it is.
    // @relation(CAT-QUEUE-008, scope=function)
    TEST(queue, ACountReadAtTheFrontDoubtsASpliceWithinTheCapacity) {
        const windows w = a_splice_read_at_the_front(0u);
        EXPECT_EQ(w.rule.handled, 6u);
        EXPECT_EQ(w.rule.spliced, 1u);
        EXPECT_EQ(w.rule.same_count, 1u); // its start and its end read one count
        EXPECT_EQ(w.rule.missed, 0u);
        EXPECT_EQ(w.wider.missed, 0u);
        EXPECT_EQ(w.shorter.missed, 1u);
        EXPECT_EQ(w.rule.whole, 2u);
        EXPECT_EQ(w.rule.trusted, 0u);
    }

    // The same pushes, the count read after each item's pop. The consumer pops item 0 and the
    // producer fills the queue behind it and drops two before the reading for item 0 is made: the
    // count differs at item 0, the sequence that is no message starts at item 4, one past the
    // rule's window, and the rule trusts it. A consumer that reads after the pop doubts one item
    // more, the capacity taken after the item at which it saw the count differ.
    // @relation(CAT-QUEUE-008, scope=function)
    TEST(queue, ACountReadAfterThePopDoubtsOneItemMore) {
        const small_t  q{};
        small_t::state st{};
        windows        w = windows_from(0u);
        EXPECT_TRUE(q.push(st, part(0, 0, 2)));
        const std::uint32_t first = take(q, st); // item 0 popped, its reading not yet made
        push_a_splice(q, st, 0u);
        gather(w, first, q.dropped(st));        // the reading for item 0, after the drops
        handle_after_the_pop(q, st, w);         // item 1: room for one
        EXPECT_TRUE(q.push(st, part(3, 1, 2))); // message 3 ends
        for (std::uint32_t i = 2; i < 6; ++i) {
            handle_after_the_pop(q, st, w);
        }
        EXPECT_EQ(q.front(st), nullptr);
        EXPECT_EQ(w.rule.handled, 6u);
        EXPECT_EQ(w.rule.spliced, 1u);
        EXPECT_EQ(w.rule.missed, 1u);  // the rule's window ends one item before its start
        EXPECT_EQ(w.wider.missed, 0u); // one item more holds it
    }

    // The first reading is compared with 0, the count of a queue at rest. A consumer that starts
    // after the producer, and takes the count it reads then as the one to compare with, sees no
    // difference at any item where the drops came before it started: it trusts the splice at every
    // window. Compared with 0, the count differs at its first item and the splice, which starts at
    // the last item of the window, is in doubt.
    // @relation(CAT-QUEUE-008, scope=function)
    TEST(queue, AFirstReadingComparedWithALateOneTrustsASplice) {
        const small_t  q{};
        small_t::state st{};
        EXPECT_TRUE(q.push(st, part(0, 0, 3))); // message 0, whole
        EXPECT_TRUE(q.push(st, part(0, 1, 3)));
        EXPECT_TRUE(q.push(st, part(0, 2, 3)));
        EXPECT_TRUE(q.push(st, part(1, 0, 2)));          // message 1 starts, and the queue is full
        EXPECT_FALSE(q.push(st, part(1, 1, 2)));         // its end is dropped,
        EXPECT_FALSE(q.push(st, part(2, 0, 2)));         // and message 2's start
        windows    late   = windows_from(q.dropped(st)); // the consumer starts here, and reads 2
        windows    rest   = windows_from(0u);
        const auto handle = [&] {
            const std::uint32_t* front = q.front(st);
            ASSERT_NE(front, nullptr);
            gather(late, front != nullptr ? *front : 0u, q.dropped(st));
            gather(rest, front != nullptr ? *front : 0u, q.dropped(st));
            q.pop(st);
        };
        handle();                               // item 0: room for one
        EXPECT_TRUE(q.push(st, part(2, 1, 2))); // message 2 ends
        for (std::uint32_t i = 1; i < 5; ++i) {
            handle();
        }
        EXPECT_EQ(q.front(st), nullptr);
        EXPECT_EQ(late.rule.spliced, 1u);
        EXPECT_EQ(late.rule.missed, 1u);  // no difference seen: trusted,
        EXPECT_EQ(late.wider.missed, 1u); // whatever the window
        EXPECT_EQ(rest.rule.missed, 0u);  // from 0 it differs at the first item
        EXPECT_EQ(rest.shorter.missed, 1u);
    }

    // The count of drops is modulo 2^32: where 2^32 items are dropped between two of the consumer's
    // readings, the second reads as the first and the rule sees nothing. The splice of the case
    // above, with 2^32 - 2 added to the count before its two drops as if that many more had been
    // dropped there: every window trusts it.
    // @relation(CAT-QUEUE-008, CAT-QUEUE-004, scope=function)
    TEST(queue, DropsOfTwoToThe32BetweenTwoReadingsReadAsNone) {
        const windows w = a_splice_read_at_the_front(0xFFFFFFFEu);
        EXPECT_EQ(w.rule.spliced, 1u);
        EXPECT_EQ(w.rule.missed, 1u);
        EXPECT_EQ(w.wider.missed, 1u);
        EXPECT_EQ(w.rule.whole, 2u);
        EXPECT_EQ(w.rule.trusted, 2u); // and nothing is in doubt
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

    /// Takes every item the queue holds, as the audio thread would, into `account`, and no more
    /// than one past `most`, the items pushed in all: a queue whose front never empties fails the
    /// account and does not turn the loop for ever.
    void drain(const threads_t& q, threads_t::state& st, taken_account& account, std::uint32_t most) {
        catenae_test::on_audio_path([&]() noexcept {
            for (const numbered* n = q.front(st); n != nullptr && account.taken <= most; n = q.front(st)) {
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
            drain(q, *st, account, items);
            buffers.fetch_add(1u);
        }
        producer.join();
        drain(q, *st, account, items); // what the producer kept after the last look
        EXPECT_EQ(waited, items / pace);
        EXPECT_GT(kept, threads_t::capacity);
        EXPECT_EQ(account.taken, kept);
        EXPECT_EQ(kept + q.dropped(*st), items);
        EXPECT_EQ(account.torn, 0u);
        EXPECT_EQ(account.order, 0u);
    }
#endif

} // namespace
