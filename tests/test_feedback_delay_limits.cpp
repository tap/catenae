/// @file test_feedback_delay_limits.cpp
/// @brief The limits the feedback delay's card states, each measured on its output
/// (include/catenae/feedback_delay.h; docs/design/feedback_delay.md sections 3.4, 4.3, 4.4, 5 and 7).
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/dc_blocker.h"
#include "catenae/delay.h"
#include "catenae/feedback_delay.h"
#include "catenae/gain.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/floating_point.h"
#include "feedback_delay_support.h"

namespace {

    using catenae::dc_blocker;
    using catenae::delay_read;
    using catenae::feedback_delay;
    using catenae::feedback_delay_control;
    using catenae::feedback_delay_spec;
    using feedback_delay_support::runner;

    template <typename S>
    using unity = catenae::gain<S, 1>;

    template <typename S>
    feedback_delay_spec<S> spec(std::uint32_t frames, double fraction, std::uint32_t longest, std::uint32_t glide,
                                double feedback, double mix, std::uint32_t ramp) {
        return feedback_delay_spec<S>{
            frames, static_cast<S>(fraction), longest, glide, static_cast<S>(feedback), static_cast<S>(mix), ramp};
    }

    template <typename Stage, typename S>
    typename Stage::design_type design_of(const feedback_delay_spec<S>& s) {
        const auto d = Stage::design_type::from_spec(s);
        EXPECT_TRUE(d.has_value());
        return *d;
    }

    template <typename Stage, typename S, typename... Loop>
    Stage made(const feedback_delay_spec<S>& s, const Loop&... loop) {
        const auto d = Stage::design_type::from_spec(s);
        EXPECT_TRUE(d.has_value());
        return Stage(*d, loop...);
    }

    /// The read point after each frame of a glide from `from` to `to` over `g`, a frame a call,
    /// until it ends.
    template <typename S>
    std::vector<long double> glide_points(std::uint32_t from, std::uint32_t to, std::uint32_t g,
                                          std::uint32_t longest = 10000) {
        using stage     = feedback_delay<S, 1, delay_read::hermite, unity<S>>;
        const auto make = [&](std::uint32_t t) { return design_of<stage>(spec<S>(t, 0.0, longest, g, 0.0, 1.0, 0)); };
        runner<stage>            r(stage(make(from), unity<S>(S{1}, 0)));
        std::vector<long double> points{static_cast<long double>(from)};
        r.stage.set_design(make(to));
        S in = S{0}, out = S{0};
        do {
            r.run(&in, &out, 1, 1);
            points.push_back(r.position());
        } while (r.st->gliding != 0u);
        return points;
    }

    /// The frame after the last at which a glide from `from` to `to` over `g` frames is more than 10
    /// frames from its end, its points counted as `glide_points` counts them and none kept.
    template <typename S>
    double settled(std::uint32_t from, std::uint32_t to, std::uint32_t g) {
        using stage        = feedback_delay<S, 1, delay_read::hermite, unity<S>>;
        const auto    make = [&](std::uint32_t t) { return design_of<stage>(spec<S>(t, 0.0, 10000, g, 0.0, 1.0, 0)); };
        runner<stage> r(stage(make(from), unity<S>(S{1}, 0)));
        r.stage.set_design(make(to));
        S           in = S{0}, out = S{0};
        std::size_t n = 0, last = 0;
        do {
            r.run(&in, &out, 1, 1);
            ++n;
            if (std::fabs(r.position() - static_cast<long double>(to)) > 10.0L) {
                last = n;
            }
        } while (r.st->gliding != 0u);
        return static_cast<double>(last + 1);
    }


    /// The largest step of a path, in frames a frame, signed by the jump's direction.
    long double fastest(const std::vector<long double>& p) {
        long double most = 0.0L;
        for (std::size_t n = 1; n < p.size(); ++n) {
            most = std::max(most, std::fabs(p[n] - p[n - 1]));
        }
        return most;
    }


    // A glide's largest speed is K jump / G, K the discrete glide's at G: 2.70043 at 5, 2.42349 at
    // 10, 2.46459 at 20, 2.44117 at 50, 2.44299 at 100, 2.44213 at 480, 2.44211 at 4800, the same
    // in both formats, so the pitch it bends is 1 + K jump / G toward a shorter time.
    //
    // @relation(CAT-FEEDBACK-DELAY-017, scope=function)
    TEST(feedback_delay_limits, AGlidesLargestSpeedIsKJumpOverItsFrames) {
        const std::vector<std::pair<std::uint32_t, double>> k = {{5u, 2.70043},   {10u, 2.42349},  {20u, 2.46459},
                                                                 {50u, 2.44117},  {100u, 2.44299}, {480u, 2.44213},
                                                                 {4800u, 2.44211}};
        for (const auto& row : k) {
            const double f =
                static_cast<double>(fastest(glide_points<float>(2000, 3000, row.first))) * row.first / 1000.0;
            const double d =
                static_cast<double>(fastest(glide_points<double>(2000, 3000, row.first))) * row.first / 1000.0;
            EXPECT_NEAR(d, row.second, 6e-6) << row.first;
            EXPECT_NEAR(f, row.second, 2e-5) << row.first; // its words rounded in float
            // Toward a shorter time, the same speed.
            const double down =
                static_cast<double>(fastest(glide_points<double>(3000, 2000, row.first))) * row.first / 1000.0;
            EXPECT_NEAR(down, row.second, 6e-6) << row.first;
        }
    }

    // A lengthening glide of at least 100 frames and 2.443 times its jump never reads backward, nor
    // one of at least 5 frames and 2.71 times; one shorter does.
    //
    // @relation(CAT-FEEDBACK-DELAY-018, scope=function)
    TEST(feedback_delay_limits, ALengtheningGlideOfKTimesItsJumpNeverReadsBackward) {
        for (const auto& never : {std::pair<std::uint32_t, std::uint32_t>{1000u, 2443u},
                                  {40u, 100u},
                                  {100u, 271u},
                                  {1u, 5u},
                                  {2000u, 4886u}}) {
            EXPECT_LE(fastest(glide_points<double>(2000, 2000 + never.first, never.second)), 1.0L)
                << never.first << " over " << never.second;
            EXPECT_LE(fastest(glide_points<float>(2000, 2000 + never.first, never.second)), 1.0L)
                << never.first << " over " << never.second;
        }
        for (const auto& does : {std::pair<std::uint32_t, std::uint32_t>{1000u, 2440u}, {41u, 100u}, {1000u, 1000u}}) {
            EXPECT_GT(fastest(glide_points<double>(2000, 2000 + does.first, does.second)), 1.0L)
                << does.first << " over " << does.second;
        }
    }

    /// The power at f of x over its whole length, by Goertzel, against its whole power.
    double fraction_at(const std::vector<double>& x, double f) {
        const double w  = 2.0 * 3.14159265358979323846 * f;
        double       s1 = 0.0, s2 = 0.0, all = 0.0;
        for (const double v : x) {
            const double s = v + (2.0 * std::cos(w) * s1) - s2;
            s2             = s1;
            s1             = s;
            all += v * v;
        }
        const double re = s1 - (s2 * std::cos(w));
        const double im = s2 * std::sin(w);
        return (2.0 * ((re * re) + (im * im)) / static_cast<double>(x.size())) / all;
    }

    /// A tone of `tone` cycles a sample read at a speed `speed` by the time control: the output
    /// over 1000 frames, after the line has been filled at rest.
    template <typename S>
    std::vector<double> read_at_speed(double tone, double speed, std::uint32_t start) {
        using stage = feedback_delay<S, 1, delay_read::hermite, unity<S>, 32, feedback_delay_control::frames>;
        runner<stage>       r(made<stage>(spec<S>(start, 0.0, start + 64, 0, 0.0, 1.0, 0), unity<S>(S{1}, 0)));
        std::vector<S>      in(1), out(1), time(1);
        std::vector<double> got;
        const auto          x = [&](std::size_t n) {
            return static_cast<S>(std::sin(2.0 * 3.14159265358979323846 * tone * static_cast<double>(n)));
        };
        std::size_t n = 0;
        for (; n < start + 64; ++n) {
            in[0]   = x(n);
            time[0] = static_cast<S>(start);
            r.run(in.data(), out.data(), time.data(), 1, 1);
        }
        for (std::size_t k = 0; k < 1000; ++k, ++n) {
            in[0]   = x(n);
            time[0] = static_cast<S>(static_cast<double>(start) - ((speed - 1.0) * static_cast<double>(k)));
            r.run(in.data(), out.data(), time.data(), 1, 1);
            got.push_back(static_cast<double>(out[0]));
        }
        return got;
    }

    // A read moving at a playing speed s folds what the line holds above 0.5/s cycles a sample:
    // a tone of 0.2 at 2.6 lands at 0.48, at 4.0 at 0.2; one of 0.05 at 13.2 at 0.34, each with
    // its power; below the band nothing folds.
    //
    // @relation(CAT-FEEDBACK-DELAY-019, scope=function)
    TEST(feedback_delay_limits, AMovingReadFoldsWhatIsAboveHalfACycleOverItsSpeed) {
        struct row {
            double tone, speed, lands;
        };
        for (const row& r : {row{0.2, 2.6, 0.48}, row{0.2, 4.0, 0.2}, row{0.05, 13.2, 0.34}, row{0.03, 13.2, 0.396}}) {
            const auto start = static_cast<std::uint32_t>(std::ceil((r.speed - 1.0) * 1000.0)) + 200u;
            for (const bool single : {true, false}) {
                const auto out   = single ? read_at_speed<float>(r.tone, r.speed, start)
                                          : read_at_speed<double>(r.tone, r.speed, start);
                double     power = 0.0;
                for (const double v : out) {
                    power += v * v;
                }
                EXPECT_GE(fraction_at(out, r.lands), 0.99) << r.tone << " at " << r.speed;
                EXPECT_NEAR(10.0 * std::log10(power / 500.0), 0.0, 0.25) << r.tone << " at " << r.speed;
            }
        }
    }

    /// The last frame of an impulse's output above 1e-6, in double, mix 1, the time the longest.
    template <typename Stage, typename... Loop>
    std::size_t last_above(std::uint32_t time, double fb, std::size_t frames, const Loop&... loop) {
        runner<Stage>       r(made<Stage>(spec<double>(time, 0.0, time, 0, fb, 1.0, 0), loop...));
        std::vector<double> x(4096, 0.0);
        x[0]             = 1.0;
        std::size_t last = 0;
        for (std::size_t n = 0; n < frames; n += x.size()) {
            r.run(x.data(), x.data(), x.size(), 1);
            for (std::size_t i = 0; i < x.size(); ++i) {
                if (std::fabs(x[i]) > 1e-6) {
                    last = n + i;
                }
            }
            std::fill(x.begin(), x.end(), 0.0);
        }
        return last;
    }

    // The practical tail is outlasted by a negative or a small feedback below 1,000 frames over the
    // default loop, and by a loop stage's latency; tail_frames() covers both.
    //
    // @relation(CAT-FEEDBACK-DELAY-020, scope=function)
    TEST(feedback_delay_limits, ThePracticalTailIsOutlastedBelowAThousandFramesAndByALoopsLatency) {
        using blocked = feedback_delay<double, 1>;
        struct row {
            std::uint32_t time;
            double        fb;
            std::size_t   last;
        };
        for (const row& r : {row{33, 0.5, 3695}, row{33, -0.5, 8194}, row{33, -0.9, 10586}, row{100, -0.5, 8381},
                             row{400, -0.5, 9201}}) {
            const auto stage = made<blocked>(spec<double>(r.time, 0.0, r.time, 0, r.fb, 1.0, 0));
            const auto last  = last_above<blocked>(r.time, r.fb, 40000);
            EXPECT_EQ(last, r.last) << r.time << " " << r.fb;
            EXPECT_LE(last, stage.tail_frames());
            if (r.fb < 0.0) {
                EXPECT_GT(last, stage.practical_tail_frames()) << r.time << " " << r.fb;
            }
        }
        // At 1000 frames the practical tail holds.
        for (const double fb : {0.5, -0.5, 0.9, -0.9}) {
            const auto stage = made<blocked>(spec<double>(1000, 0.0, 1000, 0, fb, 1.0, 0));
            EXPECT_LE(last_above<blocked>(1000, fb, 200000), stage.practical_tail_frames()) << fb;
        }
        // A delay of 1000 frames in the loop outlasts it.
        using delayed = feedback_delay<double, 1, delay_read::hermite, catenae::delay<double, 1, 1000>>;
        const auto stage =
            made<delayed>(spec<double>(4800, 0.0, 4800, 0, 0.5, 1.0, 0), catenae::delay<double, 1, 1000>{});
        const auto last = last_above<delayed>(4800, 0.5, 140000, catenae::delay<double, 1, 1000>{});
        EXPECT_GT(last, stage.practical_tail_frames());
        EXPECT_LE(last, stage.tail_frames());
    }

    // A loop stage's latency adds to each repeat's period; a loop stage of gain above 1 has no
    // tail the card states, its repeats growing past it.
    //
    // @relation(CAT-FEEDBACK-DELAY-021, scope=function)
    TEST(feedback_delay_limits, ALoopsLatencyAddsToEachPeriodAndAGainAboveOneHasNoTail) {
        using delayed = feedback_delay<double, 1, delay_read::truncated, catenae::delay<double, 1, 50>>;
        runner<delayed> r(made<delayed>(spec<double>(100, 0.0, 100, 0, 0.5, 1.0, 0), catenae::delay<double, 1, 50>{}));
        std::vector<double> x(1000, 0.0);
        x[0] = 1.0;
        r.run(x.data(), x.data(), x.size(), 1);
        for (std::size_t n = 0; n < x.size(); ++n) {
            const double want = n == 100 ? 1.0 : (n == 250 ? 0.5 : (n == 400 ? 0.25 : (n == 550 ? 0.125 : 0.0)));
            EXPECT_EQ(x[n], n >= 700 ? x[n] : want) << n;
        }
        using loud = feedback_delay<double, 1, delay_read::truncated, unity<double>>;
        runner<loud>        l(made<loud>(spec<double>(100, 0.0, 100, 0, 0.9, 1.0, 0), unity<double>(1.5, 0)));
        const std::size_t   tail = l.stage.tail_frames();
        std::vector<double> y(1, 1.0); // an impulse, then silence
        y.resize(tail + 500, 0.0);
        l.run(y.data(), y.data(), y.size(), 1);
        double after = 0.0;
        for (std::size_t n = tail; n < y.size(); ++n) {
            after = std::max(after, std::fabs(y[n]));
        }
        EXPECT_GT(after, 1.0e6);
    }

    // A value that is not finite stays in the line until a reset, at mixes and feedbacks of 0 and
    // 0.5: the output is not finite on its frame and on every frame after its second period; a
    // reset makes it finite again.
    //
    // @relation(CAT-FEEDBACK-DELAY-022, scope=function)
    TEST(feedback_delay_limits, ANonFiniteInputStaysUntilAReset) {
        using stage = feedback_delay<float, 1>;
        for (const float fb : {0.0f, 0.5f}) {
            for (const float mix : {0.0f, 0.5f}) {
                runner<stage> r(
                    made<stage>(spec<float>(4800, 0.0, 9600, 0, static_cast<double>(fb), static_cast<double>(mix), 0)));
                std::vector<float> x(64);
                std::size_t        first = 0, finite_after = 0;
                bool               seen = false;
                for (std::size_t k = 0; k < 400; ++k) {
                    std::fill(x.begin(), x.end(), 0.0f);
                    if (k == 10) {
                        x[0] = std::numeric_limits<float>::quiet_NaN();
                    }
                    r.run(x.data(), x.data(), x.size(), 1);
                    for (std::size_t i = 0; i < x.size(); ++i) {
                        const std::size_t n = (k * 64) + i;
                        if (std::isnan(x[i]) && !seen) {
                            seen  = true;
                            first = n;
                        }
                        else if (seen && !std::isnan(x[i])) {
                            finite_after = n;
                        }
                    }
                }
                EXPECT_EQ(first, 640u) << fb << " " << mix;
                EXPECT_LT(finite_after, 640u + (2u * 4800u)) << fb << " " << mix;
                r.reset();
                std::fill(x.begin(), x.end(), 0.25f);
                r.run(x.data(), x.data(), x.size(), 1);
                EXPECT_TRUE(std::all_of(x.begin(), x.end(), [](float v) { return std::isfinite(v); }));
            }
        }
    }

    // Without flush-to-zero the default loop's state settles on a subnormal after a burst, and the
    // line takes subnormals from it; with it, both fall to 0.
    //
    // @relation(CAT-FEEDBACK-DELAY-023, scope=function)
    TEST(feedback_delay_limits, WithoutFlushToZeroItsLoopSettlesOnASubnormal) {
        if constexpr (catenae::detail::k_subnormal_control<float>) {
            for (const bool on : {false, true}) {
                if (catenae::detail::k_audit_level && on != (CATENAE_FLUSH_TO_ZERO != 0)) {
                    continue; // at audit the stage checks the build's setting
                }
                const catenae_test::flush_to_zero_scope scope(on);
                using stage = feedback_delay<float, 2>;
                runner<stage>      r(made<stage>(spec<float>(480, 0.0, 480, 0, 0.5, 0.5, 0)));
                std::vector<float> x(128);
                std::uint32_t      seed = 1u;
                for (std::size_t k = 0; k < 3000; ++k) {
                    for (float& v : x) {
                        v = k < 10 ? static_cast<float>(feedback_delay_support::noise(seed)) : 0.0f;
                    }
                    r.run(x.data(), x.data(), 64, 2);
                }
                const float y = r.st->loop.y1[0];
                if (on) {
                    EXPECT_EQ(std::fpclassify(y), FP_ZERO);
                }
                else {
                    EXPECT_EQ(std::fpclassify(y), FP_SUBNORMAL);
                }
            }
        }
    }

    // A float time resolves to its ulp, 2^-7 frames from 2^16 frames: a control a half ulp past is
    // the control itself; and a float glide comes within 1 % on frame G + 1 within G times 2.3e-9
    // of itself.
    //
    // @relation(CAT-FEEDBACK-DELAY-024, scope=function)
    TEST(feedback_delay_limits, AFloatTimeResolvesToItsUlp) {
        EXPECT_EQ(static_cast<double>(std::nextafter(65536.0f, 1e9f) - 65536.0f), 1.0 / 128.0);
        EXPECT_EQ(static_cast<double>(std::nextafter(65535.0f, 1e9f) - 65535.0f), 1.0 / 256.0);
        using stage = feedback_delay<float, 1, delay_read::linear, unity<float>, 32, feedback_delay_control::frames>;
        // 66,000 frames a buffer of 1,000 at a time, the last 464 kept: a board's memory holds the
        // line and no more.
        const auto with = [](double t) {
            runner<stage>      r(made<stage>(spec<float>(65536, 0.0, 65600, 0, 0.0, 1.0, 0), unity<float>(1.0f, 0)));
            std::vector<float> in(1000), out(in.size()), time(in.size(), static_cast<float>(t)), last;
            for (std::size_t b = 0; b < 66; ++b) {
                for (std::size_t n = 0; n < in.size(); ++n) {
                    in[n] = static_cast<float>(std::sin(0.3 * static_cast<double>((b * in.size()) + n)));
                }
                r.run(in.data(), out.data(), time.data(), in.size(), 1);
            }
            last.assign(out.begin() + 536, out.end());
            return last;
        };
        const auto at   = with(65536.0);
        const auto half = with(65536.0 + (1.0 / 256.0));
        const auto ulp  = with(65536.0 + (1.0 / 128.0));
        EXPECT_TRUE(feedback_delay_support::same_bits(at, half));
        EXPECT_FALSE(feedback_delay_support::same_bits(at, ulp));
        // A float glide's settling against double's.
#if defined(CATENAE_TEST_EMULATED)
        const std::vector<std::uint32_t> glides = {4800, 65536};
#else
        const std::vector<std::uint32_t> glides = {4800, 65536, 1u << 20u};
#endif
        for (const std::uint32_t g : glides) {
            const double f    = settled<float>(2000, 3000, g);
            const double d    = settled<double>(2000, 3000, g);
            const double want = static_cast<double>(g) + 1.0;
            EXPECT_LE(std::fabs(d - want), 1.0) << g;
            EXPECT_LE(std::fabs(f - want), (static_cast<double>(g) * 2.3e-9 * want) + 1.0) << g;
        }
    }

} // namespace
