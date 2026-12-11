/// @file test_async_threads.cpp
/// @brief The asynchronous converter between two real threads, a third reading its report
/// (CAT-ASYNC-005): under the thread sanitizer on its leg, and on arm64 hardware.
//
// Copyright 2026 Timothy Place

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>

#if defined(CATENAE_TEST_THREADS)
#include <atomic>
#include <thread>
#endif

#include <gtest/gtest.h>

#include "catenae/async.h"
#include "catenae_test/audio_path.h"

namespace {

#if defined(CATENAE_TEST_THREADS)
    /// What the consumer checks of the frames it is given: none torn, and between the
    /// converter's own starts, underruns and resyncs, the ramp rising by about a frame a frame.
    class ramp_check {
      public:
        /// The frames of one pull, and the converter's count of underruns and resyncs after it.
        void take(const double* out, std::size_t got, std::size_t asked, std::uint32_t events) noexcept {
            if (events != m_events) { // a resync or an underrun in this pull: the ramp jumps
                m_events = events;
                m_since  = 0;
            }
            for (std::size_t i = 0; i < got; ++i) {
                m_torn += out[2 * i + 1] < -out[2 * i] || out[2 * i + 1] > -out[2 * i] ? 1u : 0u;
                if (m_since > 64 + 48) { // past the fade-in and the bank's window
                    const double rise = out[2 * i] - m_last;
                    m_broken += rise < 0.5 || rise > 1.5 ? 1u : 0u;
                }
                m_last = out[2 * i];
                ++m_since;
            }
            if (got < asked) { // it fills again, and the frames after the next start fade in
                m_since = 0;
            }
        }

        std::size_t torn() const noexcept {
            return m_torn;
        }

        std::size_t broken() const noexcept {
            return m_broken;
        }

      private:
        double        m_last   = 0.0;
        std::size_t   m_since  = 0; // frames since the last start, underrun or resync
        std::size_t   m_torn   = 0;
        std::size_t   m_broken = 0;
        std::uint32_t m_events = 0;
    };

    // Two million stereo frames of a ramp, the right channel the left's negative, pushed by one
    // thread and pulled by another, a third reading the report. In double, through a bank whose
    // rows sum to 1 within 1e-15, a frame that is torn has unequal halves, and one out of order or
    // skipped breaks the ramp's slope: each frame out is the ramp delayed, so it rises by 1 + the
    // estimate, never by less than a half or more than one and a half.
    // @relation(CAT-ASYNC-005, scope=function)
    TEST(async_threads, TwoThreadsMoveEveryFrameUntornAndInOrder) {
        using link = catenae::async<double, 2, 1024, 200, 64>;
        const link                  j{};
        auto                        st     = std::make_unique<link::state>();
        constexpr std::size_t       frames = 2000000;
        std::atomic<bool>           done{false};
        std::atomic<bool>           produced{false};
        std::thread                 producer([&] {
            std::array<double, 64 * 2> block{};
            std::size_t                next = 1;
            while (next < frames && !done.load()) {
                // Paced by what the ring holds, so the two run near the target rather than at the
                // high water, where every pull would resync. The producer's own head, and the
                // consumer's tail as the converter reads it: frames dropped at a start or a resync
                // leave the ring, so they never hold the producer back.
                const std::uint32_t held =
                    catenae::detail::atomic_load_relaxed(st->head) - catenae::detail::atomic_load_acquire(st->tail);
                if (held > 400u) {
                    std::this_thread::yield();
                    continue;
                }
                for (std::size_t i = 0; i < 64; ++i) {
                    block[2 * i]     = static_cast<double>(next + i);
                    block[2 * i + 1] = -block[2 * i];
                }
                next += catenae_test::on_audio_path(
                    [&]() noexcept { return j.push(*st, catenae::span<const double>(block)); });
                std::this_thread::yield();
            }
            produced.store(true);
        });
        std::thread                 watcher([&] {
            while (!done.load()) {
                const catenae::async_report r = j.report(*st);
                EXPECT_LE(r.ppm, 1500.0f);
                EXPECT_GE(r.ppm, -1500.0f);
                std::this_thread::yield();
            }
        });
        std::array<double, 128 * 2> out{};
        ramp_check                  check;
        std::size_t                 real = 0;
        while (real < frames / 2) {
            const bool        last_round = produced.load();
            const std::size_t got =
                catenae_test::on_audio_path([&]() noexcept { return j.pull(*st, catenae::span<double>(out)); });
            const catenae::async_report r = catenae_test::on_audio_path([&]() noexcept { return j.report(*st); });
            check.take(out.data(), got, 128, r.underruns + r.resyncs);
            real += got;
            if (last_round && got == 0) {
                break; // the producer is done and the ring dry
            }
            std::this_thread::yield();
        }
        done.store(true);
        producer.join();
        watcher.join();
        std::printf("[ measured ] %zu frames out\n", real);
        EXPECT_GT(real, frames / 4);
        EXPECT_EQ(check.torn(), 0u);
        EXPECT_EQ(check.broken(), 0u);
    }
#endif

} // namespace
