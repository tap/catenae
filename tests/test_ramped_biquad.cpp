/// @file test_ramped_biquad.cpp
/// @brief ramped_biquad's contract (include/catenae/ramped_biquad.h).
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/biquad.h"
#include "catenae/chain.h"
#include "catenae/check.h"
#include "catenae/compiler.h"
#include "catenae/gain.h"
#include "catenae/ramped_biquad.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/floating_point.h"
#include "catenae_test/harness.h"
#include "lowpass_table.h"

namespace {

    template <typename T>
    class ramped_biquad_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(ramped_biquad_formats, formats, );

    using catenae::biquad_response;

    template <typename S, std::size_t K>
    using table_of = typename catenae::biquad_design<S, K>::table_type;

    template <typename S, std::size_t Order>
    catenae::biquad_design<S, Order / 2> butterworth_at(double fc) {
        const auto d = catenae::butterworth_design<S, Order>::from_spec(catenae::butterworth_spec{fc});
        EXPECT_TRUE(d.has_value()) << Order << " at " << fc;
        return *d;
    }

    template <typename S>
    catenae::biquad_design<S> cookbook(biquad_response r, double f0, double q, double g = 0.0) {
        const auto d = catenae::biquad_design<S>::from_spec({r, f0, q, g});
        EXPECT_TRUE(d.has_value()) << static_cast<int>(r) << " at " << f0;
        return *d;
    }

    template <typename S>
    std::vector<S> noise(std::size_t values, std::uint32_t seed, double level = 1.0) {
        catenae_test::signal s(seed);
        std::vector<S>       v(values);
        for (S& x : v) {
            x = static_cast<S>(level * static_cast<double>(s.next<S>()));
        }
        return v;
    }

    /// A stage's run over `frames` frames of `in` from frame `at`, into `out` at the same place.
    template <typename Stage, typename S>
    void run(const Stage& stage, typename Stage::state& st, const std::vector<S>& in, std::vector<S>& out,
             std::size_t at, std::size_t frames) {
        constexpr std::size_t ch = Stage::input_port::channels;
        catenae::no_workspace ws{};
        ASSERT_EQ(stage.run(st, ws, catenae::span<const S>(in.data() + at * ch, frames * ch),
                            catenae::span<S>(out.data() + at * ch, frames * ch)),
                  frames);
    }

    /// The frames a ramp of `length` frames takes: at least 3.
    constexpr std::uint32_t whole(std::uint32_t length) {
        return length > 3 ? length : 3;
    }

    /// The rows of the k-th frame of a ramp that takes `length` frames (k from 2, 3 frames at
    /// least), which starts from the rows `start` of its second frame: those, and from the third
    /// the goal less a step for each frame left, as the requirement writes it.
    template <typename S, std::size_t K>
    table_of<S, K> ramp_rows(const table_of<S, K>& start, const table_of<S, K>& goal, std::uint32_t length,
                             std::uint32_t k) {
        if (k == 2) {
            return start;
        }
        table_of<S, K> rows{};
        for (std::size_t s = 0; s < K; ++s) {
            for (std::size_t j = 0; j < 5; ++j) {
                const S step = (goal[s][j] - start[s][j]) / static_cast<S>(length - 2);
                const S back = step * static_cast<S>(length - k);
                rows[s][j]   = goal[s][j] - back;
            }
        }
        return rows;
    }

    /// What the kernel reads in the k-th frame of a ramp (k from 1): that frame's b0, the next
    /// frame's b1 and a1, and b2 and a2 of the frame after that. The first frame's b0 is `first`'s, the
    /// rows that frame would have had without the new design.
    template <typename S, std::size_t K>
    table_of<S, K> rows_read(const table_of<S, K>& first, const table_of<S, K>& start, const table_of<S, K>& goal,
                             std::uint32_t length, std::uint32_t k) {
        const table_of<S, K> own = k == 1 ? first : ramp_rows<S, K>(start, goal, length, k);
        const table_of<S, K> one = ramp_rows<S, K>(start, goal, length, std::min(k + 1, length));
        const table_of<S, K> two = ramp_rows<S, K>(start, goal, length, std::min(k + 2, length));
        table_of<S, K>       rows{};
        for (std::size_t s = 0; s < K; ++s) {
            rows[s] = {own[s][0], one[s][1], two[s][2], one[s][3], two[s][4]};
        }
        return rows;
    }

    template <typename T>
    bool bits_equal(const T& a, const T& b) {
        return std::memcmp(&a, &b, sizeof(T)) == 0;
    }

    /// The histories of a ramped stage as the plain stage's state.
    template <typename S, std::size_t Ch, std::size_t K>
    typename catenae::biquad<S, Ch, K>::state histories(const typename catenae::ramped_biquad<S, Ch, K>::state& st) {
        typename catenae::biquad<S, Ch, K>::state plain{};
        plain.z = st.z;
        return plain;
    }

    // @relation(CAT-RAMPED-BIQUAD-001, scope=function)
    TYPED_TEST(ramped_biquad_formats, AtRestItIsBiquad) {
        constexpr std::size_t                          ch     = 3;
        constexpr std::size_t                          frames = 500;
        const auto                                     design = butterworth_at<TypeParam, 4>(0.1);
        const catenae::ramped_biquad<TypeParam, ch, 2> stage(design, 64);
        const catenae::biquad<TypeParam, ch, 2>        plain(design);
        typename decltype(stage)::state                st;
        typename decltype(plain)::state                st_plain{};
        std::memset(&st, 0xA5, sizeof st);
        catenae::stage_traits<catenae::ramped_biquad<TypeParam, ch, 2>>::reset(stage, st);
        const std::vector<TypeParam> in = noise<TypeParam>(frames * ch, 5);
        std::vector<TypeParam>       out(in.size());
        std::vector<TypeParam>       want(in.size());
        run(stage, st, in, out, 0, frames);
        run(plain, st_plain, in, want, 0, frames);
        EXPECT_EQ(std::memcmp(out.data(), want.data(), out.size() * sizeof(TypeParam)), 0);
        EXPECT_EQ(st.remaining, 0u);
        // In place, the same bits.
        typename decltype(stage)::state again{};
        catenae::stage_traits<catenae::ramped_biquad<TypeParam, ch, 2>>::reset(stage, again);
        std::vector<TypeParam> buffer = in;
        run(stage, again, buffer, buffer, 0, frames);
        EXPECT_EQ(std::memcmp(buffer.data(), want.data(), want.size() * sizeof(TypeParam)), 0);
        // The generic tests: reset over any storage, the counts, the arrival numbers, any split into calls.
        const catenae::ramped_biquad<TypeParam, 2, 1> one(cookbook<TypeParam>(biquad_response::peaking, 0.05, 2.0, 6.0),
                                                          48);
        const catenae::ramped_butterworth<TypeParam, 3, 8> eighth(butterworth_at<TypeParam, 8>(0.2), 480);
        EXPECT_TRUE(catenae_test::reset_ignores_storage(one));
        EXPECT_TRUE(catenae_test::counts_are_exact(one));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(one, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(one));
        EXPECT_TRUE(catenae_test::reset_ignores_storage(eighth));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(eighth));
    }

    // Every frame of a ramp runs every channel through the kernel over the rows the formula gives,
    // each coefficient of the frame its product is used in; the last frame's are the goal's.
    // @relation(CAT-RAMPED-BIQUAD-002, scope=function)
    TYPED_TEST(ramped_biquad_formats, ANewFilterIsReachedOverTheRamp) {
        constexpr std::size_t   ch     = 2;
        constexpr std::uint32_t length = 8;
        constexpr std::size_t   before = 40;
        const auto              first  = butterworth_at<TypeParam, 4>(0.05);
        const auto              second = butterworth_at<TypeParam, 4>(0.2);
        using stage_t                  = catenae::ramped_butterworth<TypeParam, ch, 4>;
        stage_t                 stage(first, length);
        typename stage_t::state st{};
        catenae::stage_traits<stage_t>::reset(stage, st);
        const std::vector<TypeParam> in = noise<TypeParam>((before + length) * ch, 11);
        std::vector<TypeParam>       out(in.size());
        run(stage, st, in, out, 0, before);
        std::array<TypeParam, ch * 4> z = st.z; // the histories the ramp starts on
        stage.set_design(stage.design().with_filter(second));
        for (std::uint32_t k = 1; k <= length; ++k) {
            run(stage, st, in, out, before + k - 1, 1);
            const auto rows = rows_read<TypeParam, 2>(first.table(), first.table(), second.table(), length, k);
            EXPECT_EQ(st.remaining, length - k);
            for (std::size_t c = 0; c < ch; ++c) {
                const TypeParam want = catenae::detail::biquad_cascade_frame<TypeParam, 2>(
                    rows, z.data() + c * 4, in[(before + k - 1) * ch + c]);
                EXPECT_TRUE(bits_equal(want, out[(before + k - 1) * ch + c])) << "frame " << k << " channel " << c;
            }
        }
        EXPECT_TRUE(bits_equal(rows_read<TypeParam, 2>(first.table(), first.table(), second.table(), length, length),
                               second.table())); // the goal, exactly
        EXPECT_TRUE(bits_equal(st.z, z));
    }

    /// Direct form I in long double, one channel, its rows given frame by frame: each section's output
    /// from its input's and its own last two values, which are signals and not products.
    template <typename S, std::size_t K>
    class direct_form {
      public:
        double frame(const table_of<S, K>& rows, S x) {
            long double v = static_cast<long double>(x);
            for (std::size_t s = 0; s < K; ++s) {
                const auto        c = [&](std::size_t j) { return static_cast<long double>(rows[s][j]); };
                const long double y =
                    c(0) * v + c(1) * m_x[s][0] + c(2) * m_x[s][1] - c(3) * m_y[s][0] - c(4) * m_y[s][1];
                m_x[s] = {v, m_x[s][0]};
                m_y[s] = {y, m_y[s][0]};
                v      = y;
            }
            return static_cast<double>(v);
        }

      private:
        std::array<std::array<long double, 2>, K> m_x{};
        std::array<std::array<long double, 2>, K> m_y{};
    };

    // The law itself: each frame's output is what direct form I gives by that frame's own rows,
    // within rounding, through a ramp, through another set while it runs, and through lengths
    // below 3, where the first two frames are still the rows' before.
    // @relation(CAT-RAMPED-BIQUAD-002, CAT-RAMPED-BIQUAD-005, scope=function)
    TYPED_TEST(ramped_biquad_formats, EveryFrameIsDirectFormOneByItsOwnRows) {
        using table_type                           = table_of<TypeParam, 2>;
        using stage_t                              = catenae::ramped_butterworth<TypeParam, 1, 4>;
        const auto                         first   = butterworth_at<TypeParam, 4>(0.05);
        const auto                         second  = butterworth_at<TypeParam, 4>(0.2);
        const auto                         third   = butterworth_at<TypeParam, 4>(0.01);
        constexpr std::size_t              before  = 200;
        constexpr std::size_t              after   = 300;
        const std::array<std::uint32_t, 5> lengths = {0, 2, 3, 48, 200};
        double                             largest = 0.0;
        for (const std::uint32_t length : lengths) {
            const std::uint32_t takes = whole(length);
            // the frames after the second filter is set that the third is
            const std::array<std::uint32_t, 5> agains = {1, 2, takes / 2, takes - 1, takes};
            for (const std::uint32_t again : agains) {
                const std::vector<TypeParam> in = noise<TypeParam>(before + again + takes + after, 41);
                std::vector<TypeParam>       out(in.size());
                std::vector<table_type>      rows(in.size(), first.table());
                const auto                   from = [&](std::size_t at, const table_type& goal) {
                    const table_type start = rows.at(at + 1); // the second frame's as they were to be
                    for (std::uint32_t k = 2; k <= takes; ++k) {
                        rows.at(at + k - 1) = ramp_rows<TypeParam, 2>(start, goal, takes, k);
                    }
                    std::fill(rows.begin() + static_cast<std::ptrdiff_t>(at + takes), rows.end(), goal);
                };
                from(before, second.table());
                from(before + again, third.table());
                stage_t                 stage(first, length);
                typename stage_t::state st{};
                catenae::stage_traits<stage_t>::reset(stage, st);
                run(stage, st, in, out, 0, before);
                stage.set_design(stage.design().with_filter(second));
                run(stage, st, in, out, before, again);
                stage.set_design(stage.design().with_filter(third));
                run(stage, st, in, out, before + again, takes + after);
                direct_form<TypeParam, 2> direct;
                for (std::size_t n = 0; n < in.size(); ++n) {
                    const double away = std::fabs(static_cast<double>(out[n]) - direct.frame(rows[n], in[n]));
                    largest           = std::max(largest, away);
                }
            }
        }
        const double ulp = static_cast<double>(std::numeric_limits<TypeParam>::epsilon());
        std::printf("the largest departure from direct form I by each frame's own rows: %.3g, %.3g ULP of 1\n", largest,
                    largest / ulp);
        EXPECT_LT(largest, 4096.0 * ulp);
    }

    /// What ran before the filter under test is set, and how the two frames after it are called.
    struct two_frames_case {
        std::uint32_t  length; ///< every ramp's
        std::ptrdiff_t after;  ///< frames of a ramp run before, or below 0 where none was asked for
        bool           cut;    ///< the two frames in two calls
    };

    /// Whether the first two frames after `next` is set have the bits of the stage left as it was. The stage runs
    /// `filter`, and where the case asks for it a ramp to `between` is running when `next` is set.
    template <typename S>
    bool first_two_are_unchanged(const catenae::biquad_design<S>& filter, const catenae::biquad_design<S>& between,
                                 const catenae::biquad_design<S>& next, const two_frames_case& c) {
        using stage_t              = catenae::ramped_biquad<S, 2>;
        const std::vector<S>    in = noise<S>(40 * 2, 47);
        std::vector<S>          out(in.size());
        std::size_t             at = 20;
        stage_t                 stage(filter, c.length);
        typename stage_t::state st{};
        catenae::stage_traits<stage_t>::reset(stage, st);
        run(stage, st, in, out, 0, at);
        if (c.after >= 0) {
            stage.set_design(stage.design().with_filter(between));
            run(stage, st, in, out, at, static_cast<std::size_t>(c.after));
            at += static_cast<std::size_t>(c.after);
        }
        // The stage left as it was. Where a ramp was asked for and no frame of it ran, that ramp never
        // began, so the filter before it is the one that stays.
        stage_t                 still    = stage;
        typename stage_t::state st_still = st;
        std::vector<S>          want     = out;
        if (c.after == 0) {
            still.set_design(still.design().with_filter(filter));
        }
        run(still, st_still, in, want, at, 2);
        stage.set_design(stage.design().with_filter(next));
        const std::size_t one = c.cut ? 1 : 2;
        run(stage, st, in, out, at, one);
        run(stage, st, in, out, at + one, 2 - one);
        return std::memcmp(out.data(), want.data(), out.size() * sizeof(S)) == 0;
    }

    // The first two frames after a filter is set are the unchanged stage's, bit for bit, however large the new
    // filter's coefficients are beside the old one's: a gain of 1 to one of 1e8 or 1e17, which rounding back from
    // the goal would lose; sections that recur, to ones with gain and back; at rest and while a ramp runs; in one
    // call and in two.
    // @relation(CAT-RAMPED-BIQUAD-002, CAT-RAMPED-BIQUAD-005, scope=function)
    TYPED_TEST(ramped_biquad_formats, TheFirstTwoFramesAreTheUnchangedStages) {
        using design_t    = catenae::biquad_design<TypeParam>;
        const auto gained = [](double b0) {
            return design_t::from_table({{{static_cast<TypeParam>(b0), 0, 0, 0, 0}}}, {0.0f, 0.0f, 1, 1, 0.0f});
        };
        const double                        huge    = std::is_same<TypeParam, float>::value ? 1e8 : 1e17;
        const std::array<design_t, 6>       filters = {gained(1.0),
                                                       gained(huge),
                                                       gained(-0.3 * huge),
                                                       cookbook<TypeParam>(biquad_response::lowpass, 20.0 / 48000.0, 0.7071),
                                                       cookbook<TypeParam>(biquad_response::peaking, 0.01, 1.0, 24.0),
                                                       cookbook<TypeParam>(biquad_response::highpass, 0.2, 8.0)};
        const std::array<std::uint32_t, 6>  lengths = {0, 3, 7, 23, 64, 48000};
        const std::array<std::ptrdiff_t, 4> afters  = {-1, 0, 1, 9}; // frames of a ramp run before, or none begun
        for (std::size_t a = 0; a < filters.size(); ++a) {
            for (std::size_t b = 0; b < filters.size(); ++b) {
                for (const std::uint32_t length : lengths) {
                    for (const std::ptrdiff_t after : afters) {
                        for (const bool cut : {false, true}) {
                            EXPECT_TRUE(first_two_are_unchanged<TypeParam>(
                                filters[a], filters[(a + 1) % filters.size()], filters[b], {length, after, cut}))
                                << a << " to " << b << " over " << length << " after " << after << (cut ? ", cut" : "");
                        }
                    }
                }
            }
        }
    }

    // A length below 3 is 3: the two frames whose products the histories hold, and the new filter's
    // first. From the frame after them the stage is biquad of it.
    // @relation(CAT-RAMPED-BIQUAD-002, scope=function)
    TYPED_TEST(ramped_biquad_formats, ALengthBelowThreeFramesIsThree) {
        constexpr std::size_t frames         = 300;
        const auto            first          = cookbook<TypeParam>(biquad_response::lowpass, 0.05, 0.7);
        const auto            second         = cookbook<TypeParam>(biquad_response::highpass, 0.2, 2.0);
        using stage_t                        = catenae::ramped_biquad<TypeParam, 2>;
        using plain_t                        = catenae::biquad<TypeParam, 2>;
        const std::vector<TypeParam> in      = noise<TypeParam>(2 * frames * 2, 9);
        const auto                   through = [&](std::uint32_t length) -> std::vector<TypeParam> {
            stage_t                 stage(first, length);
            typename stage_t::state st{};
            catenae::stage_traits<stage_t>::reset(stage, st);
            std::vector<TypeParam> out(in.size());
            run(stage, st, in, out, 0, frames);
            stage.set_design(stage.design().with_filter(second));
            std::array<TypeParam, 4> z = st.z;
            run(stage, st, in, out, frames, 3);
            EXPECT_EQ(st.remaining, 0u);
            for (std::uint32_t k = 1; k <= 3; ++k) {
                const auto rows = rows_read<TypeParam, 1>(first.table(), first.table(), second.table(), 3, k);
                for (std::size_t c = 0; c < 2; ++c) {
                    const std::size_t at = (frames + k - 1) * 2 + c;
                    const TypeParam   want =
                        catenae::detail::biquad_cascade_frame<TypeParam, 1>(rows, z.data() + c * 2, in[at]);
                    EXPECT_TRUE(bits_equal(want, out[at])) << length << ", frame " << k;
                }
            }
            EXPECT_TRUE(bits_equal(st.z, z));
            const plain_t           plain(second);
            typename plain_t::state st_plain = histories<TypeParam, 2, 1>(st);
            std::vector<TypeParam>  want     = out;
            run(stage, st, in, out, frames + 3, frames - 3);
            run(plain, st_plain, in, want, frames + 3, frames - 3);
            EXPECT_EQ(std::memcmp(out.data(), want.data(), out.size() * sizeof(TypeParam)), 0) << length;
            return out;
        };
        const std::vector<TypeParam> three = through(3);
        for (const std::uint32_t length : {0u, 1u, 2u}) {
            const std::vector<TypeParam> out = through(length);
            EXPECT_EQ(std::memcmp(out.data(), three.data(), out.size() * sizeof(TypeParam)), 0) << length;
        }
    }

    // A ramp that ends inside a call hands over to the buffer's kernel in the same call, and from the
    // frame after the ramp's last the stage is biquad of the new filter on the histories as they
    // stand, in place or apart.
    // @relation(CAT-RAMPED-BIQUAD-003, scope=function)
    TYPED_TEST(ramped_biquad_formats, AfterTheRampItIsBiquadOfTheNewFilter) {
        constexpr std::size_t   ch     = 2;
        constexpr std::uint32_t length = 37;
        constexpr std::size_t   after  = 400;
        const auto              first  = cookbook<TypeParam>(biquad_response::peaking, 0.03, 1.5, 9.0);
        const auto              second = cookbook<TypeParam>(biquad_response::peaking, 0.11, 0.8, -6.0);
        using stage_t                  = catenae::ramped_biquad<TypeParam, ch>;
        using plain_t                  = catenae::biquad<TypeParam, ch>;
        stage_t                 stage(first, length);
        typename stage_t::state whole{};
        typename stage_t::state split{};
        typename stage_t::state in_place{};
        catenae::stage_traits<stage_t>::reset(stage, whole);
        catenae::stage_traits<stage_t>::reset(stage, split);
        catenae::stage_traits<stage_t>::reset(stage, in_place);
        stage.set_design(stage.design().with_filter(second));
        const std::vector<TypeParam> in = noise<TypeParam>((length + after) * ch, 13);
        std::vector<TypeParam>       out(in.size());
        std::vector<TypeParam>       want(in.size());
        std::vector<TypeParam>       same = in;
        run(stage, whole, in, out, 0, length + after); // the ramp and the rest in one call
        run(stage, in_place, same, same, 0, length + after);
        run(stage, split, in, want, 0, length); // the ramp alone
        EXPECT_EQ(split.remaining, 0u);
        const plain_t           plain(second);
        typename plain_t::state st_plain = histories<TypeParam, ch, 1>(split);
        run(plain, st_plain, in, want, length, after);
        EXPECT_EQ(std::memcmp(out.data(), want.data(), out.size() * sizeof(TypeParam)), 0);
        EXPECT_EQ(std::memcmp(same.data(), want.data(), same.size() * sizeof(TypeParam)), 0);
        EXPECT_TRUE(bits_equal(whole.z, st_plain.z));
    }

    // @relation(CAT-RAMPED-BIQUAD-004, scope=function)
    TYPED_TEST(ramped_biquad_formats, AnySplitIsTheSame) {
        constexpr std::size_t   ch      = 3;
        constexpr std::uint32_t length  = 200;
        constexpr std::size_t   before  = 150;
        constexpr std::size_t   after   = 450; // the ramp, and 250 frames past it
        const auto              first   = butterworth_at<TypeParam, 8>(0.04);
        const auto              second  = butterworth_at<TypeParam, 8>(0.3);
        using stage_t                   = catenae::ramped_butterworth<TypeParam, ch, 8>;
        const std::vector<TypeParam> in = noise<TypeParam>((before + after) * ch, 17);
        const auto                   by = [&](std::uint32_t seed, std::size_t largest) -> std::vector<TypeParam> {
            stage_t                 stage(first, length);
            typename stage_t::state st{};
            catenae::stage_traits<stage_t>::reset(stage, st);
            std::vector<TypeParam> out(in.size());
            std::size_t            at = 0;
            for (const std::size_t n : catenae_test::splits(before, largest, seed)) {
                run(stage, st, in, out, at, n);
                at += n;
            }
            stage.set_design(stage.design().with_filter(second));
            for (const std::size_t n : catenae_test::splits(after, largest, seed + 1)) {
                run(stage, st, in, out, at, n);
                at += n;
            }
            return out;
        };
        const std::vector<TypeParam> whole = by(1, before + after);
        for (std::uint32_t seed = 20; seed < 26; ++seed) {
            const std::vector<TypeParam> pieces = by(seed, seed == 20 ? 1 : (seed - 19) * 23);
            EXPECT_EQ(std::memcmp(whole.data(), pieces.data(), whole.size() * sizeof(TypeParam)), 0) << seed;
        }
    }

    // @relation(CAT-RAMPED-BIQUAD-005, scope=function)
    TYPED_TEST(ramped_biquad_formats, AFilterSetWhileARampRunsStartsFromWhereTheRowsAre) {
        constexpr std::uint32_t length = 16;
        const auto              first  = cookbook<TypeParam>(biquad_response::lowpass, 0.02, 0.7);
        const auto              second = cookbook<TypeParam>(biquad_response::lowpass, 0.2, 0.7);
        const auto              third  = cookbook<TypeParam>(biquad_response::high_shelf, 0.1, 0.7, -9.0);
        using stage_t                  = catenae::ramped_biquad<TypeParam, 1>;
        stage_t                 stage(first, length);
        typename stage_t::state st{};
        catenae::stage_traits<stage_t>::reset(stage, st);
        const std::vector<TypeParam> in = noise<TypeParam>(64, 19);
        std::vector<TypeParam>       out(in.size());
        stage.set_design(stage.design().with_filter(second));
        run(stage, st, in, out, 0, 5);
        // Five frames into the first ramp: the next two frames keep the rows they were to have.
        const auto               next  = ramp_rows<TypeParam, 1>(first.table(), second.table(), length, 6);
        const auto               after = ramp_rows<TypeParam, 1>(first.table(), second.table(), length, 7);
        std::array<TypeParam, 2> z     = st.z;
        stage.set_design(stage.design().with_filter(third));
        for (std::uint32_t k = 1; k <= length; ++k) {
            run(stage, st, in, out, 5 + k - 1, 1);
            const auto      rows = rows_read<TypeParam, 1>(next, after, third.table(), length, k);
            const TypeParam want = catenae::detail::biquad_cascade_frame<TypeParam, 1>(rows, z.data(), in[5 + k - 1]);
            EXPECT_TRUE(bits_equal(want, out[5 + k - 1])) << k;
            EXPECT_TRUE(bits_equal(st.z, z)) << k;
            EXPECT_EQ(st.remaining, length - k);
        }
        EXPECT_TRUE(bits_equal(st.next_b0[0], third.table()[0][0]));
    }

    // The same filter set again, at rest or while its ramp runs, is no change.
    // @relation(CAT-RAMPED-BIQUAD-005, scope=function)
    TYPED_TEST(ramped_biquad_formats, TheSameFilterSetAgainChangesNothing) {
        constexpr std::uint32_t length  = 32;
        const auto              first   = cookbook<TypeParam>(biquad_response::notch, 0.07, 4.0);
        const auto              second  = cookbook<TypeParam>(biquad_response::bandpass_peak, 0.21, 1.2);
        using stage_t                   = catenae::ramped_biquad<TypeParam, 2>;
        const std::vector<TypeParam> in = noise<TypeParam>(100 * 2, 23);
        std::vector<TypeParam>       out(in.size());
        std::vector<TypeParam>       want(in.size());
        stage_t                      once(first, length);
        stage_t                      again(first, length);
        typename stage_t::state      st_once{};
        typename stage_t::state      st_again{};
        catenae::stage_traits<stage_t>::reset(once, st_once);
        catenae::stage_traits<stage_t>::reset(again, st_again);
        run(once, st_once, in, want, 0, 10);
        run(again, st_again, in, out, 0, 5);
        again.set_design(again.design()); // at rest
        run(again, st_again, in, out, 5, 5);
        EXPECT_EQ(st_again.remaining, 0u);
        once.set_design(once.design().with_filter(second));
        again.set_design(again.design().with_filter(second));
        run(once, st_once, in, want, 10, 90);
        run(again, st_again, in, out, 10, 7);
        again.set_design(again.design().with_filter(second)); // while its ramp runs
        EXPECT_EQ(st_again.remaining, length - 7);
        run(again, st_again, in, out, 17, 83);
        EXPECT_EQ(std::memcmp(out.data(), want.data(), out.size() * sizeof(TypeParam)), 0);
    }

    // A call of no frames starts no ramp: a filter set and replaced before any frame ran leaves the
    // stage as it was, at rest and while a ramp runs, and one that stays is ramped to from the next
    // frame.
    // @relation(CAT-RAMPED-BIQUAD-005, scope=function)
    TYPED_TEST(ramped_biquad_formats, ACallOfNoFramesStartsNoRamp) {
        const auto first                = cookbook<TypeParam>(biquad_response::lowpass, 20.0 / 48000.0, 0.7071);
        const auto second               = cookbook<TypeParam>(biquad_response::lowpass, 0.2, 0.7071);
        const auto third                = cookbook<TypeParam>(biquad_response::highpass, 0.03, 2.0);
        using stage_t                   = catenae::ramped_biquad<TypeParam, 1>;
        const std::vector<TypeParam> in = noise<TypeParam>(3000, 43);
        for (const std::uint32_t length : {0u, 64u, 480u}) {
            std::vector<TypeParam>  out(in.size());
            std::vector<TypeParam>  want(in.size());
            stage_t                 stage(first, length);
            stage_t                 still(first, length);
            typename stage_t::state st{};
            typename stage_t::state st_still{};
            catenae::stage_traits<stage_t>::reset(stage, st);
            catenae::stage_traits<stage_t>::reset(still, st_still);
            const auto set_and_replaced = [&](const auto& other, const auto& back, std::size_t at) {
                stage.set_design(stage.design().with_filter(other));
                run(stage, st, in, out, at, 0);
                stage.set_design(stage.design().with_filter(back));
                run(stage, st, in, out, at, 0);
            };
            run(stage, st, in, out, 0, 1000);
            run(still, st_still, in, want, 0, 1000);
            set_and_replaced(second, first, 1000); // at rest
            EXPECT_EQ(st.remaining, 0u);
            run(stage, st, in, out, 1000, 1000);
            run(still, st_still, in, want, 1000, 1000);
            stage.set_design(stage.design().with_filter(second));
            still.set_design(still.design().with_filter(second));
            run(stage, st, in, out, 2000, 0); // the filter stays: its ramp starts with the next frame
            EXPECT_EQ(st.remaining, 0u);
            run(stage, st, in, out, 2000, 20);
            run(still, st_still, in, want, 2000, 20);
            EXPECT_EQ(st.remaining, whole(length) > 20 ? length - 20 : 0);
            set_and_replaced(third, second, 2020); // while it runs
            run(stage, st, in, out, 2020, 980);
            run(still, st_still, in, want, 2020, 980);
            EXPECT_EQ(std::memcmp(out.data(), want.data(), out.size() * sizeof(TypeParam)), 0) << length;
        }
    }

    // @relation(CAT-RAMPED-BIQUAD-006, scope=function)
    TYPED_TEST(ramped_biquad_formats, ANewLengthAloneStartsNoRamp) {
        constexpr std::uint32_t length  = 24;
        const auto              first   = cookbook<TypeParam>(biquad_response::lowpass, 0.1, 0.7);
        const auto              second  = cookbook<TypeParam>(biquad_response::lowpass, 0.03, 2.0);
        const auto              third   = cookbook<TypeParam>(biquad_response::highpass, 0.03, 2.0);
        using stage_t                   = catenae::ramped_biquad<TypeParam, 1>;
        const std::vector<TypeParam> in = noise<TypeParam>(120, 29);
        std::vector<TypeParam>       out(in.size());
        std::vector<TypeParam>       want(in.size());
        stage_t                      kept(first, length);
        stage_t                      moved(first, length);
        typename stage_t::state      st_kept{};
        typename stage_t::state      st_moved{};
        catenae::stage_traits<stage_t>::reset(kept, st_kept);
        catenae::stage_traits<stage_t>::reset(moved, st_moved);
        // At rest: no ramp starts.
        moved.set_design(moved.design().with_ramp_frames(7));
        run(kept, st_kept, in, want, 0, 20);
        run(moved, st_moved, in, out, 0, 20);
        EXPECT_EQ(st_moved.remaining, 0u);
        // The next change of filter takes the new length; set back while it runs, the ramp keeps
        // the count and the steps it started with.
        kept.set_design(kept.design().with_ramp_frames(7).with_filter(second));
        moved.set_design(moved.design().with_filter(second));
        run(kept, st_kept, in, want, 20, 3);
        run(moved, st_moved, in, out, 20, 3);
        EXPECT_EQ(st_moved.remaining, 4u);
        moved.set_design(moved.design().with_ramp_frames(length));
        run(kept, st_kept, in, want, 23, 37);
        run(moved, st_moved, in, out, 23, 37);
        EXPECT_EQ(std::memcmp(out.data(), want.data(), 60 * sizeof(TypeParam)), 0);
        // And the change after that is spread over the length set meanwhile.
        moved.set_design(moved.design().with_filter(third));
        run(moved, st_moved, in, out, 60, 1);
        EXPECT_EQ(st_moved.remaining, length - 1);
    }

    // A length no shorter than what is left changes nothing. A shorter one gives the rest of the
    // ramp the new length: a ramp of that many frames from the rows reached to the same goal, each
    // frame's rows and output what such a ramp's are, and `biquad` of the goal after it.
    // @relation(CAT-RAMPED-BIQUAD-006, scope=function)
    TYPED_TEST(ramped_biquad_formats, ALengthShorterThanWhatIsLeftShortensARunningRamp) {
        constexpr std::size_t   ch      = 2;
        constexpr std::uint32_t length  = 200;
        constexpr std::uint32_t shorter = 20;
        const auto              first   = cookbook<TypeParam>(biquad_response::lowpass, 0.1, 0.7);
        const auto              second  = cookbook<TypeParam>(biquad_response::highpass, 0.03, 2.0);
        using stage_t                   = catenae::ramped_biquad<TypeParam, ch>;
        using plain_t                   = catenae::biquad<TypeParam, ch>;
        const std::vector<TypeParam> in = noise<TypeParam>(400 * ch, 31);
        std::vector<TypeParam>       out(in.size());
        stage_t                      stage(first, length);
        typename stage_t::state      st{};
        catenae::stage_traits<stage_t>::reset(stage, st);
        run(stage, st, in, out, 0, 10);
        stage.set_design(stage.design().with_filter(second));
        run(stage, st, in, out, 10, 50);
        EXPECT_EQ(st.remaining, 150u);
        const table_of<TypeParam, 1> steps = st.step;
        stage.set_design(stage.design().with_ramp_frames(150)); // what is left: the ramp is kept
        run(stage, st, in, out, 60, 1);
        EXPECT_EQ(st.remaining, 149u);
        EXPECT_TRUE(bits_equal(st.step, steps));
        // 51 frames in: the next two keep their rows, and the rest starts from the second's.
        const auto                    next  = ramp_rows<TypeParam, 1>(first.table(), second.table(), length, 52);
        const auto                    after = ramp_rows<TypeParam, 1>(first.table(), second.table(), length, 53);
        std::array<TypeParam, ch * 2> z     = st.z;
        stage.set_design(stage.design().with_ramp_frames(shorter));
        for (std::uint32_t k = 1; k <= shorter; ++k) {
            const std::size_t at = 60 + k;
            run(stage, st, in, out, at, 1);
            const auto rows = rows_read<TypeParam, 1>(next, after, second.table(), shorter, k);
            EXPECT_EQ(st.remaining, shorter - k);
            for (std::size_t c = 0; c < ch; ++c) {
                const TypeParam want =
                    catenae::detail::biquad_cascade_frame<TypeParam, 1>(rows, z.data() + c * 2, in[at * ch + c]);
                EXPECT_TRUE(bits_equal(want, out[at * ch + c])) << "frame " << k << " channel " << c;
            }
        }
        EXPECT_TRUE(bits_equal(st.z, z));
        std::vector<TypeParam>  want(in.size());
        const plain_t           plain(second);
        typename plain_t::state st_plain = histories<TypeParam, ch, 1>(st);
        run(stage, st, in, out, 81, 319);
        run(plain, st_plain, in, want, 81, 319);
        EXPECT_EQ(std::memcmp(out.data() + 81 * ch, want.data() + 81 * ch, 319 * ch * sizeof(TypeParam)), 0);
    }

    // A length of 0 set while a ramp runs ends it in 3 frames, and the stage is `biquad` of the
    // filter from the frame after them, on the histories as they stand.
    // @relation(CAT-RAMPED-BIQUAD-006, scope=function)
    TYPED_TEST(ramped_biquad_formats, ALengthOfNoFramesEndsARunningRamp) {
        const auto first                = butterworth_at<TypeParam, 4>(0.05);
        const auto second               = butterworth_at<TypeParam, 4>(0.2);
        using stage_t                   = catenae::ramped_butterworth<TypeParam, 1, 4>;
        using plain_t                   = catenae::butterworth<TypeParam, 1, 4>;
        const std::vector<TypeParam> in = noise<TypeParam>(300, 37);
        std::vector<TypeParam>       out(in.size());
        std::vector<TypeParam>       want(in.size());
        stage_t                      stage(first, 480);
        typename stage_t::state      st{};
        catenae::stage_traits<stage_t>::reset(stage, st);
        stage.set_design(stage.design().with_filter(second));
        run(stage, st, in, out, 0, 100);
        EXPECT_EQ(st.remaining, 380u);
        stage.set_design(stage.design().with_ramp_frames(0));
        run(stage, st, in, out, 100, 3);
        EXPECT_EQ(st.remaining, 0u);
        const plain_t           plain(second);
        typename plain_t::state st_plain = histories<TypeParam, 1, 2>(st);
        run(stage, st, in, out, 103, 197);
        run(plain, st_plain, in, want, 103, 197);
        EXPECT_EQ(std::memcmp(out.data() + 103, want.data() + 103, 197 * sizeof(TypeParam)), 0);
    }

    /// The rows of the frame a ramp has just run, from its second on, by the words in its state.
    template <typename S, std::size_t K>
    table_of<S, K> rows_just_run(const typename catenae::ramped_biquad<S, 1, K>::state& st) {
        table_of<S, K> rows{};
        for (std::size_t s = 0; s < K; ++s) {
            for (std::size_t j = 0; j < 5; ++j) {
                const S back = st.step[s][j] * static_cast<S>(st.remaining);
                rows[s][j]   = st.goal[s][j] - back;
            }
        }
        return rows;
    }

    /// Every frame's rows of a ramp from `from` to `to`, read from the state frame by frame.
    template <typename S, std::size_t K>
    void rows_stay_stable(const catenae::biquad_design<S, K>& from, const catenae::biquad_design<S, K>& to,
                          std::uint32_t length, const char* what) {
        using stage_t = catenae::ramped_biquad<S, 1, K>;
        stage_t                 stage(from, length);
        typename stage_t::state st{};
        catenae::stage_traits<stage_t>::reset(stage, st);
        stage.set_design(stage.design().with_filter(to));
        catenae::no_workspace ws{};
        std::array<S, 1>      frame{};
        for (std::uint32_t k = 1; k <= whole(length); ++k) {
            static_cast<void>(stage.run(st, ws, catenae::span<const S>(frame), catenae::span<S>(frame)));
            if (k > 1) { // the first frame's are the filter's before
                ASSERT_TRUE(catenae::detail::stable_table(rows_just_run<S, K>(st)))
                    << what << ", frame " << k << " of " << length;
            }
        }
        ASSERT_EQ(st.remaining, 0u) << what;
    }

    // Each pair both ways, at ramps short and long: every frame's rows pass the check a table does.
    // The lowest frequencies are from_spec()'s own bound for the format, where a float row is a few
    // ULPs inside the stability triangle's edge.
    // @relation(CAT-RAMPED-BIQUAD-007, scope=function)
    TYPED_TEST(ramped_biquad_formats, EveryFramesRowsAreAStableFilters) {
        const double low = catenae::min_frequency<TypeParam>;
#if defined(CATENAE_TEST_EMULATED)
        const std::array<std::uint32_t, 3> lengths = {1, 7, 480};
#else
        const std::array<std::uint32_t, 5> lengths = {1, 7, 480, 4800, 48000};
#endif
        const std::array<catenae::biquad_design<TypeParam>, 12> sections = {
            cookbook<TypeParam>(biquad_response::lowpass, low, 0.7),
            cookbook<TypeParam>(biquad_response::lowpass, 2.0 * low, 12.0),
            cookbook<TypeParam>(biquad_response::highpass, low, 0.5),
            cookbook<TypeParam>(biquad_response::lowpass, 0.5 - low, 0.7),
            cookbook<TypeParam>(biquad_response::highpass, 0.499, 30.0),
            cookbook<TypeParam>(biquad_response::peaking, 0.001, 8.0, 12.0),
            cookbook<TypeParam>(biquad_response::notch, 0.25, 40.0),
            cookbook<TypeParam>(biquad_response::allpass, 0.01, 0.3),
            cookbook<TypeParam>(biquad_response::low_shelf, 0.002, 0.7, -12.0),
            cookbook<TypeParam>(biquad_response::bandpass_skirt, 0.1, 25.0),
            cookbook<TypeParam>(biquad_response::bandpass_peak, 0.3, 5.0),
            cookbook<TypeParam>(biquad_response::high_shelf, 0.4, 0.7, 12.0)};
        for (const std::uint32_t length : lengths) {
            for (std::size_t a = 0; a < sections.size(); ++a) {
                for (std::size_t b = 0; b < sections.size(); ++b) {
                    if (a != b) {
                        rows_stay_stable(sections[a], sections[b], length, "a section");
                    }
                }
            }
            rows_stay_stable(butterworth_at<TypeParam, 16>(low), butterworth_at<TypeParam, 16>(0.45), length,
                             "order 16 up");
            rows_stay_stable(butterworth_at<TypeParam, 16>(0.45), butterworth_at<TypeParam, 16>(low), length,
                             "order 16 down");
            rows_stay_stable(butterworth_at<TypeParam, 8>(0.01), butterworth_at<TypeParam, 8>(0.011), length,
                             "order 8, a fine change");
        }
    }

    /// Whether two filters are one: the same rows and the same numbers.
    template <typename S, std::size_t K>
    bool same_filter(const catenae::biquad_design<S, K>& a, const catenae::biquad_design<S, K>& b) {
        return bits_equal(a.table(), b.table()) && bits_equal(a.latency().nominal, b.latency().nominal)
               && bits_equal(a.latency().deviation, b.latency().deviation) && a.tail_frames() == b.tail_frames()
               && a.practical_tail_frames() == b.practical_tail_frames()
               && bits_equal(a.flush_residue(), b.flush_residue());
    }

    template <typename Stage, typename Design>
    bool is_the_stage_of(const Stage& stage, const Design& design) {
        return same_filter(stage.design().filter, design.filter) && stage.design().ramp_frames == design.ramp_frames;
    }

    // @relation(CAT-RAMPED-BIQUAD-008, scope=function)
    TYPED_TEST(ramped_biquad_formats, ItsDesignIsItsFilterAndItsLength) {
        using stage_t  = catenae::ramped_biquad<TypeParam, 2>;
        using design_t = catenae::ramped_biquad_design<TypeParam>;
        static_assert(std::is_same<typename stage_t::design_type, design_t>::value, "the design");
        static_assert(std::is_aggregate<design_t>::value && std::is_trivially_copyable<design_t>::value,
                      "an aggregate, a plain value a mailbox carries");
        const auto     filter = cookbook<TypeParam>(biquad_response::peaking, 0.05, 0.9, 6.0);
        const design_t design{filter, 96};
        const stage_t  by_design(design);
        const stage_t  by_parts(filter, 96);
        EXPECT_TRUE(is_the_stage_of(by_design, design));
        EXPECT_TRUE(is_the_stage_of(by_parts, design));
        EXPECT_TRUE(same_filter(by_design.filter(), filter));
        EXPECT_EQ(by_design.ramp_frames(), 96u);
        // The setters name one member each and leave the other.
        const auto other = cookbook<TypeParam>(biquad_response::notch, 0.2, 3.0);
        EXPECT_TRUE(same_filter(design.with_filter(other).filter, other));
        EXPECT_EQ(design.with_filter(other).ramp_frames, 96u);
        EXPECT_EQ(design.with_ramp_frames(7).ramp_frames, 7u);
        EXPECT_TRUE(same_filter(design.with_ramp_frames(7).filter, filter));
        // from_spec() is the designer's: the stage of its design, or its status.
        const catenae::biquad_spec spec{biquad_response::peaking, 0.05, 0.9, 6.0};
        const auto                 made_design = design_t::from_spec(spec, 96);
        const auto                 made_stage  = stage_t::from_spec(spec, 96);
        ASSERT_TRUE(made_design.has_value());
        ASSERT_TRUE(made_stage.has_value());
        EXPECT_TRUE(is_the_stage_of(*made_stage, *made_design));
        EXPECT_TRUE(is_the_stage_of(*made_stage, design));
        const catenae::biquad_spec bad     = spec.with_q(-1.0);
        const auto                 refused = catenae::biquad_design<TypeParam>::from_spec(bad);
        ASSERT_FALSE(refused.has_value());
        ASSERT_FALSE(design_t::from_spec(bad, 96).has_value());
        ASSERT_FALSE(stage_t::from_spec(bad, 96).has_value());
        EXPECT_EQ(design_t::from_spec(bad, 96).error(), refused.error());
        EXPECT_EQ(stage_t::from_spec(bad, 96).error(), refused.error());
    }

    // A design from a table is a constant, and so is the stage of it.
    // @relation(CAT-RAMPED-BIQUAD-008, scope=function)
    TEST(ramped_biquad, ATableDesignIsAConstant) {
        constexpr catenae::ramped_biquad_design<float, 2>  design{example::lowpass_at_0_1, 480};
        constexpr catenae::ramped_butterworth<float, 2, 4> stage(design.with_ramp_frames(96));
        static_assert(stage.ramp_frames() == 96 && design.ramp_frames == 480, "a setter returns a copy");
        EXPECT_TRUE(same_filter(stage.filter(), example::lowpass_at_0_1));
    }

    // @relation(CAT-RAMPED-BIQUAD-009, scope=function)
    TYPED_TEST(ramped_biquad_formats, ItReportsItsFiltersNumbersAndTheRamp) {
        const auto d  = butterworth_at<TypeParam, 4>(0.1);
        using stage_t = catenae::ramped_butterworth<TypeParam, 2, 4>;
        stage_t stage(d, 480);
        using traits = catenae::stage_traits<stage_t>;
        static_assert(!traits::has_exact_latency, "a recursion has no exact latency");
        static_assert(!traits::rests_at_zero && traits::is_in_place && traits::is_frame_synchronous, "the contract");
        EXPECT_EQ(stage.latency().nominal, d.latency().nominal);
        EXPECT_EQ(stage.latency().deviation, d.latency().deviation);
        EXPECT_EQ(stage.tail_frames(), d.tail_frames() + 480);
        EXPECT_EQ(stage.practical_tail_frames(), d.practical_tail_frames() + 480);
        EXPECT_EQ(stage.flush_residue(), d.flush_residue());
        // A new design's numbers from the moment it is set, and a chain composes it.
        const auto next = butterworth_at<TypeParam, 4>(0.02);
        stage.set_design(stage.design().with_filter(next).with_ramp_frames(48));
        EXPECT_EQ(stage.latency().nominal, next.latency().nominal);
        EXPECT_EQ(stage.tail_frames(), next.tail_frames() + 48);
        // A length below 3 frames is 3, in the tails as in the ramp.
        for (const std::uint32_t length : {0u, 1u, 2u, 3u}) {
            const stage_t brief(next, length);
            EXPECT_EQ(brief.tail_frames(), next.tail_frames() + 3);
            EXPECT_EQ(brief.practical_tail_frames(), next.practical_tail_frames() + 3);
        }
        const auto strip = catenae::chain(stage) | catenae::gain<TypeParam, 2>{TypeParam(0.5), 0};
        EXPECT_EQ(strip.latency().nominal, next.latency().nominal);
    }

    /// A residue bound as a double, from its bits: a double stage's is float's smallest positive
    /// value, which a thread that flushes to zero reads as 0 when it converts it.
    double bound_of(float residue) {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &residue, sizeof bits);
        const int           exponent = static_cast<int>((bits >> 23) & 0xffu);
        const std::uint32_t fraction = bits & 0x7fffffu;
        return exponent == 0 ? std::ldexp(static_cast<double>(fraction), -149)
                             : std::ldexp(static_cast<double>(fraction | 0x800000u), exponent - 150);
    }

    /// A full-scale square wave, a redesign, and the input ending `into` frames into the ramp,
    /// where the ramp's length is set to `then`: after the tail the stage then reports, of zeros,
    /// its output is within its residue.
    template <typename S, std::size_t K>
    void flush_is_covered(const catenae::biquad_design<S, K>& from, const catenae::biquad_design<S, K>& to,
                          std::uint32_t length, std::size_t into, const char* what, std::uint32_t then) {
        using stage_t = catenae::ramped_biquad<S, 1, K>;
        stage_t                 stage(from, length);
        typename stage_t::state st{};
        catenae::stage_traits<stage_t>::reset(stage, st);
        std::vector<S> in(4096 + into);
        for (std::size_t n = 0; n < in.size(); ++n) {
            in[n] = (n / 32) % 2 == 0 ? S{1} : S{-1};
        }
        std::vector<S> out(in.size());
        run(stage, st, in, out, 0, 4096);
        stage.set_design(stage.design().with_filter(to));
        run(stage, st, in, out, 4096, into);
        stage.set_design(stage.design().with_ramp_frames(then));
        const std::vector<S> zeros(stage.tail_frames(), S{0});
        std::vector<S>       tail(zeros.size());
        run(stage, st, zeros, tail, 0, zeros.size());
        EXPECT_EQ(st.remaining, 0u) << what << ", " << into << " frames in";
        const std::vector<S> silent(256, S{0});
        std::vector<S>       after(256);
        run(stage, st, silent, after, 0, 256);
        for (const S v : after) {
            ASSERT_LE(std::fabs(static_cast<double>(v)), bound_of(stage.flush_residue()))
                << what << ", " << into << " frames in, then a ramp of " << then;
        }
    }

    /// The same with the ramp's length left as it was.
    template <typename S, std::size_t K>
    void flush_is_covered(const catenae::biquad_design<S, K>& from, const catenae::biquad_design<S, K>& to,
                          std::uint32_t length, std::size_t into, const char* what) {
        flush_is_covered(from, to, length, into, what, length);
    }

    // @relation(CAT-RAMPED-BIQUAD-009, scope=function)
    TYPED_TEST(ramped_biquad_formats, AFlushThatBeginsInsideARampIsCovered) {
#if defined(CATENAE_TEST_EMULATED)
        const std::array<double, 2> cutoffs = {0.05, 0.45};
#else
        const std::array<double, 4> cutoffs = {0.005, 0.05, 0.25, 0.45};
#endif
        // The zeros begin as the ramp does, one frame in, part of the way, on its last frame
        // and after it.
        const std::array<std::size_t, 6> into = {0, 1, 100, 240, 479, 480};
        std::size_t                      next = 0;
        for (const double from : cutoffs) {
            for (const double to : cutoffs) {
                flush_is_covered(butterworth_at<TypeParam, 4>(from), butterworth_at<TypeParam, 4>(to), 480,
                                 into[next++ % into.size()], "order 4");
                flush_is_covered(butterworth_at<TypeParam, 8>(from), butterworth_at<TypeParam, 8>(to), 480,
                                 into[next++ % into.size()], "order 8");
            }
        }
        for (const std::size_t at : {std::size_t{1}, std::size_t{2400}, std::size_t{4799}}) {
            flush_is_covered(cookbook<TypeParam>(biquad_response::peaking, 0.05, 3.0, 9.0),
                             cookbook<TypeParam>(biquad_response::notch, 0.15, 8.0), 4800, at, "peaking to notch");
        }
    }

    // The tail is the configured length's, so a length set while a ramp runs is the one the
    // flush is given: shorter than what is left, to nothing or to a few frames, and longer.
    // @relation(CAT-RAMPED-BIQUAD-006, CAT-RAMPED-BIQUAD-009, scope=function)
    TYPED_TEST(ramped_biquad_formats, AFlushAfterTheLengthIsChangedInsideARampIsCovered) {
#if defined(CATENAE_TEST_EMULATED)
        // A board's heap holds the zeros and the tail: a filter whose tail is short, and ramps of
        // a tenth of the length.
        constexpr double                   lowest = 0.05;
        constexpr std::uint32_t            length = 4'800;
        const std::array<std::uint32_t, 3> then   = {0u, 16u, 4'800u};
#else
        constexpr double                   lowest = 0.005;
        constexpr std::uint32_t            length = 48'000;
        const std::array<std::uint32_t, 6> then   = {0u, 1u, 16u, 47'900u, 48'000u, 96'000u};
#endif
        const auto low  = butterworth_at<TypeParam, 4>(lowest);
        const auto high = butterworth_at<TypeParam, 4>(0.25);
        for (const std::uint32_t frames : then) {
            flush_is_covered(low, high, length, 100, "up", frames);
            flush_is_covered(high, low, length, 100, "down", frames);
        }
        flush_is_covered(low, high, 480'000, 217, "a long ramp", 0);
    }

    // @relation(CAT-RAMPED-BIQUAD-010, scope=function)
    TEST(ramped_biquad, AtAuditRunChecksItsBuffersAndTheFlushToZeroSetting) {
        using stage_t = catenae::ramped_biquad<float, 1>;
        const stage_t         stage(cookbook<float>(biquad_response::lowpass, 0.1, 0.7), 48);
        stage_t::state        st{};
        catenae::no_workspace ws{};
        catenae::stage_traits<stage_t>::reset(stage, st);
        std::array<float, 8> buffer{};
        std::array<float, 4> small{};
        const auto           run_it = [&] {
            static_cast<void>(stage.run(st, ws, catenae::span<const float>(buffer), catenae::span<float>(buffer)));
        };
        run_it(); // the battery's setting is the build's
        if constexpr (catenae::detail::k_audit_level) {
            CATENAE_EXPECT_CHECK(
                catenae::check::index_out_of_range,
                static_cast<void>(stage.run(st, ws, catenae::span<const float>(buffer), catenae::span<float>(small))));
        }
        if constexpr (catenae::detail::k_subnormal_control<float>) {
            const catenae_test::flush_to_zero_scope other(CATENAE_FLUSH_TO_ZERO == 0);
            if constexpr (catenae::detail::k_audit_level) {
                CATENAE_EXPECT_CHECK(catenae::check::flush_to_zero, run_it());
            }
            else {
                run_it(); // at boundary nothing is read
            }
        }
        EXPECT_TRUE(catenae::flush_to_zero_as_stated<float>());
    }

    /// How far a constant input of 1 is left, from 400 frames before a low-pass at `a` of the rate
    /// becomes one at `b`, both of Q 0.7071 and of unity gain at DC, as is every row between them:
    /// while the first filter stands, and from the redesign on. Each side of the ramp is `still` frames.
    struct departure {
        double settled;
        double after;
    };

    template <typename S>
    departure constant_left_by(double a, double b, std::uint32_t length, std::size_t still = 4000) {
        using stage_t = catenae::ramped_biquad<S, 1>;
        stage_t                 stage(cookbook<S>(biquad_response::lowpass, a, 0.7071), length);
        typename stage_t::state st{};
        catenae::stage_traits<stage_t>::reset(stage, st);
        const std::vector<S> in(still + length + still, S{1});
        std::vector<S>       out(in.size());
        run(stage, st, in, out, 0, still); // settled
        stage.set_design(stage.design().with_filter(cookbook<S>(biquad_response::lowpass, b, 0.7071)));
        run(stage, st, in, out, still, length + still);
        departure worst{0.0, 0.0};
        for (std::size_t n = still - 400; n < out.size(); ++n) {
            double& side = n < still ? worst.settled : worst.after;
            side         = std::max(side, std::fabs(static_cast<double>(out[n]) - 1.0));
        }
        return worst;
    }

    // A constant is left by rounding alone: every frame's output is its own rows' over the input's
    // and the output's past, which are the constant. The numbers the requirement quotes are this
    // test's own, printed here.
    // @relation(CAT-RAMPED-BIQUAD-011, scope=function)
    TYPED_TEST(ramped_biquad_formats, AConstantIsLeftByRoundingAlone) {
        const std::array<std::uint32_t, 4> lengths = {0, 48, 480, 4800};
        double                             settled = 0.0;
        double                             up      = 0.0;
        double                             down    = 0.0;
        for (const std::uint32_t length : lengths) {
            const departure rising  = constant_left_by<TypeParam>(0.01, 0.1, length);
            const departure falling = constant_left_by<TypeParam>(0.1, 0.01, length);
            std::printf("a constant of 1, a ramp of %u: low-pass 0.01 -> 0.1 leaves it by %.3g (%.3g settled before), "
                        "0.1 -> 0.01 by %.3g (%.3g)\n",
                        static_cast<unsigned>(length), rising.after, rising.settled, falling.after, falling.settled);
            settled = std::max(settled, std::max(rising.settled, falling.settled));
            up      = std::max(up, rising.after);
            down    = std::max(down, falling.after);
        }
        constexpr bool single = std::is_same<TypeParam, float>::value;
        // What the low-pass at 0.01 leaves it by at rest, and no ramp to or from it by more: 3.5e-5
        // in float and 2e-13 in double.
        EXPECT_LT(settled, single ? 3.5e-5 : 2e-13);
        EXPECT_LT(up, single ? 3.5e-5 : 2e-13);
        EXPECT_LT(down, single ? 3.5e-5 : 2e-13);
        EXPECT_GT(down, 0.0); // and it is not none
#if !defined(CATENAE_TEST_EMULATED)
        // Between 20 and 40 Hz at 48 kHz the rounding of a row is worth more: in float a long ramp
        // leaves the constant by four times what either filter does at rest.
        departure low{0.0, 0.0};
        for (const std::uint32_t length : {0u, 480u, 4800u, 48000u}) {
            const departure rising  = constant_left_by<TypeParam>(20.0 / 48000.0, 40.0 / 48000.0, length, 48000);
            const departure falling = constant_left_by<TypeParam>(40.0 / 48000.0, 20.0 / 48000.0, length, 48000);
            std::printf("between 20 and 40 Hz of 48 kHz, a ramp of %u: up leaves it by %.3g (%.3g settled before), "
                        "down by %.3g (%.3g)\n",
                        static_cast<unsigned>(length), rising.after, rising.settled, falling.after, falling.settled);
            low.settled = std::max(low.settled, std::max(rising.settled, falling.settled));
            low.after   = std::max(low.after, std::max(rising.after, falling.after));
        }
        EXPECT_LT(low.settled, single ? 3.3e-3 : 4.5e-11);
        EXPECT_LT(low.after, single ? 0.013 : 4.5e-11);
        if (single) {
            EXPECT_GT(low.after, 3.0 * low.settled);
        }
#endif
    }

    /// One row's largest gain, in dB, and where it is, in cycles per frame, over 16,384 frequencies
    /// from 0 to 1/2.
    struct resonance {
        double db;
        double frequency;
    };

    template <typename S>
    resonance peak_of(const catenae::detail::biquad_row<S>& r) {
        double peak = 0.0;
        double at   = 0.0;
        for (std::size_t i = 0; i <= 16384; ++i) {
            const double               w  = 3.14159265358979323846 * static_cast<double>(i) / 16384.0;
            const std::complex<double> z1 = std::polar(1.0, -w);
            const std::complex<double> z2 = z1 * z1;
            const std::complex<double> h =
                (static_cast<double>(r[0]) + static_cast<double>(r[1]) * z1 + static_cast<double>(r[2]) * z2)
                / (1.0 + static_cast<double>(r[3]) * z1 + static_cast<double>(r[4]) * z2);
            if (std::abs(h) > peak) {
                peak = std::abs(h);
                at   = static_cast<double>(i) / 32768.0;
            }
        }
        return {20.0 * std::log10(peak), at};
    }

    // @relation(CAT-RAMPED-BIQUAD-012, scope=function)
    TYPED_TEST(ramped_biquad_formats, HalfwayBetweenTwoLowPassesIsNoLowPassOfTheirs) {
        const auto first  = cookbook<TypeParam>(biquad_response::lowpass, 0.02, 4.0);
        const auto second = cookbook<TypeParam>(biquad_response::lowpass, 0.2, 4.0);
        using stage_t     = catenae::ramped_biquad<TypeParam, 1>;
        stage_t                 stage(first, 4);
        typename stage_t::state st{};
        catenae::stage_traits<stage_t>::reset(stage, st);
        stage.set_design(stage.design().with_filter(second));
        const std::vector<TypeParam> in(3, TypeParam{0});
        std::vector<TypeParam>       out(3);
        run(stage, st, in, out, 0, 3); // the third of four frames: halfway
        const resonance at_first  = peak_of(first.table()[0]);
        const resonance at_second = peak_of(second.table()[0]);
        const resonance halfway   = peak_of(rows_just_run<TypeParam, 1>(st)[0]);
        std::printf("peaks: %.3f dB at %.4f, %.3f dB at %.4f, halfway %.3f dB at %.4f\n", at_first.db,
                    at_first.frequency, at_second.db, at_second.frequency, halfway.db, halfway.frequency);
        EXPECT_NEAR(at_first.db, 12.11, 0.01); // a Q of 4
        EXPECT_NEAR(at_second.db, 12.11, 0.01);
        EXPECT_NEAR(halfway.db, 15.23, 0.02);         // 3.1 dB above either
        EXPECT_NEAR(halfway.frequency, 0.133, 0.001); // not the mean, 0.11, nor the geometric mean, 0.063
    }

    /// The largest output of full-scale noise before a redesign from `from` to `to`, and from it on:
    /// the ramp's frames and as many again, and 2,000 more.
    struct largest {
        double before;
        double after;
        bool   finite; ///< every output a number
    };

    template <typename S, std::size_t K>
    largest largest_output(const catenae::biquad_design<S, K>& from, const catenae::biquad_design<S, K>& to,
                           std::uint32_t length, std::uint32_t seed) {
        using stage_t                  = catenae::ramped_biquad<S, 1, K>;
        constexpr std::size_t   before = 4000;
        const std::size_t       after  = 2 * static_cast<std::size_t>(length) + 2000;
        stage_t                 stage(from, length);
        typename stage_t::state st{};
        catenae::stage_traits<stage_t>::reset(stage, st);
        const std::vector<S> in = noise<S>(before + after, seed);
        std::vector<S>       out(in.size());
        run(stage, st, in, out, 0, before);
        stage.set_design(stage.design().with_filter(to));
        run(stage, st, in, out, before, after);
        largest worst{0.0, 0.0, true};
        for (std::size_t n = 0; n < out.size(); ++n) {
            double& side = n < before ? worst.before : worst.after;
            side         = std::max(side, std::fabs(static_cast<double>(out[n])));
            worst.finite = worst.finite && std::isfinite(out[n]); // a NaN would not move the maximum
        }
        return worst;
    }

    /// What the battery's pairs leave at a ramp's length, each pair both ways on a noise of its own from `seed`
    /// on: the filters' own largest output before any change, the largest after one between single sections
    /// and after the Butterworth's, and whether every output is a number.
    struct over_pairs {
        double own      = 0.0;
        double sections = 0.0;
        double cascade  = 0.0;
        bool   finite   = true;

        void take(double& after, const largest& found) {
            own    = std::max(own, found.before);
            after  = std::max(after, found.after);
            finite = finite && found.finite;
        }
    };

    template <typename S>
    void run_pairs(over_pairs& most, std::uint32_t length, std::uint32_t seed) {
        const std::array<catenae::biquad_design<S>, 8> sections = {
            cookbook<S>(biquad_response::lowpass, 0.002, 0.7),
            cookbook<S>(biquad_response::lowpass, 0.05, 8.0),
            cookbook<S>(biquad_response::highpass, 0.3, 8.0),
            cookbook<S>(biquad_response::peaking, 0.01, 4.0, 12.0),
            cookbook<S>(biquad_response::peaking, 0.2, 4.0, -12.0),
            cookbook<S>(biquad_response::notch, 0.25, 10.0),
            cookbook<S>(biquad_response::high_shelf, 0.1, 0.7, 9.0),
            cookbook<S>(biquad_response::bandpass_peak, 0.45, 20.0)};
        for (std::size_t a = 0; a < sections.size(); ++a) {
            for (std::size_t b = 0; b < sections.size(); ++b) {
                if (a != b) {
                    most.take(most.sections, largest_output(sections[a], sections[b], length, ++seed));
                }
            }
        }
        const auto low  = butterworth_at<S, 8>(0.01);
        const auto high = butterworth_at<S, 8>(0.4);
        most.take(most.cascade, largest_output(low, high, length, ++seed));
        most.take(most.cascade, largest_output(high, low, length, ++seed));
    }

    // Unlike filters, each pair both ways: what the rows between them do to full-scale noise, beside
    // what the filters do themselves and what a jump does, each the largest over several noises, a
    // pair's the same at every length. The numbers the requirement quotes are this test's own, printed
    // here.
    // @relation(CAT-RAMPED-BIQUAD-013, scope=function)
    TYPED_TEST(ramped_biquad_formats, OverTheBatterysPairsTheOutputStaysBounded) {
#if defined(CATENAE_TEST_EMULATED)
        const std::array<std::uint32_t, 2> lengths = {48, 480};
        constexpr std::uint32_t            noises  = 1;
#else
        const std::array<std::uint32_t, 4> lengths = {7, 48, 480, 4800};
        constexpr std::uint32_t            noises  = 8;
#endif
        over_pairs jumped;
        over_pairs ramped;
        for (std::uint32_t which = 0; which < noises; ++which) {
            const std::uint32_t seed = 100 + 1000 * which;
            run_pairs<TypeParam>(jumped, 0, seed);
            for (const std::uint32_t length : lengths) {
                run_pairs<TypeParam>(ramped, length, seed);
            }
        }
        const double own = std::max(jumped.own, ramped.own);
        std::printf("full-scale noise: the filters' own largest output %.2f; between single sections %.2f after a "
                    "jump and %.2f through a ramp; the Butterworth %.2f after its jump and %.2f through its ramp\n",
                    own, jumped.sections, ramped.sections, jumped.cascade, ramped.cascade);
        EXPECT_TRUE(jumped.finite && ramped.finite);
        EXPECT_LT(own, 8.0);
        EXPECT_LT(std::max(ramped.sections, ramped.cascade), 256.0);
        EXPECT_GT(ramped.sections, own);           // the rows between two filters can be louder than either
        EXPECT_GT(jumped.sections, own);           // and so can the new filter on the old one's output
        EXPECT_GT(ramped.cascade, jumped.cascade); // and a ramp louder than the jump it replaces, on the same noise
#if !defined(CATENAE_TEST_EMULATED)
        // The requirement's figures on a host, over every length and noise, each to its last digit: the
        // filters' own 4.8, the Butterworth's 155 through its ramp and 22.6 after its jump, and the
        // single sections' 48.5 through a ramp and 184 after a jump.
        EXPECT_NEAR(own, 4.82, 0.05);
        EXPECT_NEAR(ramped.cascade, 155.4, 0.5);
        EXPECT_NEAR(jumped.cascade, 22.6, 0.05);
        EXPECT_NEAR(ramped.sections, 48.5, 0.5);
        EXPECT_NEAR(jumped.sections, 184.1, 0.5);
#endif
    }

    // @relation(CAT-RAMPED-BIQUAD-015, scope=function)
    TYPED_TEST(ramped_biquad_formats, CoefficientsFurtherApartThanTheFormatsLargestValueDoNotRamp) {
        using stage_t        = catenae::ramped_biquad<TypeParam, 1>;
        const TypeParam huge = std::is_same<TypeParam, float>::value ? TypeParam(3e38) : TypeParam(1.5e308);
        const auto      from =
            catenae::biquad_design<TypeParam>::from_table({{{huge, 0, 0, 0, 0}}}, {0.0f, 0.0f, 1, 1, 0.0f});
        const auto to =
            catenae::biquad_design<TypeParam>::from_table({{{-huge, 0, 0, 0, 0}}}, {0.0f, 0.0f, 1, 1, 0.0f});
        stage_t                 stage(from, 3);
        typename stage_t::state st{};
        catenae::stage_traits<stage_t>::reset(stage, st);
        stage.set_design(stage.design().with_filter(to));
        const std::vector<TypeParam> in(3, TypeParam{1});
        std::vector<TypeParam>       out(3, TypeParam{0});
        run(stage, st, in, out, 0, 3);
        EXPECT_TRUE(bits_equal(out[0], huge)); // still the first filter's rows
        EXPECT_TRUE(bits_equal(out[1], huge));
        EXPECT_FALSE(std::isfinite(out[2])); // where the new filter's rows should give -huge
        EXPECT_FALSE(std::isfinite(st.z[0]));
    }

    constexpr double pi = 3.14159265358979323846;

    /// A Butterworth of order 1 to 8 at `cutoff` of the rate, in four sections, its rows a caller's own: an odd
    /// order's section of one pole first, then the pairs, the widest first, then sections that pass their input. Only
    /// the rows are read here, so its numbers are zeros.
    template <typename S>
    catenae::biquad_design<S, 4> order_of(std::size_t order, double cutoff, bool highpass) {
        const double   t = std::tan(pi * cutoff);
        table_of<S, 4> rows{};
        std::size_t    at  = 0;
        const auto     add = [&](double b0, double b1, double b2, double a1, double a2) {
            rows[at++] = {static_cast<S>(b0), static_cast<S>(b1), static_cast<S>(b2), static_cast<S>(a1),
                          static_cast<S>(a2)};
        };
        if (order % 2 == 1) {
            const double b0 = (highpass ? 1.0 : t) / (1.0 + t);
            add(b0, highpass ? -b0 : b0, 0.0, (t - 1.0) / (t + 1.0), 0.0);
        }
        for (std::size_t pair = 0; pair < order / 2; ++pair) {
            const double angle = pi * static_cast<double>(2 * (order / 2 - pair) - 1) / static_cast<double>(2 * order);
            const double over  = 1.0 / (1.0 + 2.0 * std::sin(angle) * t + t * t);
            const double b0    = (highpass ? 1.0 : t * t) * over;
            add(b0, (highpass ? -2.0 : 2.0) * b0, b0, 2.0 * (t * t - 1.0) * over,
                (1.0 - 2.0 * std::sin(angle) * t + t * t) * over);
        }
        while (at < 4) {
            add(1.0, 0.0, 0.0, 0.0, 0.0);
        }
        return catenae::biquad_design<S, 4>::from_table(rows, {0.0f, 0.0f, 0, 0, 0.0f});
    }

    constexpr double rate = 48000.0;

    /// The frame an order changes at, and the frames left after its ramp: on a board's memory, fewer.
#if defined(CATENAE_TEST_EMULATED)
    constexpr std::size_t change = 20000;
#else
    constexpr std::size_t change = 48000;
#endif

    /// A constant of 0.5, or a 50 Hz tone of that amplitude, at 48 kHz, `turn` radians into it.
    template <typename S>
    std::vector<S> half_scale(std::size_t frames, bool tone, double turn = 0.0) {
        std::vector<S> v(frames, static_cast<S>(0.5));
        for (std::size_t n = 0; tone && n < frames; ++n) {
            v[n] = static_cast<S>(0.5 * std::sin(2.0 * pi * 50.0 / rate * static_cast<double>(n) + turn));
        }
        return v;
    }

    template <typename S>
    double loudest(const std::vector<S>& v, std::size_t from, std::size_t to) {
        double most = 0.0;
        for (std::size_t n = from; n < to; ++n) {
            most = std::max(most, std::fabs(static_cast<double>(v[n])));
        }
        return most;
    }

    /// A filter's output once settled: `biquad`'s, over the last 4,800 frames, five periods of the tone.
    template <typename S>
    double settled_level(const catenae::biquad_design<S, 4>& design, const std::vector<S>& in) {
        const catenae::biquad<S, 1, 4>           stage(design);
        typename catenae::biquad<S, 1, 4>::state st{};
        std::vector<S>                           out(in.size());
        run(stage, st, in, out, 0, in.size());
        return loudest(out, out.size() - 4800, out.size());
    }

    /// Through a filter, and from frame `change` ramping to the second over `length` frames and, where `again`
    /// is not 0, to the third from `again` frames later: the loudest output from the change on.
    template <typename S>
    double loudest_through(const std::array<catenae::biquad_design<S, 4>, 3>& filters, const std::vector<S>& in,
                           std::uint32_t length, std::size_t again) {
        using stage_t = catenae::ramped_biquad<S, 1, 4>;
        stage_t                 stage(filters[0], length);
        typename stage_t::state st{};
        catenae::stage_traits<stage_t>::reset(stage, st);
        std::vector<S> out(in.size());
        run(stage, st, in, out, 0, change);
        stage.set_design(stage.design().with_filter(filters[1]));
        if (again != 0) {
            run(stage, st, in, out, change, again);
            stage.set_design(stage.design().with_filter(filters[2]));
        }
        run(stage, st, in, out, change + again, in.size() - change - again);
        return loudest(out, change, out.size());
    }

    /// From a state settled at frame `at` in a stage's filter, the loudest output through its ramp to `to` over
    /// `length` frames and `after` more.
    template <typename S, std::size_t K>
    double loudest_ramped(catenae::ramped_biquad<S, 1, K> stage, typename catenae::ramped_biquad<S, 1, K>::state st,
                          const catenae::biquad_design<S, K>& to, const std::vector<S>& in, std::size_t at,
                          std::uint32_t length, std::size_t after) {
        std::vector<S> out(in.size());
        stage.set_design({to, length});
        run(stage, st, in, out, at, length + after);
        return loudest(out, at, at + length + after);
    }

    /// The loudest output of a fade a host makes from `one` to `other` over `length` frames from frame `change`, and
    /// `after` more.
    template <typename S>
    double loudest_faded(const std::vector<S>& one, const std::vector<S>& other, std::uint32_t length,
                         std::size_t after) {
        double most = 0.0;
        for (std::size_t k = 1; k <= length + after; ++k) {
            const S g = k < length ? static_cast<S>(k) / static_cast<S>(length) : S{1};
            const S v = (S{1} - g) * one[change + k - 1] + g * other[change + k - 1];
            most      = std::max(most, std::fabs(static_cast<double>(v)));
        }
        return most;
    }

    struct cut {
        double hertz;
        bool   highpass;
    };

#if defined(CATENAE_TEST_EMULATED)
    constexpr std::array<cut, 1>                        cuts   = {{{20.0, true}}};
    constexpr std::array<std::array<std::size_t, 2>, 2> orders = {{{1, 2}, {2, 1}}};
    constexpr std::array<std::uint32_t, 2>              ramps  = {0, 1024};
#else
    constexpr std::array<cut, 9>                        cuts   = {{{20.0, true},
                                                                   {40.0, true},
                                                                   {80.0, true},
                                                                   {100.0, true},
                                                                   {20.0, false},
                                                                   {40.0, false},
                                                                   {50.0, false},
                                                                   {100.0, false},
                                                                   {1000.0, false}}};
    constexpr std::array<std::array<std::size_t, 2>, 7> orders = {
        {{1, 2}, {2, 1}, {2, 3}, {3, 2}, {3, 4}, {4, 3}, {7, 8}}};
    constexpr std::array<std::uint32_t, 7> ramps = {0, 64, 300, 1024, 2400, 4800, 48000};
#endif

    /// How far the output passes the louder of the settled levels of the filters a change is between, the most
    /// over the cuts and the changes of order, a ramp's length each, and through a fade.
    struct excess {
        std::array<double, ramps.size()> ramp{};
        std::array<double, ramps.size()> fade{};
    };

    /// Over a constant, or a tone with the change made at `places` evenly spaced in half its period; each run goes on
    /// for `after` frames past its ramp. The host's new filter runs on the input for 4,800 frames before the change.
    template <typename S>
    excess across_parity(bool tone, std::size_t places, std::size_t after) {
        using stage_t = catenae::ramped_biquad<S, 1, 4>;
        using plain_t = catenae::biquad<S, 1, 4>;
        excess most;
        for (const cut& c : cuts) {
            for (const auto& o : orders) {
                const auto   from    = order_of<S>(o[0], c.hertz / rate, c.highpass);
                const auto   to      = order_of<S>(o[1], c.hertz / rate, c.highpass);
                const double settled = [&] {
                    const std::vector<S> still = half_scale<S>(2 * change, tone);
                    return std::max(settled_level(from, still), settled_level(to, still));
                }();
                for (std::size_t place = 0; place < places; ++place) {
                    const double            turn = pi * static_cast<double>(place) / static_cast<double>(places);
                    const std::vector<S>    in   = half_scale<S>(change + ramps.back() + after, tone, turn);
                    const stage_t           stage(from, 0);
                    const plain_t           plain(from);
                    const plain_t           next(to);
                    typename stage_t::state st{};
                    typename plain_t::state st_next{};
                    std::vector<S>          one(in.size());
                    std::vector<S>          other(in.size());
                    catenae::stage_traits<stage_t>::reset(stage, st);
                    run(stage, st, in, one, 0, change);
                    typename plain_t::state st_plain = histories<S, 1, 4>(st); // the old filter, going on
                    run(plain, st_plain, in, one, change, in.size() - change);
                    run(next, st_next, in, other, change - 4800, in.size() - (change - 4800));
                    for (std::size_t i = 0; i < ramps.size(); ++i) {
                        most.ramp[i] = std::max(
                            most.ramp[i], loudest_ramped<S, 4>(stage, st, to, in, change, ramps[i], after) - settled);
                        most.fade[i] = std::max(most.fade[i], loudest_faded(one, other, ramps[i], after) - settled);
                    }
                }
            }
        }
        return most;
    }

    void print(const char* what, const excess& most) {
        std::printf("%s, the order changed across parity: past the settled level by", what);
        for (std::size_t i = 0; i < ramps.size(); ++i) {
            std::printf(" %.3g", most.ramp[i]);
        }
        std::printf(" at ramps of");
        for (const std::uint32_t r : ramps) {
            std::printf(" %u", static_cast<unsigned>(r));
        }
        std::printf("; two biquads and a fade");
        for (std::size_t i = 0; i < ramps.size(); ++i) {
            std::printf(" %.3g", most.fade[i]);
        }
        std::printf("\n");
    }

    // A cut whose order changes between odd and even, its sections gaining or losing a pole, on a constant: one
    // case as the requirement names it, then every one, then another change while the first one's ramp runs.
    // @relation(CAT-RAMPED-BIQUAD-021, scope=function)
    TYPED_TEST(ramped_biquad_formats, AConstantThroughAChangeOfOrderStaysAtItsSettledLevel) {
        const auto                   one     = order_of<TypeParam>(1, 20.0 / rate, true);
        const auto                   two     = order_of<TypeParam>(2, 20.0 / rate, true);
        const std::vector<TypeParam> in      = half_scale<TypeParam>(2 * change + 1024, false);
        const double                 settled = std::max(settled_level(one, in), settled_level(two, in));
        const double                 named   = loudest_through<TypeParam>({one, two, two}, in, 1024, 0);
        std::printf("0.5 through a 20 Hz high-pass, order 1 to 2 over 1024 frames: %.3g, settled %.3g\n", named,
                    settled);
        const excess most = across_parity<TypeParam>(false, 1, change);
        print("a constant of 0.5", most);
        double restarted = 0.0;
#if !defined(CATENAE_TEST_EMULATED)
        for (const double hertz : {20.0, 100.0}) {
            for (const auto& o : {std::array<std::size_t, 3>{1, 2, 1}, std::array<std::size_t, 3>{1, 2, 4},
                                  std::array<std::size_t, 3>{2, 1, 3}, std::array<std::size_t, 3>{4, 3, 8}}) {
                const std::array<catenae::biquad_design<TypeParam, 4>, 3> filters = {
                    order_of<TypeParam>(o[0], hertz / rate, true), order_of<TypeParam>(o[1], hertz / rate, true),
                    order_of<TypeParam>(o[2], hertz / rate, true)};
                double level = 0.0;
                for (const auto& f : filters) {
                    level = std::max(level, settled_level(f, in));
                }
                for (const std::uint32_t length : {64u, 1024u}) {
                    for (const std::uint32_t again : {length / 4, length / 2, length - 3, length - 1}) {
                        restarted = std::max(restarted, loudest_through(filters, in, length, again) - level);
                    }
                }
            }
        }
        std::printf("and another order set while the ramp runs: past it by %.3g\n", restarted);
#endif
        constexpr bool single = std::is_same<TypeParam, float>::value;
        // The case named: not above what a settled design gives, 7.6e-5 in float; below 1e-12 in double.
        EXPECT_LT(named, single ? 7.7e-5 : 1e-12);
        // Every case: in float the low-passes at 20 and 40 Hz leave the most, whose settled levels
        // are off by as much themselves.
        for (std::size_t i = 0; i < ramps.size(); ++i) {
            EXPECT_LT(most.ramp[i], single ? 8e-4 : 2e-11) << ramps[i];
        }
        EXPECT_LT(restarted, single ? 1.7e-5 : 1e-11);
    }

    // The same on a 50 Hz tone, which stands in or near the cuts' transitions, the change made at places evenly
    // spaced in half its period: no ramp is silent there, and two stages faded by the host are quieter.
    // @relation(CAT-RAMPED-BIQUAD-022, scope=function)
    TYPED_TEST(ramped_biquad_formats, AToneIsHeardThroughAChangeOfOrderAndLessThroughAFade) {
#if defined(CATENAE_TEST_EMULATED)
        constexpr std::size_t places = 1;
#else
        constexpr std::size_t places = 16;
#endif
        const excess most = across_parity<TypeParam>(true, places, 9600);
        print("a 50 Hz tone of 0.5", most);
        const double largest  = *std::max_element(most.ramp.begin(), most.ramp.end());
        const double by_fades = *std::max_element(most.fade.begin(), most.fade.end());
#if defined(CATENAE_TEST_EMULATED)
        EXPECT_LT(largest, 0.25);
#else
        EXPECT_NEAR(*std::min_element(most.ramp.begin(), most.ramp.end()), 0.244, 0.0005);
        EXPECT_NEAR(largest, 0.295, 0.0005);
        EXPECT_GT(by_fades, 0.01);
#endif
        EXPECT_LT(by_fades, 0.0125);
    }

    /// A fourth-order cut as `order_of` writes one, or with a corner of 0 sections that pass their input.
    template <typename S>
    catenae::biquad_design<S, 4> fourth_order_at(double hertz, bool highpass) {
        return order_of<S>(hertz > 0.0 ? 4 : 0, hertz / rate, highpass);
    }

    // A full-scale tone above a low corner that a short ramp brings in: the new filter takes up the old one's last
    // outputs as its own past. Beside it `biquad`, stepped, whose histories are products. The numbers the requirement
    // quotes are this test's own, printed here.
    // @relation(CAT-RAMPED-BIQUAD-023, scope=function)
    TYPED_TEST(ramped_biquad_formats, AShortRampToALowCornerIsLoudUnderATone) {
        using stage_t                              = catenae::ramped_biquad<TypeParam, 1, 4>;
        using plain_t                              = catenae::biquad<TypeParam, 1, 4>;
        constexpr std::size_t              settled = 24000;
        constexpr std::size_t              after   = 9600;
        const std::array<double, 3>        tones   = {1000.0, 3000.0, 10000.0};
        const std::array<std::uint32_t, 6> lengths = {0, 16, 64, 480, 1024, 4800};
        struct move {
            double from;
            double to;
            bool   highpass;
        };
#if defined(CATENAE_TEST_EMULATED)
        const std::array<move, 1> moves  = {{{200.0, 20.0, true}}};
        constexpr std::size_t     places = 1;
#else
        const std::array<move, 4> moves = {
            {{80.0, 40.0, true}, {200.0, 20.0, true}, {1000.0, 20.0, true}, {0.0, 100.0, false}}};
        constexpr std::size_t places = 16;
#endif
        std::array<std::array<double, 6>, 4> ramped{};
        std::array<double, 4>                stepped{};
        for (std::size_t m = 0; m < moves.size(); ++m) {
            const auto from = fourth_order_at<TypeParam>(moves[m].from, moves[m].highpass);
            const auto to   = fourth_order_at<TypeParam>(moves[m].to, moves[m].highpass);
            for (const double hertz : tones) {
                for (std::size_t place = 0; place < places; ++place) {
                    std::vector<TypeParam> in(settled + lengths.back() + after);
                    for (std::size_t n = 0; n < in.size(); ++n) {
                        const double turn = pi * static_cast<double>(place) / static_cast<double>(places);
                        in[n] =
                            static_cast<TypeParam>(std::sin(2.0 * pi * hertz / rate * static_cast<double>(n) + turn));
                    }
                    const stage_t           stage(from, 0);
                    typename stage_t::state st{};
                    std::vector<TypeParam>  out(in.size());
                    catenae::stage_traits<stage_t>::reset(stage, st);
                    run(stage, st, in, out, 0, settled);
                    for (std::size_t i = 0; i < lengths.size(); ++i) {
                        ramped[m][i] = std::max(
                            ramped[m][i], loudest_ramped<TypeParam, 4>(stage, st, to, in, settled, lengths[i], after));
                    }
                    const plain_t           jumped(to);
                    typename plain_t::state st_jumped = histories<TypeParam, 1, 4>(st);
                    run(jumped, st_jumped, in, out, settled, after);
                    stepped[m] = std::max(stepped[m], loudest(out, settled, settled + after));
                }
            }
            std::printf(
                "a full-scale tone through order 4, %g to %g Hz, %s: %.3g, %.3g, %.3g, %.3g, %.3g and %.3g over "
                "0, 16, 64, 480, 1024 and 4800 frames; biquad stepped %.3g\n",
                moves[m].from, moves[m].to, moves[m].highpass ? "high-pass" : "low-pass", ramped[m][0], ramped[m][1],
                ramped[m][2], ramped[m][3], ramped[m][4], ramped[m][5], stepped[m]);
        }
#if defined(CATENAE_TEST_EMULATED)
        EXPECT_GT(ramped[0][0], stepped[0]); // one place: louder than the step, and quiet over 1,024 frames
        EXPECT_LT(ramped[0][4], 1.06);
#else
        // The requirement's table, to one in a hundred.
        const std::array<std::array<double, 7>, 4> stated = {{{1.80, 1.70, 1.11, 1.01, 1.01, 1.00, 1.10},
                                                              {8.29, 7.40, 1.95, 1.12, 1.05, 1.02, 2.43},
                                                              {40.4, 32.2, 38.2, 1.89, 1.66, 1.56, 21.9},
                                                              {74.2, 28.1, 43.9, 40.5, 16.6, 32.2, 0.0383}}};
        for (std::size_t m = 0; m < stated.size(); ++m) {
            for (std::size_t i = 0; i < lengths.size(); ++i) {
                EXPECT_NEAR(ramped[m][i] / stated[m][i], 1.0, 0.01) << moves[m].from << " over " << lengths[i];
            }
            EXPECT_NEAR(stepped[m] / stated[m][6], 1.0, 0.01) << moves[m].from;
        }
#endif
    }

} // namespace
