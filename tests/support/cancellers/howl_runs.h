/// @file howl_runs.h
/// @brief What the guard's loop rows take of the detector's measurement: the harness's ceiling,
/// the detector's spec for a loop, and the burst oracle.
//
// Copyright 2026 Timothy Place
//
// Carried from MuTap's tests/support/howl_runs.h at c6ce7a7 (NOTICE.md), as much of it as the
// guard's loop rows need. The near end sits at unit RMS, not at a calibrated level, so the
// detector's absolute ceiling is placed 10 dB under the 40 dB rule; a deployment sets it from its
// own gain structure. The detector is the library's, `howl_detector<S, 1>`, which decides as
// MuTap's does on MuTap's signals (tests/test_howl_detector.cpp). The detector's loop period is not
// set here: the loop writes it into the canceller's design (feedback_loop.h). MuTap's runs of its
// detector alone, dry and in a loop, are its detector battery's, carried with the library's own
// detector, and its rows against a second detector are not carried.

#ifndef CATENAE_TESTS_SUPPORT_CANCELLERS_HOWL_RUNS_H
#define CATENAE_TESTS_SUPPORT_CANCELLERS_HOWL_RUNS_H

#include <cstddef>
#include <cstdint>
#include <vector>

#include "catenae/howl_detector.h"

namespace catenae_test {

    namespace cancellers {

        /// The harness's ceiling, dB over the unit near end: 10 dB under the 40 dB rule.
        inline constexpr double harness_ceiling_db = 30.0;

        /// Hops a burst reaches past the hop that made it: 0.5 s at hop 64.
        inline constexpr std::int64_t burst_reach = 375;

        /// The hop RMS of a burst: 20 dB over the unit near end.
        inline constexpr float burst_rms = 10.0F;


        /// The detector at MuTap's defaults, its ceiling the harness's.
        template <typename S>
        catenae::howl_detector_spec<S> harness_detector() {
            return catenae::howl_detector_spec<S>::defaults().with_ceiling_db(static_cast<S>(harness_ceiling_db));
        }


        /// The burst oracle: hop t lies within 0.5 s of a hop whose RMS reaches 10, so that a
        /// duck there coincides with a burst the loop itself made, not with the singer.
        inline std::vector<char> burst_oracle(const std::vector<float>& rms) {
            const std::size_t n = rms.size();
            std::vector<char> out(n, 0);
            std::int64_t      last = -1000000;
            for (std::size_t t = 0; t < n; ++t) {
                if (rms[t] >= burst_rms) {
                    last = static_cast<std::int64_t>(t);
                }
                out[t] = (static_cast<std::int64_t>(t) - last <= burst_reach) ? 1 : 0;
            }
            std::int64_t next = std::int64_t{1} << 40;
            for (std::size_t t = n; t-- > 0;) {
                if (rms[t] >= burst_rms) {
                    next = static_cast<std::int64_t>(t);
                }
                out[t] = static_cast<char>(out[t] | ((next - static_cast<std::int64_t>(t) <= burst_reach) ? 1 : 0));
            }
            return out;
        }

    } // namespace cancellers

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CANCELLERS_HOWL_RUNS_H
