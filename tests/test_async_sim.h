/// @file test_async_sim.h
/// @brief Two clocks on one thread for the asynchronous converter's battery: a producer pushing
/// buffers at the input clock and a consumer pulling at the output clock, directly or through
/// `feeding` and `fed_by`, whichever clock is due next running.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_TESTS_TEST_ASYNC_SIM_H
#define CATENAE_TESTS_TEST_ASYNC_SIM_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/async.h"
#include "catenae/chain.h"
#include "catenae/fed_by.h"
#include "catenae/feeding.h"
#include "catenae/gain.h"
#include "catenae/sample_format.h"

namespace catenae_test {

    namespace async_sim {

        constexpr double rate = 48000.0;

        /// What one run shows.
        struct outcome {
            double                locked_at; ///< seconds at the first report of track or quiet, or -1
            catenae::async_report end;       ///< the report at the end
            double                mean_ppm;  ///< the estimate averaged, frame-weighted, over the window
            double                low_ppm;   ///< the lowest estimate a pull reported in the window
            double                high_ppm;  ///< the highest
            double                breath;    ///< the farthest the backlog a pull saw was from the target, once locked
            std::size_t           starved;   ///< fed_by's starved frames after the first real one
        };

        /// The beat of `push`-frame buffers against the pulls at `ppm`, in seconds: push / (ppm rate).
        inline double beat_seconds(std::size_t push, double ppm) noexcept {
            return static_cast<double>(push) / (std::fabs(ppm) * 1e-6 * rate);
        }

        /// The backlog a pull reads: the ring's and the frames staged in the resampler.
        template <typename J>
        double backlog(const typename J::state& st) noexcept {
            return static_cast<double>(st.head - st.tail + st.resampler.staged_frames - st.resampler.staged_read);
        }

        /// `push`-frame buffers of a constant pushed at 48 kHz (1 + ppm 1e-6), pulls of `pulls` in
        /// turn at 48 kHz, for `seconds`; the estimate averaged over the last `average` seconds.
        template <typename J>
        outcome direct(const J& j, std::size_t push, const std::vector<std::size_t>& pulls, double ppm, double seconds,
                       double average) {
            using value       = typename J::sink_port::value_type;
            constexpr auto c  = J::sink_port::channels;
            auto           st = std::make_unique<typename J::state>(); // value-initialised: at rest
            value          level{};
            if constexpr (std::is_floating_point<value>::value) {
                level = static_cast<value>(0.5);
            }
            else {
                level = static_cast<value>(1) << (8 * sizeof(value) - 2); // half of full scale
            }
            const std::vector<value> in(push * c, level);
            std::vector<value>       out(*std::max_element(pulls.begin(), pulls.end()) * c);
            const double             in_rate = rate * (1.0 + ppm * 1e-6);
            outcome                  o{-1.0, {}, 0.0, 1e9, -1e9, 0.0, 0};
            double                   t_in = 0.0, t_out = 0.0, sum = 0.0, weight = 0.0;
            std::size_t              next = 0;
            while (t_out < seconds) {
                if (t_in <= t_out) {
                    static_cast<void>(j.push(*st, catenae::span<const value>(in.data(), in.size())));
                    t_in += static_cast<double>(push) / in_rate;
                    continue;
                }
                const std::size_t n = pulls[next++ % pulls.size()];
                if (o.locked_at >= 0.0) {
                    o.breath = std::max(o.breath, std::fabs(backlog<J>(*st) - static_cast<double>(J::target_frames)));
                }
                static_cast<void>(j.pull(*st, catenae::span<value>(out.data(), n * c)));
                t_out += static_cast<double>(n) / rate;
                const catenae::async_report r = j.report(*st);
                if (o.locked_at < 0.0
                    && (r.phase == catenae::async_phase::track || r.phase == catenae::async_phase::quiet)) {
                    o.locked_at = t_out;
                }
                if (t_out > seconds - average) {
                    sum += static_cast<double>(r.ppm) * static_cast<double>(n);
                    weight += static_cast<double>(n);
                    o.low_ppm  = std::min(o.low_ppm, static_cast<double>(r.ppm));
                    o.high_ppm = std::max(o.high_ppm, static_cast<double>(r.ppm));
                }
            }
            o.end      = j.report(*st);
            o.mean_ppm = sum / weight;
            return o;
        }

        /// The same through `feeding` (a unity gain) and `fed_by` (`chain`), `request` frames a
        /// request at the chain's output clock.
        template <std::size_t MaxRequest, typename J, typename C>
        outcome through(const J& j, const C& chain, std::size_t request, std::size_t push, double ppm, double seconds,
                        double average) {
            constexpr std::size_t c = J::sink_port::channels;
            using chain_t           = std::remove_cv_t<C>;
            auto shared             = std::make_unique<typename J::state>();
            auto st                 = std::make_unique<catenae::fed_by_state<chain_t>>();
            auto ws                 = std::make_unique<catenae::fed_by_workspace<chain_t, MaxRequest>>();
            reset(chain, *st);
            // In chunks of the junction's largest push: what one chunk writes, the junction takes.
            constexpr auto feed = catenae::with_chunk<J::largest_push>(catenae::gain<float, c>{1.0f, 0});
            using feed_t        = decltype(feed);
            auto fst            = std::make_unique<catenae::feeding_state<feed_t>>();
            auto fws            = std::make_unique<catenae::feeding_workspace<feed_t>>();
            feed.reset(*fst);
            const std::vector<float> in(push * c, 0.5f);
            // Room for twice the request, of which a span of the request is passed: inlined here,
            // GCC 13 reads a segmented stage's copy of a whole group as overflowing a request's worth.
            std::vector<float> out(2 * request * c);
            const double       in_rate  = rate * (1.0 + ppm * 1e-6);
            const double       out_rate = rate * chain_t::rate_ratio.up / chain_t::rate_ratio.down;
            outcome            o{-1.0, {}, 0.0, 1e9, -1e9, 0.0, 0};
            double             t_in = 0.0, t_out = 0.0, sum = 0.0, weight = 0.0;
            std::size_t        starved_first = 0;
            bool               real          = false;
            while (t_out < seconds) {
                if (t_in <= t_out) {
                    static_cast<void>(catenae::feeding(j, *shared, feed, *fst, *fws, catenae::span<const float>(in)));
                    t_in += static_cast<double>(push) / in_rate;
                    continue;
                }
                if (o.locked_at >= 0.0) {
                    o.breath =
                        std::max(o.breath, std::fabs(backlog<J>(*shared) - static_cast<double>(J::target_frames)));
                }
                static_cast<void>(
                    catenae::fed_by(j, *shared, chain, *st, *ws, catenae::span<float>(out.data(), request * c)));
                t_out += static_cast<double>(request) / out_rate;
                const catenae::async_report r = j.report(*shared);
                if (!real && r.phase != catenae::async_phase::filling) {
                    real          = true;
                    starved_first = st->starved;
                }
                if (o.locked_at < 0.0
                    && (r.phase == catenae::async_phase::track || r.phase == catenae::async_phase::quiet)) {
                    o.locked_at = t_out;
                }
                if (t_out > seconds - average) {
                    sum += static_cast<double>(r.ppm) * static_cast<double>(request);
                    weight += static_cast<double>(request);
                }
            }
            o.end      = j.report(*shared);
            o.mean_ppm = sum / weight;
            o.starved  = st->starved - starved_first;
            return o;
        }

        /// Locked within `by` seconds and at the end, no underrun, overrun or resync, the estimate
        /// within `within` ppm of `ppm`, and once locked the backlog within `range` of the target.
        inline ::testing::AssertionResult locks(const outcome& o, double ppm, double by, double within, double range) {
            const bool locked_end =
                o.end.phase == catenae::async_phase::track || o.end.phase == catenae::async_phase::quiet;
            if (o.locked_at < 0.0 || o.locked_at > by || !locked_end) {
                return ::testing::AssertionFailure()
                       << "locked at " << o.locked_at << " s, phase " << static_cast<unsigned>(o.end.phase);
            }
            if (o.end.underruns != 0 || o.end.overruns != 0 || o.end.resyncs != 0 || o.starved != 0) {
                return ::testing::AssertionFailure()
                       << o.end.underruns << " underruns, " << o.end.overruns << " overruns, " << o.end.resyncs
                       << " resyncs, " << o.starved << " frames starved";
            }
            if (o.breath > range) {
                return ::testing::AssertionFailure() << "the backlog " << o.breath << " frames from the target";
            }
            if (std::fabs(o.mean_ppm - ppm) > within) {
                return ::testing::AssertionFailure() << "estimate " << o.mean_ppm << " ppm for " << ppm;
            }
            return ::testing::AssertionSuccess() << "locked at " << o.locked_at << " s, estimate " << o.mean_ppm;
        }

    } // namespace async_sim

} // namespace catenae_test

#endif // CATENAE_TESTS_TEST_ASYNC_SIM_H
