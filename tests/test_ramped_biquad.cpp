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

    /// The rows the k-th frame of a ramp of `length` frames applies (k from 1): the goal less a
    /// step for each frame left, as the header writes it.
    template <typename S, std::size_t K>
    table_of<S, K> ramp_rows(const table_of<S, K>& start, const table_of<S, K>& goal, std::uint32_t length,
                             std::uint32_t k) {
        table_of<S, K> rows{};
        for (std::size_t s = 0; s < K; ++s) {
            for (std::size_t j = 0; j < 5; ++j) {
                const S step = (goal[s][j] - start[s][j]) / static_cast<S>(length);
                const S back = step * static_cast<S>(length - k);
                rows[s][j]   = goal[s][j] - back;
            }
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

    // Every frame of a ramp runs every channel through the rows the formula gives, and leaves them
    // in the state; the last frame's are the goal's.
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
            const auto rows = ramp_rows<TypeParam, 2>(first.table(), second.table(), length, k);
            EXPECT_TRUE(bits_equal(st.current, rows)) << "frame " << k;
            EXPECT_EQ(st.remaining, length - k);
            for (std::size_t c = 0; c < ch; ++c) {
                const TypeParam want = catenae::detail::biquad_cascade_frame<TypeParam, 2>(
                    rows, z.data() + c * 4, in[(before + k - 1) * ch + c]);
                EXPECT_TRUE(bits_equal(want, out[(before + k - 1) * ch + c])) << "frame " << k << " channel " << c;
            }
        }
        EXPECT_TRUE(bits_equal(st.current, second.table())); // the goal, exactly
        EXPECT_TRUE(bits_equal(st.z, z));
    }

    // @relation(CAT-RAMPED-BIQUAD-002, scope=function)
    TYPED_TEST(ramped_biquad_formats, ARampOfNoFramesJumpsAsBiquadDoes) {
        constexpr std::size_t frames = 300;
        const auto            first  = cookbook<TypeParam>(biquad_response::lowpass, 0.05, 0.7);
        const auto            second = cookbook<TypeParam>(biquad_response::highpass, 0.2, 2.0);
        using stage_t                = catenae::ramped_biquad<TypeParam, 2>;
        using plain_t                = catenae::biquad<TypeParam, 2>;
        stage_t                 stage(first, 0);
        plain_t                 plain(first);
        typename stage_t::state st{};
        typename plain_t::state st_plain{};
        catenae::stage_traits<stage_t>::reset(stage, st);
        const std::vector<TypeParam> in = noise<TypeParam>(2 * frames * 2, 9);
        std::vector<TypeParam>       out(in.size());
        std::vector<TypeParam>       want(in.size());
        run(stage, st, in, out, 0, frames);
        run(plain, st_plain, in, want, 0, frames);
        stage.set_design(stage.design().with_filter(second));
        plain.set_design(second);
        run(stage, st, in, out, frames, frames);
        run(plain, st_plain, in, want, frames, frames);
        EXPECT_EQ(std::memcmp(out.data(), want.data(), out.size() * sizeof(TypeParam)), 0);
        EXPECT_EQ(st.remaining, 0u);
        EXPECT_TRUE(bits_equal(st.current, second.table()));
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
        const table_of<TypeParam, 1> reached = st.current; // five frames into the first ramp
        EXPECT_TRUE(bits_equal(reached, ramp_rows<TypeParam, 1>(first.table(), second.table(), length, 5)));
        stage.set_design(stage.design().with_filter(third));
        for (std::uint32_t k = 1; k <= length; ++k) {
            run(stage, st, in, out, 5 + k - 1, 1);
            EXPECT_TRUE(bits_equal(st.current, ramp_rows<TypeParam, 1>(reached, third.table(), length, k))) << k;
            EXPECT_EQ(st.remaining, length - k);
        }
        EXPECT_TRUE(bits_equal(st.current, third.table()));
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
        EXPECT_TRUE(bits_equal(st.current, ramp_rows<TypeParam, 1>(first.table(), second.table(), length, 51)));
        const table_of<TypeParam, 1>  reached = st.current;
        std::array<TypeParam, ch * 2> z       = st.z;
        stage.set_design(stage.design().with_ramp_frames(shorter));
        for (std::uint32_t k = 1; k <= shorter; ++k) {
            const std::size_t at = 60 + k;
            run(stage, st, in, out, at, 1);
            const auto rows = ramp_rows<TypeParam, 1>(reached, second.table(), shorter, k);
            EXPECT_TRUE(bits_equal(st.current, rows)) << "frame " << k;
            EXPECT_EQ(st.remaining, shorter - k);
            for (std::size_t c = 0; c < ch; ++c) {
                const TypeParam want =
                    catenae::detail::biquad_cascade_frame<TypeParam, 1>(rows, z.data() + c * 2, in[at * ch + c]);
                EXPECT_TRUE(bits_equal(want, out[at * ch + c])) << "frame " << k << " channel " << c;
            }
        }
        EXPECT_TRUE(bits_equal(st.current, second.table())); // the goal, exactly
        std::vector<TypeParam>  want(in.size());
        const plain_t           plain(second);
        typename plain_t::state st_plain = histories<TypeParam, ch, 1>(st);
        run(stage, st, in, out, 81, 319);
        run(plain, st_plain, in, want, 81, 319);
        EXPECT_EQ(std::memcmp(out.data() + 81 * ch, want.data() + 81 * ch, 319 * ch * sizeof(TypeParam)), 0);
    }

    // A length of 0 set while a ramp runs jumps to the filter: `biquad` of it from the next frame,
    // on the histories as they stand.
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
        const plain_t           plain(second);
        typename plain_t::state st_plain = histories<TypeParam, 1, 2>(st);
        stage.set_design(stage.design().with_ramp_frames(0));
        run(stage, st, in, out, 100, 200);
        run(plain, st_plain, in, want, 100, 200);
        EXPECT_EQ(st.remaining, 0u);
        EXPECT_TRUE(bits_equal(st.current, second.table()));
        EXPECT_EQ(std::memcmp(out.data() + 100, want.data() + 100, 200 * sizeof(TypeParam)), 0);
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
        for (std::uint32_t k = 1; k <= length; ++k) {
            static_cast<void>(stage.run(st, ws, catenae::span<const S>(frame), catenae::span<S>(frame)));
            ASSERT_TRUE(catenae::detail::stable_table(st.current)) << what << ", frame " << k << " of " << length;
        }
        ASSERT_TRUE(bits_equal(st.current, to.table())) << what;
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
        EXPECT_TRUE(catenae::detail::flush_to_zero_as_stated<float>());
    }

    /// What a redesign does to a constant input of 1 when a low-pass at 0.01 of the rate becomes one
    /// at 0.1, both of Q 0.7071 and of unity gain at DC, as is every row between them: how far the
    /// output leaves 1, and its largest step from one frame to the next.
    struct departure {
        double from_one;
        double step;
    };

    template <typename S>
    departure transient(std::uint32_t length) {
        using stage_t = catenae::ramped_biquad<S, 1>;
        stage_t                 stage(cookbook<S>(biquad_response::lowpass, 0.01, 0.7071), length);
        typename stage_t::state st{};
        catenae::stage_traits<stage_t>::reset(stage, st);
        const std::vector<S> in(4000 + length + 4000, S{1});
        std::vector<S>       out(in.size());
        run(stage, st, in, out, 0, 4000); // settled
        stage.set_design(stage.design().with_filter(cookbook<S>(biquad_response::lowpass, 0.1, 0.7071)));
        run(stage, st, in, out, 4000, length + 4000);
        departure worst{0.0, 0.0};
        for (std::size_t n = 4000; n < out.size(); ++n) {
            worst.from_one = std::max(worst.from_one, std::fabs(static_cast<double>(out[n]) - 1.0));
            worst.step = std::max(worst.step, std::fabs(static_cast<double>(out[n]) - static_cast<double>(out[n - 1])));
        }
        return worst;
    }

    // The numbers the requirement quotes are this test's own, printed here.
    // @relation(CAT-RAMPED-BIQUAD-011, scope=function)
    TYPED_TEST(ramped_biquad_formats, TheTransientIsSmallerNotNone) {
        const departure jumped    = transient<TypeParam>(0);
        const departure over_48   = transient<TypeParam>(48);
        const departure over_480  = transient<TypeParam>(480);
        const departure over_4800 = transient<TypeParam>(4800);
        std::printf("a constant through low-pass 0.01 -> 0.1: leaves 1 by %.4f, %.4f, %.4f, %.4f and steps by "
                    "%.5f, %.5f, %.5f, %.5f at ramps of 0, 48, 480, 4800 frames\n",
                    jumped.from_one, over_48.from_one, over_480.from_one, over_4800.from_one, jumped.step, over_48.step,
                    over_480.step, over_4800.step);
        // A jump: more than half of full scale, at once.
        EXPECT_GT(jumped.from_one, 0.5);
        EXPECT_GT(jumped.step, 0.5);
        // A ramp: the step falls about as 1 / R, the departure more slowly.
        EXPECT_LT(over_48.step, 0.04);
        EXPECT_LT(over_480.step, 0.007);
        EXPECT_LT(over_4800.step, 0.001);
        EXPECT_LT(over_48.from_one, 0.27);
        EXPECT_LT(over_480.from_one, 0.1);
        EXPECT_LT(over_4800.from_one, 0.023);
        // And it is not none.
        EXPECT_GT(over_4800.from_one, 0.015);
#if !defined(CATENAE_TEST_EMULATED)
        // The requirement's figures on a host, each to its last digit: 0.59, 0.24, 0.091 and 0.020
        // from 1, and steps of 0.56, 0.035, 0.0060 and 0.00075.
        EXPECT_NEAR(jumped.from_one, 0.59, 0.005);
        EXPECT_NEAR(over_48.from_one, 0.24, 0.005);
        EXPECT_NEAR(over_480.from_one, 0.091, 0.0005);
        EXPECT_NEAR(over_4800.from_one, 0.020, 0.0005);
        EXPECT_NEAR(jumped.step, 0.56, 0.005);
        EXPECT_NEAR(over_48.step, 0.035, 0.0005);
        EXPECT_NEAR(over_480.step, 0.0060, 0.00005);
        EXPECT_NEAR(over_4800.step, 0.00075, 0.000005);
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
        stage_t                 stage(first, 2);
        typename stage_t::state st{};
        catenae::stage_traits<stage_t>::reset(stage, st);
        stage.set_design(stage.design().with_filter(second));
        const std::vector<TypeParam> in(1, TypeParam{0});
        std::vector<TypeParam>       out(1);
        run(stage, st, in, out, 0, 1); // the first of two frames: halfway
        const resonance at_first  = peak_of(first.table()[0]);
        const resonance at_second = peak_of(second.table()[0]);
        const resonance halfway   = peak_of(st.current[0]);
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

    // Unlike filters, each pair both ways: what the rows between them do to full-scale noise, beside
    // what the filters do themselves and what a jump does, a pair's noise the same at every length.
    // The numbers the requirement quotes are this test's own, printed here.
    // @relation(CAT-RAMPED-BIQUAD-013, scope=function)
    TYPED_TEST(ramped_biquad_formats, OverTheBatterysPairsTheOutputStaysBounded) {
#if defined(CATENAE_TEST_EMULATED)
        const std::array<std::uint32_t, 3> lengths = {0, 48, 480};
#else
        const std::array<std::uint32_t, 6> lengths = {0, 1, 7, 48, 480, 4800};
#endif
        const std::array<catenae::biquad_design<TypeParam>, 8> sections = {
            cookbook<TypeParam>(biquad_response::lowpass, 0.002, 0.7),
            cookbook<TypeParam>(biquad_response::lowpass, 0.05, 8.0),
            cookbook<TypeParam>(biquad_response::highpass, 0.3, 8.0),
            cookbook<TypeParam>(biquad_response::peaking, 0.01, 4.0, 12.0),
            cookbook<TypeParam>(biquad_response::peaking, 0.2, 4.0, -12.0),
            cookbook<TypeParam>(biquad_response::notch, 0.25, 10.0),
            cookbook<TypeParam>(biquad_response::high_shelf, 0.1, 0.7, 9.0),
            cookbook<TypeParam>(biquad_response::bandpass_peak, 0.45, 20.0)};
        double own             = 0.0; // the filters' own, before any change
        double jumped_sections = 0.0; // after a jump between single sections
        double ramped_sections = 0.0; // through a ramp between them and after it
        double jumped_cascade  = 0.0; // after the Butterworth's jump
        double ramped_cascade  = 0.0; // through the Butterworth's ramp and after it
        bool   finite          = true;
        for (const std::uint32_t length : lengths) {
            std::uint32_t seed = 100; // a pair's noise is the same at every length
            for (std::size_t a = 0; a < sections.size(); ++a) {
                for (std::size_t b = 0; b < sections.size(); ++b) {
                    if (a != b) {
                        const largest found = largest_output(sections[a], sections[b], length, ++seed);
                        double&       after = length == 0 ? jumped_sections : ramped_sections;
                        own                 = std::max(own, found.before);
                        after               = std::max(after, found.after);
                        finite              = finite && found.finite;
                    }
                }
            }
            const largest up =
                largest_output(butterworth_at<TypeParam, 8>(0.01), butterworth_at<TypeParam, 8>(0.4), length, ++seed);
            const largest down =
                largest_output(butterworth_at<TypeParam, 8>(0.4), butterworth_at<TypeParam, 8>(0.01), length, ++seed);
            double& after = length == 0 ? jumped_cascade : ramped_cascade;
            own           = std::max(own, std::max(up.before, down.before));
            after         = std::max(after, std::max(up.after, down.after));
            finite        = finite && up.finite && down.finite;
        }
        std::printf("full-scale noise: the filters' own largest output %.2f; between single sections %.2f after a "
                    "jump and %.2f through a ramp; the Butterworth %.2f after its jump and %.2f through its ramp\n",
                    own, jumped_sections, ramped_sections, jumped_cascade, ramped_cascade);
        EXPECT_TRUE(finite);
        EXPECT_LT(own, 8.0);
        EXPECT_LT(std::max(ramped_sections, ramped_cascade), 256.0);
        EXPECT_GT(ramped_sections, own);           // the rows between two filters can be louder than either
        EXPECT_GT(ramped_cascade, jumped_cascade); // and a ramp louder than the jump it replaces, on the same noise
#if !defined(CATENAE_TEST_EMULATED)
        // The requirement's figures on a host, over every length, each to its last digit: the
        // filters' own 4.3, the Butterworth's 84 through its ramp and 4.8 after its jump, and the
        // single sections' 23 through a ramp and 21 after a jump.
        EXPECT_NEAR(own, 4.3, 0.05);
        EXPECT_NEAR(ramped_cascade, 84.0, 0.5);
        EXPECT_NEAR(jumped_cascade, 4.8, 0.05);
        EXPECT_NEAR(ramped_sections, 23.0, 0.5);
        EXPECT_NEAR(jumped_sections, 21.0, 0.5);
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
        stage_t                 stage(from, 2);
        typename stage_t::state st{};
        catenae::stage_traits<stage_t>::reset(stage, st);
        stage.set_design(stage.design().with_filter(to));
        const std::vector<TypeParam> in(2, TypeParam{0});
        std::vector<TypeParam>       out(2, TypeParam{1});
        run(stage, st, in, out, 0, 2);
        EXPECT_FALSE(std::isfinite(out[0]));
        EXPECT_FALSE(std::isfinite(out[1])); // where the new filter's rows should give 0
        EXPECT_FALSE(std::isfinite(st.z[0]));
    }

} // namespace
