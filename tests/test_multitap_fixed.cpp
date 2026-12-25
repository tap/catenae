/// @file test_multitap_fixed.cpp
/// @brief The multitap in q15, q31 and Q4.27: bit for bit against the stage written again from its
/// requirements over the whole input and no ring, a tap at rest against `delay_line`, a gliding one
/// against `feedback_delay`, its designer in integers, and its glide against `double`'s as Limits
/// (include/catenae/multitap.h; docs/design/taps.md section 5).
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/dc_blocker.h"
#include "catenae/delay_line.h"
#include "catenae/feedback_delay.h"
#include "catenae/gain.h"
#include "catenae/multitap.h"
#include "catenae/named.h"
#include "catenae/parallel.h"
#include "catenae/steady.h"
#include "catenae_test/harness.h"
#include "feedback_delay_fixed_support.h"
#include "feedback_delay_support.h"
#include "multitap_support.h"

namespace {

    using catenae::delay_line;
    using catenae::delay_line_design;
    using catenae::delay_read;
    using catenae::multitap;
    using catenae::multitap_design;
    using catenae::multitap_spec;
    using catenae::q15;
    using catenae::q31;
    using catenae::q4_27;
    using catenae::status;
    using catenae::storage_t;
    using catenae::tap_time;
    using multitap_support::design;
    using multitap_support::runner;

    namespace model = feedback_delay_fixed_support;

    constexpr std::uint32_t k_f = 1589137899u; ///< 0.37 of a frame in Q0.32, rounded down

    /// The numbers a test draws, from a linear congruential sequence.
    struct draw {
        std::uint32_t seed;

        std::uint32_t next() {
            seed = (seed * 1664525u) + 1013904223u;
            return seed ^ (seed >> 15u);
        }

        std::uint32_t below(std::uint32_t n) {
            return static_cast<std::uint32_t>((std::uint64_t{next()} * n) >> 32u);
        }
    };


    /// `n` words over the whole of the format's range, both ends among them.
    template <typename S>
    std::vector<storage_t<S>> words(std::size_t n, std::uint32_t seed) {
        using word = storage_t<S>;
        draw              d{seed};
        std::vector<word> out(n);
        for (word& v : out) {
            const std::int64_t u = static_cast<std::int64_t>(d.next()) - 2147483648LL;
            v = static_cast<word>(sizeof(word) == 2u ? (u >= 0 ? u / 65536 : -((65535 - u) / 65536)) : u);
            if (d.below(16) == 0u) {
                v = u < 0 ? std::numeric_limits<word>::min() : std::numeric_limits<word>::max();
            }
        }
        return out;
    }

    /// The multitap over `Ch` channels, frame by frame over the whole history and no ring, from its
    /// requirements: a tap whose time in a new design is new takes the design's word, its speed
    /// taken to that word's scale, or jumps; a frame is written, then each tap reads it at its time
    /// or its held point, the products summed exactly, rounded half up once and saturated; then a
    /// gliding tap steps.
    template <typename S, std::size_t Ch, std::size_t Taps, delay_read Read>
    class taps_model {
      public:
        using word        = storage_t<S>;
        using design_type = multitap_design<S, Taps, Read>;

        struct tap {
            std::int64_t      position;
            std::int64_t      speed;
            std::int64_t      goal;
            model::glide_word glide;
            bool              gliding;
        };

        taps_model(const design_type& d, std::uint32_t most)
        : m_most(most) {
            for (std::size_t t = 0; t < Taps; ++t) {
                const std::int64_t at = goal_of(d.time(t));
                taps[t]               = {at, 0, at, {0u, 0, 0}, false};
            }
        }

        void take(const design_type& d) {
            for (std::size_t t = 0; t < Taps; ++t) {
                const std::int64_t goal = goal_of(d.time(t));
                tap&               x    = taps[t];
                if (goal == x.goal) {
                    continue;
                }
                x.goal = goal;
                if (d.glide_frames() == 0u) {
                    x.position = goal;
                    x.speed    = 0;
                    x.gliding  = false;
                    continue;
                }
                const auto& g = d.glide();
                x.speed       = model::speed_at(x.speed, x.glide.sigma, g.sigma);
                x.glide       = {g.mantissa, g.shift, g.sigma};
                x.gliding     = true;
            }
        }

        std::vector<word> run(const word* in, std::size_t frames) {
            std::vector<word> out;
            for (std::size_t f = 0; f < frames; ++f) {
                m_in.insert(m_in.end(), in + (f * Ch), in + ((f + 1) * Ch));
                for (tap& x : taps) {
                    read(x, out);
                    if (x.gliding) {
                        model::glide_step(x.position, x.speed, x.gliding, x.goal, x.glide);
                    }
                }
            }
            return out;
        }

        std::array<tap, Taps> taps{};

      private:
        static constexpr std::int64_t k_before =
            Read == delay_read::truncated ? 0 : (Read == delay_read::linear ? 1 : 2);
        static constexpr std::int64_t k_least = Read == delay_read::hermite ? 1 : 0;
        static constexpr std::int64_t k_frame = std::int64_t{1} << 32;

        std::int64_t held(std::int64_t p) const {
            return std::max(k_least * k_frame, std::min(p, std::int64_t{m_most} * k_frame));
        }

        std::int64_t goal_of(const tap_time<S>& t) const {
            const std::uint32_t q = Read == delay_read::truncated ? 0u : t.fraction;
            return held((std::int64_t{t.frames} * k_frame) + q);
        }

        void read(const tap& x, std::vector<word>& out) const {
            const std::int64_t p    = held(x.position);
            const auto         w    = model::weights(Read, static_cast<std::uint32_t>(p % k_frame));
            const std::int64_t back = p / k_frame;
            const auto         now  = static_cast<std::int64_t>(m_in.size() / Ch) - 1;
            for (std::size_t c = 0; c < Ch; ++c) {
                model::wide sum = model::from(0);
                for (std::size_t j = 0; j < w.size(); ++j) {
                    const std::int64_t at = now - back - k_before + static_cast<std::int64_t>(j);
                    if (at >= 0) {
                        sum = model::add(sum, model::mul(w[j], m_in[(static_cast<std::size_t>(at) * Ch) + c]));
                    }
                }
                out.push_back(model::format<S>::saturated(model::half_up(sum, 30u)));
            }
        }

        std::uint32_t     m_most;
        std::vector<word> m_in;
    };

    template <typename S>
    class multitap_fixed : public ::testing::Test {};

    using formats = ::testing::Types<q15, q31, q4_27>;
    TYPED_TEST_SUITE(multitap_fixed, formats, );


    // --- The design ---------------------------------------------------------------------------

    // Every fraction of 32 bits is on [0, 1), so none is refused; the rest is refused as in float,
    // and the design is its spec and the integer designer's 12 bytes: 61 taps in 508.
    //
    // @relation(CAT-MULTITAP-019, scope=function)
    TYPED_TEST(multitap_fixed, ItsDesignerWorksInIntegers) {
        using format    = TypeParam;
        using hermite   = multitap_design<format, 1, delay_read::hermite>;
        using truncated = multitap_design<format, 1, delay_read::truncated>;
        static_assert(std::is_same<typename hermite::fraction_type, std::uint32_t>::value, "Q0.32");
        const auto verdict = [](auto made, status want) { return !made.has_value() && made.error() == want; };
        EXPECT_TRUE(hermite::from_spec({{{{999, 0xFFFFFFFFu}}}, 1000, 0}).has_value());
        EXPECT_TRUE(verdict(hermite::from_spec({{{{1000, 1u}}}, 1000, 0}), status::out_of_range));
        EXPECT_TRUE(verdict(hermite::from_spec({{{{0, 5u}}}, 1000, 0}), status::out_of_range));
        EXPECT_TRUE(verdict(hermite::from_spec({{{{9, 0u}}}, 1000, (1u << 24u) + 1u}), status::out_of_range));
        EXPECT_EQ(hermite::most_frames, 0x7FFFFFFDu);
        EXPECT_TRUE(hermite::from_spec({{{{9, 0u}}}, hermite::most_frames, 0}).has_value());
        EXPECT_TRUE(verdict(hermite::from_spec({{{{9, 0u}}}, hermite::most_frames + 1u, 0}), status::out_of_range));
        const auto kept = truncated::from_spec({{{{1000, k_f}}}, 1000, 0});
        ASSERT_TRUE(kept.has_value());
        EXPECT_EQ(kept->time(0).fraction, 0u);
        EXPECT_TRUE((multitap<format, 2, 4>::from_spec(multitap_spec<format, 4>{}).has_value()));

        EXPECT_EQ((sizeof(multitap_design<format, 61, delay_read::hermite>)), 508u);
        EXPECT_EQ((sizeof(multitap<format, 2, 61>)), 508u);
        EXPECT_TRUE((std::is_trivially_copyable<multitap<format, 2, 61>>::value));
        for (const std::uint32_t g : {0u, 1u, 9u, 480u, 48000u, (1u << 24u) - 1u, 1u << 24u}) {
            const auto d     = design<format, 1, delay_read::hermite>({{{9, k_f}}}, 1000, g);
            const auto words = catenae::detail::glide_fixed(g);
            EXPECT_EQ(d.glide().mantissa, words.mantissa) << g;
            EXPECT_EQ(d.glide().shift, words.shift) << g;
            EXPECT_EQ(d.glide().sigma, words.sigma) << g;
        }
    }


    // --- Bit for bit --------------------------------------------------------------------------

    /// Moves each time or keeps it, by the draw.
    template <typename S, std::size_t Taps>
    void move_some(draw& d, std::array<tap_time<S>, Taps>& times, std::uint32_t longest) {
        for (auto& t : times) {
            if (d.below(2) == 0u) {
                t = {1u + d.below(longest - 1u), d.below(4) == 0u ? 0u : d.next()};
            }
        }
    }

    /// Eight taps over full-range words in calls of 0 to 150 frames, a new design before about one call
    /// in three, each tap's time kept or moved, on glides of 0 to 60,000 frames; the values and the tap
    /// states that differ from the model's.
    template <typename S, std::size_t Ch, delay_read Read, std::size_t Chunk>
    void against_the_model(std::uint32_t seed, std::size_t frames, std::size_t& values, std::size_t& states) {
        constexpr std::size_t   taps    = 8;
        constexpr std::uint32_t longest = 700;
        using stage_type                = multitap<S, Ch, taps, Read, Chunk>;
        draw                          d{seed};
        std::array<tap_time<S>, taps> times{
            {{5, k_f}, {300, 0u}, {longest, 0u}, {17, 9u}, {400, k_f}, {64, 0u}, {1, 0u}, {650, k_f}}};
        runner<stage_type>            r(stage_type(design<S, taps, Read>(times, longest, 0)));
        taps_model<S, Ch, taps, Read> m(r.stage.design(), stage_type::most(*r.st));
        const auto                    in = words<S>(frames * Ch, seed + 1u);
        std::vector<storage_t<S>>     out(150 * taps * Ch);
        const std::uint32_t           glides[] = {0u, 1u, 3u, 9u, 30u, 64u, 480u, 4800u, 16000u, 60000u};
        for (std::size_t at = 0; at < frames;) {
            if (d.below(3) == 0u) {
                move_some<S>(d, times, longest);
                r.stage.set_design(design<S, taps, Read>(times, longest, glides[d.below(10)]));
                m.take(r.stage.design());
            }
            const std::size_t n = std::min<std::size_t>(d.below(151), frames - at);
            r.run(&in[at * Ch], out.data(), n);
            const auto want = m.run(&in[at * Ch], n);
            for (std::size_t i = 0; i < want.size(); ++i) {
                values += want[i] == out[i] ? 0u : 1u;
            }
            for (std::size_t t = 0; t < taps; ++t) {
                const auto& a = r.st->taps[t];
                const auto& b = m.taps[t];
                states += a.position == b.position && a.speed == b.speed && (a.gliding != 0u) == b.gliding ? 0u : 1u;
            }
            at += n;
        }
    }

    // Each read in stereo at a chunk of 64, Hermite's at 7 too and in mono at 1, its taps at rest,
    // gliding, retimed in the middle of a glide and jumped: every value is the model's, and every tap's
    // point and speed after every call.
    //
    // @relation(CAT-MULTITAP-009, CAT-MULTITAP-020, CAT-MULTITAP-021, scope=function)
    TYPED_TEST(multitap_fixed, EachTapIsItsModelBitForBit) {
        using format       = TypeParam;
        std::size_t values = 0, states = 0;
        for (std::uint32_t k = 0; k < 3; ++k) {
            against_the_model<format, 2, delay_read::truncated, 64>(100u + k, 5000, values, states);
            against_the_model<format, 2, delay_read::linear, 64>(200u + k, 5000, values, states);
            against_the_model<format, 2, delay_read::hermite, 64>(300u + k, 5000, values, states);
            against_the_model<format, 2, delay_read::hermite, 7>(400u + k, 5000, values, states);
            against_the_model<format, 1, delay_read::hermite, 1>(500u + k, 5000, values, states);
        }
        EXPECT_EQ(values, 0u);
        EXPECT_EQ(states, 0u);
    }

    /// Eight taps at rest beside eight delay lines at the same times over full-range words, in calls
    /// of 0 to 80 frames: the values that differ.
    template <typename S, delay_read Read, std::size_t Ch>
    std::size_t rest_against_delay_line() {
        constexpr std::size_t         taps    = 8;
        constexpr std::uint32_t       longest = 2000;
        constexpr std::size_t         frames  = 6000;
        draw                          d{17u};
        std::array<tap_time<S>, taps> times{};
        for (std::size_t t = 0; t < taps; ++t) {
            times[t] = {static_cast<std::uint32_t>((230u * (t + 1u)) + 7u),
                        Read == delay_read::truncated ? 0u : d.next()};
        }
        times[0].frames  = catenae::line_least_frames<Read>(0);
        times[7]         = {longest, 0u};
        using stage_type = multitap<S, Ch, taps, Read>;
        using line_stage = delay_line<S, Ch, Read>;
        runner<stage_type>              r(stage_type(design<S, taps, Read>(times, longest, 480)));
        std::vector<runner<line_stage>> lines;
        for (const auto& t : times) {
            lines.emplace_back(line_stage(*delay_line_design<S, Read>::from_spec({t.frames, t.fraction, longest, 0})));
        }
        const auto                in = words<S>(frames * Ch, 5u);
        std::vector<storage_t<S>> out(80 * taps * Ch), lo(80 * Ch);
        std::size_t               moved = 0;
        for (std::size_t at = 0; at < frames;) {
            const std::size_t n = std::min<std::size_t>(d.below(81), frames - at);
            r.run(&in[at * Ch], out.data(), n);
            for (std::size_t t = 0; t < taps; ++t) {
                lines[t].run(&in[at * Ch], lo.data(), n);
                for (std::size_t i = 0; i < n * Ch; ++i) {
                    moved += lo[i] == out[((i / Ch) * taps * Ch) + (t * Ch) + (i % Ch)] ? 0u : 1u;
                }
            }
            at += n;
        }
        return moved;
    }

    // @relation(CAT-MULTITAP-005, scope=function)
    TYPED_TEST(multitap_fixed, ATapAtRestIsTheDelayLinesRead) {
        using format = TypeParam;
        EXPECT_EQ((rest_against_delay_line<format, delay_read::truncated, 1>()), 0u);
        EXPECT_EQ((rest_against_delay_line<format, delay_read::linear, 2>()), 0u);
        EXPECT_EQ((rest_against_delay_line<format, delay_read::hermite, 1>()), 0u);
        EXPECT_EQ((rest_against_delay_line<format, delay_read::hermite, 2>()), 0u);
    }

    /// One tap from 9,000 to 1,000 frames and, in the middle, to 5,000, each on its own glide, beside a
    /// feedback delay of no feedback and all repeats, in calls of 64 frames: the values and the points
    /// that differ, and the frames it rests by.
    template <typename S, delay_read Read>
    void glide_against_feedback_delay(std::uint32_t first, std::uint32_t second, std::size_t& moved,
                                      std::size_t& points, std::size_t& rested) {
        constexpr std::uint32_t longest = 9600;
        constexpr std::size_t   call    = 64;
        const std::size_t       frames  = (40u * call) + (5u * std::size_t{std::max(first, second)});
        const std::uint32_t     f       = Read == delay_read::truncated ? 0u : k_f;
        using stage_type                = multitap<S, 1, 1, Read>;
        using echo_type                 = catenae::feedback_delay<S, 1, Read, catenae::dc_blocker<S, 1>, 32>;
        const auto echo_design          = [&](std::uint32_t t, std::uint32_t g) {
            return *catenae::feedback_delay_design<S, Read, 32>::from_spec({t, f, longest, g, 0, 1073741824, 0});
        };
        runner<stage_type>                        r(stage_type(design<S, 1, Read>({{{9000, f}}}, longest, first)));
        feedback_delay_support::runner<echo_type> e(echo_type(echo_design(9000, first)));
        std::array<storage_t<S>, call>            a{}, b{};
        moved = points = rested = 0;
        for (std::size_t at = 0; at + call <= frames; at += call) {
            if (at == 10u * call || at == 30u * call) {
                const std::uint32_t t = at == 10u * call ? 1000u : 5000u;
                const std::uint32_t g = at == 10u * call ? first : second;
                r.stage.set_design(design<S, 1, Read>({{{t, f}}}, longest, g));
                e.stage.set_design(echo_design(t, g));
            }
            const auto in = words<S>(call, static_cast<std::uint32_t>(at));
            r.run(in.data(), a.data(), call);
            e.run(in.data(), b.data(), call, 1);
            points += r.st->taps[0].position == e.st->position && r.st->taps[0].speed == e.st->speed ? 0u : 1u;
            for (std::size_t n = 0; n < call; ++n) {
                moved += a[n] == b[n] ? 0u : 1u;
            }
            if (rested == 0 && at >= 30u * call && r.st->taps[0].gliding == 0u) {
                rested = at + call;
            }
        }
    }

    // A gliding tap is the feedback delay's glide in every format: its point and its speed after
    // every call, its output at no feedback and all repeats, a new time in the middle taken to a
    // wider scale and to a narrower.
    //
    // @relation(CAT-MULTITAP-008, CAT-MULTITAP-021, scope=function)
    TYPED_TEST(multitap_fixed, AGlidingTapIsTheFeedbackDelaysGlide) {
        using format      = TypeParam;
        std::size_t moved = 0, points = 0, rested = 0;
        glide_against_feedback_delay<format, delay_read::truncated>(4800, 4800, moved, points, rested);
        EXPECT_EQ(moved + points, 0u);
        EXPECT_NE(rested, 0u);
        glide_against_feedback_delay<format, delay_read::linear>(2000, 9000, moved, points, rested);
        EXPECT_EQ(moved + points, 0u);
        EXPECT_NE(rested, 0u);
        glide_against_feedback_delay<format, delay_read::hermite>(9000, 1500, moved, points, rested);
        EXPECT_EQ(moved + points, 0u);
        EXPECT_NE(rested, 0u);
    }

    // One tap's glide is the same bits whatever another is given, whose sigma is its own: tap 0 from
    // 9,000 to 1,000 frames at 480, tap 1 given a new time 72 frames in at 48,000, 4,800 or 0.
    //
    // @relation(CAT-MULTITAP-007, scope=function)
    TYPED_TEST(multitap_fixed, OneTapsGlideIsNotAnothers) {
        using format     = TypeParam;
        using stage_type = multitap<format, 1, 2>;
        const auto make  = [](std::uint32_t t0, std::uint32_t t1, std::uint32_t g) {
            return design<format, 2, delay_read::hermite>({{{t0, k_f}, {t1, k_f}}}, 9600, g);
        };
        constexpr std::size_t          frames = 3000;
        const auto                     in     = words<format>(frames, 7u);
        std::vector<storage_t<format>> alone;
        for (const std::uint32_t second : {1u << 25u, 48000u, 4800u, 0u}) { // the first: no change
            runner<stage_type>             r(stage_type(make(9000, 4000, 480)));
            const auto                     prime = words<format>(9600, 8u);
            std::vector<storage_t<format>> y(2 * 9600), tap0;
            r.run(prime.data(), y.data(), prime.size());
            r.stage.set_design(make(1000, 4000, 480));
            r.run(in.data(), y.data(), 72);
            for (std::size_t n = 0; n < 72; ++n) {
                tap0.push_back(y[n * 2]);
            }
            if (second <= 1u << 24u) {
                r.stage.set_design(make(1000, 6000, second));
            }
            r.run(in.data() + 72, y.data(), frames - 72);
            for (std::size_t n = 0; n < frames - 72; ++n) {
                tap0.push_back(y[n * 2]);
            }
            EXPECT_EQ(r.st->taps[0].gliding, 0u);
            EXPECT_EQ(r.st->taps[1].gliding, second == 48000u || second == 4800u ? 1u : 0u) << second;
            if (alone.empty()) {
                alone = tap0;
            }
            EXPECT_TRUE(tap0 == alone) << second;
        }
    }

    // A read's weights sum to 1 exactly, so a constant passes a tap unchanged, at rest and gliding.
    //
    // @relation(CAT-MULTITAP-020, scope=function)
    TYPED_TEST(multitap_fixed, AConstantPassesATapUnchanged) {
        using format     = TypeParam;
        using word       = storage_t<format>;
        using stage_type = multitap<format, 1, 2>;
        for (const word x :
             {std::numeric_limits<word>::min(), std::numeric_limits<word>::max(), word{-1}, word{12345}}) {
            runner<stage_type> r(
                stage_type(design<format, 2, delay_read::hermite>({{{20, k_f}, {300, 7u}}}, 400, 480)));
            const std::vector<word> in(1000, x);
            std::vector<word>       out(2000);
            r.run(in.data(), out.data(), 420);
            r.stage.set_design(design<format, 2, delay_read::hermite>({{{280, k_f}, {5, 9u}}}, 400, 480));
            r.run(in.data(), out.data(), 1000);
            EXPECT_NE(r.st->gliding, 0u);
            EXPECT_TRUE(std::all_of(out.begin(), out.end(), [x](word y) { return y == x; }));
        }
    }

#if !defined(CATENAE_TEST_EMULATED) // a line of 40 MB: the hosts alone
    // Past 2^24 frames, and past Q23.8's 8,388,607 that hold the feedback delay, a time is read where
    // it is, whole frames and fraction.
    //
    // @relation(CAT-MULTITAP-019, scope=function)
    TEST(multitap_fixed_long, ATimePastTwoToThe24FramesIsRead) {
        using stage_type                = multitap<q15, 1, 2, delay_read::linear>;
        constexpr std::uint32_t longest = 20000000;
        runner<stage_type>      r(
            stage_type(design<q15, 2, delay_read::linear>({{{16777300, 1u << 30u}, {longest, 0u}}}, longest, 0)));
        std::vector<std::int16_t> in(1u << 20u, 0), out(2u << 20u);
        in[0]                = 16384;
        std::size_t  heard   = 0;
        std::int16_t last[3] = {0, 0, 0};
        for (std::size_t at = 0; at < 20u << 20u; at += in.size()) {
            r.run(in.data(), out.data(), in.size());
            in[0] = 0;
            for (std::size_t n = 0; n < in.size(); ++n) {
                heard += out[n * 2] != 0 ? 1u : 0u;
                heard += out[(n * 2) + 1] != 0 ? 1u : 0u;
                last[0] = at + n == 16777300u ? out[n * 2] : last[0];
                last[1] = at + n == 16777301u ? out[n * 2] : last[1];
                last[2] = at + n == longest ? out[(n * 2) + 1] : last[2];
            }
        }
        EXPECT_EQ(heard, 3u);
        EXPECT_EQ(last[0], 12288);
        EXPECT_EQ(last[1], 4096);
        EXPECT_EQ(last[2], 16384);
    }
#endif


    // --- The harness --------------------------------------------------------------------------

    template <typename Stage>
    void every_check_passes(const Stage& stage) {
        EXPECT_TRUE(catenae_test::reset_ignores_storage(stage, 1000));
        EXPECT_TRUE(catenae_test::counts_are_exact(stage, 2000));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(stage, true, 64));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(stage, 1500));
    }

    struct pattern {};

    // @relation(CAT-MULTITAP-011, scope=function)
    TYPED_TEST(multitap_fixed, EveryCheckPasses) {
        using format = TypeParam;
        const auto h = *multitap<format, 2, 3>::from_spec({{{{7, k_f}, {1, 0u}, {40, 0u}}}, 40, 16});
        every_check_passes(h);
        every_check_passes(*multitap<format, 1, 2, delay_read::truncated>::from_spec({{{{0, 0u}, {33, 0u}}}, 33, 0}));
        every_check_passes(*multitap<format, 2, 2, delay_read::linear, 5>::from_spec({{{{0, k_f}, {9, 0u}}}, 9, 4}));
        every_check_passes(catenae::name<pattern>(h));
        every_check_passes(
            catenae::steady<multitap<format, 2, 1>>(*multitap<format, 2, 1>::from_spec({{{{7, k_f}}}, 40, 16})));
    }


    // --- Its glide against double's, as Limits --------------------------------------------------

    /// A frame in the read point's word.
    constexpr std::int64_t k_frame = std::int64_t{1} << 32;

    /// The longest time's point, Hermite's.
    constexpr std::int64_t k_longest = std::int64_t{0x7FFFFFFD} * k_frame;

    /// What the two glides from a point and no speed to a time did: the points' largest distance, in
    /// frames, the frames each came within 1 % of the jump on and the frames each ended on.
    struct beside_double {
        double        apart;
        std::uint32_t within_fixed, within_double, end_fixed, end_double;
    };

    /// The shared step, fixed and in `double`, from `from` to `goal` at `glide`, frame by frame: a
    /// line that holds the longest jump is 8 GB, so the step is run with none.
    beside_double glide_beside_double(std::uint32_t glide, std::int64_t from, std::int64_t goal) {
        namespace detail    = catenae::detail;
        const auto    fixed = detail::glide_fixed(glide);
        const auto    real  = detail::glide_of(glide, 0.0);
        std::int64_t  pf = from, pd = from, vf = 0;
        double        vd = 0.0;
        std::uint32_t gf = 1u, gd = 1u;
        const double  jump   = std::fabs(static_cast<double>(from) - static_cast<double>(goal));
        double        most   = 0.0;
        beside_double out    = {0.0, 0u, 0u, 0u, 0u};
        const auto    within = [&](std::int64_t p) {
            return std::fabs(static_cast<double>(p) - static_cast<double>(goal)) <= 0.01 * jump;
        };
        for (std::uint32_t n = 1; gf != 0u || gd != 0u; ++n) {
            if (gf != 0u) {
                detail::glide_step_fixed(pf, vf, gf, goal, detail::glide_error(pf, goal), fixed);
                out.end_fixed = n;
            }
            if (gd != 0u) {
                const double e =
                    static_cast<double>(catenae::shift_right(pd, 32) - catenae::shift_right(goal, 32))
                    + ((static_cast<double>(detail::glide_low(pd)) - static_cast<double>(detail::glide_low(goal)))
                       * detail::k_glide_two_m32<double>);
                detail::glide_step(pd, vd, gd, goal, e, real.decay, real.pull);
                out.end_double = n;
            }
            // Exact: two points this near differ by far less than the word.
            most              = std::max(most, std::fabs(static_cast<double>(pf / 2 - pd / 2)) * 2.0);
            out.within_fixed  = out.within_fixed == 0u && within(pf) ? n : out.within_fixed;
            out.within_double = out.within_double == 0u && within(pd) ? n : out.within_double;
        }
        out.apart = std::ldexp(most, -32);
        return out;
    }

    /// The bound the limit states on the two points' distance, in frames.
    double stated_apart(std::uint32_t glide, double jump) {
        return 2e-6 + std::ldexp(static_cast<double>(glide), -33) + std::ldexp(jump, -32);
    }

    // A limit: a gliding tap's point parts from double's by a term in the glide's length and one in
    // the jump, the glide's word being a mantissa of 32 bits. Over the longest jump, at every glide
    // to 600 frames and a fifth apart to 2^20, and over jumps of 1/16 to 100,000 frames; the farthest
    // is at 9 frames over the longest jump, 0.31 frames.
    //
    // @relation(CAT-MULTITAP-022, scope=function)
    TEST(multitap_fixed_limits, AGlidingPointIsWithinItsBoundOfDoubles) {
#if defined(CATENAE_TEST_EMULATED)
        constexpr std::uint32_t k_every = 40, k_most = 5000;
#else
        constexpr std::uint32_t k_every = 600, k_most = 1u << 20u;
#endif
        double     worst = 0.0;
        const auto take  = [&](std::uint32_t g, std::int64_t from, std::int64_t to) {
            const auto   r    = glide_beside_double(g, from, to);
            const double jump = std::ldexp(std::fabs(static_cast<double>(from) - static_cast<double>(to)), -32);
            const double part = r.apart / stated_apart(g, jump);
            EXPECT_LE(part, 1.0) << g << " over " << jump;
            worst = std::max(worst, part);
        };
        for (std::uint32_t g = 1; g <= k_most; g = g < k_every ? g + 1u : g + (g / 5u)) {
            take(g, k_frame, k_longest);
            take(g, k_longest, k_frame);
        }
        for (const std::uint32_t g : {1u, 9u, 480u, 879u, 4800u, 48000u, 262096u, 1048576u}) {
            for (const std::int64_t jump : {k_frame / 16, k_frame, 1000 * k_frame, 100000 * k_frame}) {
                if (g <= k_most) {
                    take(g, (200000 * k_frame) + k_f, (200000 * k_frame) + k_f + jump);
                }
            }
        }
        const auto nine = glide_beside_double(9u, k_frame, k_longest);
        EXPECT_NEAR(nine.apart, 0.3088, 0.0001);
        EXPECT_GT(worst, 0.6);
        std::printf("[ measured ] a fixed glide's point against double's: %.4f of the bound at worst\n", worst);
    }

    // A limit: the error is held to its word, so a point more than 2^31 frames under its time is
    // pulled as from 2^31 frames under and arrives later: from the word's least to the longest time,
    // half of double's pull at first, and 16 to 17 % later within 1 % of the jump.
    //
    // @relation(CAT-MULTITAP-023, scope=function)
    TEST(multitap_fixed_limits, APointFarUnderItsTimeIsPulledLess) {
        struct row {
            std::uint32_t glide, fixed, real;
        };
        for (const row& c : {row{64, 76, 65}, row{4800, 5566, 4801}, row{48000, 55636, 48001}}) {
            const auto r = glide_beside_double(c.glide, std::numeric_limits<std::int64_t>::min(), k_longest);
            EXPECT_EQ(r.within_fixed, c.fixed) << c.glide;
            EXPECT_EQ(r.within_double, c.real) << c.glide;
        }
        // From 0 frames the error is inside its word, and the two come on one frame.
        const auto zero = glide_beside_double(4800u, 0, k_longest);
        EXPECT_EQ(zero.within_fixed, 4801u);
        EXPECT_EQ(zero.within_double, 4801u);
    }

    /// The floor the limit states, in last bits, over an input within 0.89 of the format's one: q15's its
    /// rounding, q31's its weights', and Q4.27's between the two, its one 4 bits under its word's end.
    template <typename S>
    constexpr double stated_floor = std::is_same<S, q15>::value ? 0.5003 : (std::is_same<S, q31>::value ? 8.0 : 1.0);

    /// A tap gliding from 100 to 900 frames and back over noise within 0.89 of the format's one, against
    /// the read in `double` at the tap's own point: the largest difference, in last bits.
    template <typename S, delay_read Read>
    double floor_gliding() {
        constexpr std::size_t frames = 8000;
        constexpr double      one    = static_cast<double>(std::int64_t{1} << catenae::format_traits<S>::fraction_bits);
        using stage_type             = multitap<S, 1, 1, Read>;
        const auto          make     = [](std::uint32_t t) { return design<S, 1, Read>({{{t, k_f}}}, 1000, 900); };
        runner<stage_type>  r(stage_type(make(100)));
        std::vector<double> x(frames);
        multitap_support::noise_source<double> source;
        double                                 most = 0.0;
        for (std::size_t n = 0; n < frames; ++n) {
            if (n == 1000u || n == 2500u) {
                r.stage.set_design(make(n == 1000u ? 900u : 100u));
                r.run(nullptr, nullptr, 0);
            }
            const std::int64_t p  = r.st->taps[0].position;
            const auto         in = static_cast<storage_t<S>>(std::floor(1.78 * source.next() * one));
            storage_t<S>       out{};
            x[n] = static_cast<double>(in);
            r.run(&in, &out, 1);
            const double want = multitap_support::read_without_ring<double, Read>(
                x, 1, 0, static_cast<long>(n), static_cast<std::uint32_t>(p / (std::int64_t{1} << 32)),
                std::ldexp(static_cast<double>(p % (std::int64_t{1} << 32)), -32));
            const double held = std::min(std::max(want, static_cast<double>(std::numeric_limits<storage_t<S>>::min())),
                                         static_cast<double>(std::numeric_limits<storage_t<S>>::max()));
            most              = std::max(most, std::fabs(static_cast<double>(out) - held));
        }
        return most;
    }

    // A limit: what a gliding tap writes beside double's read at the tap's own point, a truncated read
    // exact and the others within the read's floor.
    //
    // @relation(CAT-MULTITAP-022, scope=function)
    TYPED_TEST(multitap_fixed, AGlidingReadIsWithinItsFloorOfDoubles) {
        using format = TypeParam;
        EXPECT_LE((floor_gliding<format, delay_read::truncated>()), 0.0);
        const double linear  = floor_gliding<format, delay_read::linear>();
        const double hermite = floor_gliding<format, delay_read::hermite>();
        EXPECT_LE(linear, stated_floor<format>);
        EXPECT_LE(hermite, stated_floor<format>);
        std::printf("[ measured ] a gliding read's floor against double: linear %.3f, Hermite %.3f of the last bit\n",
                    linear, hermite);
    }

    /// A tap from `from` to `to` frames at `first`, given `then` frames at `second` after `after`
    /// frames: the frames from that change to its rest, and its point's farthest either way.
    template <typename S>
    void changed_mid_glide(std::uint32_t from, std::uint32_t to, std::uint32_t then, std::uint32_t first,
                           std::uint32_t second, std::size_t after, std::size_t& rested, double& least, double& most) {
        using stage_type = multitap<S, 1, 1, delay_read::truncated>;
        const auto make  = [](std::uint32_t t, std::uint32_t g) {
            return design<S, 1, delay_read::truncated>({{{t, typename stage_type::fraction_type{0}}}}, 60000, g);
        };
        runner<stage_type> r(stage_type(make(from, first)));
        storage_t<S>       in{}, out{};
        r.stage.set_design(make(to, first));
        for (std::size_t n = 0; n < after; ++n) {
            r.run(&in, &out, 1);
        }
        r.stage.set_design(make(then, second));
        least  = 1e30;
        most   = -1e30;
        rested = 0;
        do {
            r.run(&in, &out, 1);
            ++rested;
            least = std::min(least, static_cast<double>(r.position(0)));
            most  = std::max(most, static_cast<double>(r.position(0)));
        } while (r.st->taps[0].gliding != 0u);
    }

    // A limit: a speed taken up into a much longer glide comes to rest sooner than double's: 1.32 % at
    // 4,800 then 480,000 frames and 4.83 % at 1 then 1,048,576, more than a glide from rest does,
    // whose speed is held to 2^61 where the design is taken up, so the point turns where double's runs
    // to its word's end.
    //
    // @relation(CAT-MULTITAP-024, scope=function)
    TEST(multitap_fixed_limits, ASpeedTakenIntoALongGlideRestsSooner) {
        std::size_t fixed = 0, real = 0;
        double      least = 0.0, most = 0.0;
        changed_mid_glide<q31>(9000, 3000, 3001, 480, 4800, 72, fixed, least, most);
        changed_mid_glide<double>(9000, 3000, 3001, 480, 4800, 72, real, least, most);
        EXPECT_EQ(fixed, 19343u);
        EXPECT_EQ(real, 19348u);
#if !defined(CATENAE_TEST_EMULATED) // 1.9 and 5.7 million frames a frame at a time: the hosts alone
        changed_mid_glide<q15>(9000, 3000, 3001, 4800, 480000, 723, fixed, least, most);
        EXPECT_EQ(fixed, 1893809u);
        EXPECT_NEAR(least, -74969.2, 0.05);
        changed_mid_glide<double>(9000, 3000, 3001, 4800, 480000, 723, real, least, most);
        EXPECT_EQ(real, 1919051u);
        changed_mid_glide<q4_27>(100, 48100, 48000, 1, 1048576, 1, fixed, least, most);
        EXPECT_EQ(fixed, 5468697u);
        EXPECT_NEAR(most, 476046615.0, 1.0);
        changed_mid_glide<double>(100, 48100, 48000, 1, 1048576, 1, real, least, most);
        EXPECT_EQ(real, 5746115u);
        EXPECT_NEAR(most, 2147483648.0, 1.0);
#endif
    }

} // namespace
