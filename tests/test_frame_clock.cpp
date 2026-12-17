/// @file test_frame_clock.cpp
/// @brief frame_clock's contract (include/catenae/frame_clock.h).
//
// Copyright 2026 Timothy Place

#include <cstdint>
#include <type_traits>

#if defined(CATENAE_TEST_THREADS)
#include <atomic>
#include <memory>
#include <thread>
#endif

#include <gtest/gtest.h>

#include "catenae/compiler.h"
#include "catenae/frame_clock.h"
#include "catenae/queue.h"
#include "catenae_test/audio_path.h"

namespace {

    using catenae::frame_clock;
    using catenae::frame_clock_spec;
    using catenae::frame_clock_state;

    static_assert(sizeof(frame_clock_state) == 24u && std::is_trivially_default_constructible<frame_clock_state>::value
                      && std::is_standard_layout<frame_clock_state>::value,
                  "its state is 24 bytes of plain storage");
    static_assert(std::is_trivially_copyable<frame_clock>::value, "a clock is a configuration");

    // A clock is a constant expression where its spec is one.
    constexpr frame_clock k_clock = frame_clock::from_spec({3125u, 6u, 64u}).value();
    static_assert(k_clock.design().whole_frames_per_tick == 0u && k_clock.design().fraction_numerator == 6u
                      && k_clock.latency_frames() == 64u,
                  "25 MHz at 48 kHz: no whole frame a tick, 6 / 3125 of one");

    CATENAE_CONSTINIT frame_clock_state s_clock{};

    /// The tick frame `f` of a buffer begun at `start` begins at, 3125 ticks in 6 frames.
    std::uint32_t frame_start(std::uint32_t start, std::uint32_t f) {
        return start + (f * 3125u + 5u) / 6u;
    }

    // @relation(CAT-FRAME-CLOCK-002, CAT-FRAME-CLOCK-003, CAT-FRAME-CLOCK-005, scope=function)
    TEST(frame_clock, EachTickOfABufferStampsItsOwnFrame) {
        const frame_clock clock = k_clock;
        EXPECT_EQ(clock.stamp(s_clock, 12345u), 0u); // before any buffer
        EXPECT_EQ(clock.begin(s_clock, 1000000u), 0u);
        clock.end(s_clock, 64u);
        const std::uint32_t start = 1000000u + 33334u; // the second buffer, 33,333.3 ticks after
        EXPECT_EQ(clock.begin(s_clock, start), 64u);
        for (std::uint32_t f = 0; f < 64u; ++f) {
            EXPECT_EQ(clock.stamp(s_clock, frame_start(start, f)), 64u + f) << f;
            EXPECT_EQ(clock.stamp(s_clock, frame_start(start, f + 1u) - 1u), 64u + f) << f;
        }
        clock.end(s_clock, 64u);
        EXPECT_EQ(clock.begin(s_clock, frame_start(start, 64u)), 128u); // end counted the frames
    }

    // @relation(CAT-FRAME-CLOCK-006, scope=function)
    TEST(frame_clock, AReadingBeforeTheLatestBufferStampsTheBufferBefore) {
        const frame_clock clock = k_clock;
        frame_clock_state st{};
        clock.begin(st, 1000000u);
        clock.end(st, 64u);
        clock.begin(st, 1033334u);
        // 1 tick behind is frame 63; 520 ticks (0.998 frames) still 63; 521 (1.0003 frames) 62.
        EXPECT_EQ(clock.stamp(st, 1033333u), 63u);
        EXPECT_EQ(clock.stamp(st, 1033334u - 520u), 63u);
        EXPECT_EQ(clock.stamp(st, 1033334u - 521u), 62u);
    }

    // @relation(CAT-FRAME-CLOCK-007, scope=function)
    TEST(frame_clock, TheCounterWraps) {
        const frame_clock clock = k_clock;
        frame_clock_state st{};
        clock.begin(st, 0xFFFFFF00u);
        EXPECT_EQ(clock.stamp(st, 0x00000100u), (0x200u * 6u) / 3125u);
        clock.end(st, 64u);
        clock.begin(st, 0xFFFFFF00u + 33334u); // the second buffer begins past the wrap
        EXPECT_EQ(clock.stamp(st, 0xFFFFFF00u + 33334u + 5209u), 64u + 10u);
    }

    // @relation(CAT-FRAME-CLOCK-003, scope=function)
    TEST(frame_clock, ItsCountSkipsZero) {
        const frame_clock clock = k_clock;
        frame_clock_state st{};
        st.published  = 0xFFFFFFFEu;
        st.next_frame = 0x12345600u;
        clock.begin(st, 0u);
        EXPECT_EQ(st.published, 0xFFFFFFFFu);
        clock.end(st, 64u);
        clock.begin(st, 33334u);
        EXPECT_EQ(st.published, 2u); // not 0, no buffer; not 1, the slot just written
        EXPECT_EQ(clock.stamp(st, 33334u + 5209u), 0x12345600u + 64u + 10u);
        EXPECT_EQ(clock.stamp(st, 33333u), 0x12345600u + 63u);
        clock.end(st, 64u);
        clock.begin(st, 66667u);
        EXPECT_EQ(st.published, 3u);
        EXPECT_EQ(clock.stamp(st, 66667u), 0x12345600u + 128u);
    }

    // A call that begins late moves every stamp of its buffer early relative to the frames: a
    // reading stamped under the buffer before can be a later frame than one stamped after it.
    // @relation(CAT-FRAME-CLOCK-008, scope=function)
    TEST(frame_clock, ALateBufferStartMovesItsStampsEarly) {
        const frame_clock clock = k_clock;
        frame_clock_state st{};
        clock.begin(st, 0u);
        clock.end(st, 64u);
        const std::uint32_t before = clock.stamp(st, 36334u); // past where the second buffer was due
        EXPECT_EQ(before, 69u);
        clock.begin(st, 33334u + 3125u); // it begins 6 frames late
        const std::uint32_t after = clock.stamp(st, 36460u);
        EXPECT_EQ(after, 64u);
        EXPECT_LT(after, before);
    }

    // @relation(CAT-FRAME-CLOCK-001, scope=function)
    TEST(frame_clock, FromSpecRefusesAZeroAndNothingElse) {
        EXPECT_EQ(frame_clock::from_spec({3125u, 0u, 64u}).error(), catenae::status::invalid_argument);
        EXPECT_EQ(frame_clock::from_spec({0u, 6u, 64u}).error(), catenae::status::invalid_argument);
        EXPECT_EQ(frame_clock::from_spec({3125u, 6u, 0u}).error(), catenae::status::invalid_argument);
        EXPECT_EQ(catenae::frame_clock_design::from_spec({0u, 0u, 0u}).error(), catenae::status::invalid_argument);
        const auto spec =
            frame_clock_spec{}.with_ticks_numerator(125u).with_ticks_denominator(6u).with_latency_frames(64u);
        ASSERT_TRUE(frame_clock::from_spec(spec).has_value());
        EXPECT_EQ(frame_clock::from_spec(spec)->design().ticks_numerator, 125u);
        EXPECT_TRUE(frame_clock::from_spec({0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu}).has_value());
        EXPECT_TRUE(frame_clock::from_spec({1u, 0xFFFFFFFFu, 1u}).has_value());
    }

    /// floor(ticks d / n) and ceil(ticks d / n) modulo 2^32, in 64 bits.
    std::uint32_t floor_frames(std::uint64_t ticks, std::uint64_t n, std::uint64_t d) {
        return static_cast<std::uint32_t>(ticks * d / n);
    }

    std::uint32_t ceil_frames(std::uint64_t ticks, std::uint64_t n, std::uint64_t d) {
        return static_cast<std::uint32_t>((ticks * d + n - 1u) / n);
    }

    struct ratio {
        std::uint32_t n;
        std::uint32_t d;
    };

    // Counters faster than the frames, slower, and of a tick a frame: each stamp ahead of a buffer's
    // start and behind it, over 2^31 ticks either way, against floor and ceiling in 64 bits.
    // @relation(CAT-FRAME-CLOCK-005, CAT-FRAME-CLOCK-006, scope=function)
    TEST(frame_clock, AnyRatioExactEitherWay) {
        const ratio ratios[] = {{3125u, 6u},       {250000u, 441u},           {125u, 6u}, {1000u, 48000u},
                                {32768u, 48000u},  {32768u, 44100u},          {6u, 6u},   {1u, 1u},
                                {3u, 4294967291u}, {4294967291u, 4294967279u}};
        for (const ratio rc : ratios) {
            const frame_clock clock = frame_clock::from_spec({rc.n, rc.d, 64u}).value();
            frame_clock_state st{};
            clock.begin(st, 1000u);
            std::uint32_t wrong = 0;
            for (std::uint64_t since = 0; since < 0x80000000u; since += 7919u) {
                wrong += clock.stamp(st, static_cast<std::uint32_t>(1000u + since)) == floor_frames(since, rc.n, rc.d)
                             ? 0u
                             : 1u;
                if (since != 0u) {
                    const std::uint32_t behind = 0u - ceil_frames(since, rc.n, rc.d);
                    wrong += clock.stamp(st, static_cast<std::uint32_t>(1000u - since)) == behind ? 0u : 1u;
                }
            }
            EXPECT_EQ(wrong, 0u) << rc.n << " / " << rc.d;
        }
    }

    // Where the multiply alone is wrong (for 25 MHz at 44.1 kHz past 197 frames), the correction
    // makes the conversion exact: at each frame's last tick and first, over the counter's 2^32
    // ticks, every frame for the first 2^16 and every 997th after them.
    // @relation(CAT-FRAME-CLOCK-005, scope=function)
    TEST(frame_clock, ExactAtEveryFramesEdgeOver2To32Ticks) {
        const ratio ratios[] = {{3125u, 6u}, {250000u, 441u}, {3125u, 1u}, {560000u, 147u}, {10000u, 1u}, {125u, 6u}};
        for (const ratio rc : ratios) {
            const frame_clock clock    = frame_clock::from_spec({rc.n, rc.d, 64u}).value();
            std::uint32_t     wrong    = 0;
            std::uint32_t     multiply = 0; // edges the multiply alone converts wrong
            for (std::uint64_t k = 1; k < (1ull << 32); k += k < 65536u ? 1u : 997u) {
                const std::uint64_t last = (k * rc.n + rc.d - 1u) / rc.d - 1u; // ceil(k n / d) - 1
                if (last + 1u >= (1ull << 32)) {
                    break;
                }
                const auto tick = static_cast<std::uint32_t>(last);
                wrong += clock.frames_since(tick) == k - 1u ? 0u : 1u;
                wrong += clock.frames_since(tick + 1u) == static_cast<std::uint32_t>(k) ? 0u : 1u;
                multiply +=
                    ((last * clock.design().frames_per_tick_q32) >> 32u) + last * clock.design().whole_frames_per_tick
                            == k - 1u
                        ? 0u
                        : 1u;
            }
            EXPECT_EQ(wrong, 0u) << rc.n << " / " << rc.d;
            if (rc.n == 250000u) {
                EXPECT_GT(multiply, 0u) << "the case the correction is for";
            }
        }
    }

    // frames_until is the ceiling: a reading that many ticks behind lies in the frame it counts.
    // @relation(CAT-FRAME-CLOCK-006, scope=function)
    TEST(frame_clock, FramesUntilIsTheCeiling) {
        const frame_clock clock = k_clock;
        EXPECT_EQ(clock.frames_until(0u), 0u);
        EXPECT_EQ(clock.frames_until(1u), 1u);
        EXPECT_EQ(clock.frames_until(520u), 1u);
        EXPECT_EQ(clock.frames_until(521u), 2u);
        EXPECT_EQ(clock.frames_until(3125u), 6u);
        EXPECT_EQ(clock.frames_until(3126u), 7u);
        const frame_clock ms = frame_clock::from_spec({1u, 48u, 64u}).value(); // a millisecond counter
        EXPECT_EQ(ms.frames_until(2u), 96u);
        EXPECT_EQ(ms.frames_since(2u), 96u);
    }

#if defined(CATENAE_TEST_THREADS)
#if defined(__SANITIZE_THREAD__)
    constexpr std::uint32_t k_torn_stamps = 2000000u; // the sanitizer is some fifty times slower
#elif defined(__has_feature)
#if __has_feature(thread_sanitizer)
    constexpr std::uint32_t k_torn_stamps = 2000000u;
#else
    constexpr std::uint32_t k_torn_stamps = 20000000u;
#endif
#else
    constexpr std::uint32_t k_torn_stamps = 20000000u;
#endif

    // The torn read. The audio side begins and ends buffers of 64 frames in a tight loop, each 128
    // ticks of a counter at two ticks a frame after the last; another thread reads the counter and
    // stamps it in a tight loop, and counts the stamps that are not its reading's frame, its reading
    // / 2 - 64 modulo 2^31. The window is a buffer published while a producer makes its three reads,
    // which the tight loop reaches: with a second read that accepted a count moved by one, it counts
    // wrong stamps.
    // @relation(CAT-FRAME-CLOCK-004, scope=function)
    TEST(frame_clock, ATornReadIsReadAgain) {
        auto st                 = std::make_unique<frame_clock_state>();
        *st                     = frame_clock_state{};
        const frame_clock clock = frame_clock::from_spec({2u, 1u, 64u}).value();
        std::uint32_t     ticks = 128u;
        clock.begin(*st, 128u);
        clock.end(*st, 64u);
        std::atomic<bool> go{false};
        std::atomic<bool> stop{false};
        std::uint32_t     wrong = 0;
        std::thread       producer([&] {
            while (!go.load()) {
            }
            for (std::uint32_t i = 0; i < k_torn_stamps; ++i) {
                const std::uint32_t now = catenae::detail::atomic_load_relaxed(ticks);
                const std::uint32_t got = catenae_test::on_audio_path([&]() noexcept { return clock.stamp(*st, now); });
                wrong += ((got - ((now >> 1u) - 64u)) & 0x7FFFFFFFu) != 0u ? 1u : 0u;
            }
            stop.store(true);
        });
        go.store(true);
        std::uint32_t buffers = 0;
        while (!stop.load(std::memory_order_relaxed)) {
            const std::uint32_t now = catenae::detail::atomic_load_relaxed(ticks) + 128u;
            catenae::detail::atomic_store_relaxed(ticks, now);
            catenae_test::on_audio_path([&]() noexcept {
                clock.begin(*st, now);
                clock.end(*st, 64u);
            });
            ++buffers;
        }
        producer.join();
        EXPECT_EQ(wrong, 0u);
        EXPECT_GT(buffers, 1000u);
    }

    /// An item of the queue and clock test: the producer's count of items kept before it, and its stamp.
    struct counted {
        std::uint32_t kept;
        std::uint32_t stamp;
    };

    using counted_queue = catenae::queue<counted, 64>;

    /// The shared words of the queue and clock test.
    struct shared {
        counted_queue::state       q;
        frame_clock_state          clock;
        std::uint32_t              ticks;   // a counter both read
        std::atomic<std::uint32_t> buffers; // the consumer's buffers, which pace the producer
        std::atomic<std::uint32_t> seen;    // the last of them the producer waited for, which paces the consumer
    };

    /// The producer: `items` stamped and pushed, waiting for a new buffer every `pace`.
    void produce(shared& s, const frame_clock& clock, std::uint32_t items, std::uint32_t pace, std::uint32_t& kept,
                 std::uint32_t& paced, std::uint32_t& wrong) {
        const counted_queue q{};
        std::uint32_t       seen = s.buffers.load();
        for (std::uint32_t i = 0; i < items; ++i) {
            if (i % pace == 0u) {
                std::uint32_t now = s.buffers.load();
                while (now == seen) {
                    std::this_thread::yield();
                    now = s.buffers.load();
                }
                ++paced;
                seen = now;
                s.seen.store(seen);
            }
            // A reading the audio side may have passed: up to 127 ticks ahead of the counter, or behind.
            const std::uint32_t now   = catenae::detail::atomic_load_relaxed(s.ticks) + (i % 128u);
            const std::uint32_t stamp = clock.stamp(s.clock, now);
            wrong += ((stamp - ((now >> 1u) - 64u)) & 0x7FFFFFFFu) != 0u ? 1u : 0u;
            if (q.push(s.q, counted{kept, stamp})) {
                ++kept;
            }
        }
    }

    // A million items, each stamped by the clock, from one thread into a queue of 64 while another
    // drains it and publishes buffers. Every stamp is its reading's frame whichever buffer it is
    // reckoned from, and every item taken is the next kept. The consumer waits when it is four
    // million buffers (2^29 ticks) past the last the producer waited for, so a reading stays within
    // the 2^31 ticks of the latest buffer that a stamp asks.
    // @relation(CAT-FRAME-CLOCK-004, CAT-FRAME-CLOCK-006, scope=function)
    TEST(frame_clock, AQueueAndItsClockBetweenTwoThreads) {
        constexpr std::uint32_t items = 1000000u;
        constexpr std::uint32_t pace  = 1000u;
        auto                    s     = std::make_unique<shared>();
        s->q                          = counted_queue::state{};
        s->clock                      = frame_clock_state{};
        s->ticks                      = 128u;
        const frame_clock   clock     = frame_clock::from_spec({2u, 1u, 64u}).value();
        const counted_queue q{};
        clock.begin(s->clock, 128u);
        clock.end(s->clock, 64u);
        std::uint32_t kept  = 0;
        std::uint32_t paced = 0;
        std::uint32_t wrong = 0;
        std::thread   producer([&] { produce(*s, clock, items, pace, kept, paced, wrong); });
        std::uint32_t taken   = 0;
        std::uint32_t order   = 0;
        std::uint32_t buffers = 0;
        while (q.dropped(s->q) + taken != items) {
            while (buffers - s->seen.load() > 4000000u) {
                std::this_thread::yield(); // the producer far behind: let it run
            }
            const std::uint32_t now = catenae::detail::atomic_load_relaxed(s->ticks) + 128u;
            catenae::detail::atomic_store_relaxed(s->ticks, now);
            clock.begin(s->clock, now);
            clock.end(s->clock, 64u);
            ++buffers;
            s->buffers.store(buffers);
            for (const counted* c = q.front(s->q); c != nullptr; c = q.front(s->q)) {
                order += c->kept == taken ? 0u : 1u;
                ++taken;
                q.pop(s->q);
            }
        }
        producer.join();
        EXPECT_EQ(paced, items / pace);
        EXPECT_GT(kept, counted_queue::capacity);
        EXPECT_EQ(wrong, 0u);
        EXPECT_EQ(order, 0u);
        EXPECT_EQ(kept, taken);
        EXPECT_EQ(kept + q.dropped(s->q), items);
    }
#endif

} // namespace
