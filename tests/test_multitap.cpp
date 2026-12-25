/// @file test_multitap.cpp
/// @brief The multitap: its designer, its design by value, its ports, its line, each tap at rest
/// against `delay_line`, the hold, a design taken up, a gliding tap against `feedback_delay`, the two
/// orders, its latency and tail, and the generic harness over it and its holders
/// (include/catenae/multitap.h; docs/design/taps.md section 4).
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/dc_blocker.h"
#include "catenae/delay_line.h"
#include "catenae/feedback_delay.h"
#include "catenae/gain.h"
#include "catenae/multitap.h"
#include "catenae/named.h"
#include "catenae/parallel.h"
#include "catenae/steady.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/harness.h"
#include "feedback_delay_support.h"
#include "multitap_support.h"

namespace {

    using catenae::delay_line;
    using catenae::delay_line_design;
    using catenae::delay_read;
    using catenae::multitap;
    using catenae::multitap_design;
    using catenae::multitap_spec;
    using catenae::status;
    using catenae::tap_time;
    using multitap_support::design;
    using multitap_support::noise;
    using multitap_support::noise_source;
    using multitap_support::read_without_ring;
    using multitap_support::runner;
    using multitap_support::same;

    struct pattern {};

    /// A design made: what `verdict` gives where `from_spec()` gives no status.
    constexpr int made    = 0;
    constexpr int invalid = static_cast<int>(status::invalid_argument);
    constexpr int range   = static_cast<int>(status::out_of_range);

    /// The status `from_spec()` gives one tap of `t` at `longest` and `glide`, as its code, or
    /// `made` and the fraction it kept.
    template <typename S, delay_read Read>
    int verdict(tap_time<S> t, std::uint32_t longest, std::uint32_t glide, S* kept = nullptr) {
        const auto d = multitap_design<S, 1, Read>::from_spec({{{t}}, longest, glide});
        if (!d.has_value()) {
            return static_cast<int>(d.error());
        }
        if (kept != nullptr) {
            *kept = d->time(0).fraction;
        }
        return made;
    }


    // The designer accepts what both stages' designers accept, refuses as `feedback_delay`'s does
    // with its statuses, and accepts and drops a truncated read's fraction.
    //
    // @relation(CAT-MULTITAP-001, scope=function)
    TEST(multitap, ItsDesignerRefusesAsTheFeedbackDelaysDoes) {
        using hermite      = multitap_design<float, 1, delay_read::hermite>;
        using truncated    = multitap_design<float, 1, delay_read::truncated>;
        const float    nan = std::numeric_limits<float>::quiet_NaN();
        constexpr auto H   = delay_read::hermite;
        constexpr auto T   = delay_read::truncated;
        constexpr auto L   = delay_read::linear;
        EXPECT_EQ(hermite::least_frames, 1u);
        EXPECT_EQ(truncated::least_frames, 0u);
        EXPECT_EQ((multitap_design<float, 1, L>::least_frames), 0u);
        EXPECT_EQ((verdict<float, H>({0, 0.0f}, 1000, 0)), range);
        EXPECT_EQ((verdict<float, H>({1, 0.0f}, 1000, 0)), made);
        EXPECT_EQ((verdict<float, T>({0, 0.0f}, 1000, 0)), made);
        EXPECT_EQ((verdict<float, L>({0, 0.5f}, 1000, 0)), made);
        EXPECT_EQ((verdict<float, H>({1001, 0.0f}, 1000, 0)), range);
        EXPECT_EQ((verdict<float, H>({500, 1.0f}, 1000, 0)), invalid);
        EXPECT_EQ((verdict<float, H>({500, nan}, 1000, 0)), invalid);
        EXPECT_EQ((verdict<float, H>({500, -0.5f}, 1000, 0)), invalid);
        EXPECT_EQ((verdict<float, H>({1000, 0.37f}, 1000, 0)), range);
        EXPECT_EQ((verdict<float, H>({1000, 0.0f}, 1000, 0)), made);
        float kept = 1.0f;
        EXPECT_EQ((verdict<float, T>({500, 0.37f}, 1000, 0, &kept)), made);
        EXPECT_TRUE(same(kept, 0.0f));
        EXPECT_EQ((verdict<float, T>({1000, 0.37f}, 1000, 0)), made);
        EXPECT_EQ((verdict<float, T>({500, 1.0f}, 1000, 0)), invalid);
        EXPECT_EQ((verdict<float, H>({500, 0.0f}, 1000, 1u << 24u)), made);
        EXPECT_EQ((verdict<float, H>({500, 0.0f}, 1000, (1u << 24u) + 1u)), range);
        EXPECT_EQ(hermite::most_frames, 0x7FFFFFFFu - 2u);
        EXPECT_EQ(truncated::most_frames, 0x7FFFFFFFu);
        EXPECT_EQ((verdict<float, H>({500, 0.0f}, hermite::most_frames, 0)), made);
        EXPECT_EQ((verdict<float, H>({500, 0.0f}, hermite::most_frames + 1u, 0)), range);
        EXPECT_EQ((verdict<double, H>({500, 0.25}, 1000, 0)), made);
        // One tap refused refuses the design.
        multitap_spec<float, 3> spec{};
        EXPECT_TRUE((multitap_design<float, 3, H>::from_spec(spec).has_value()));
        spec.taps[1].fraction = 1.0f;
        EXPECT_EQ((multitap_design<float, 3, H>::from_spec(spec).error()), status::invalid_argument);
        // A setter for each member, and the spec still an aggregate.
        constexpr auto set = multitap_spec<float, 2>{}
                                 .with_taps({{{10, 0.5f}, {20, 0.0f}}})
                                 .with_longest_frames(30)
                                 .with_glide_frames(480);
        static_assert(set.taps[0].frames == 10 && set.taps[1].frames == 20 && set.longest_frames == 30
                          && set.glide_frames == 480,
                      "each by name");
        static_assert(std::is_aggregate<multitap_spec<float, 2>>::value, "an aggregate");
        // The stage's own from_spec(): the design's, or its status.
        EXPECT_TRUE((multitap<float, 2, 3>::from_spec(multitap_spec<float, 3>{}).has_value()));
        EXPECT_EQ((multitap<float, 2, 3>::from_spec(spec).error()), status::invalid_argument);
    }

    // A design is its spec and the glide's words and nothing else: 512 bytes at 62 taps in float and
    // 504 at 30 in double, a configuration by value; its words are the shared designer's.
    //
    // @relation(CAT-MULTITAP-002, scope=function)
    TEST(multitap, ItsDesignIsItsSpecAndTheGlidesWords) {
        EXPECT_EQ((sizeof(multitap_design<float, 62, delay_read::hermite>)), 512u);
        EXPECT_EQ((sizeof(multitap_design<double, 30, delay_read::hermite>)), 504u);
        EXPECT_EQ((sizeof(multitap_design<float, 8, delay_read::truncated>)), 80u);
        EXPECT_EQ((sizeof(multitap_design<double, 8, delay_read::linear>)), 152u);
        EXPECT_TRUE((std::is_trivially_copyable<multitap<float, 1, 62>>::value));
        EXPECT_TRUE((std::is_trivially_copyable<multitap<double, 2, 30>>::value));
        EXPECT_EQ((sizeof(multitap<float, 1, 62>)), 512u);
        const auto d = design<double, 2, delay_read::hermite>({{{123, 0.25}, {456, 0.5}}}, 1000, 480);
        EXPECT_EQ(d.time(0).frames, 123u);
        EXPECT_EQ(d.time(1).fraction, 0.5);
        EXPECT_EQ(d.longest_frames(), 1000u);
        EXPECT_EQ(d.glide_frames(), 480u);
        const auto words = catenae::detail::glide_of(480u, 0.0);
        EXPECT_TRUE(same(d.glide().decay, words.decay));
        EXPECT_TRUE(same(d.glide().pull, words.pull));
        EXPECT_EQ(d.spec().taps[1].frames, 456u);
        // The stage holds it and gives it back; set_design() replaces it.
        multitap<double, 1, 2> stage(d);
        EXPECT_EQ(stage.design().time(0).frames, 123u);
        stage.set_design(design<double, 2, delay_read::hermite>({{{7, 0.0}, {8, 0.0}}}, 10, 0));
        EXPECT_EQ(stage.design().longest_frames(), 10u);
    }

    // Channel t Ch + c is tap t's channel c: three taps of a stereo input, each channel its own.
    //
    // @relation(CAT-MULTITAP-003, scope=function)
    TEST(multitap, ChannelTChPlusCIsTapTsChannelC) {
        using stage_type = multitap<float, 2, 3, delay_read::truncated>;
        static_assert(stage_type::input_port::channels == 2, "two in");
        static_assert(stage_type::output_port::channels == 6, "taps by channels out");
        static_assert(!stage_type::is_in_place, "not in place");
        static_assert(std::is_same<typename stage_type::output_port::value_type, float>::value, "its format");
        runner<stage_type> r(stage_type(design<float, 3, delay_read::truncated>({{{5, 0}, {0, 0}, {17, 0}}}, 20, 0)));
        const std::size_t  frames = 100;
        std::vector<float> in(frames * 2), out(frames * 6);
        for (std::size_t n = 0; n < frames; ++n) {
            in[n * 2]       = static_cast<float>(n + 1);
            in[(n * 2) + 1] = -static_cast<float>(n + 1);
        }
        r.run(in.data(), out.data(), frames);
        const std::size_t time[3] = {5, 0, 17};
        for (std::size_t n = 0; n < frames; ++n) {
            for (std::size_t t = 0; t < 3; ++t) {
                const float want = n >= time[t] ? static_cast<float>(n + 1 - time[t]) : 0.0f;
                EXPECT_EQ(out[(n * 6) + (t * 2)], want) << n << " " << t;
                EXPECT_EQ(out[(n * 6) + (t * 2) + 1], -want) << n << " " << t;
            }
        }
    }

    // Its line is `delay_line`'s size for the longest time and `Chunk - 1` frames, whatever the
    // count of taps; a reset empties it and brings every tap to rest at its design's time.
    //
    // @relation(CAT-MULTITAP-004, scope=function)
    TEST(multitap, ItsLineIsOneLineAChunkLonger) {
        std::array<tap_time<float>, 8> ones{};
        ones.fill({1, 0.0f});
        const multitap<float, 1, 8> eight(design<float, 8, delay_read::hermite>(ones, 9600, 0));
        const delay_line<float, 1>  one(*delay_line_design<float, delay_read::hermite>::from_spec({1, 0.0f, 9600, 0}));
        EXPECT_EQ(eight.backing_size(), 9666u);
        EXPECT_EQ(one.backing_size(), 9603u);
        EXPECT_EQ((multitap<float, 2, 1, delay_read::hermite, 1>(
                       design<float, 1, delay_read::hermite>({{{1, 0.0f}}}, 9600, 0))
                       .backing_size()),
                  2u * 9603u);
        EXPECT_EQ((multitap<double, 3, 2, delay_read::truncated, 7>(
                       design<double, 2, delay_read::truncated>({{{0, 0.0}, {100, 0.0}}}, 100, 0))
                       .backing_size()),
                  3u * catenae::line_frames_for<delay_read::truncated>(106));
        // A line filled with 99s reads as silence after the reset, and every tap rests.
        using stage_type = multitap<float, 1, 2, delay_read::linear>;
        runner<stage_type> r(stage_type(design<float, 2, delay_read::linear>({{{10, 0.5f}, {40, 0.0f}}}, 40, 480)));
        EXPECT_EQ(r.st->gliding, 0u);
        EXPECT_EQ(r.st->taps[0].gliding, 0u);
        EXPECT_EQ(r.position(0), 10.5L);
        std::vector<float> in(30, 1.0f), out(60);
        r.run(in.data(), out.data(), 30);
        for (std::size_t n = 0; n < 30; ++n) {
            EXPECT_EQ(out[(n * 2) + 1], 0.0f) << n;
            EXPECT_EQ(out[n * 2], n < 10 ? 0.0f : (n == 10 ? 0.5f : 1.0f)) << n;
        }
    }

    /// Eight taps at rest against eight delay lines of the same times, under calls of 0 to 80 frames:
    /// the stage run again for each tap beside that tap's line, call by call, so no target holds more
    /// than a call's output.
    template <typename S, delay_read Read, std::size_t Ch>
    std::size_t rest_against_delay_line() {
        constexpr std::size_t         taps    = 8;
        constexpr std::uint32_t       longest = 9600;
        constexpr std::size_t         frames  = 30000;
        const S                       f       = Read == delay_read::truncated ? S{0} : static_cast<S>(0.37);
        std::array<tap_time<S>, taps> times{};
        for (std::size_t t = 0; t < taps; ++t) {
            times[t] = {static_cast<std::uint32_t>((1100u * (t + 1u)) + 7u), f};
        }
        times[0]                = {catenae::line_least_frames<Read>(0), f}; // the least time
        times[7]                = {longest, S{0}};                          // the longest: no fraction there
        using stage_type        = multitap<S, Ch, taps, Read>;
        using line_stage        = delay_line<S, Ch, Read>;
        const std::vector<S> in = noise<S>(frames * Ch);
        std::vector<S>       out(80 * taps * Ch), lo(80 * Ch);
        std::size_t          moved = 0;
        for (std::size_t t = 0; t < taps; ++t) {
            runner<stage_type> r(stage_type(design<S, taps, Read>(times, longest, 0)));
            runner<line_stage> one(
                line_stage(*delay_line_design<S, Read>::from_spec({times[t].frames, times[t].fraction, longest, 0})));
            std::uint32_t seed = 3u;
            for (std::size_t at = 0; at < frames;) {
                seed                = (seed * 1664525u) + 1013904223u;
                const std::size_t n = std::min<std::size_t>((seed >> 8) % 81u, frames - at);
                r.run(&in[at * Ch], out.data(), n);
                catenae::no_workspace ws{};
                static_cast<void>(one.stage.run(*one.st, ws, catenae::span<const S>(&in[at * Ch], n * Ch),
                                                catenae::span<S>(lo.data(), n * Ch)));
                for (std::size_t k = 0; k < n; ++k) {
                    for (std::size_t c = 0; c < Ch; ++c) {
                        moved += same(lo[(k * Ch) + c], out[(k * taps * Ch) + (t * Ch) + c]) ? 0u : 1u;
                    }
                }
                at += n;
            }
        }
        return moved;
    }

    // A tap at rest is `delay_line`'s read at its time, bit for bit, at every time both designers
    // accept, in each read and format, under any split.
    //
    // @relation(CAT-MULTITAP-005, scope=function)
    TEST(multitap, ATapAtRestIsTheDelayLinesRead) {
        EXPECT_EQ((rest_against_delay_line<float, delay_read::truncated, 1>()), 0u);
        EXPECT_EQ((rest_against_delay_line<float, delay_read::linear, 1>()), 0u);
        EXPECT_EQ((rest_against_delay_line<float, delay_read::hermite, 1>()), 0u);
        EXPECT_EQ((rest_against_delay_line<float, delay_read::hermite, 2>()), 0u);
        EXPECT_EQ((rest_against_delay_line<double, delay_read::truncated, 2>()), 0u);
        EXPECT_EQ((rest_against_delay_line<double, delay_read::linear, 1>()), 0u);
        EXPECT_EQ((rest_against_delay_line<double, delay_read::hermite, 1>()), 0u);
    }

    /// A line bound for 100 frames, a tap at its most, then a design with a longest of 5,000 and the
    /// tap at 4,000: the values that are not the input that many frames back.
    template <delay_read Read>
    std::size_t held_to_the_line(std::uint32_t& top) {
        constexpr std::size_t   frames = 4000;
        constexpr std::uint32_t least  = catenae::line_least_frames<Read>(0);
        using stage_type               = multitap<double, 1, 2, Read>;
        runner<stage_type>        r(stage_type(design<double, 2, Read>({{{100, 0.0}, {least, 0.0}}}, 100, 0)));
        const std::vector<double> in = noise<double>(frames);
        std::vector<double>       out(frames * 2);
        r.run(in.data(), out.data(), frames / 2);
        r.stage.set_design(design<double, 2, Read>({{{4000, 0.0}, {least, 0.0}}}, 5000, 0));
        r.run(in.data() + (frames / 2), out.data() + frames, frames / 2);
        top               = stage_type::most(*r.st);
        std::size_t moved = 0;
        for (std::size_t n = top; n < frames; ++n) {
            moved += same(out[n * 2], in[n - top]) ? 0u : 1u;
        }
        return moved;
    }

    // Every time is held to the line the state holds: a design whose longest is not the one bound
    // reads at the line's most, `length - before - Chunk`, and not outside it.
    //
    // @relation(CAT-MULTITAP-006, scope=function)
    TEST(multitap, EveryTimeIsHeldToTheLine) {
        std::uint32_t top = 0;
        EXPECT_EQ(held_to_the_line<delay_read::truncated>(top), 0u);
        EXPECT_EQ(top, 100u);
        EXPECT_EQ(held_to_the_line<delay_read::linear>(top), 0u);
        EXPECT_EQ(top, 100u);
        EXPECT_EQ(held_to_the_line<delay_read::hermite>(top), 0u);
        EXPECT_EQ(top, 100u);
        // A gliding point past the line is read at its most too: a tap from 50 to 4,000 frames over
        // 200, its line bound for 100.
        using stage_type = multitap<float, 1, 1, delay_read::linear, 16>;
        runner<stage_type> r(stage_type(design<float, 1, delay_read::linear>({{{50, 0.0f}}}, 100, 200)));
        EXPECT_EQ(stage_type::most(*r.st), 100u);
        r.stage.set_design(design<float, 1, delay_read::linear>({{{4000, 0.0f}}}, 5000, 200));
        const std::vector<float> in = noise<float>(3000);
        std::vector<float>       out(3000);
        r.run(in.data(), out.data(), 3000);
        for (std::size_t n = 2000; n < 3000; ++n) {
            EXPECT_EQ(out[n], in[n - 100]) << n;
        }
    }

    // A design is taken up at the top of a call, of no frames too: only the taps whose time is new
    // take its glide, a glide of 0 jumps them alone, and each glides on its own words, so tap 0's
    // glide is the same bits whatever tap 1 is given; taps cross.
    //
    // @relation(CAT-MULTITAP-007, scope=function)
    TEST(multitap, OnlyTheTapsWhoseTimeIsNewTakeADesign) {
        const auto alone = multitap_support::own_glide<float>(false, 0);
        EXPECT_EQ(alone.rest0, 1893u);
        for (const std::uint32_t second : {48000u, 4800u, 0u}) {
            const auto beside = multitap_support::own_glide<float>(true, second);
            EXPECT_EQ(beside.rest0, alone.rest0) << second;
            EXPECT_EQ(beside.tap0, alone.tap0) << second;
            EXPECT_EQ(beside.rest1, second == 48000u ? 170857u : (second == 4800u ? 17757u : 1u)) << second;
        }
        const auto alone_d = multitap_support::own_glide<double>(false, 0);
        EXPECT_EQ(alone_d.rest0, 1892u);
        const auto beside_d = multitap_support::own_glide<double>(true, 48000);
        EXPECT_EQ(beside_d.rest0, 1892u);
        EXPECT_EQ(beside_d.rest1, 170818u);
        EXPECT_EQ(beside_d.tap0, alone_d.tap0);
        // A design taken up by a call of no frames counts: set back before the next call, the tap
        // glides back from where it is, which is where it was.
        using stage_type = multitap<float, 1, 2>;
        const auto make  = [](std::uint32_t t0, std::uint32_t t1, std::uint32_t g) {
            return design<float, 2, delay_read::hermite>({{{t0, 0.0f}, {t1, 0.0f}}}, 1000, g);
        };
        runner<stage_type> r(stage_type(make(100, 200, 480)));
        r.stage.set_design(make(300, 200, 480));
        r.run(nullptr, nullptr, 0);
        EXPECT_EQ(r.st->taps[0].gliding, 1u);
        EXPECT_EQ(r.st->taps[1].gliding, 0u);
        EXPECT_EQ(r.st->gliding, 1u);
        r.stage.set_design(make(100, 200, 480));
        float in = 0.0f, out[2] = {0.0f, 0.0f};
        EXPECT_EQ(r.st->taps[0].gliding, 1u);
        r.run(&in, out, 1); // a glide over no distance reads one frame, and rests
        EXPECT_EQ(r.st->taps[0].gliding, 0u);
        EXPECT_EQ(r.position(0), 100.0L);
        // A glide of 0 jumps the taps whose time is new, and leaves a running glide running.
        r.stage.set_design(make(500, 200, 480));
        r.run(&in, out, 1);
        r.stage.set_design(make(500, 50, 0));
        r.run(&in, out, 1);
        EXPECT_EQ(r.position(1), 50.0L);
        EXPECT_EQ(r.st->taps[1].gliding, 0u);
        EXPECT_EQ(r.st->taps[0].gliding, 1u);
        EXPECT_LT(r.position(0), 110.0L);
    }

    /// One tap gliding 9,000 to 1,000 and, in the middle, to 5,000 frames against a feedback delay of
    /// no feedback and all repeats, calls of 64 frames until it rests: the values that differ and the
    /// calls after which the read points are not the same word.
    template <typename S, delay_read Read>
    void glide_against_feedback_delay(std::size_t& moved, std::size_t& points, std::size_t& rested) {
        constexpr std::uint32_t longest = 9600;
        constexpr std::size_t   frames  = 200000;
        constexpr std::size_t   call    = 64;
        const S                 f       = Read == delay_read::truncated ? S{0} : static_cast<S>(0.37);
        using stage_type                = multitap<S, 1, 1, Read>;
        using echo_type                 = catenae::feedback_delay<S, 1, Read, catenae::dc_blocker<S, 1>, 32>;
        const auto echo_design          = [&](std::uint32_t t) {
            return *catenae::feedback_delay_design<S, Read, 32>::from_spec({t, f, longest, 20000, S{0}, S{1}, 0});
        };
        runner<stage_type>                        r(stage_type(design<S, 1, Read>({{{9000, f}}}, longest, 20000)));
        feedback_delay_support::runner<echo_type> e(echo_type(echo_design(9000)));
        noise_source<S>                           source;
        std::array<S, call>                       in{}, a{}, b{};
        moved = points = rested = 0;
        for (std::size_t at = 0; at + call <= frames; at += call) {
            for (S& x : in) {
                x = source.next();
            }
            for (const std::uint32_t t : {1000u, 5000u}) {
                if (at == (t == 1000u ? 64u * 100u : 64u * 300u)) {
                    r.stage.set_design(design<S, 1, Read>({{{t, f}}}, longest, 20000));
                    e.stage.set_design(echo_design(t));
                }
            }
            r.run(in.data(), a.data(), call);
            e.run(in.data(), b.data(), call, 1);
            points += r.st->taps[0].position == e.st->position ? 0u : 1u;
            for (std::size_t n = 0; n < call; ++n) {
                moved += same(a[n], b[n]) ? 0u : 1u;
            }
            if (rested == 0 && at > 64u * 300u && r.st->taps[0].gliding == 0u) {
                rested = at + call;
            }
        }
    }

    // A gliding tap is `feedback_delay`'s glide: its read point is that stage's after every call,
    // and its output that stage's at no feedback and all repeats where the point is above that
    // stage's least time.
    //
    // @relation(CAT-MULTITAP-008, scope=function)
    TEST(multitap, AGlidingTapIsTheFeedbackDelaysGlide) {
        std::size_t moved = 0, points = 0, rested = 0;
        glide_against_feedback_delay<float, delay_read::truncated>(moved, points, rested);
        EXPECT_EQ(moved, 0u);
        EXPECT_EQ(points, 0u);
        glide_against_feedback_delay<float, delay_read::linear>(moved, points, rested);
        EXPECT_EQ(moved, 0u);
        EXPECT_EQ(points, 0u);
        glide_against_feedback_delay<float, delay_read::hermite>(moved, points, rested);
        EXPECT_EQ(moved, 0u);
        EXPECT_EQ(points, 0u);
        EXPECT_EQ(rested, 94080u);
        glide_against_feedback_delay<double, delay_read::linear>(moved, points, rested);
        EXPECT_EQ(moved, 0u);
        EXPECT_EQ(points, 0u);
        glide_against_feedback_delay<double, delay_read::hermite>(moved, points, rested);
        EXPECT_EQ(moved, 0u);
        EXPECT_EQ(points, 0u);
        EXPECT_EQ(rested, 94016u);
    }

    /// A fast glide's speed carried into a very long one: the point's largest and the frames from the
    /// second change to the rest.
    template <typename S>
    void word(double& most, std::size_t& rested) {
        using stage_type = multitap<S, 1, 1>;
        const auto make  = [](std::uint32_t t, std::uint32_t g) {
            return design<S, 1, delay_read::hermite>({{{t, S{0}}}}, 60000, g);
        };
        runner<stage_type> r(stage_type(make(100, 1)));
        S                  in = static_cast<S>(0.25), out = S{0};
        most   = -1e30;
        rested = 0;
        r.stage.set_design(make(48100, 1));
        for (std::size_t n = 0; n < 40000000u && rested == 0; ++n) {
            if (n == 1u) {
                r.stage.set_design(make(48000, 1u << 20u));
            }
            r.run(&in, &out, 1);
            most = std::max(most, static_cast<double>(r.position(0)));
            EXPECT_TRUE(std::isfinite(out));
            if (n >= 1u && r.st->taps[0].gliding == 0u) {
                rested = n;
            }
        }
    }

    // The point's word is held to [-2^31, 2^31) frames: a jump of 48,000 frames at a glide of 1, then
    // a new time at 2^20 a frame later, runs the point to its word's end, held, under the
    // undefined-behaviour sanitizer, and the tap still comes to rest.
    //
    // @relation(CAT-MULTITAP-008, scope=function)
    TEST(multitap, ThePointsWordIsHeld) {
        double      most   = 0.0;
        std::size_t rested = 0;
        word<float>(most, rested);
        EXPECT_NEAR(most, 2147483648.0, 1.0);
        EXPECT_EQ(rested, 5756603u);
        word<double>(most, rested);
        EXPECT_NEAR(most, 2147483648.0, 1.0);
        EXPECT_EQ(rested, 5746115u);
    }

    /// What a tap read on a frame: its point while it glides, its time where it rests.
    struct used {
        std::int64_t  position;
        bool          gliding;
        std::uint32_t frames;
        double        fraction;
    };


    /// Eight stereo taps, three gliding twice, over 40,000 frames of noise in calls of `call`, run a
    /// block of 100 frames at a time so that two orders run side by side; where `held`, the design
    /// is taken up by a call of no frames before each call of one frame, and the points read.
    template <typename S, delay_read Read, std::size_t Chunk>
    struct eight_stereo {
        static constexpr std::size_t   taps    = 8;
        static constexpr std::uint32_t longest = 9600;
        using stage_type                       = multitap<S, 2, taps, Read, Chunk>;

        std::array<tap_time<S>, taps> times;
        runner<stage_type>            r;
        std::size_t                   call;

        static std::array<tap_time<S>, taps> first_times() {
            const S                       f = Read == delay_read::truncated ? S{0} : static_cast<S>(0.37);
            std::array<tap_time<S>, taps> t{};
            for (std::size_t k = 0; k < taps; ++k) {
                t[k] = {static_cast<std::uint32_t>(1100u * (k + 1u)), f};
            }
            t[0].frames = catenae::line_least_frames<Read>(0);
            t[7]        = {longest, S{0}};
            return t;
        }

        explicit eight_stereo(std::size_t c)
        : times(first_times())
        , r(stage_type(design<S, taps, Read>(times, longest, 5000)))
        , call(c) {}

        /// Frames `at` to `at + 100` of `in` to `out`, 16 values a frame, and, where `p`, each frame's
        /// points.
        void block(const std::vector<S>& in, std::size_t at, S* out, std::array<used, 8>* p) {
            for (std::size_t k = at; k < at + 100; k += call) {
                if (k == 3000u || k == 6000u) { // three taps to new times, the second while the first glide runs
                    times[2].frames += k == 3000u ? 2500u : 900u;
                    times[5].frames -= 1700u;
                    times[0].frames += 40u;
                    r.stage.set_design(design<S, taps, Read>(times, longest, 5000));
                }
                if (p != nullptr) {
                    r.run(nullptr, nullptr, 0); // the design taken up, by a call of no frames, before it is read
                    for (std::size_t t = 0; t < taps; ++t) {
                        const auto& tap = r.st->taps[t];
                        p[k - at][t]    = {tap.position, tap.gliding != 0u, tap.target.frames,
                                           static_cast<double>(tap.target.fraction)};
                    }
                }
                r.run(&in[k * 2], out + ((k - at) * taps * 2), call);
            }
        }
    };


    /// Frame `n` read where the stage read it, a gliding tap at its held point, with no ring.
    template <typename S, delay_read Read>
    void modelled_frame(const std::vector<S>& in, std::size_t n, const std::array<used, 8>& points, S* out) {
        constexpr std::uint32_t least = catenae::line_least_frames<Read>(0);
        for (std::size_t t = 0; t < 8; ++t) {
            const used&   u = points[t];
            std::uint32_t w = u.frames;
            S             f = static_cast<S>(u.fraction);
            if (u.gliding) {
                const auto whole = catenae::shift_right(u.position, 32);
                const S    q     = static_cast<S>(static_cast<std::uint32_t>(static_cast<std::uint64_t>(u.position)));
                const bool under = whole < std::int64_t{least};
                w                = under ? least : static_cast<std::uint32_t>(whole);
                f                = under ? S{0} : q * catenae::detail::k_glide_two_m32<S>;
            }
            for (std::size_t c = 0; c < 2; ++c) {
                out[(t * 2) + c] = read_without_ring<S, Read>(in, 2, c, static_cast<long>(n), w, f);
            }
        }
    }


    /// Eight stereo taps in two orders side by side, `A` in calls of 100 and `B` of `call_b`: the
    /// values that differ between them and, where `B` is held, B's values that differ from the model.
    template <typename S, delay_read Read, std::size_t ChunkA, std::size_t ChunkB>
    void two_orders(std::size_t call_b, bool held, std::size_t& apart, std::size_t& unlike_model) {
        constexpr std::size_t            frames = 40000;
        const std::vector<S>             in     = noise<S>(frames * 2);
        eight_stereo<S, Read, ChunkA>    a(100);
        eight_stereo<S, Read, ChunkB>    b(call_b);
        std::vector<S>                   ya(100 * 16), yb(100 * 16), ym(16);
        std::vector<std::array<used, 8>> points(100);
        apart = unlike_model = 0;
        for (std::size_t at = 0; at < frames; at += 100) {
            a.block(in, at, ya.data(), nullptr);
            b.block(in, at, yb.data(), held ? points.data() : nullptr);
            for (std::size_t i = 0; i < ya.size(); ++i) {
                apart += same(ya[i], yb[i]) ? 0u : 1u;
            }
            for (std::size_t k = 0; held && k < 100; ++k) {
                modelled_frame<S, Read>(in, at + k, points[k], ym.data());
                for (std::size_t i = 0; i < 16; ++i) {
                    unlike_model += same(ym[i], yb[(k * 16) + i]) ? 0u : 1u;
                }
            }
        }
    }

    // The two orders write the same values: tap by tap at a chunk of 64, 7 and 1 against each other,
    // and every read against the held point's read over the input with no ring; the line is the
    // chunk less one frame longer.
    //
    // @relation(CAT-MULTITAP-009, scope=function)
    TEST(multitap, TheTwoOrdersWriteTheSameValues) {
        std::size_t apart = 0, unlike = 0;
        two_orders<float, delay_read::hermite, 64, 7>(100, false, apart, unlike);
        EXPECT_EQ(apart, 0u);
        two_orders<float, delay_read::hermite, 64, 1>(1, true, apart, unlike);
        EXPECT_EQ(apart, 0u);
        EXPECT_EQ(unlike, 0u);
        two_orders<double, delay_read::hermite, 64, 1>(1, true, apart, unlike);
        EXPECT_EQ(apart, 0u);
        EXPECT_EQ(unlike, 0u);
        two_orders<float, delay_read::truncated, 64, 64>(1, true, apart, unlike);
        EXPECT_EQ(apart, 0u);
        EXPECT_EQ(unlike, 0u);
        two_orders<double, delay_read::linear, 5, 64>(1, true, apart, unlike);
        EXPECT_EQ(apart, 0u);
        EXPECT_EQ(unlike, 0u);
    }

    /// The last frame of an impulse's output that is not silence, for a tap at `t` and `f`.
    template <delay_read Read>
    std::size_t last_heard(std::uint32_t t, double f) {
        using stage_type = multitap<double, 1, 1, Read>;
        runner<stage_type>  r(stage_type(design<double, 1, Read>({{{t, f}}}, 300, 0)));
        std::vector<double> x(1000, 0.0), y(1000);
        x[0]             = 1.0;
        std::size_t last = 0;
        r.run(x.data(), y.data(), x.size());
        for (std::size_t n = 0; n < y.size(); ++n) {
            last = std::fpclassify(y[n]) != FP_ZERO ? n : last;
        }
        return last;
    }

    // Its latency is a nominal 0 and not exact; its tail is the longest time and the read's frames
    // before it and one, exact and practical, a bound; it has no residue.
    //
    // @relation(CAT-MULTITAP-010, scope=function)
    TEST(multitap, ItsTailBoundsEveryRead) {
        using truncated_tap = multitap<double, 1, 1, delay_read::truncated>;
        using linear_tap    = multitap<double, 1, 1, delay_read::linear>;
        using hermite_tap   = multitap<double, 1, 1, delay_read::hermite>;
        static_assert(!hermite_tap::has_exact_latency, "nominal");
        const truncated_tap t(design<double, 1, delay_read::truncated>({{{300, 0.0}}}, 300, 0));
        const linear_tap    l(design<double, 1, delay_read::linear>({{{300, 0.0}}}, 300, 0));
        const hermite_tap   h(design<double, 1, delay_read::hermite>({{{300, 0.0}}}, 300, 0));
        EXPECT_EQ(h.latency().nominal, 0.0f);
        EXPECT_EQ(h.latency().deviation, 0.0f);
        EXPECT_EQ(t.tail_frames(), 301u);
        EXPECT_EQ(l.tail_frames(), 302u);
        EXPECT_EQ(h.tail_frames(), 303u);
        EXPECT_EQ(h.practical_tail_frames(), h.tail_frames());
        EXPECT_EQ(h.flush_residue(), 0.0f);
        EXPECT_EQ(last_heard<delay_read::truncated>(300, 0.0), 300u);
        EXPECT_EQ(last_heard<delay_read::linear>(299, 0.5), 300u);
        EXPECT_EQ(last_heard<delay_read::hermite>(299, 0.5), 301u);
        // Silence for the tail after a glide, wherever its point is: every tap reads silence.
        using gliding_tap = multitap<float, 1, 2, delay_read::hermite, 16>;
        runner<gliding_tap> r(
            gliding_tap(design<float, 2, delay_read::hermite>({{{20, 0.0f}, {300, 0.0f}}}, 300, 4800)));
        std::vector<float> x = noise<float>(500), y(1000);
        r.run(x.data(), y.data(), 500);
        r.stage.set_design(design<float, 2, delay_read::hermite>({{{280, 0.5f}, {1, 0.0f}}}, 300, 4800));
        std::fill(x.begin(), x.end(), 0.0f);
        r.run(x.data(), y.data(), 200);
        EXPECT_NE(r.st->gliding, 0u);
        const std::size_t  tail = r.stage.tail_frames();
        std::vector<float> z(tail * 2);
        std::vector<float> zeros(tail, 0.0f);
        r.run(zeros.data(), z.data(), tail);
        std::vector<float> w(64);
        r.run(zeros.data(), w.data(), 32);
        EXPECT_TRUE(std::all_of(w.begin(), w.end(), [](float v) { return std::fpclassify(v) == FP_ZERO; }));
    }


    /// The four checks every stage meets.
    template <typename Stage>
    void every_check_passes(const Stage& stage) {
        EXPECT_TRUE(catenae_test::reset_ignores_storage(stage, 1000));
        EXPECT_TRUE(catenae_test::counts_are_exact(stage, 2000));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(stage, true, 64));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(stage, 1500));
    }


    // The generic harness passes over it, with its backing, in each read and order, and in the
    // holders that carry a backing.
    //
    // @relation(CAT-MULTITAP-011, CAT-STAGE-026, scope=function)
    TEST(multitap_harness, EveryCheckPasses) {
        const auto h = *multitap<float, 2, 3>::from_spec({{{{7, 0.37f}, {1, 0.0f}, {40, 0.0f}}}, 40, 16});
        every_check_passes(h);
        every_check_passes(
            *multitap<float, 1, 2, delay_read::truncated>::from_spec({{{{0, 0.0f}, {33, 0.0f}}}, 33, 0}));
        every_check_passes(*multitap<double, 2, 2, delay_read::linear, 5>::from_spec({{{{0, 0.25}, {9, 0.0}}}, 9, 4}));
        every_check_passes(*multitap<float, 1, 1, delay_read::hermite, 1>::from_spec({{{{3, 0.5f}}}, 4, 0}));
        every_check_passes(catenae::gain<float, 2>(0.5f, 0) | h);
        // In steady<>, one tap, whose ports are one type, and three, whose are not.
        every_check_passes(
            catenae::steady<multitap<float, 2, 1>>(*multitap<float, 2, 1>::from_spec({{{{7, 0.37f}}}, 40, 16})));
        every_check_passes(catenae::steady<multitap<float, 2, 3>>(h));
        every_check_passes(catenae::name<pattern>(h));
        every_check_passes(catenae::parallel<multitap<float, 2, 3>, catenae::gain<float, 1>, catenae::align::by_caller>(
            h, catenae::gain<float, 1>(0.5f, 0)));
    }

    // At the audit level a call checks that its output holds its taps' frames.
    //
    // @relation(CAT-MULTITAP-011, scope=function)
    TEST(multitap, AnOutputTooShortIsCaughtAtAudit) {
        if constexpr (catenae::detail::k_audit_level) {
            using stage_type = multitap<float, 1, 2>;
            runner<stage_type>    r(*stage_type::from_spec({{{{1, 0.0f}, {2, 0.0f}}}, 10, 0}));
            std::vector<float>    in(8), out(15);
            catenae::no_workspace ws{};
            CATENAE_EXPECT_CHECK(
                catenae::check::index_out_of_range,
                static_cast<void>(r.stage.run(*r.st, ws, catenae::span<const float>(in), catenae::span<float>(out))));
        }
    }

} // namespace
