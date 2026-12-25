/// @file test_frame_clock.cpp
/// @brief frame_clock's contract (include/catenae/frame_clock.h).
//
// Copyright 2026 Timothy Place

#include <cstdint>
#include <initializer_list>
#include <type_traits>

#if defined(CATENAE_TEST_THREADS)
#include <atomic>
#include <chrono>
#include <cstdio>
#include <memory>
#include <thread>
#if defined(__linux__)
#include <sched.h>
#endif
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

    // A stall. A timer of 1 MHz at 48 kHz, 125 ticks in 6 frames, and buffers of 48 frames, 1000
    // ticks. After the first buffer the audio side makes no call for a second, 1,000,000 ticks and
    // 48,000 frames past the tick the next was due; a reading is taken half a second into the
    // stall and another 10 ms after the audio resumes. The frames expected are the ticks times 6
    // over 125, worked here. Uncounted, the reading in the stall, taken 24,000 frames before the
    // audio resumed, is stamped 24,000 frames after the resume's first frame, so it is due that
    // long and the latency after the resume, a second and the latency after it arrived, and the
    // reading after the resume is stamped 23,520 frames below it. With the stall's frames counted
    // by `end` before the next `begin`, the reading in the stall is the frame it fell in, 24,000
    // before the resume's first, its latency has passed, and the later reading is stamped after it.
    // The test asserts the stamps. When each is due is the stamp and the clock's latency, which the
    // helper `play` adds, and no line here reads it.
    // @relation(CAT-FRAME-CLOCK-008, scope=function)
    TEST(frame_clock, AStallMovesItsStampsAheadUnlessItsFramesAreCounted) {
        const frame_clock       clock  = frame_clock::from_spec({125u, 6u, 48u}).value();
        constexpr std::uint32_t due    = 1000u;    // the tick the second buffer was due
        constexpr std::uint32_t stall  = 1000000u; // ticks the audio side made no call past it
        constexpr std::uint32_t into   = 500000u;  // ticks into the stall the first reading is taken
        constexpr std::uint32_t after  = 10000u;   // ticks after the resume the second is taken
        constexpr std::uint32_t missed = 48000u;   // 1,000,000 * 6 / 125: the stall in frames
        constexpr std::uint32_t taken  = 24000u;   // 500,000 * 6 / 125
        static_assert(static_cast<std::uint64_t>(stall) * 6u == static_cast<std::uint64_t>(missed) * 125u
                          && static_cast<std::uint64_t>(into) * 6u == static_cast<std::uint64_t>(taken) * 125u
                          && static_cast<std::uint64_t>(after) * 6u == 480u * 125u,
                      "the frames of the test's ticks");
        for (const bool counted : {false, true}) {
            frame_clock_state st{};
            EXPECT_EQ(clock.begin(st, 0u), 0u);
            clock.end(st, 48u);
            const std::uint32_t in_stall = clock.stamp(st, due + into);
            EXPECT_EQ(in_stall, 48u + taken);
            if (counted) {
                clock.end(st, missed);
            }
            const std::uint32_t resumed = clock.begin(st, due + stall);
            const std::uint32_t later   = clock.stamp(st, due + stall + after);
            if (counted) {
                EXPECT_EQ(resumed, 48u + missed);
                EXPECT_EQ(resumed - in_stall, taken);      // the frame it fell in
                EXPECT_EQ(later - in_stall, taken + 480u); // and the later reading is after it
            }
            else {
                EXPECT_EQ(resumed, 48u);
                EXPECT_EQ(in_stall - resumed, taken);      // as far ahead as it was into the stall
                EXPECT_EQ(in_stall - later, taken - 480u); // the later reading 23,520 frames below
            }
        }
    }

    // A latency of 2^31 frames or more is refused where the spec is a constant too.
    static_assert(frame_clock::from_spec({3125u, 6u, 0x7FFFFFFFu}).has_value()
                      && !frame_clock::from_spec({3125u, 6u, 0x80000000u}).has_value(),
                  "the largest latency is 2^31 - 1 frames");

    // @relation(CAT-FRAME-CLOCK-001, scope=function)
    TEST(frame_clock, FromSpecRefusesAZeroAndALatencyOf2To31FramesOrMore) {
        // Each refusal holds no value before its status is read: `error()` of a result that holds
        // one stops the image at a check, where a spec taken by mistake should fail this test.
        const frame_clock_spec zeros[] = {{3125u, 0u, 64u}, {0u, 6u, 64u}, {3125u, 6u, 0u}, {0u, 0u, 0u}};
        for (const frame_clock_spec& zero : zeros) {
            const auto clock  = frame_clock::from_spec(zero);
            const auto design = catenae::frame_clock_design::from_spec(zero);
            ASSERT_FALSE(clock.has_value()) << zero.ticks_numerator << " / " << zero.ticks_denominator;
            ASSERT_FALSE(design.has_value()) << zero.ticks_numerator << " / " << zero.ticks_denominator;
            EXPECT_EQ(clock.error(), catenae::status::invalid_argument) << zero.ticks_numerator;
            EXPECT_EQ(design.error(), catenae::status::invalid_argument) << zero.ticks_numerator;
        }
        const auto spec =
            frame_clock_spec{}.with_ticks_numerator(125u).with_ticks_denominator(6u).with_latency_frames(64u);
        ASSERT_TRUE(frame_clock::from_spec(spec).has_value());
        EXPECT_EQ(frame_clock::from_spec(spec)->design().ticks_numerator, 125u);
        EXPECT_TRUE(frame_clock::from_spec({1u, 0xFFFFFFFFu, 1u}).has_value());
        // The latency: 2^31 - 1 frames is the largest taken, with any ratio; 2^31 and 2^32 - 1 are
        // refused, by the clock's from_spec and by the design's.
        const auto largest = frame_clock::from_spec({0xFFFFFFFFu, 0xFFFFFFFFu, 0x7FFFFFFFu});
        ASSERT_TRUE(largest.has_value());
        EXPECT_EQ(largest->latency_frames(), 0x7FFFFFFFu);
        EXPECT_TRUE(catenae::frame_clock_design::from_spec({3125u, 6u, 0x7FFFFFFFu}).has_value());
        const std::uint32_t refused[] = {0x80000000u, 0x80000001u, 0xFFFFFFFFu};
        for (const std::uint32_t latency : refused) {
            const auto clock  = frame_clock::from_spec({3125u, 6u, latency});
            const auto design = catenae::frame_clock_design::from_spec({3125u, 6u, latency});
            ASSERT_FALSE(clock.has_value()) << latency;
            ASSERT_FALSE(design.has_value()) << latency;
            EXPECT_EQ(clock.error(), catenae::status::invalid_argument) << latency;
            EXPECT_EQ(design.error(), catenae::status::invalid_argument) << latency;
        }
    }

    /// A ratio and its design, each number worked by hand from d = q n + r and 2^32 r / n.
    struct designed {
        std::uint32_t n;
        std::uint32_t d;
        std::uint32_t q;
        std::uint32_t r;
        std::uint32_t multiplier;
    };

    // The design's numbers against a table, and its multiplier against the ceiling's two
    // inequalities in 64 bits: m is the least integer with m n >= 2^32 r. Where n divides 2^32 r
    // (a tick of half a frame, a counter of 32.768 kHz, whole frames a tick) the ceiling is the
    // quotient itself and floor plus one is one too many, which moves the published number and,
    // the correction taking it back, no stamp.
    // @relation(CAT-FRAME-CLOCK-001, scope=function)
    TEST(frame_clock, ItsMultiplierIsTheCeiling) {
        const designed rows[]  = {{3125u, 6u, 0u, 6u, 8246338u},
                                  {250000u, 441u, 0u, 441u, 7576323u},
                                  {125u, 6u, 0u, 6u, 206158431u},
                                  {2u, 1u, 0u, 1u, 2147483648u},
                                  {32768u, 48000u, 1u, 15232u, 1996488704u},
                                  {32768u, 44100u, 1u, 11332u, 1485307904u},
                                  {1000u, 48000u, 48u, 0u, 0u},
                                  {1u, 1u, 1u, 0u, 0u},
                                  {3u, 4294967291u, 1431655763u, 2u, 2863311531u},
                                  {4294967291u, 4294967279u, 0u, 4294967279u, 4294967284u}};
        std::uint32_t  divides = 0;
        for (const designed& row : rows) {
            const auto design = catenae::frame_clock_design::from_spec({row.n, row.d, 64u}).value();
            EXPECT_EQ(design.whole_frames_per_tick, row.q) << row.n << " / " << row.d;
            EXPECT_EQ(design.fraction_numerator, row.r) << row.n << " / " << row.d;
            EXPECT_EQ(design.frames_per_tick_q32, row.multiplier) << row.n << " / " << row.d;
            const std::uint64_t scaled = static_cast<std::uint64_t>(design.fraction_numerator) << 32u; // 2^32 r
            const std::uint64_t m      = design.frames_per_tick_q32;
            EXPECT_GE(m * row.n, scaled) << row.n << " / " << row.d;
            if (m != 0u) {
                EXPECT_LT((m - 1u) * row.n, scaled) << row.n << " / " << row.d;
            }
            if (scaled % row.n == 0u) {
                EXPECT_EQ(m * row.n, scaled) << row.n << " / " << row.d;
                ++divides;
            }
        }
        EXPECT_EQ(divides, 5u) << "the rows where floor plus one is not the ceiling";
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

    // The reading exactly 2^31 ticks from a buffer's start, which the sweep above steps over. One
    // tick short of 2^31 after the start is ahead, floor(since d / n) frames after the first; 2^31
    // exactly is read as 2^31 ticks behind, ceil(2^31 d / n) frames before it; and one tick more
    // is 2^31 - 1 behind. Each ratio is one at which ahead and behind differ at 2^31, which a tick
    // of a frame or of 48 frames is not, so a clock that took 2^31 as ahead fails here. The floor
    // and the ceiling are the 64-bit quotients above, at 2^31 and at the counter's last tick.
    // @relation(CAT-FRAME-CLOCK-005, CAT-FRAME-CLOCK-006, scope=function)
    TEST(frame_clock, AReadingExactly2To31TicksFromTheStartIsBehind) {
        const ratio             ratios[] = {{3125u, 6u},      {250000u, 441u},  {125u, 6u},        {2u, 1u},
                                            {32768u, 48000u}, {32768u, 44100u}, {3u, 4294967291u}, {4294967291u, 4294967279u}};
        constexpr std::uint32_t half     = 0x80000000u;
        // Arrays of the one type and no braced lists: `std::uint32_t` is `unsigned long` where the
        // library is newlib, and a list of it with an `unsigned` literal has no one type to deduce.
        const std::uint32_t starts[]   = {1000u, 0x7FFFFFFFu, 0xFFFFFF00u};
        const std::uint32_t readings[] = {half - 1u, half, half + 1u, 0xFFFFFFFFu};
        for (const ratio rc : ratios) {
            const frame_clock   clock  = frame_clock::from_spec({rc.n, rc.d, 64u}).value();
            const std::uint32_t ahead  = floor_frames(half, rc.n, rc.d);
            const std::uint32_t behind = 0u - ceil_frames(half, rc.n, rc.d);
            ASSERT_NE(ahead, behind) << rc.n << " / " << rc.d << ": the ratio tells the two apart";
            for (const std::uint32_t start : starts) {
                frame_clock_state st{};
                st.next_frame             = 0x12345600u;
                const std::uint32_t first = clock.begin(st, start);
                EXPECT_EQ(clock.stamp(st, start + (half - 1u)), first + floor_frames(half - 1u, rc.n, rc.d))
                    << rc.n << " / " << rc.d;
                EXPECT_EQ(clock.stamp(st, start + half), first + behind) << rc.n << " / " << rc.d;
                EXPECT_EQ(clock.stamp(st, start + (half + 1u)), first - ceil_frames(half - 1u, rc.n, rc.d))
                    << rc.n << " / " << rc.d;
            }
            for (const std::uint32_t ticks : readings) {
                EXPECT_EQ(clock.frames_since(ticks), floor_frames(ticks, rc.n, rc.d)) << rc.n << " / " << rc.d;
                EXPECT_EQ(clock.frames_until(ticks), ceil_frames(ticks, rc.n, rc.d)) << rc.n << " / " << rc.d;
            }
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
    // The torn read's stamps: a hundred million natively. The thread sanitizer runs the two
    // threads some fifty times slower and Hexagon's emulator translates them, so each takes fewer.
#if defined(__SANITIZE_THREAD__)
    constexpr std::uint32_t k_torn_stamps = 2000000u;
#elif defined(__has_feature)
#if __has_feature(thread_sanitizer)
    constexpr std::uint32_t k_torn_stamps = 2000000u;
#elif defined(__hexagon__)
    constexpr std::uint32_t k_torn_stamps = 20000000u;
#else
    constexpr std::uint32_t k_torn_stamps = 100000000u;
#endif
#else
    constexpr std::uint32_t k_torn_stamps = 100000000u;
#endif
    // The stamps the test goes on for beside the audio side, a tenth of that count, and the seconds
    // it goes on for them; the stamps beside it asks for, a hundredth, and the seconds a run that
    // has fewer after the first limit goes on for those. The second limit is for a host that gives
    // the two threads little time together, and is under the 600 s CTest gives a test of this image.
    constexpr std::uint32_t k_torn_beside  = k_torn_stamps / 10u;
    constexpr int           k_torn_seconds = 30;
    constexpr std::uint32_t k_torn_least   = k_torn_stamps / 100u;
    constexpr int           k_torn_longest = 300;

#if defined(__linux__) && defined(__GLIBC__)
#define CATENAE_TEST_PLACES_THREADS 1

    /// The processors the calling thread may run on, into `allowed`: their count, 0 if the host
    /// does not say.
    unsigned allowed_processors(cpu_set_t& allowed) {
        CPU_ZERO(&allowed);
        return sched_getaffinity(0, sizeof(allowed), &allowed) == 0 ? static_cast<unsigned>(CPU_COUNT(&allowed)) : 0u;
    }

    /// Keeps the calling thread to the `nth` of the processors in `allowed`, if the host lets it.
    void keep_to_processor(const cpu_set_t& allowed, unsigned nth) {
        unsigned seen = 0;
        for (unsigned cpu = 0; cpu < CPU_SETSIZE; ++cpu) {
            if (CPU_ISSET(cpu, &allowed)) {
                if (seen == nth) {
                    cpu_set_t one;
                    CPU_ZERO(&one);
                    CPU_SET(cpu, &one);
                    static_cast<void>(sched_setaffinity(0, sizeof(one), &one));
                    return;
                }
                ++seen;
            }
        }
    }
#endif

    // What the two threaded tests show of CAT-FRAME-CLOCK-004, and what they do not. They show the
    // reading again: a stamp made while the audio side publishes is its reading's frame, where a
    // clock that used a slot after its count had moved gives a frame of one buffer with a reading
    // of another. They do not show the six memory orders, the three release stores and the three
    // acquire loads. On x86-64, where it was tried, both tests pass with each made relaxed,
    // natively and under the thread sanitizer: every word the two sides share is read and written
    // by an atomic operation, so the sanitizer has no plain access to report, and on x86-64 an
    // ordered load or store is the instruction a relaxed one is, which GCC 13 emits in the same
    // order either way, so no run of its code can differ. On arm64 the ordered forms are other
    // instructions (`ldar` or `ldapr`, and `stlr`), and the battery has not been run there with
    // them relaxed. The orders are held by the argument in the requirement's rationale and in
    // src/frame_clock.cpp.

    /// What the torn read's producer counts: its stamps, those that are not their reading's frame,
    /// those the count of buffers moved under and, of those, the ones it moved under by fewer than
    /// 64, which were made while the audio side ran.
    struct torn_counts {
        std::uint64_t stamps;
        std::uint64_t wrong;
        std::uint64_t under;
        std::uint64_t beside;
    };

    /// 2^20 stamps of the counter `ticks`, counted into `made`. `before` is the count of buffers
    /// loaded after the stamp before.
    void stamp_on(const frame_clock& clock, frame_clock_state& st, std::uint32_t& ticks, std::uint32_t& before,
                  torn_counts& made) {
        for (std::uint32_t i = 0; i < (1u << 20u); ++i) {
            const std::uint32_t now   = catenae::detail::atomic_load_relaxed(ticks);
            const std::uint32_t got   = catenae_test::on_audio_path([&]() noexcept { return clock.stamp(st, now); });
            const std::uint32_t after = catenae::detail::atomic_load_relaxed(st.published);
            const std::uint32_t moved = after - before;
            before                    = after;
            made.wrong += ((got - ((now >> 1u) - 64u)) & 0x7FFFFFFFu) != 0u ? 1u : 0u;
            made.under += moved != 0u ? 1u : 0u;
            made.beside += moved - 1u < 63u ? 1u : 0u;
        }
        made.stamps += 1u << 20u;
    }

    /// Whether the producer stamps on, `run` after it began: until it has made its count of stamps;
    /// then, on two processors or more, until a tenth of that count were beside the audio side or
    /// the first limit has passed; and then, where fewer than a hundredth were, until they are a
    /// hundredth or the second limit has passed.
    bool stamps_on(const torn_counts& made, unsigned cores, std::chrono::steady_clock::duration run) {
        if (made.stamps < k_torn_stamps) {
            return true;
        }
        if (cores < 2u) {
            return false;
        }
        if (made.beside < k_torn_least) {
            return run < std::chrono::seconds(k_torn_longest);
        }
        return made.beside < k_torn_beside && run < std::chrono::seconds(k_torn_seconds);
    }

    // The torn read. The audio side begins and ends buffers of 64 frames in a tight loop, each 128
    // ticks of a counter at two ticks a frame after the last; another thread reads the counter and
    // stamps it in a tight loop, and counts the stamps that are not its reading's frame, its reading
    // / 2 - 64 modulo 2^31. The window is a buffer published while a producer makes its three reads,
    // and only a run that reaches it could fail. So the producer loads the count of buffers after
    // each stamp: where it moved since the load after the stamp before, a buffer was published
    // under that stamp, and where it moved by fewer than 64 the audio side was running beside the
    // stamp, on another processor, which is the window. With two processors or more the test
    // stamps on until a tenth of its count of stamps were made so, for at most half a minute, and
    // asks that a hundredth were. A host with more threads to run than processors gives the two
    // little time together, and half a minute can end below the hundredth with a correct clock, so
    // such a run stamps on until it has the hundredth, for at most five minutes, and fails only
    // past them: the floor is what lets a run that passes mean something, and it is not lowered.
    // Where the host lets it (Linux with glibc), the test keeps its two threads to two processors,
    // since a busy host can leave both on one for the whole run; elsewhere (macOS, Windows,
    // Hexagon's musl under its emulator) the scheduler places them, and the counts and the limits
    // are the same. The line the test prints says what a run reached, with its seconds. On one
    // processor the count moves under a stamp only where the producer is preempted and the audio
    // side runs a whole time slice, thousands of buffers: such a run shows that a slot is not used
    // after that, and it could not fail for a second read that accepted a count moved by one. The
    // test is a likelihood, and the algorithm's proof is the argument.
    // @relation(CAT-FRAME-CLOCK-004, scope=function)
    TEST(frame_clock, ATornReadIsReadAgain) {
        auto st                 = std::make_unique<frame_clock_state>();
        *st                     = frame_clock_state{};
        const frame_clock clock = frame_clock::from_spec({2u, 1u, 64u}).value();
        std::uint32_t     ticks = 128u;
        clock.begin(*st, 128u);
        clock.end(*st, 64u);
#if defined(CATENAE_TEST_PLACES_THREADS)
        cpu_set_t      allowed;
        const unsigned cores = allowed_processors(allowed);
#else
        const unsigned cores = std::thread::hardware_concurrency();
#endif
        std::atomic<bool> go{false};
        std::atomic<bool> stop{false};
        torn_counts       made{};
        double            seconds = 0.0; // the producer's, from its first stamp to its last
        std::thread       producer([&] {
#if defined(CATENAE_TEST_PLACES_THREADS)
            if (cores >= 2u) {
                keep_to_processor(allowed, 1u);
            }
#endif
            while (!go.load()) {
            }
            const auto    began = std::chrono::steady_clock::now();
            auto          run   = std::chrono::steady_clock::duration::zero();
            torn_counts   mine{};
            std::uint32_t before = catenae::detail::atomic_load_relaxed(st->published);
            // A million stamps and more, then a look at the count beside and at the time.
            do {
                stamp_on(clock, *st, ticks, before, mine);
                run = std::chrono::steady_clock::now() - began;
            } while (stamps_on(mine, cores, run));
            made    = mine;
            seconds = std::chrono::duration<double>(run).count();
            stop.store(true);
        });
#if defined(CATENAE_TEST_PLACES_THREADS)
        if (cores >= 2u) {
            keep_to_processor(allowed, 0u);
        }
#endif
        go.store(true);
        std::uint64_t buffers = 0;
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
#if defined(CATENAE_TEST_PLACES_THREADS)
        if (cores >= 2u) {
            static_cast<void>(sched_setaffinity(0, sizeof(allowed), &allowed)); // this thread where it was
        }
#endif
        std::printf("[ torn read ] %llu stamps over %llu buffers in %.1f s on %u processors: %llu with a buffer "
                    "published under them, %llu beside the audio side, %llu wrong\n",
                    static_cast<unsigned long long>(made.stamps), static_cast<unsigned long long>(buffers), seconds,
                    cores, static_cast<unsigned long long>(made.under), static_cast<unsigned long long>(made.beside),
                    static_cast<unsigned long long>(made.wrong));
        EXPECT_EQ(made.wrong, 0u);
        EXPECT_GT(buffers, 1000u);
        if (cores >= 2u) {
            EXPECT_GE(made.beside, k_torn_least) << "too few stamps were made while the audio side ran, after "
                                                 << seconds << " s: this run could not fail for a torn read";
        }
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
        std::atomic<bool>          done;    // the producer has pushed its last item
        std::atomic<bool>          stop;    // the consumer gave up: a failure, not a hang
    };

    /// The seconds the queue and clock test gives its two threads before it gives up, under the
    /// 300 s CTest gives a test, so that a run that does not end fails in the test's own words.
    constexpr int k_pair_seconds = 120;

    /// The producer: `items` stamped and pushed, waiting for a new buffer every `pace`, and no
    /// longer where the consumer has given up.
    void produce(shared& s, const frame_clock& clock, std::uint32_t items, std::uint32_t pace, std::uint32_t& kept,
                 std::uint32_t& paced, std::uint32_t& wrong) {
        const counted_queue q{};
        std::uint32_t       seen = s.buffers.load();
        for (std::uint32_t i = 0; i < items; ++i) {
            if (i % pace == 0u) {
                std::uint32_t now = s.buffers.load();
                while (now == seen) {
                    if (s.stop.load()) {
                        return;
                    }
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
    // the 2^31 ticks of the latest buffer that a stamp asks. Of the clock's orders it shows what
    // the torn read does and no more (the comment above that test): the composition of a queue and
    // its clock under the thread sanitizer, whose report would be of the queue's ring, plain
    // memory, and readings on either side of a buffer's start between two threads. The consumer's
    // loop ends where the producer has pushed its last item, as the queue's own test of two
    // threads does, and no more items are taken than were pushed: a queue that miscounts its
    // drops, or whose front never empties, fails an expectation below where it would turn the loop
    // for ever. The loop has a bound in time too, as the helper's test of two threads has: past it
    // both threads stop and the test fails.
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
        std::thread   producer([&] {
            produce(*s, clock, items, pace, kept, paced, wrong);
            s->done.store(true);
        });
        std::uint32_t taken   = 0;
        std::uint32_t order   = 0;
        std::uint32_t buffers = 0;
        // What the queue holds, taken: at most one item more than the producer pushes in all.
        const auto drain = [&] {
            for (const counted* c = q.front(s->q); c != nullptr && taken <= items; c = q.front(s->q)) {
                order += c->kept == taken ? 0u : 1u;
                ++taken;
                q.pop(s->q);
            }
        };
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(k_pair_seconds);
        while (!s->done.load()) {
            while (buffers - s->seen.load() > 4000000u && !s->done.load() && !s->stop.load()) {
                std::this_thread::yield(); // the producer far behind: let it run
                s->stop.store(std::chrono::steady_clock::now() > deadline);
            }
            if (s->stop.load() || ((buffers % 65536u) == 0u && std::chrono::steady_clock::now() > deadline)) {
                s->stop.store(true); // a producer that does not end would keep both threads here
                break;
            }
            const std::uint32_t now = catenae::detail::atomic_load_relaxed(s->ticks) + 128u;
            catenae::detail::atomic_store_relaxed(s->ticks, now);
            clock.begin(s->clock, now);
            clock.end(s->clock, 64u);
            ++buffers;
            s->buffers.store(buffers);
            drain();
        }
        producer.join();
        ASSERT_FALSE(s->stop.load()) << "the producer had not pushed its items after " << k_pair_seconds << " s";
        drain(); // what the producer kept after the last look
        EXPECT_EQ(paced, items / pace);
        EXPECT_GT(kept, counted_queue::capacity);
        EXPECT_EQ(wrong, 0u);
        EXPECT_EQ(order, 0u);
        EXPECT_EQ(kept, taken);
        EXPECT_EQ(kept + q.dropped(s->q), items);
    }
#endif

} // namespace
