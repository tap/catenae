/// @file test_multitap_limits.cpp
/// @brief The limits the multitap's card states, each measured on its output
/// (include/catenae/multitap.h; docs/design/taps.md sections 4.4 and 4.7).
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/mix.h"
#include "catenae/multitap.h"
#include "catenae_test/check_trap.h"
#include "multitap_support.h"

namespace {

    using catenae::delay_read;
    using catenae::multitap;
    using catenae::tap_time;
    using multitap_support::design;
    using multitap_support::runner;

    constexpr double k_pi = 3.14159265358979323846;

    /// One tap of `Read` at `from` frames, sent to `to` at `glide` frames on frame `at` of a tone of
    /// `tone` cycles a frame, a frame a call until it rests: from frame `at`, each frame's index from
    /// `at`, output and the point it was read at, handed to `each` as they come, so no target holds
    /// them all.
    template <typename S, delay_read Read, typename Each>
    void glide_on_a_tone(std::uint32_t from, std::uint32_t to, std::uint32_t glide, std::uint32_t longest, double tone,
                         std::size_t at, Each&& each) {
        using stage_type = multitap<S, 1, 1, Read>;
        runner<stage_type> r(stage_type(design<S, 1, Read>({{{from, S{0}}}}, longest, glide)));
        for (std::size_t n = 0;; ++n) {
            if (n == at) {
                r.stage.set_design(design<S, 1, Read>({{{to, S{0}}}}, longest, glide));
            }
            const long double p  = r.position(0);
            const S           in = static_cast<S>(std::sin(2.0 * k_pi * tone * static_cast<double>(n)));
            S                 y  = S{0};
            r.run(&in, &y, 1);
            if (n >= at) {
                each(n - at, static_cast<double>(y), p);
                if (r.st->taps[0].gliding == 0u) {
                    return;
                }
            }
        }
    }


    /// Signal to error, in dB, of a tap gliding from 2,000 to 4,000 frames over 9,600 on a tone of
    /// `tone`, against the tone read exactly at each frame's point, over the frames it moves faster
    /// than 0.05 frames a frame.
    template <typename S, delay_read Read>
    double moving_read_snr(double tone) {
        double      signal = 0.0, error = 0.0;
        long double before = 0.0L;
        glide_on_a_tone<S, Read>(2000, 4000, 9600, 4100, tone, 5000, [&](std::size_t k, double y, long double p) {
            const long double step = std::fabs(p - before);
            before                 = p;
            if (k == 0 || step <= 0.05L) {
                return; // its approach, where the fraction barely moves, measures a fixed filter
            }
            const long double n    = static_cast<long double>(5000 + k);
            const double      want = static_cast<double>(
                std::sin(2.0L * static_cast<long double>(k_pi) * static_cast<long double>(tone) * (n - p)));
            signal += want * want;
            error += (y - want) * (y - want);
        });
        return 10.0 * std::log10(signal / error);
    }

    // A read that moves has the feedback delay's error: on a tone of 0.01 cycles a frame, 28.8 dB
    // truncated, 68.9 linear and 110.9 Hermite, against the tone read exactly at its point, wherever
    // it moves faster than 0.05 frames a frame; its approach to its goal, where the fraction barely
    // moves, is a fixed filter's.
    //
    // @relation(CAT-MULTITAP-012, scope=function)
    TEST(multitap_limits, AMovingReadHasTheFeedbackDelaysError) {
        EXPECT_NEAR((moving_read_snr<double, delay_read::truncated>(0.01)), 28.8, 0.2);
        EXPECT_NEAR((moving_read_snr<double, delay_read::linear>(0.01)), 68.9, 0.2);
        EXPECT_NEAR((moving_read_snr<double, delay_read::hermite>(0.01)), 110.9, 0.2);
        EXPECT_NEAR((moving_read_snr<float, delay_read::linear>(0.01)), 68.9, 0.2);
    }

    /// The power at f of x over its whole length, by Goertzel, against its whole power.
    double fraction_at(const double* x, std::size_t n, double f) {
        const double w  = 2.0 * k_pi * f;
        double       s1 = 0.0, s2 = 0.0, all = 0.0;
        for (std::size_t i = 0; i < n; ++i) {
            const double s = x[i] + (2.0 * std::cos(w) * s1) - s2;
            s2             = s1;
            s1             = s;
            all += x[i] * x[i];
        }
        const double re = s1 - (s2 * std::cos(w));
        const double im = s2 * std::sin(w);
        return (2.0 * ((re * re) + (im * im)) / static_cast<double>(n)) / all;
    }

    /// A tone of `tone` read through a glide from 24,000 to 4,000 frames over 20,000, in the 256
    /// frames around its fastest: the playing speed there, and the fraction of the output's power at
    /// the tone's alias f s folded into [0, 0.5]. The glide is run twice, to find its fastest frame
    /// and then to keep the frames around it.
    void fold_at_fastest(double tone, double& speed, double& at_alias, double& alias) {
        std::size_t fastest = 1;
        long double most = 0.0L, before = 0.0L;
        glide_on_a_tone<double, delay_read::hermite>(24000, 4000, 20000, 24100, tone, 30000,
                                                     [&](std::size_t k, double, long double p) {
                                                         if (k == 1 || (k > 1 && before - p > most)) {
                                                             fastest = k;
                                                             most    = before - p;
                                                         }
                                                         before = p;
                                                     });
        const std::size_t        first = fastest - 128;
        std::vector<double>      out(256);
        std::vector<long double> points(257);
        glide_on_a_tone<double, delay_read::hermite>(24000, 4000, 20000, 24100, tone, 30000,
                                                     [&](std::size_t k, double y, long double p) {
                                                         if (k >= first && k <= first + 256) {
                                                             points[k - first] = p;
                                                         }
                                                         if (k >= first && k < first + 256) {
                                                             out[k - first] = y;
                                                         }
                                                     });
        speed               = 1.0 + static_cast<double>((points[0] - points[256]) / 256.0L);
        const double played = tone * speed;
        alias               = std::fabs(played - std::round(played));
        at_alias            = fraction_at(out.data(), 256, alias);
    }

    // A read moving at a playing speed s folds what the line holds above 0.5/s cycles a frame: a
    // shortening glide of 20,000 frames over 20,000 plays at 3.44 at its fastest, so a tone of 0.2
    // lands at 0.31, and one of 0.1 at 0.344 unfolded, each with its power.
    //
    // @relation(CAT-MULTITAP-013, scope=function)
    TEST(multitap_limits, AMovingReadFoldsWhatIsAboveHalfACycleOverItsSpeed) {
        double speed = 0.0, at_alias = 0.0, alias = 0.0;
        fold_at_fastest(0.2, speed, at_alias, alias);
        EXPECT_NEAR(speed, 1.0 + (2.442 * 20000.0 / 20000.0), 0.01);
        EXPECT_NEAR(alias, 0.312, 0.005);
        EXPECT_GE(at_alias, 0.9);
        fold_at_fastest(0.1, speed, at_alias, alias);
        EXPECT_NEAR(alias, 0.344, 0.005);
        EXPECT_GE(at_alias, 0.9);
    }

    /// The largest step of a glide's points, in frames a frame.
    template <typename S>
    long double fastest_step(std::uint32_t from, std::uint32_t to, std::uint32_t glide) {
        long double most = 0.0L, before = 0.0L;
        glide_on_a_tone<S, delay_read::hermite>(from, to, glide, 10000, 0.0, 10000,
                                                [&](std::size_t k, double, long double p) {
                                                    if (k > 0) {
                                                        most = std::max(most, std::fabs(p - before));
                                                    }
                                                    before = p;
                                                });
        return most;
    }

    // A glide that lengthens a time by more than `glide_frames` / 2.44 reads backward for part of
    // it: its point steps by more than a frame a frame; one of 2.443 times its jump does not.
    //
    // @relation(CAT-MULTITAP-014, scope=function)
    TEST(multitap_limits, ALengtheningGlideOfMoreThanItsFramesOver244ReadsBackward) {
        EXPECT_LE((fastest_step<double>(2000, 3000, 2443)), 1.0L);
        EXPECT_LE((fastest_step<float>(2000, 3000, 2443)), 1.0L);
        EXPECT_LE((fastest_step<double>(2000, 2040, 100)), 1.0L);
        EXPECT_GT((fastest_step<double>(2000, 3000, 2440)), 1.0L);
        EXPECT_GT((fastest_step<double>(2000, 2041, 100)), 1.0L);
        EXPECT_GT((fastest_step<float>(2000, 3000, 1000)), 1.0L);
    }

    /// One Hermite tap at 0.37 from `from` to `to` over `glide`, a frame a call: the frames to its rest,
    /// and its distance from its goal `glide + 1` frames in, of the jump.
    template <typename S>
    std::size_t settles(std::uint32_t from, std::uint32_t to, std::uint32_t glide, double& left) {
        using stage_type = multitap<S, 1, 1>;
        const auto make  = [&](std::uint32_t t) {
            return design<S, 1, delay_read::hermite>({{{t, static_cast<S>(0.37)}}}, 9600, glide);
        };
        runner<stage_type> r(stage_type(make(from)));
        r.stage.set_design(make(to));
        S in = S{0}, out = S{0};
        for (std::size_t n = 1;; ++n) {
            r.run(&in, &out, 1);
            if (n == glide + 1u) {
                left = std::fabs(static_cast<double>(r.position(0)) - (to + 0.37)) / std::fabs(1.0 * to - from);
            }
            if (r.st->taps[0].gliding == 0u) {
                return n;
            }
        }
    }

    // A tap comes within 1 % of its goal on the frame after its `glide_frames`, and stays gliding,
    // and costs as such, for 3.56 to 3.94 times as long: 1,893 frames at 480, 17,757 at 4,800 and
    // 170,857 at 48,000.
    //
    // @relation(CAT-MULTITAP-015, scope=function)
    TEST(multitap_limits, AGlideRunsForThreeAndAHalfToFourTimesItsFrames) {
        struct row {
            std::uint32_t from, to, glide;
            std::size_t   rests;
            double        times;
        };
        for (const row& g : {row{9000, 1000, 480, 1893, 3.94}, row{4000, 6000, 4800, 17757, 3.70},
                             row{4000, 6000, 48000, 170857, 3.56}}) {
            double            left  = 1.0;
            const std::size_t rests = settles<float>(g.from, g.to, g.glide, left);
            EXPECT_EQ(rests, g.rests) << g.glide;
            EXPECT_NEAR(static_cast<double>(rests) / g.glide, g.times, 0.005) << g.glide;
            EXPECT_LE(left, 0.01 * (1.0 + 1e-3)) << g.glide; // float's words, rounded, slow it
            static_cast<void>(settles<double>(g.from, g.to, g.glide, left));
            EXPECT_LE(left, 0.01) << g.glide;
        }
    }

    /// One tap's own corner: a Hermite tap in double from 9,000 to 3,000 frames at `first`, then
    /// `after` frames in 3,001 at `second`.
    void corner(std::uint32_t first, std::uint32_t second, std::size_t after, double& lowest, std::size_t& pinned,
                std::size_t& rested) {
        using stage_type = multitap<double, 1, 1>;
        const auto make  = [](std::uint32_t t, std::uint32_t g) {
            return design<double, 1, delay_read::hermite>({{{t, 0.0}}}, 9600, g);
        };
        runner<stage_type> r(stage_type(make(9000, first)));
        double             in = 0.25, out = 0.0;
        lowest = 1e30;
        pinned = rested = 0;
        r.stage.set_design(make(3000, first));
        for (std::size_t n = 0; n < 4000000u && rested == 0; ++n) {
            if (n == after) {
                r.stage.set_design(make(3001, second));
            }
            r.run(&in, &out, 1);
            const double at = static_cast<double>(r.position(0));
            lowest          = std::min(lowest, at);
            pinned += at < 1.0 ? 1u : 0u;
            if (n >= after && r.st->taps[0].gliding == 0u) {
                rested = n + 1 - after;
            }
        }
    }

    // A new length in the middle of a tap's own glide carries its speed into the long glide and its
    // point past the line's end, where the tap reads at its least time until the point returns.
    //
    // @relation(CAT-MULTITAP-016, scope=function)
    TEST(multitap_limits, ANewLengthMidGlideCanPinATapAtItsLeast) {
        struct row {
            std::uint32_t first, second;
            std::size_t   after;
            double        lowest;
            std::size_t   pinned, rested;
        };
        const std::vector<row> rows = {
            row{480, 4800, 72, -2052.8, 1520, 19348},
            row{4800, 5000, 723, 3001.0, 0, 18559},
#if !defined(CATENAE_TEST_EMULATED) // 200,000 and 1.9 million frames: the hosts alone
            row{1000, 48000, 142, -32605.6, 36673, 200030},
            row{4800, 480000, 723, -74969.2, 437093, 1919051},
#endif
        };
        for (const row& c : rows) {
            double      lowest = 0.0;
            std::size_t pinned = 0, rested = 0;
            corner(c.first, c.second, c.after, lowest, pinned, rested);
            EXPECT_NEAR(lowest, c.lowest, 0.05) << c.first << " then " << c.second;
            EXPECT_EQ(pinned, c.pinned) << c.first << " then " << c.second;
            EXPECT_EQ(rested, c.rested) << c.first << " then " << c.second;
        }
    }

    /// The least power, in dB, of a tap's constant output panned by `mix<double, 1, 2>` from `from` to
    /// `to` over 960 frames.
    double least_power_db(const std::array<double, 2>& from, const std::array<double, 2>& to) {
        using tap_type = multitap<double, 1, 1>;
        using pan_type = catenae::mix<double, 1, 2>;
        runner<tap_type>             r(tap_type(design<double, 1, delay_read::hermite>({{{10, 0.0}}}, 10, 0)));
        pan_type                     pan(catenae::mix_design<double, 1, 2>{{from[0], from[1]}, 960});
        typename pan_type::state     ps{};
        typename pan_type::workspace pw{};
        catenae::stage_traits<pan_type>::reset(pan, ps);
        std::vector<double> in(64, 1.0), tapped(64), out(128);
        r.run(in.data(), tapped.data(), 64);
        static_cast<void>(pan.run(ps, pw, catenae::span<const double>(tapped.data() + 32, 32),
                                  catenae::span<double>(out.data(), 64)));
        pan.set_design(catenae::mix_design<double, 1, 2>{{to[0], to[1]}, 960});
        double least = 1e30;
        for (std::size_t k = 0; k < 1000 / 32; ++k) {
            r.run(in.data(), tapped.data(), 32);
            static_cast<void>(
                pan.run(ps, pw, catenae::span<const double>(tapped.data(), 32), catenae::span<double>(out.data(), 64)));
            for (std::size_t n = 0; n < 32; ++n) {
                least = std::min(least, (out[2 * n] * out[2 * n]) + (out[(2 * n) + 1] * out[(2 * n) + 1]));
            }
        }
        return 10.0 * std::log10(least);
    }

    // `mix` after it ramps coefficients, not a pan: a pan across two channels dips 3.01 dB at its
    // middle, and from the centre to a side 0.69 dB.
    //
    // @relation(CAT-MULTITAP-017, scope=function)
    TEST(multitap_limits, AMixAfterItRampsCoefficientsNotAPan) {
        const double c = std::sqrt(0.5);
        EXPECT_NEAR(least_power_db({1.0, 0.0}, {0.0, 1.0}), -3.01, 0.005);
        EXPECT_NEAR(least_power_db({c, c}, {1.0, 0.0}), -0.69, 0.005);
    }

    // A value that is not finite reaches each tap at its time and leaves the line after the tail:
    // no reset is needed.
    //
    // @relation(CAT-MULTITAP-018, scope=function)
    TEST(multitap_limits, ANonFiniteInputLeavesAfterTheTail) {
        using stage_type = multitap<float, 1, 2>;
        runner<stage_type> r(
            stage_type(design<float, 2, delay_read::hermite>({{{4800, 0.0f}, {100, 0.5f}}}, 9600, 480)));
        const std::size_t  tail = r.stage.tail_frames();
        std::vector<float> x(64), y(128);
        std::size_t        first = 0, last = 0;
        for (std::size_t k = 0; k * 64 < 640 + tail + 640; ++k) {
            std::fill(x.begin(), x.end(), 0.25f);
            if (k == 10) {
                x[0] = std::numeric_limits<float>::quiet_NaN();
            }
            if (k == 20) { // a glide passing over it
                r.stage.set_design(design<float, 2, delay_read::hermite>({{{4800, 0.0f}, {9000, 0.5f}}}, 9600, 480));
            }
            r.run(x.data(), y.data(), x.size());
            for (std::size_t i = 0; i < 64; ++i) {
                const std::size_t n = (k * 64) + i;
                if (std::isnan(y[2 * i]) && first == 0) {
                    first = n;
                }
                if (std::isnan(y[2 * i]) || std::isnan(y[(2 * i) + 1])) {
                    last = n;
                }
            }
        }
        EXPECT_EQ(first, 640u + 4800u - 1u); // its frame weighed by 0 is NaN still
        EXPECT_LT(last, 640u + tail);
        EXPECT_GE(last, 640u + 4800u + 2u);
    }

} // namespace
