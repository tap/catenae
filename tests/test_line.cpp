/// @file test_line.cpp
/// @brief The line: its layout, its backing, its steps, every read against a model of the whole
/// input with no ring, from every frame of the line and in each format, the times it holds and
/// their ends, the forward recipe, its rounding and its checks (include/catenae/line.h).
//
// Copyright 2026 Timothy Place

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/line.h"
#include "catenae_test/check_trap.h"

namespace {

    using catenae::delay_read;
    using catenae::delay_read_after;
    using catenae::delay_read_before;
    using catenae::delay_read_points;
    using catenae::q15;
    using catenae::q31;
    using catenae::q4_27;
    using catenae::storage_t;

    template <typename S>
    constexpr bool k_fixed = catenae::format_traits<S>::is_fixed_point;

    constexpr std::size_t k_ch = 2;

    /// Whether two values are the same bits.
    template <typename V>
    bool same(V a, V b) {
        return std::memcmp(&a, &b, sizeof(V)) == 0;
    }

    /// A linear congruential sequence.
    struct sequence {
        std::uint32_t seed;

        std::uint32_t next() {
            seed = (seed * 1664525u) + 1013904223u;
            return seed;
        }
    };

    /// A value of `S` from the sequence: on [-0.5, 0.5) in float and double, any word in fixed point.
    template <typename S>
    storage_t<S> value_of(sequence& s) {
        const std::uint32_t u = s.next();
        if constexpr (k_fixed<S>) {
            using stored = storage_t<S>;
            if constexpr (sizeof(stored) == 2u) {
                return static_cast<stored>(static_cast<std::int32_t>(u >> 16u) - 32768);
            }
            else {
                return static_cast<stored>(static_cast<std::int64_t>(u) - 2147483648LL);
            }
        }
        else {
            return static_cast<S>((static_cast<double>(u >> 8u) / 16777216.0) - 0.5);
        }
    }

    /// A fraction of `S` from the sequence: on [0, 1) in float and double, a Q0.32 word in fixed point.
    template <typename S, delay_read Read>
    catenae::delay_line_read<S, Read> read_of(std::uint32_t frames, sequence& s) {
        const std::uint32_t u = Read == delay_read::truncated ? 0u : s.next();
        if constexpr (k_fixed<S>) {
            return catenae::delay_weights<S, Read>(frames, u);
        }
        else {
            return catenae::delay_weights<S, Read>(frames, static_cast<S>(static_cast<double>(u >> 8u) / 16777216.0));
        }
    }

    /// The model's read of channel `c` at absolute frame `at`, over the whole input `h` with no
    /// ring, a frame before the first written being zero, as `bind` leaves it.
    template <typename S, delay_read Read>
    storage_t<S> model(const std::vector<storage_t<S>>& h, std::int64_t at, const catenae::delay_line_read<S, Read>& r,
                       std::size_t c) {
        using stored           = storage_t<S>;
        const std::int64_t old = at - std::int64_t{r.frames} - std::int64_t{delay_read_before<Read>};
        const auto x = [&](std::int64_t p) { return p < 0 ? stored{0} : h[(static_cast<std::size_t>(p) * k_ch) + c]; };
        if constexpr (Read == delay_read::truncated) {
            return x(old);
        }
        else if constexpr (k_fixed<S>) {
            std::int64_t y = 0;
            for (std::size_t j = 0; j < delay_read_points<Read>; ++j) {
                y += std::int64_t{r.weights[j]} * x(old + static_cast<std::int64_t>(j));
            }
            const std::int64_t q  = (y + 0x20000000) >> 30; // floor: the battery's compilers shift arithmetically
            const auto         lo = std::int64_t{std::numeric_limits<stored>::min()};
            const auto         hi = std::int64_t{std::numeric_limits<stored>::max()};
            return static_cast<stored>(q < lo ? lo : (q > hi ? hi : q));
        }
        else {
            S y = S{0};
            for (std::size_t j = 0; j < delay_read_points<Read>; ++j) {
                y += r.weights[j] * x(old + static_cast<std::int64_t>(j));
            }
            return y;
        }
    }

    /// Every read the rule says a line holds, against the model: lines of 1 to 12 frames, each
    /// pushed frame by frame past twice around, every frame `from` names counted from it at every
    /// time between the two ends. Returns the reads compared.
    template <typename S, delay_read Read>
    std::size_t every_read(std::uint32_t seed) {
        using stored     = storage_t<S>;
        std::size_t done = 0;
        sequence    s{seed};
        for (std::uint32_t length = 1; length <= 12u; ++length) {
            std::vector<stored>    backing(length * k_ch + 3u, stored{1}); // three values past the line stay
            catenae::line<S, k_ch> ln{};
            std::vector<stored>    h;
            ln.bind(catenae::span<stored>(backing.data(), backing.size()), length);
            for (std::uint32_t t = 1; t <= (2u * length) + 3u; ++t) {
                stored frame[k_ch];
                for (stored& v : frame) {
                    v = value_of<S>(s);
                    h.push_back(v);
                }
                const std::uint32_t pushed = ln.push(frame);
                EXPECT_EQ(pushed, (t - 1u) % length);
                EXPECT_EQ(ln.before(ln.write), pushed);
                const auto newest = static_cast<std::int64_t>(t) - 1;
                for (std::int32_t ahead = -static_cast<std::int32_t>(length - 1u); ahead <= 1; ++ahead) {
                    if (std::int64_t{length} < std::int64_t{1} + delay_read_before<Read> - ahead) {
                        continue; // too short for any read at this frame
                    }
                    const auto from = static_cast<std::uint32_t>((((newest + ahead) % length) + length) % length);
                    const std::uint32_t least = catenae::line_least_frames<Read>(ahead);
                    const std::uint32_t most  = catenae::line_most_frames<Read>(length, ahead);
                    for (std::uint32_t d = least; d <= most; ++d) {
                        const auto r = read_of<S, Read>(d, s);
                        for (std::size_t c = 0; c < k_ch; ++c) {
                            const stored want = model<S, Read>(h, newest + ahead, r, c);
                            EXPECT_TRUE(same(ln.read(r, from, c), want))
                                << "length " << length << ", frame " << t << ", ahead " << ahead << ", frames " << d;
                            EXPECT_TRUE(same(ln.rounded(ln.sum(r, from, c)), want));
                            ++done;
                        }
                    }
                }
            }
            for (std::size_t i = length * k_ch; i < backing.size(); ++i) {
                EXPECT_TRUE(same(backing[i], stored{1})); // nothing past the line is written
            }
        }
        return done;
    }

    /// The reads `every_read` compares in each format: the sum over every line, frame and `from`
    /// of the times between the two ends, two channels each.
    constexpr std::size_t k_reads_truncated = 18720;
    constexpr std::size_t k_reads_linear    = 15268;
    constexpr std::size_t k_reads_hermite   = 11490;

    template <typename S>
    class line_typed : public ::testing::Test {};

    using formats = ::testing::Types<float, double, q15, q31, q4_27>;
    TYPED_TEST_SUITE(line_typed, formats, );


    // @relation(CAT-LINE-001, scope=function)
    TYPED_TEST(line_typed, ItIsAnAggregateOfThreeWords) {
        using sample = TypeParam;
        using ln     = catenae::line<sample, k_ch>;
        static_assert(std::is_aggregate<ln>::value, "an aggregate");
        static_assert(std::is_trivially_copyable<ln>::value, "trivially copyable");
        static_assert(std::is_same<typename ln::value_type, storage_t<sample>>::value, "its values are the format's");
        static_assert(
            std::is_same<typename ln::sum_type, std::conditional_t<k_fixed<sample>, std::int64_t, sample>>::value,
            "its sum is the format's or an int64");
        EXPECT_EQ(sizeof(ln), sizeof(void*) == 4u ? 12u : 16u);
        const ln zero{};
        EXPECT_EQ(zero.values, nullptr);
        EXPECT_EQ(zero.length, 0u);
        EXPECT_EQ(zero.write, 0u);
    }


    // @relation(CAT-LINE-002, scope=function)
    TYPED_TEST(line_typed, BindingEmptiesTheFramesItViews) {
        using sample = TypeParam;
        using stored = storage_t<sample>;
        std::vector<stored>         backing(7u * k_ch + 2u, stored{3});
        catenae::line<sample, k_ch> ln{};
        ln.write = 5u;
        ln.bind(catenae::span<stored>(backing.data(), backing.size()), 7u);
        EXPECT_EQ(ln.values, backing.data());
        EXPECT_EQ(ln.length, 7u);
        EXPECT_EQ(ln.write, 0u);
        for (std::size_t i = 0; i < backing.size(); ++i) {
            EXPECT_TRUE(same(backing[i], i < 7u * k_ch ? stored{0} : stored{3})) << i;
        }
        EXPECT_EQ((catenae::line<sample, k_ch>::values_for(7u)), 7u * k_ch);
        EXPECT_EQ((catenae::line<sample, 3>::values_for(SIZE_MAX / 3u + 1u)), SIZE_MAX);
        EXPECT_EQ((catenae::line<sample, 3>::values_for(SIZE_MAX / 3u)), (SIZE_MAX / 3u) * 3u);
    }


    // @relation(CAT-LINE-003, scope=function)
    TYPED_TEST(line_typed, APushWritesAtWriteAndStepsAroundTheEnd) {
        using sample = TypeParam;
        using stored = storage_t<sample>;
        std::vector<stored>         backing(3u * k_ch);
        catenae::line<sample, k_ch> ln{};
        ln.bind(catenae::span<stored>(backing.data(), backing.size()), 3u);
        for (std::uint32_t t = 0; t < 7u; ++t) {
            const stored        frame[k_ch] = {static_cast<stored>(t + 1u), static_cast<stored>(t + 11u)};
            const std::uint32_t w           = ln.write;
            EXPECT_EQ(ln.push(frame), w);
            EXPECT_EQ(w, t % 3u);
            EXPECT_EQ(ln.write, ln.after(w));
            EXPECT_EQ(ln.before(ln.write), w);
            EXPECT_EQ(ln.frame(w), backing.data() + (w * k_ch));
            EXPECT_TRUE(same(ln.frame(w)[0], frame[0]));
            EXPECT_TRUE(same(ln.frame(w)[1], frame[1]));
        }
        EXPECT_EQ(ln.after(2u), 0u);
        EXPECT_EQ(ln.after(0u), 1u);
        EXPECT_EQ(ln.before(0u), 2u);
        EXPECT_EQ(ln.before(2u), 1u);
    }


    // @relation(CAT-LINE-004, CAT-LINE-005, CAT-LINE-006, scope=function)
    TYPED_TEST(line_typed, EveryReadItHoldsIsTheModelsFromEveryFrame) {
        using sample = TypeParam;
        static_assert(delay_read_points<delay_read::truncated> == 1u && delay_read_points<delay_read::linear> == 2u
                          && delay_read_points<delay_read::hermite> == 4u,
                      "the points");
        static_assert(delay_read_before<delay_read::truncated> == 0u && delay_read_before<delay_read::linear> == 1u
                          && delay_read_before<delay_read::hermite> == 2u,
                      "the frames before");
        static_assert(delay_read_after<delay_read::truncated> == 0u && delay_read_after<delay_read::linear> == 0u
                          && delay_read_after<delay_read::hermite> == 1u,
                      "the frames after");
        EXPECT_EQ((every_read<sample, delay_read::truncated>(11u)), k_reads_truncated);
        EXPECT_EQ((every_read<sample, delay_read::linear>(12u)), k_reads_linear);
        EXPECT_EQ((every_read<sample, delay_read::hermite>(13u)), k_reads_hermite);
    }


    template <typename S>
    void one_past_each_end_at(const catenae::line<S, k_ch>& ln, std::uint32_t length, std::uint32_t t,
                              std::int32_t ahead) {
        using stored              = storage_t<S>;
        const auto          from  = static_cast<std::uint32_t>((std::int64_t{t} - 1 + ahead) % length);
        const std::uint32_t most  = catenae::line_most_frames<delay_read::truncated>(length, ahead);
        const std::uint32_t least = catenae::line_least_frames<delay_read::truncated>(ahead);
        // Past the most: still inside the backing where most + 1 <= length.
        if (most + 1u <= length) {
            const catenae::delay_line_read<S, delay_read::truncated> r{most + 1u, {}, {k_fixed<S> ? 0 : 1}};
            const auto want = static_cast<stored>(static_cast<std::int64_t>(t) + ahead - (most + 1u));
            EXPECT_FALSE(same(ln.read(r, from, 0), want)) << length << ' ' << t << ' ' << ahead;
        }
        if (least > 0u) {
            const catenae::delay_line_read<S, delay_read::truncated> r{least - 1u, {}, {k_fixed<S> ? 0 : 1}};
            const auto want = static_cast<stored>(static_cast<std::int64_t>(t) + ahead - (least - 1u));
            EXPECT_FALSE(same(ln.read(r, from, 0), want)) << length << ' ' << t << ' ' << ahead;
        }
    }


    /// One past each end the read at that frame takes a frame of another time: each frame of the
    /// input holds a value of its own, so the truncated read names the frame it took.
    template <typename S>
    void one_past_each_end() {
        using stored = storage_t<S>;
        for (std::uint32_t length = 2; length <= 9u; ++length) {
            std::vector<stored>    backing(length * k_ch);
            catenae::line<S, k_ch> ln{};
            ln.bind(catenae::span<stored>(backing.data(), backing.size()), length);
            for (std::uint32_t t = 1; t <= 2u * length; ++t) {
                const stored frame[k_ch] = {static_cast<stored>(t), static_cast<stored>(1000u + t)};
                static_cast<void>(ln.push(frame));
                if (t < length) {
                    continue; // the line is full from here on, so every frame it holds is the input's
                }
                for (std::int32_t ahead = -static_cast<std::int32_t>(length - 1u); ahead <= 1; ++ahead) {
                    one_past_each_end_at(ln, length, t, ahead);
                }
            }
        }
    }


    // @relation(CAT-LINE-006, scope=function)
    TYPED_TEST(line_typed, OnePastEitherEndIsAnotherFrame) {
        one_past_each_end<TypeParam>();
    }


    // @relation(CAT-LINE-007, scope=function)
    TEST(line, ItsLengthForALongestTime) {
        static_assert(catenae::line_frames_for<delay_read::truncated>(10u) == 11u, "truncated");
        static_assert(catenae::line_frames_for<delay_read::linear>(10u) == 12u, "linear");
        static_assert(catenae::line_frames_for<delay_read::hermite>(10u) == 13u, "Hermite");
        static_assert(catenae::delay_read_longest<delay_read::truncated> == 0xFFFFFFFEu, "truncated's longest");
        static_assert(catenae::delay_read_longest<delay_read::hermite> == 0xFFFFFFFCu, "Hermite's longest");
        static_assert(
            catenae::line_frames_for<delay_read::truncated>(catenae::delay_read_longest<delay_read::truncated>)
                == 0xFFFFFFFFu,
            "the longest fits 32 bits");
        static_assert(catenae::line_frames_for<delay_read::linear>(catenae::delay_read_longest<delay_read::linear>)
                          == 0xFFFFFFFFu,
                      "the longest fits 32 bits");
        static_assert(catenae::line_frames_for<delay_read::hermite>(catenae::delay_read_longest<delay_read::hermite>)
                          == 0xFFFFFFFFu,
                      "the longest fits 32 bits");
        // The ends at the three frames the library's stages count from.
        static_assert(catenae::line_least_frames<delay_read::hermite>(0) == 1u, "the frame pushed");
        static_assert(catenae::line_least_frames<delay_read::hermite>(4) == 5u, "a chunk of 4 not yet written");
        static_assert(catenae::line_least_frames<delay_read::linear>(-3) == 0u, "a frame of a chunk pushed");
        static_assert(catenae::line_most_frames<delay_read::hermite>(13u, 0) == 10u, "the frame pushed");
        static_assert(catenae::line_most_frames<delay_read::hermite>(13u, 1) == 11u, "the frame not yet written");
        static_assert(catenae::line_most_frames<delay_read::linear>(12u, -3) == 7u, "a frame of a chunk pushed");
        static_assert(catenae::line_most_frames<delay_read::hermite>(0xFFFFFFFFu, 0)
                          == catenae::delay_read_longest<delay_read::hermite>,
                      "near 2^32");
    }


    // @relation(CAT-LINE-008, CAT-DELAY-LINE-003, CAT-DELAY-LINE-004, CAT-DELAY-LINE-005, scope=function)
    TEST(line, TheWeightsAreTheDelayLines) {
        // Compared by their bits: the battery compares no float with ==.
        const auto t = catenae::delay_weights<float, delay_read::truncated>(3u, 0.0f);
        EXPECT_EQ(t.frames, 3u);
        EXPECT_TRUE(same(t.weights[0], 1.0f));
        const auto l = catenae::delay_weights<double, delay_read::linear>(2u, 0.25);
        EXPECT_TRUE(same(l.weights[0], 0.25) && same(l.weights[1], 0.75)); // oldest frame first
        // A fraction of exactly 1 gives exact weights, in a constant expression too.
        constexpr auto h1 = catenae::delay_weights<float, delay_read::hermite>(0u, 1.0f);
        EXPECT_TRUE(same(h1.weights, std::array<float, 4>{0.0f, 1.0f, 0.0f, 0.0f}));
        constexpr auto d1 = catenae::delay_weights<double, delay_read::hermite>(0u, 1.0);
        EXPECT_TRUE(same(d1.weights, std::array<double, 4>{0.0, 1.0, 0.0, 0.0}));
        const auto h0 = catenae::delay_weights<double, delay_read::hermite>(0u, 0.0);
        EXPECT_TRUE(same(h0.weights, std::array<double, 4>{0.0, 0.0, 1.0, 0.0}));
        // Keys' weights at a half, -1/16, 9/16, 9/16, -1/16.
        const auto hh = catenae::delay_weights<double, delay_read::hermite>(5u, 0.5);
        EXPECT_TRUE(same(hh.weights, std::array<double, 4>{-0.0625, 0.5625, 0.5625, -0.0625}));
    }


    // @relation(CAT-LINE-008, CAT-DELAY-LINE-025, scope=function)
    TEST(line, TheFixedPointWeightsAreTheDelayLines) {
        // In Q1.30 from Q0.32, summing to 1 exactly.
        constexpr auto q = catenae::delay_weights<q31, delay_read::hermite>(5u, 0x80000000u);
        static_assert(q.weights[0] == -67108864 && q.weights[1] == 603979776 && q.weights[2] == 603979776
                          && q.weights[3] == -67108864,
                      "Hermite at a half in Q1.30");
        constexpr auto ql = catenae::delay_weights<q15, delay_read::linear>(1u, 0x40000000u);
        static_assert(ql.weights[0] == 0x10000000 && ql.weights[1] == 0x30000000, "linear at a quarter in Q1.30");
        sequence s{5u};
        for (int i = 0; i < 1000; ++i) {
            const std::uint32_t u   = s.next();
            const auto          r   = catenae::delay_weights<q4_27, delay_read::hermite>(7u, u);
            std::int64_t        sum = 0;
            for (const std::int32_t w : r.weights) {
                sum += w;
            }
            EXPECT_EQ(sum, std::int64_t{0x40000000}) << u;
            EXPECT_EQ(r.frames, 7u);
            EXPECT_EQ(r.fraction, u);
        }
    }


    // @relation(CAT-LINE-004, scope=function)
    TEST(line, AReadCountedForwardIsAReadBackFromTheFrameAfter) {
        catenae::line<double, 1>  ld{};
        catenae::line<q31, 1>     lq{};
        std::vector<double>       bd(8);
        std::vector<std::int32_t> bq(8);
        ld.bind(catenae::span<double>(bd.data(), bd.size()), 8u);
        lq.bind(catenae::span<std::int32_t>(bq.data(), bq.size()), 8u);
        for (int i = 0; i < 11; ++i) {
            const double       vd = i == 5 ? 8000.0 : (i == 6 ? 9000.0 : 0.0);
            const std::int32_t vq = i == 5 ? 8000 : (i == 6 ? 9000 : 0);
            static_cast<void>(ld.push(&vd));
            static_cast<void>(lq.push(&vq));
        }
        const std::uint32_t p = 5u; // frame p holds 8000, the next 9000
        // g = 1/2: from the frame after p, 0 frames and the fraction 1 - g.
        const auto rd = catenae::delay_weights<double, delay_read::linear>(0u, 0.5);
        const auto rq = catenae::delay_weights<q31, delay_read::linear>(0u, 0x80000000u);
        EXPECT_TRUE(same(ld.read(rd, ld.after(p), 0), 8500.0));
        EXPECT_EQ(lq.read(rq, lq.after(p), 0), 8500);
        // g = 1/4: 8250.
        const auto rd4 = catenae::delay_weights<double, delay_read::linear>(0u, 0.75);
        const auto rq4 = catenae::delay_weights<q31, delay_read::linear>(0u, 0xC0000000u);
        EXPECT_TRUE(same(ld.read(rd4, ld.after(p), 0), 8250.0));
        EXPECT_EQ(lq.read(rq4, lq.after(p), 0), 8250);
        // g = 0: from p itself, 0 frames and the fraction 0.
        const auto zd = catenae::delay_weights<double, delay_read::linear>(0u, 0.0);
        const auto zq = catenae::delay_weights<q31, delay_read::linear>(0u, 0u);
        EXPECT_TRUE(same(ld.read(zd, p, 0), 8000.0));
        EXPECT_EQ(lq.read(zq, p, 0), 8000);
        const auto td = catenae::delay_weights<double, delay_read::truncated>(0u, 0.0);
        EXPECT_TRUE(same(ld.read(td, p, 0), 8000.0));
    }


    // @relation(CAT-LINE-003, CAT-LINE-005, scope=function)
    TYPED_TEST(line_typed, ALineNotPushedReadsTheSameAgain) {
        using sample = TypeParam;
        using stored = storage_t<sample>;
        std::vector<stored>         backing(9u * k_ch);
        catenae::line<sample, k_ch> ln{};
        ln.bind(catenae::span<stored>(backing.data(), backing.size()), 9u);
        sequence s{21u};
        for (int i = 0; i < 13; ++i) {
            stored frame[k_ch];
            for (stored& v : frame) {
                v = value_of<sample>(s);
            }
            static_cast<void>(ln.push(frame));
        }
        const std::uint32_t write = ln.write;
        std::vector<stored> first;
        // A point that moves over the frozen line, from the newest frame back, at every fraction.
        for (int pass = 0; pass < 2; ++pass) {
            sequence      f{77u};
            std::uint32_t at = ln.before(ln.write);
            std::size_t   n  = 0;
            for (std::uint32_t d = 1; d <= 6u; ++d) {
                const auto r = read_of<sample, delay_read::hermite>(d, f);
                for (std::size_t c = 0; c < k_ch; ++c) {
                    const stored v = ln.read(r, at, c);
                    if (pass == 0) {
                        first.push_back(v);
                    }
                    else {
                        EXPECT_TRUE(same(v, first[n]));
                    }
                    ++n;
                }
                at = ln.before(at);
            }
        }
        EXPECT_EQ(ln.write, write);
    }


    // @relation(CAT-LINE-005, scope=function)
    TYPED_TEST(line_typed, TheSumIsRoundedOnceHalfUpAndSaturated) {
        using sample    = TypeParam;
        using stored    = storage_t<sample>;
        using line_type = catenae::line<sample, 1>;
        if constexpr (k_fixed<sample>) {
            EXPECT_EQ(line_type::rounded(std::int64_t{0x20000000}), stored{1});                // +1/2 up
            EXPECT_EQ(line_type::rounded(std::int64_t{0x1FFFFFFF}), stored{0});                // under a half
            EXPECT_EQ(line_type::rounded(-std::int64_t{0x20000000}), stored{0});               // -1/2 up
            EXPECT_EQ(line_type::rounded(-std::int64_t{0x20000001}), static_cast<stored>(-1)); // past -1/2
            EXPECT_EQ(line_type::rounded(std::int64_t{1} << 62), std::numeric_limits<stored>::max());
            EXPECT_EQ(line_type::rounded(-(std::int64_t{1} << 62)), std::numeric_limits<stored>::min());
            // A linear read of two full-scale frames whose weights sum past 1 saturates.
            std::vector<stored> backing(2);
            line_type           ln{};
            ln.bind(catenae::span<stored>(backing.data(), backing.size()), 2u);
            const stored top = std::numeric_limits<stored>::max();
            static_cast<void>(ln.push(&top));
            static_cast<void>(ln.push(&top));
            const catenae::delay_line_read<sample, delay_read::linear> r{0u, 0u, {0x30000000, 0x30000000}}; // 3/4 each
            EXPECT_EQ(ln.sum(r, 1u, 0), (std::int64_t{0x60000000} * top));
            EXPECT_EQ(ln.read(r, 1u, 0), top);
        }
        else {
            EXPECT_TRUE(same(line_type::rounded(sample(0.375)), sample(0.375)));
            std::vector<stored> backing(2);
            line_type           ln{};
            ln.bind(catenae::span<stored>(backing.data(), backing.size()), 2u);
            const stored a = sample(0.5);
            const stored b = sample(-0.25);
            static_cast<void>(ln.push(&a));
            static_cast<void>(ln.push(&b));
            const catenae::delay_line_read<sample, delay_read::linear> r{
                0u, sample(0.25), {sample(0.25), sample(0.75)}};
            EXPECT_TRUE(same(ln.read(r, 1u, 0), static_cast<sample>((sample(0.25) * a) + (sample(0.75) * b))));
        }
    }


    // @relation(CAT-LINE-009, scope=function)
    TEST(line, TheAuditLevelChecksWhatEachMemberIndexes) {
        if (!catenae::detail::k_audit_level) {
            return; // the boundary level checks nothing in the line
        }
        using catenae::check;
        catenae::line<float, 2> unbound{};
        std::vector<float>      backing(8);
        catenae::line<float, 2> ln{};
        const float             frame[2] = {1.0f, 2.0f};
        const auto              r        = catenae::delay_weights<float, delay_read::hermite>(1u, 0.5f);
        const auto              t        = catenae::delay_weights<float, delay_read::truncated>(4u, 0.0f);
        CATENAE_EXPECT_CHECK(check::index_out_of_range, ln.bind(catenae::span<float>(backing.data(), 8u), 0u));
        CATENAE_EXPECT_CHECK(check::index_out_of_range, ln.bind(catenae::span<float>(backing.data(), 8u), 5u));
        CATENAE_EXPECT_NO_CHECK(ln.bind(catenae::span<float>(backing.data(), 8u), 4u));
        CATENAE_EXPECT_CHECK(check::index_out_of_range, static_cast<void>(unbound.push(frame)));
        CATENAE_EXPECT_CHECK(check::index_out_of_range, static_cast<void>(unbound.read(t, 0u, 0)));
        CATENAE_EXPECT_CHECK(check::index_out_of_range, static_cast<void>(unbound.sum(r, 0u, 0)));
        CATENAE_EXPECT_CHECK(check::index_out_of_range, static_cast<void>(unbound.frame(0u)));
        CATENAE_EXPECT_CHECK(check::index_out_of_range, static_cast<void>(ln.after(4u)));
        CATENAE_EXPECT_CHECK(check::index_out_of_range, static_cast<void>(ln.before(4u)));
        CATENAE_EXPECT_CHECK(check::index_out_of_range, static_cast<void>(ln.frame(4u)));
        CATENAE_EXPECT_CHECK(check::index_out_of_range, static_cast<void>(ln.read(r, 4u, 0))); // `from` past the line
        CATENAE_EXPECT_CHECK(check::index_out_of_range, static_cast<void>(ln.read(r, 0u, 2))); // a channel past `Ch`
        const auto far = catenae::delay_weights<float, delay_read::hermite>(3u, 0.5f);         // 3 + 2 > 4
        CATENAE_EXPECT_CHECK(check::index_out_of_range, static_cast<void>(ln.sum(far, 0u, 0)));
        const auto five = catenae::delay_weights<float, delay_read::truncated>(5u, 0.0f);
        CATENAE_EXPECT_CHECK(check::index_out_of_range, static_cast<void>(ln.read(five, 0u, 0)));
        CATENAE_EXPECT_NO_CHECK(static_cast<void>(ln.read(t, 0u, 1))); // 4 + 0 <= 4
        ln.write = 4u;
        CATENAE_EXPECT_CHECK(check::index_out_of_range, static_cast<void>(ln.push(frame)));
        CATENAE_EXPECT_CHECK(check::index_out_of_range,
                             static_cast<void>(catenae::line_frames_for<delay_read::linear>(0xFFFFFFFEu)));
        CATENAE_EXPECT_CHECK(check::index_out_of_range,
                             static_cast<void>(catenae::line_most_frames<delay_read::hermite>(2u, 0)));
        CATENAE_EXPECT_NO_CHECK(static_cast<void>(catenae::line_most_frames<delay_read::hermite>(3u, 0)));
    }


    // @relation(CAT-LINE-010, scope=function)
    TYPED_TEST(line_typed, AReadOfTheWholeLineFromTheFramePushedIsThatFrame) {
        using sample = TypeParam;
        using stored = storage_t<sample>;
        std::vector<stored>      backing(5u);
        catenae::line<sample, 1> ln{};
        ln.bind(catenae::span<stored>(backing.data(), backing.size()), 5u);
        for (std::uint32_t t = 1; t <= 7u; ++t) {
            const auto          v = static_cast<stored>(t);
            const std::uint32_t w = ln.push(&v);
            // `length - delay_read_before` frames back from the frame pushed is past the most, and
            // inside the backing, so no level checks it: it reads the frame just pushed.
            const catenae::delay_line_read<sample, delay_read::truncated> r{5u, {}, {k_fixed<sample> ? 0 : 1}};
            EXPECT_GT(r.frames, (catenae::line_most_frames<delay_read::truncated>(5u, 0)));
            stored got{};
            CATENAE_EXPECT_NO_CHECK(got = ln.read(r, w, 0));
            EXPECT_TRUE(same(got, v));
        }
    }


    // @relation(CAT-LINE-011, scope=function)
    TEST(line, WeightsWhoseSizesSumToFourHoldTheSum) {
        // Four Hermite weights of size 1 in Q1.30 over the most negative word of 32 bits: the sum
        // is -2^63, the int64's least, and no more weight than that is held.
        std::vector<std::int32_t> backing(4);
        catenae::line<q31, 1>     ln{};
        ln.bind(catenae::span<std::int32_t>(backing.data(), backing.size()), 4u);
        const std::int32_t low = std::numeric_limits<std::int32_t>::min();
        for (int i = 0; i < 4; ++i) {
            static_cast<void>(ln.push(&low));
        }
        const catenae::delay_line_read<q31, delay_read::hermite> r{
            1u, 0u, {0x40000000, 0x40000000, 0x40000000, 0x40000000}};
        EXPECT_EQ(ln.sum(r, 3u, 0), std::numeric_limits<std::int64_t>::min());
        EXPECT_EQ(ln.read(r, 3u, 0), low);
    }

} // namespace
