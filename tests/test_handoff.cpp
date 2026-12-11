/// @file test_handoff.cpp
/// @brief handoff's contract (include/catenae/handoff.h): its fill policy as numbers.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <type_traits>
#include <vector>

#if defined(CATENAE_TEST_THREADS)
#include <atomic>
#include <thread>
#endif

#include <gtest/gtest.h>

#include "catenae/check.h"
#include "catenae/compiler.h"
#include "catenae/handoff.h"
#include "catenae/junction_traits.h"
#include "catenae_test/audio_path.h"
#include "catenae_test/check_trap.h"

namespace {

    using link_t  = catenae::handoff<float, 1, 1024, 128, 64>;
    using state_t = link_t::state;

    /// One producer and one consumer of 64-frame buffers, run by hand on one thread: frames are
    /// numbered from 1, so a frame's value says when it was pushed.
    class bench {
      public:
        bench()
        : m_state(std::make_unique<state_t>()) {}

        /// One push of the next 64 frames; returns the frames kept.
        std::size_t push() {
            std::array<float, 64> block{};
            for (float& v : block) {
                v = static_cast<float>(++m_pushed);
            }
            return m_link.push(*m_state, catenae::span<const float>(block));
        }

        /// One pull of 64 frames. Records, when it delivered real frames, the fill that pull saw:
        /// what the ring held once a starting pull's discard was done, the frames it delivered
        /// and those still held after it.
        std::size_t pull() {
            std::array<float, 64> block{};
            const std::size_t     real = m_link.pull(*m_state, catenae::span<float>(block));
            if (real > 0) {
                m_seen.push_back(m_link.report(*m_state).fill_frames + static_cast<std::uint32_t>(real));
            }
            return real;
        }

        const std::vector<std::uint32_t>& seen() const noexcept {
            return m_seen;
        }

        /// The frames pushed so far, those an overrun dropped included: the newest frame's value.
        std::uint32_t pushed() const noexcept {
            return m_pushed;
        }

        link_t::report_type report() const noexcept {
            return m_link.report(*m_state);
        }

        state_t& state() noexcept {
            return *m_state;
        }

        const link_t& link() const noexcept {
            return m_link;
        }

      private:
        link_t                     m_link{};
        std::unique_ptr<state_t>   m_state; // value-initialised: all zero, at rest
        std::uint32_t              m_pushed = 0;
        std::vector<std::uint32_t> m_seen;
    };

    // @relation(CAT-JUNCTION-001, scope=function)
    TEST(handoff, MeetsTheJunctionContract) {
        using traits = catenae::junction_traits<link_t>;
        static_assert(traits::opted_in && traits::clocking == catenae::clocks::shared, "a junction of one clock");
        static_assert(traits::capacity_frames == 1024, "its capacity");
        static_assert(std::is_empty<link_t>::value, "its configuration is its template arguments");
        const link_t link{};
        const auto   latency = link.latency(state_t{});
        EXPECT_EQ(latency.nominal, 128.0f);
        EXPECT_EQ(latency.range, 128.0f); // twice the push: the high water above the target
    }

    // The producer 0, 2 and 100 periods ahead.
    // @design(CAT-HANDOFF-U02)
    // @relation(CAT-HANDOFF-001, scope=function)
    TEST(handoff, AStartingPullSeesTheTargetWithTheProducerAhead) {
        for (const int ahead : {0, 2, 100}) {
            bench b;
            for (int i = 0; i < ahead; ++i) {
                static_cast<void>(b.push());
            }
            for (int period = 0; period < 50; ++period) {
                static_cast<void>(b.push());
                static_cast<void>(b.pull());
            }
            ASSERT_FALSE(b.seen().empty()) << ahead;
            for (const std::uint32_t fill : b.seen()) {
                EXPECT_EQ(fill, 128u) << "producer " << ahead << " periods ahead";
            }
        }
    }

    // The consumer ahead.
    // @design(CAT-HANDOFF-U02)
    // @relation(CAT-HANDOFF-001, scope=function)
    TEST(handoff, AStartingPullSeesTheTargetWithTheConsumerAhead) {
        bench b;
        for (int i = 0; i < 5; ++i) {
            EXPECT_EQ(b.pull(), 0u); // silence: the ring is filling
        }
        for (int period = 0; period < 50; ++period) {
            static_cast<void>(b.push());
            static_cast<void>(b.pull());
        }
        ASSERT_EQ(b.seen().size(), 49u); // the first pair of pushes fills it to 128
        for (const std::uint32_t fill : b.seen()) {
            EXPECT_EQ(fill, 128u);
        }
        EXPECT_EQ(b.report().underruns, 0u);
    }

    // A producer held up for five periods, then its backlog at once.
    // @design(CAT-HANDOFF-U02)
    // @relation(CAT-HANDOFF-002, scope=function)
    TEST(handoff, ABacklogCostsOneUnderrunAndReturnsToTheTarget) {
        bench b;
        for (int period = 0; period < 10; ++period) {
            static_cast<void>(b.push());
            static_cast<void>(b.pull());
        }
        for (int period = 0; period < 5; ++period) {
            static_cast<void>(b.pull()); // the producer is held up
        }
        for (int period = 0; period < 5; ++period) {
            static_cast<void>(b.push()); // and then delivers what it owed
        }
        for (int period = 0; period < 10; ++period) {
            static_cast<void>(b.push());
            static_cast<void>(b.pull());
        }
        EXPECT_EQ(b.report().underruns, 1u);
        EXPECT_EQ(b.seen().back(), 128u);
        EXPECT_EQ(b.report().overruns, 0u);
    }

    // A push the ring cannot hold keeps what fits and drops the newest.
    // @design(CAT-HANDOFF-U01)
    // @relation(CAT-HANDOFF-016, scope=function)
    TEST(handoff, AnOverrunDropsTheNewest) {
        bench b;
        for (int i = 0; i < 16; ++i) {
            ASSERT_EQ(b.push(), 64u); // 1024 frames: full
        }
        EXPECT_EQ(b.push(), 0u);
        EXPECT_EQ(b.report().overruns, 1u);
        EXPECT_EQ(b.report().fill_frames, 1024u);
        // The pull that starts keeps the newest 128 of what was kept: frames 897 to 1024.
        std::array<float, 64> block{};
        ASSERT_EQ(b.link().pull(b.state(), catenae::span<float>(block)), 64u);
        EXPECT_EQ(block[0], 897.0f);
    }

    /// The ring of a target, fed 480 frames every 480 frames of time and pulled 64 every 64, a
    /// push due before a pull made before it and a pull first when they coincide: how many
    /// underruns in `periods` of the producer.
    template <std::size_t Target>
    std::uint32_t underruns_at_480_and_64(int periods) {
        using ring = catenae::handoff<float, 1, 2048, Target, 480>;
        const ring             link{};
        auto                   st = std::make_unique<typename ring::state>();
        std::array<float, 480> in{};
        std::array<float, 64>  out{};
        const std::size_t      end       = static_cast<std::size_t>(periods) * 480;
        std::size_t            next_push = 480;
        for (std::size_t t = 64; t <= end; t += 64) {
            for (; next_push < t; next_push += 480) {
                static_cast<void>(link.push(*st, catenae::span<const float>(in)));
            }
            static_cast<void>(link.pull(*st, catenae::span<float>(out)));
            if (next_push == t) { // a push due with the pull: after it
                static_cast<void>(link.push(*st, catenae::span<const float>(in)));
                next_push += 480;
            }
        }
        return link.report(*st).underruns;
    }

    // @design(CAT-HANDOFF-U02)
    // @relation(CAT-HANDOFF-003, scope=function)
    TEST(handoff, ServesIsTheArithmetic) {
        static_assert(catenae::handoff<float, 1, 256, 64, 64>::serves(64, 64), "64 and 64: a target of 64");
        static_assert(!catenae::handoff<float, 1, 256, 64, 64>::serves(64, 1), "but not when the sizes vary");
        static_assert(catenae::handoff<float, 1, 256, 127, 64>::serves(64, 1), "64 + 64 - 1 when they vary");
        static_assert(catenae::handoff<float, 1, 2048, 512, 480>::serves(64, 32), "480 beside 64: 512");
        static_assert(!catenae::handoff<float, 1, 2048, 480, 480>::serves(64, 32), "and not 480");
        static_assert(!catenae::handoff<float, 1, 2048, 512, 480>::serves(64, 7), "a quantum that divides no push");
        EXPECT_EQ(underruns_at_480_and_64<512>(200), 0u);
        EXPECT_GT(underruns_at_480_and_64<480>(200), 0u);
    }

    // @design(CAT-HANDOFF-U02, CAT-HANDOFF-U03)
    // @relation(CAT-HANDOFF-004, CAT-HANDOFF-012, scope=function)
    TEST(handoff, RestartResetAndReport) {
        bench b;
        for (int period = 0; period < 4; ++period) {
            static_cast<void>(b.push());
            static_cast<void>(b.pull());
        }
        EXPECT_EQ(b.report().running, 1u);
        EXPECT_EQ(b.report().fill_frames, 64u);
        b.link().restart(b.state());
        EXPECT_EQ(b.report().running, 0u);
        EXPECT_EQ(b.report().fill_frames, 0u);
        static_cast<void>(b.push());
        EXPECT_EQ(b.pull(), 0u); // filling again
        static_cast<void>(b.push());
        EXPECT_EQ(b.pull(), 64u);
        EXPECT_EQ(b.seen().back(), 128u);
        b.link().reset(b.state());
        const auto rest = b.report();
        EXPECT_EQ(rest.running + rest.fill_frames + rest.underruns + rest.overruns + rest.resyncs, 0u);
    }

    // The two indices count frames modulo 2^32, and a frame stands at its count modulo the
    // capacity, which divides 2^32: so across the wrap every frame arrives once, in order, and
    // the fill is the difference of the two. The state is the caller's plain storage, so the
    // indices are set where a long run would have left them, 40 frames short of the wrap.
    // @design(CAT-HANDOFF-U01)
    TEST(handoff, IndicesThatWrapKeepEveryFrameInOrder) {
        using ring_t = catenae::handoff<float, 1, 64, 32, 16>;
        const ring_t ring{};
        auto         st = std::make_unique<ring_t::state>();
        st->head        = 0xffffffffu - 40u;
        st->tail        = st->head;
        std::array<float, 16> block{};
        std::uint32_t         pushed   = 0;
        std::uint32_t         expected = 0;
        bool                  in_order = true;
        for (int period = 0; period < 12; ++period) {
            for (float& v : block) {
                v = static_cast<float>(++pushed);
            }
            ASSERT_EQ(ring.push(*st, catenae::span<const float>(block)), 16u);
            if (ring.pull(*st, catenae::span<float>(block)) == 0u) {
                continue; // filling to its target
            }
            for (const float v : block) {
                in_order = in_order && static_cast<std::uint32_t>(v) == ++expected;
            }
            EXPECT_EQ(ring.report(*st).fill_frames, 32u - 16u);
        }
        EXPECT_TRUE(in_order);
        EXPECT_LT(st->head, 0x100u); // the producer's index wrapped
        EXPECT_LT(st->tail, 0x100u); // and the consumer's
        const auto r = ring.report(*st);
        EXPECT_EQ(r.underruns + r.overruns + r.resyncs, 0u);
    }

    // The audit of 2026-12-01, finding 4: after one stall of its consumer a handoff ran late for
    // good, by up to its capacity, and latency() still said the target.
    // @design(CAT-HANDOFF-U02)
    // @relation(CAT-HANDOFF-006, CAT-HANDOFF-008, CAT-HANDOFF-015, scope=function)
    TEST(handoff, AStalledConsumerIsAtTheTargetAgain) {
        static_assert(link_t::high_water_frames == 256, "the target and two pushes");
        for (const int stalled : {1, 2, 3, 20}) {
            bench b;
            for (int period = 0; period < 10; ++period) {
                static_cast<void>(b.push());
                static_cast<void>(b.pull());
            }
            EXPECT_EQ(b.seen().back(), 128u);
            std::size_t pushed = 10 * 64;
            for (int period = 0; period < stalled; ++period) {
                pushed += b.push(); // the consumer is held up
            }
            pushed += b.push();
            const bool            trimmed = stalled > 2;
            std::array<float, 64> block{};
            ASSERT_EQ(b.link().pull(b.state(), catenae::span<float>(block)), 64u);
            if (trimmed) {
                // Past the high water: the oldest above the target are gone, and it pays out the target.
                EXPECT_EQ(b.report().resyncs, 1u) << stalled;
                EXPECT_EQ(b.report().fill_frames, 64u) << stalled;
                EXPECT_EQ(block[0], static_cast<float>(pushed - 127)) << stalled;
            }
            else {
                // One period late, or two: the pull finds the high water or less, and it is left.
                EXPECT_EQ(b.report().resyncs, 0u) << stalled;
                EXPECT_EQ(b.report().fill_frames, 128u + 64u * static_cast<unsigned>(stalled - 1)) << stalled;
            }
            EXPECT_EQ(b.report().overruns, stalled == 20 ? 6u : 0u) << stalled; // 1024 holds 16 pushes
            for (int period = 0; period < 10; ++period) {
                static_cast<void>(b.push());
                static_cast<void>(b.pull());
                const auto latency = b.link().latency(b.state());
                EXPECT_LE(static_cast<float>(b.seen().back()), latency.nominal + latency.range) << stalled;
                EXPECT_EQ(b.seen().back(), trimmed ? 128u : 128u + 64u * static_cast<unsigned>(stalled)) << stalled;
            }
            EXPECT_EQ(b.report().resyncs, trimmed ? 1u : 0u) << stalled;
            EXPECT_EQ(b.report().underruns, 0u) << stalled;
            b.link().reset(b.state());
            EXPECT_EQ(b.report().resyncs, 0u);
        }
    }

    /// How a consumer leaves its clock in one run of `on_a_clock`.
    struct departure {
        std::size_t at      = 0; ///< the pull that is late, counted from the first
        std::size_t late    = 0; ///< the frames it is late by; the pulls after it are made when due
        std::size_t skipped = 0; ///< pulls after it that are never made: a stall of whole periods
    };

    /// What the pulls of one run of `on_a_clock` found, in frames from the ring's target.
    struct found {
        std::uint32_t resyncs       = 0;
        std::uint32_t underruns     = 0;
        long          lowest        = 0; ///< the least an on-time pull paid out from while the ring ran
        long          highest       = 0; ///< the most
        long          lowest_since  = 0; ///< the same two since the last resync
        long          highest_since = 0;
        long          late          = 0; ///< what the late pull found
    };

    /// Both sides of a ring on one clock of frames, on one thread: a push of `push` frames due
    /// every `push` frames from `phase`, after `ahead` of them made at once, and a pull of `pull`
    /// frames due every `pull` from 0; a push due before a pull is made before it, and one due
    /// with it after. One pull leaves its clock as `leave` says.
    template <typename Ring>
    found on_a_clock(std::size_t push, std::size_t pull, std::size_t phase, int ahead, const departure& leave) {
        const Ring         ring{};
        auto               st = std::make_unique<typename Ring::state>();
        std::vector<float> in(push);
        std::vector<float> out(pull);
        for (int i = 0; i < ahead; ++i) {
            static_cast<void>(ring.push(*st, catenae::span<const float>(in)));
        }
        const long        target    = static_cast<long>(Ring::target_frames);
        const std::size_t pulls     = leave.at + leave.skipped + 60;
        std::size_t       next_push = phase;
        std::size_t       clock     = 0; // when the last pull was made
        found             f;
        for (std::size_t n = 0; n < pulls; ++n) {
            if (n > leave.at && n <= leave.at + leave.skipped) {
                continue;
            }
            const bool        late = n == leave.at && leave.late != 0;
            const std::size_t due  = n * pull + (late ? leave.late : 0);
            for (; next_push < due; next_push += push) {
                static_cast<void>(ring.push(*st, catenae::span<const float>(in)));
            }
            const auto before = ring.report(*st);
            static_cast<void>(ring.pull(*st, catenae::span<float>(out)));
            const bool trimmed = ring.report(*st).resyncs != before.resyncs;
            const long over    = trimmed ? 0 : static_cast<long>(before.fill_frames) - target;
            if (trimmed) {
                f.lowest_since  = 0;
                f.highest_since = 0;
            }
            if (late) {
                f.late = static_cast<long>(before.fill_frames) - target;
            }
            else if (before.running != 0 && due >= clock) { // on time: not one that makes up a late pull
                f.lowest        = std::min(f.lowest, over);
                f.highest       = std::max(f.highest, over);
                f.lowest_since  = std::min(f.lowest_since, over);
                f.highest_since = std::max(f.highest_since, over);
            }
            clock = std::max(clock, due);
        }
        f.resyncs   = ring.report(*st).resyncs;
        f.underruns = ring.report(*st).underruns;
        return f;
    }

    constexpr std::size_t common_divisor(std::size_t a, std::size_t b) {
        return b == 0 ? a : common_divisor(b, a % b);
    }

    /// Every pull of pushes of `push` beside pulls of `pull` late in turn, by 1 frame, by their
    /// common divisor, by half a push, by a frame less than a push and by a push, from every
    /// `stride`-th phase of the producer and every `stride`-th pull of the pattern, the ring
    /// started on time: none is a resync or an underrun, and the pulls on time stay within a push
    /// of the target. Returns the most a late pull found, from the target.
    template <typename Ring>
    long late_by_a_push_or_less(std::size_t push, std::size_t pull, std::size_t stride) {
        const std::size_t g       = common_divisor(push, pull);
        const std::size_t pattern = push / g; // pulls after which the fill an on-time pull finds repeats
        const long        range   = static_cast<long>(Ring::largest_push);
        long              most    = 0;
        for (const int ahead : {0, 3}) {
            for (std::size_t phase = 0; phase < push; phase += stride) {
                for (std::size_t at = 20; at < 20 + pattern; at += stride) {
                    for (const std::size_t late : {std::size_t{1}, g, push / 2, push - 1, push}) {
                        const found f = on_a_clock<Ring>(push, pull, phase, ahead, departure{at, late, 0});
                        if (f.resyncs != 0 || f.underruns != 0 || f.lowest < -range || f.highest > range
                            || f.late > 2 * range) {
                            ADD_FAILURE() << push << " beside " << pull << ", phase " << phase << ", " << ahead
                                          << " ahead, pull " << at << " late by " << late << ": " << f.resyncs
                                          << " resyncs, " << f.underruns << " underruns, on time from " << f.lowest
                                          << " to " << f.highest << ", the late pull at " << f.late;
                            return most;
                        }
                        most = std::max(most, f.late);
                    }
                }
            }
        }
        return most;
    }

    // The review of the resync (2026-12-04): with the high water one push above the target, a pull
    // late by 17 frames was resynced where 48-frame pushes meet 64-frame pulls, the ring of the
    // guide's Two clocks, since pulls on time there already find up to 32 frames above the target.
    // At two pushes a pull late by a push or less never is, from a start made on time. The most a
    // late pull finds is the target, a push less the common divisor, and one push more: each case
    // reaches it, so the worst is run. The emulated legs run the first two rings; the others, and
    // 441 beside 480 at every seventh phase and pull, are the hosted legs'.
    // @design(CAT-HANDOFF-U02)
    // @relation(CAT-HANDOFF-011, CAT-HANDOFF-014, scope=function)
    TEST(handoff, APullLateByAPushOrLessIsLeftAlone) {
        // 128 + 32 + 48 here, above the 176 that one push allowed.
        EXPECT_EQ((late_by_a_push_or_less<catenae::handoff<float, 1, 1024, 128, 48>>(48, 64, 1)), 2 * 48 - 16);
        EXPECT_EQ((late_by_a_push_or_less<link_t>(64, 64, 1)), 64); // the same size: one push more
#if !defined(CATENAE_TEST_EMULATED)
        EXPECT_EQ((late_by_a_push_or_less<link_t>(64, 63, 1)), 2 * 64 - 1);
        EXPECT_EQ((late_by_a_push_or_less<catenae::handoff<float, 1, 2048, 512, 480>>(480, 64, 1)), 2 * 480 - 32);
        EXPECT_GT((late_by_a_push_or_less<catenae::handoff<float, 1, 4096, 1024, 441>>(441, 480, 7)), 441);
#endif
    }

    // The high water to the frame: a pull that finds the target and two pushes is left, and one
    // that finds a frame more is trimmed.
    // @design(CAT-HANDOFF-U02)
    // @relation(CAT-HANDOFF-006, scope=function)
    TEST(handoff, TheHighWaterIsTheTargetAndTwoPushesToTheFrame) {
        for (const std::size_t over : {std::size_t{0}, std::size_t{1}}) {
            const link_t          link{};
            auto                  st = std::make_unique<state_t>();
            std::array<float, 64> block{};
            const auto            push = [&](std::size_t frames) {
                ASSERT_EQ(link.push(*st, catenae::span<const float>(block.data(), frames)), frames);
            };
            push(64);
            push(64);
            ASSERT_EQ(link.pull(*st, catenae::span<float>(block)), 64u); // it starts: 64 held
            push(64);
            push(64);
            push(64);
            if (over != 0) {
                push(over);
            }
            ASSERT_EQ(link.report(*st).fill_frames, link_t::high_water_frames + over);
            ASSERT_EQ(link.pull(*st, catenae::span<float>(block)), 64u);
            EXPECT_EQ(link.report(*st).resyncs, over) << over;
            EXPECT_EQ(link.report(*st).fill_frames, over == 0 ? 192u : 64u) << over;
        }
    }

    // A stall of whole periods where the sizes differ: one period is never past the high water
    // and is left, within the latency's range; three or more always are, at the pull that first
    // finds more, and from then the pulls pay out from within a push of the target again; none
    // underruns.
    // @design(CAT-HANDOFF-U02)
    // @relation(CAT-HANDOFF-006, CAT-HANDOFF-008, CAT-HANDOFF-015, scope=function)
    TEST(handoff, AStallOfWholePeriodsIsTrimmedOrWithinTheRange) {
        using ring = catenae::handoff<float, 1, 1024, 128, 48>;
        for (const int ahead : {0, 3}) {
            for (std::size_t phase = 0; phase < 48; ++phase) {
                for (std::size_t at = 20; at < 23; ++at) {
                    for (std::size_t skipped = 1; skipped <= 8; ++skipped) {
                        const found f = on_a_clock<ring>(48, 64, phase, ahead, departure{at, 0, skipped});
                        ASSERT_EQ(f.underruns, 0u) << phase << ", " << skipped;
                        ASSERT_LE(f.resyncs, 1u) << phase << ", " << skipped;
                        ASSERT_GE(f.lowest, -48) << phase << ", " << skipped;
                        ASSERT_LE(f.highest, 96) << phase << ", " << skipped;
                        if (f.resyncs != 0) {
                            ASSERT_GE(f.lowest_since, -48) << phase << ", " << skipped;
                            ASSERT_LE(f.highest_since, 48) << phase << ", " << skipped;
                        }
                        if (skipped == 1) {
                            ASSERT_EQ(f.resyncs, 0u) << phase; // at most 32 + 64 above the target
                        }
                        if (skipped >= 3) {
                            ASSERT_EQ(f.resyncs, 1u) << phase << ", " << skipped; // at least 192 - 32 above it
                        }
                    }
                }
            }
        }
    }

    // A late start's limit: a consumer late by more than a push that makes up the time. To
    // the ring it has stalled, so the late pull is trimmed to the target; the pulls it then makes
    // up find less than they would have by what that pull caught, and here the second runs dry.
    // @design(CAT-HANDOFF-U02)
    // @relation(CAT-HANDOFF-007, scope=function)
    TEST(handoff, ALatePullMadeUpIsTrimmedAndThenRunsShort) {
        bench b;
        for (int period = 0; period < 10; ++period) {
            static_cast<void>(b.push());
            static_cast<void>(b.pull());
        }
        for (int period = 0; period < 4; ++period) {
            static_cast<void>(b.push()); // three periods late: 64 held and four pushes, 320 frames
        }
        EXPECT_EQ(b.pull(), 64u); // past the high water of 256: trimmed to 128, and 64 paid out
        EXPECT_EQ(b.report().resyncs, 1u);
        EXPECT_EQ(b.pull(), 64u); // the first pull made up: the last 64
        EXPECT_EQ(b.report().underruns, 0u);
        EXPECT_EQ(b.pull(), 0u); // the second: dry, an underrun, and it fills to the target again
        EXPECT_EQ(b.report().underruns, 1u);
        EXPECT_EQ(b.pull(), 0u); // the third: silence while it fills
        EXPECT_EQ(b.report().underruns, 1u);
        static_cast<void>(b.push());
        EXPECT_EQ(b.pull(), 0u);
        static_cast<void>(b.push());
        EXPECT_EQ(b.pull(), 64u);
        EXPECT_EQ(b.seen().back(), 128u);
    }

    // A stall's limit: a stall the ring leaves untrimmed leaves the fill where it is, here
    // two pushes above the target, and from there a pull late enough to catch one push more passes
    // the high water.
    // @design(CAT-HANDOFF-U02)
    // @relation(CAT-HANDOFF-008, scope=function)
    TEST(handoff, APullLateAfterAnUntrimmedStallIsTrimmed) {
        bench b;
        for (int period = 0; period < 10; ++period) {
            static_cast<void>(b.push());
            static_cast<void>(b.pull());
        }
        static_cast<void>(b.push()); // two periods are skipped
        static_cast<void>(b.push());
        for (int period = 0; period < 5; ++period) {
            static_cast<void>(b.push());
            static_cast<void>(b.pull());
            EXPECT_EQ(b.seen().back(), 256u); // at the high water, and left there
        }
        EXPECT_EQ(b.report().resyncs, 0u);
        static_cast<void>(b.push());
        static_cast<void>(b.push()); // the pull is late by less than a push, and this one arrives first
        static_cast<void>(b.pull());
        EXPECT_EQ(b.report().resyncs, 1u); // 320 found
        EXPECT_EQ(b.seen().back(), 128u);
    }

    // A late start's limit: the start leaves the target at the pull that makes it. Where pushes
    // and pulls of 64 meet a target of 64, the least serves() accepts, a first pull made on time
    // never runs dry; one made late, after the push that was due with it, keeps that push's
    // frames from the pulls that follow, and the next runs dry.
    // @design(CAT-HANDOFF-U02)
    // @relation(CAT-HANDOFF-007, CAT-HANDOFF-001, CAT-HANDOFF-003, scope=function)
    TEST(handoff, ALateStartLeavesThePullsAfterItShort) {
        using ring = catenae::handoff<float, 1, 256, 64, 64>;
        static_assert(ring::serves(64, 64), "the least target for 64 and 64");
        for (const bool late : {false, true}) {
            const ring            link{};
            auto                  st = std::make_unique<ring::state>();
            std::array<float, 64> block{};
            const auto            push = [&] { static_cast<void>(link.push(*st, catenae::span<const float>(block))); };
            const auto            pull = [&] { return link.pull(*st, catenae::span<float>(block)); };
            push();
            if (late) {
                push(); // the push due with the first pull, made before it
            }
            EXPECT_EQ(pull(), 64u); // the start: the target and no more, whatever it found
            if (!late) {
                push();
            }
            for (int period = 0; period < 20; ++period) {
                const std::size_t got = pull();
                push();
                if (!late) {
                    EXPECT_EQ(got, 64u) << period;
                }
                else if (period == 0) {
                    EXPECT_EQ(got, 0u); // dry: the frames that push brought were discarded at the start
                }
            }
            EXPECT_EQ(link.report(*st).underruns, late ? 1u : 0u);
        }
    }

    // A ring whose capacity is its high water: a stall fills it and the pushes after overrun, but
    // no pull can find more than the high water, so none is trimmed, and the fill a pull sees stays
    // two pushes above the target.
    // @design(CAT-HANDOFF-U01, CAT-HANDOFF-U02)
    // @relation(CAT-HANDOFF-009, scope=function)
    TEST(handoff, ARingNoLargerThanItsHighWaterOverrunsAndIsNeverTrimmed) {
        using small_t = catenae::handoff<float, 1, 256, 128, 64>;
        static_assert(small_t::high_water_frames == small_t::capacity_frames, "the capacity is the high water");
        const small_t         link{};
        auto                  st = std::make_unique<small_t::state>();
        std::array<float, 64> block{};
        const auto            push = [&] { return link.push(*st, catenae::span<const float>(block)); };
        const auto            pull = [&] { return link.pull(*st, catenae::span<float>(block)); };
        for (int period = 0; period < 10; ++period) {
            static_cast<void>(push());
            static_cast<void>(pull());
        }
        for (int period = 0; period < 8; ++period) {
            static_cast<void>(push()); // the consumer is held up: three fit beside the 64 held
        }
        EXPECT_EQ(link.report(*st).overruns, 5u);
        EXPECT_EQ(link.report(*st).fill_frames, 256u);
        for (int period = 0; period < 10; ++period) {
            const auto before = link.report(*st);
            EXPECT_EQ(pull(), 64u);
            EXPECT_EQ(before.fill_frames, 256u); // the high water, never more
            static_cast<void>(push());
        }
        EXPECT_EQ(link.report(*st).resyncs, 0u);
        EXPECT_EQ(link.report(*st).underruns, 0u);
    }

    // After an overrun the ring holds its oldest frames, so the trim that follows pays out frames
    // older than the newest pushed by what the overruns dropped: 21 pushes while the consumer is
    // held up fill the 960 frames free with 15, and the other six, 384 frames, are dropped.
    // @design(CAT-HANDOFF-U01, CAT-HANDOFF-U02)
    // @relation(CAT-HANDOFF-010, scope=function)
    TEST(handoff, AfterAnOverrunWhatIsPaidOutIsOlderByWhatWasDropped) {
        bench b;
        for (int period = 0; period < 10; ++period) {
            static_cast<void>(b.push());
            static_cast<void>(b.pull());
        }
        std::size_t kept = 0;
        for (int period = 0; period < 21; ++period) {
            kept += b.push();
        }
        EXPECT_EQ(kept, 15u * 64u);
        EXPECT_EQ(b.report().overruns, 6u);
        std::array<float, 64> block{};
        ASSERT_EQ(b.link().pull(b.state(), catenae::span<float>(block)), 64u);
        EXPECT_EQ(b.report().resyncs, 1u);
        // The trim keeps the newest `Target` frames held, and pays out the first 64 of them.
        const auto newest_held = static_cast<std::uint32_t>(block[0]) + 127u;
        EXPECT_EQ(b.pushed() - newest_held, 6u * 64u);
    }

    // The boundary checks.
    // @relation(CAT-HANDOFF-013, scope=function)
    TEST(handoff, PushAndPullAreCheckedAtTheBoundary) {
        const link_t           link{};
        auto                   st = std::make_unique<state_t>();
        std::array<float, 129> values{};
        CATENAE_EXPECT_CHECK(catenae::check::push_too_large,
                             static_cast<void>(link.push(*st, catenae::span<const float>(values.data(), 65))));
        CATENAE_EXPECT_CHECK(catenae::check::pull_too_large,
                             static_cast<void>(link.pull(*st, catenae::span<float>(values.data(), 129))));
        using stereo = catenae::handoff<float, 2, 256, 64, 64>;
        auto st2     = std::make_unique<stereo::state>();
        CATENAE_EXPECT_CHECK(catenae::check::input_not_whole_frames,
                             static_cast<void>(stereo{}.push(*st2, catenae::span<const float>(values.data(), 3))));
    }

#if defined(CATENAE_TEST_THREADS)
    // Three million stereo frames between two threads, the consumer restarting now and then and
    // a third thread reading the report, none torn or out of order.
    // @design(CAT-HANDOFF-U01, CAT-HANDOFF-U03)
    // @relation(CAT-HANDOFF-005, CAT-HANDOFF-004, CAT-HANDOFF-012, scope=function)
    TEST(handoff, TwoThreadsMoveEveryFrameUntornAndInOrder) {
        using stereo = catenae::handoff<float, 2, 1024, 128, 64>;
        const stereo              link{};
        auto                      st     = std::make_unique<stereo::state>();
        constexpr std::size_t     frames = 3000000;
        std::atomic<bool>         done{false};
        std::thread               producer([&] {
            std::array<float, 64 * 2> block{};
            std::size_t               next = 1;
            while (next < frames) {
                for (std::size_t i = 0; i < 64; ++i) {
                    block[2 * i]     = static_cast<float>(next + i);
                    block[2 * i + 1] = -block[2 * i];
                }
                next += catenae_test::on_audio_path(
                    [&]() noexcept { return link.push(*st, catenae::span<const float>(block)); });
            }
            done.store(true);
        });
        std::thread               watcher([&] {
            while (!done.load()) {
                EXPECT_LE(link.report(*st).fill_frames, 1024u);
            }
        });
        std::array<float, 64 * 2> out{};
        float                     last  = 0.0f;
        std::size_t               real  = 0;
        std::size_t               torn  = 0;
        std::size_t               order = 0;
        std::size_t               pulls = 0;
        while (!done.load()) {
            const std::size_t got =
                catenae_test::on_audio_path([&]() noexcept { return link.pull(*st, catenae::span<float>(out)); });
            for (std::size_t i = 0; i < got; ++i) {
                torn += out[2 * i + 1] < -out[2 * i] || out[2 * i + 1] > -out[2 * i] ? 1u : 0u;
                order += out[2 * i] > last ? 0u : 1u;
                last = out[2 * i];
            }
            real += got;
            if (++pulls % 5000 == 0) {
                catenae_test::on_audio_path([&]() noexcept { link.restart(*st); }); // the consumer's restart
            }
        }
        producer.join();
        watcher.join();
        EXPECT_GT(real, 0u);
        EXPECT_EQ(torn, 0u);
        EXPECT_EQ(order, 0u);
    }
#endif

} // namespace
