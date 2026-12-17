/// @file test_ramped_biquad_fixed.cpp
/// @brief ramped_biquad in q15, q31 and Q4.27 (include/catenae/ramped_biquad.h).
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/biquad.h"
#include "catenae/ramped_biquad.h"
#include "catenae_test/harness.h"

namespace {

    template <typename T>
    class ramped_fixed : public ::testing::Test {};

    using formats = ::testing::Types<catenae::q15, catenae::q31, catenae::q4_27>;
    TYPED_TEST_SUITE(ramped_fixed, formats, );

    using catenae::biquad_overflow;
    using catenae::biquad_response;
    namespace cd = catenae::detail;

    template <std::size_t K>
    using rows_of = std::array<cd::biquad_row<std::int32_t>, K>;

    template <typename S>
    using raw_t = catenae::storage_t<S>;

    template <typename S>
    using joint_t = typename cd::iir_ladder<raw_t<S>>::joint;

    template <typename S, std::size_t Ch, std::size_t K>
    using joints_of = std::array<joint_t<S>, Ch * cd::k_fixed_joints<K>>;

    template <typename S, std::size_t Order>
    catenae::biquad_design<S, Order / 2> butterworth_at(double fc) {
        const auto d = catenae::butterworth_design<S, Order>::from_spec(catenae::butterworth_spec{fc});
        EXPECT_TRUE(d.has_value()) << Order << " at " << fc;
        return *d;
    }

    template <typename S>
    catenae::biquad_design<S> cookbook(biquad_response r, double f0, double q, double g = 0.0) {
        const auto d = catenae::biquad_design<S>::from_spec({r, f0, q, g});
        EXPECT_TRUE(d.has_value()) << static_cast<int>(r) << " at " << f0 << ", Q " << q << ", " << g << " dB";
        return *d;
    }

    /// Noise at half of full scale.
    template <typename S>
    std::vector<raw_t<S>> half_noise(std::size_t values, std::uint32_t seed) {
        catenae_test::signal  s(seed);
        std::vector<raw_t<S>> v(values);
        for (raw_t<S>& x : v) {
            x = static_cast<raw_t<S>>(s.next<raw_t<S>>() / 2);
        }
        return v;
    }

    /// A full-scale sine at `f` of the rate from frame 0.
    template <typename S>
    std::vector<raw_t<S>> sine(std::size_t frames, double f) {
        const double          top = static_cast<double>(std::numeric_limits<raw_t<S>>::max());
        std::vector<raw_t<S>> v(frames);
        for (std::size_t i = 0; i < frames; ++i) {
            v[i] = static_cast<raw_t<S>>(
                std::lround(top * std::sin(2.0 * 3.141592653589793 * f * static_cast<double>(i))));
        }
        return v;
    }

    template <typename S>
    double full_scale() {
        return static_cast<double>(std::numeric_limits<raw_t<S>>::max()) + 1.0;
    }

    /// A stage's run over `frames` frames of `in` from frame `at`, into `out` at the same place.
    template <typename Stage, typename V>
    void run(const Stage& stage, typename Stage::state& st, const std::vector<V>& in, std::vector<V>& out,
             std::size_t at, std::size_t frames) {
        constexpr std::size_t ch = Stage::input_port::channels;
        catenae::no_workspace ws{};
        ASSERT_EQ(stage.run(st, ws, catenae::span<const V>(in.data() + at * ch, frames * ch),
                            catenae::span<V>(out.data() + at * ch, frames * ch)),
                  frames);
    }

    // ---- The ramp in integers, written apart from the stage's ----

    std::int64_t pow2(int n) {
        std::int64_t p = 1;
        for (int i = 0; i < n; ++i) {
            p *= 2;
        }
        return p;
    }

    /// floor(a / b) for b > 0.
    std::int64_t floor_div(std::int64_t a, std::int64_t b) {
        std::int64_t q = a / b;
        if (a % b != 0 && a < 0) {
            --q;
        }
        return q;
    }

    /// The same filter at a gain shift `by` larger: the last numerator over 2^by, rounded half up.
    template <std::size_t K>
    rows_of<K> at_shift(rows_of<K> r, int by) {
        if (by > 0) {
            for (std::size_t j = 0; j < 3; ++j) {
                r[K - 1][j] = static_cast<std::int32_t>(floor_div(r[K - 1][j] + pow2(by - 1), pow2(by)));
            }
        }
        return r;
    }

    /// The rows of the k-th frame of a ramp of `length` (k from 1 to length - 1) from `start` to
    /// `target`, both at one gain shift: the target less the step times the frames left, the step
    /// (target - start) 2^30 / length toward zero and the product's 2^-30 rounded down.
    template <std::size_t K>
    rows_of<K> ramp_rows(const rows_of<K>& start, const rows_of<K>& target, std::uint32_t length, std::uint32_t k) {
        rows_of<K> rows{};
        for (std::size_t s = 0; s < K; ++s) {
            for (std::size_t j = 0; j < 5; ++j) {
                const std::int64_t step = (std::int64_t{target[s][j]} - start[s][j]) * pow2(30) / std::int64_t{length};
                const std::int64_t back = floor_div(step * std::int64_t{length - k}, pow2(30));
                rows[s][j]              = static_cast<std::int32_t>(std::int64_t{target[s][j]} - back);
            }
        }
        return rows;
    }

    /// Every channel's last joint and its previous value times 2^by: toward zero below, and above
    /// wrapped modulo the word or clamped to it.
    template <typename S, std::size_t K, std::size_t Ch, biquad_overflow O>
    void rescale(joints_of<S, Ch, K>& z, int by) {
        using joint            = joint_t<S>;
        using unsigned_joint   = std::make_unsigned_t<joint>;
        constexpr joint top    = std::numeric_limits<joint>::max();
        constexpr joint bottom = std::numeric_limits<joint>::min();
        for (std::size_t c = 0; c < Ch; ++c) {
            for (const std::size_t i : {K, 2 * K + 1}) {
                joint& v = z[c * cd::k_fixed_joints<K> + i];
                if (by < 0) {
                    v = static_cast<joint>(static_cast<std::int64_t>(v) / pow2(-by));
                }
                else if (by > 0) {
                    const auto p = static_cast<joint>(pow2(by));
                    if (O == biquad_overflow::saturates && v > top / p) {
                        v = top;
                    }
                    else if (O == biquad_overflow::saturates && v < bottom / p) {
                        v = bottom;
                    }
                    else {
                        v = static_cast<joint>(static_cast<unsigned_joint>(static_cast<unsigned_joint>(v)
                                                                           * static_cast<unsigned_joint>(p)));
                    }
                }
            }
        }
    }

    /// The histories of a ramped stage as the plain stage's state.
    template <typename S, std::size_t Ch, std::size_t K, biquad_overflow O>
    typename catenae::biquad<S, Ch, K, O>::state histories(const joints_of<S, Ch, K>& z) {
        typename catenae::biquad<S, Ch, K, O>::state plain{};
        plain.z = z;
        return plain;
    }

    // ---- The promises ----

    template <typename S, biquad_overflow O>
    void at_rest_is_biquad() {
        constexpr std::size_t ch     = 3;
        constexpr std::size_t frames = 500;
        for (const auto& design : {butterworth_at<S, 4>(0.1), butterworth_at<S, 4>(0.003)}) {
            const catenae::ramped_biquad<S, ch, 2, O> stage(design, 64);
            const catenae::biquad<S, ch, 2, O>        plain(design);
            typename decltype(stage)::state           st;
            typename decltype(plain)::state           st_plain{};
            std::memset(&st, 0xA5, sizeof st);
            catenae::stage_traits<catenae::ramped_biquad<S, ch, 2, O>>::reset(stage, st);
            const std::vector<raw_t<S>> in = half_noise<S>(frames * ch, 5);
            std::vector<raw_t<S>>       out(in.size());
            std::vector<raw_t<S>>       want(in.size());
            run(stage, st, in, out, 0, frames);
            run(plain, st_plain, in, want, 0, frames);
            EXPECT_EQ(out, want);
            EXPECT_EQ(st.z, st_plain.z);
            EXPECT_EQ(st.remaining, 0u);
        }
        // At a gain shift of 2, in place.
        const auto                               shelf = cookbook<S>(biquad_response::high_shelf, 0.01, 0.7071, 12.0);
        const catenae::ramped_biquad<S, 2, 1, O> stage(shelf, 64);
        const catenae::biquad<S, 2, 1, O>        plain(shelf);
        typename decltype(stage)::state          st{};
        typename decltype(plain)::state          st_plain{};
        catenae::stage_traits<catenae::ramped_biquad<S, 2, 1, O>>::reset(stage, st);
        EXPECT_EQ(shelf.gain_shift(), 2);
        std::vector<raw_t<S>> buffer = half_noise<S>(400 * 2, 7);
        std::vector<raw_t<S>> want(buffer.size());
        run(plain, st_plain, buffer, want, 0, 400);
        run(stage, st, buffer, buffer, 0, 400);
        EXPECT_EQ(buffer, want);
        // The generic tests: reset over any storage, the counts, the arrival numbers, any split into calls.
        const catenae::ramped_biquad<S, 2, 1, O>      one(cookbook<S>(biquad_response::peaking, 0.05, 2.0, 6.0), 48);
        const catenae::ramped_butterworth<S, 3, 8, O> eighth(butterworth_at<S, 8>(0.2), 480);
        EXPECT_TRUE(catenae_test::reset_ignores_storage(one));
        EXPECT_TRUE(catenae_test::counts_are_exact(one));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(one, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(one));
        EXPECT_TRUE(catenae_test::reset_ignores_storage(eighth));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(eighth));
    }

    // @relation(CAT-RAMPED-BIQUAD-001, CAT-RAMPED-BIQUAD-017, scope=function)
    TYPED_TEST(ramped_fixed, AtRestItIsBiquad) {
        at_rest_is_biquad<TypeParam, biquad_overflow::unchecked>();
        at_rest_is_biquad<TypeParam, biquad_overflow::saturates>();
    }

    /// A ramp from `first` to `second` over `length` frames, checked frame by frame against the
    /// integers above: the rows, the gain shift, every channel's output and the histories.
    template <typename S, biquad_overflow O, std::size_t K>
    void reached_in_integers(const catenae::biquad_design<S, K>& first, const catenae::biquad_design<S, K>& second,
                             std::uint32_t length, const char* what) {
        constexpr std::size_t ch     = 2;
        constexpr std::size_t before = 40;
        using stage_t                = catenae::ramped_biquad<S, ch, K, O>;
        stage_t                 stage(first, length);
        typename stage_t::state st{};
        catenae::stage_traits<stage_t>::reset(stage, st);
        const std::vector<raw_t<S>> in = half_noise<S>((before + length) * ch, 11);
        std::vector<raw_t<S>>       out(in.size());
        run(stage, st, in, out, 0, before);
        const int           ka     = first.gain_shift();
        const int           kb     = second.gain_shift();
        const int           m      = std::max(ka, kb);
        const rows_of<K>    start  = at_shift<K>(first.table(), m - ka);
        const rows_of<K>    target = at_shift<K>(second.table(), m - kb);
        joints_of<S, ch, K> z      = st.z;
        rescale<S, K, ch, O>(z, ka - m);
        stage.set_design(stage.design().with_filter(second));
        for (std::uint32_t k = 1; k <= length; ++k) {
            run(stage, st, in, out, before + k - 1, 1);
            if (k == length) {
                rescale<S, K, ch, O>(z, m - kb);
            }
            const rows_of<K> rows  = k < length ? ramp_rows<K>(start, target, length, k) : second.table();
            const int        shift = k < length ? m : kb;
            EXPECT_EQ(st.current, rows) << what << ", frame " << k;
            EXPECT_EQ(st.shift, shift) << what << ", frame " << k;
            EXPECT_EQ(st.remaining, length - k);
            for (std::size_t c = 0; c < ch; ++c) {
                const raw_t<S> want = cd::biquad_fixed_frame<raw_t<S>, K, O == biquad_overflow::saturates>(
                    rows, shift, z.data() + c * cd::k_fixed_joints<K>, in[(before + k - 1) * ch + c]);
                EXPECT_EQ(want, out[(before + k - 1) * ch + c]) << what << ", frame " << k << ", channel " << c;
            }
        }
        EXPECT_EQ(st.z, z) << what;
        EXPECT_EQ(st.current, second.table()) << what;
        EXPECT_EQ(st.shift, kb) << what;
    }

    template <typename S, biquad_overflow O>
    void reached_in_integers_all() {
        const auto low   = cookbook<S>(biquad_response::lowpass, 0.05, 0.7);
        const auto shelf = cookbook<S>(biquad_response::high_shelf, 0.01, 0.7071, 12.0);
        EXPECT_EQ(low.gain_shift(), 0);
        EXPECT_EQ(shelf.gain_shift(), 2);
        reached_in_integers<S, O>(butterworth_at<S, 4>(0.05), butterworth_at<S, 4>(0.2), 8, "order 4");
        reached_in_integers<S, O>(low, shelf, 9, "to a larger gain shift");
        reached_in_integers<S, O>(shelf, low, 9, "to a smaller gain shift");
        reached_in_integers<S, O>(low, shelf, 1, "one frame");
    }

    // Every frame of a ramp runs every channel through the rows the integers give, at the larger
    // gain shift, and its last frame through the new filter's own rows at its own.
    // @relation(CAT-RAMPED-BIQUAD-016, scope=function)
    TYPED_TEST(ramped_fixed, ANewFilterIsReachedInIntegers) {
        reached_in_integers_all<TypeParam, biquad_overflow::unchecked>();
        reached_in_integers_all<TypeParam, biquad_overflow::saturates>();
    }

    // A ramp of no frames is biquad's jump where the gain shift is kept, and otherwise the jump
    // with the last joint's history taken to the new shift.
    // @relation(CAT-RAMPED-BIQUAD-016, scope=function)
    TYPED_TEST(ramped_fixed, ARampOfNoFramesTakesTheLastJointToTheNewShift) {
        using format_t                        = TypeParam;
        constexpr std::size_t frames          = 300;
        const auto            low             = cookbook<format_t>(biquad_response::lowpass, 0.05, 0.7);
        const auto            high            = cookbook<format_t>(biquad_response::highpass, 0.2, 2.0);
        const auto            shelf           = cookbook<format_t>(biquad_response::high_shelf, 0.01, 0.7071, 12.0);
        using stage_t                         = catenae::ramped_biquad<format_t, 2>;
        using plain_t                         = catenae::biquad<format_t, 2>;
        const std::vector<raw_t<format_t>> in = half_noise<format_t>(2 * frames * 2, 9);
        // The same shift: biquad's set_design.
        {
            stage_t                 stage(low, 0);
            plain_t                 plain(low);
            typename stage_t::state st{};
            typename plain_t::state st_plain{};
            catenae::stage_traits<stage_t>::reset(stage, st);
            std::vector<raw_t<format_t>> out(in.size());
            std::vector<raw_t<format_t>> want(in.size());
            run(stage, st, in, out, 0, frames);
            run(plain, st_plain, in, want, 0, frames);
            stage.set_design(stage.design().with_filter(high));
            plain.set_design(high);
            run(stage, st, in, out, frames, frames);
            run(plain, st_plain, in, want, frames, frames);
            EXPECT_EQ(out, want);
            EXPECT_EQ(st.current, high.table());
        }
        // From a shift of 2 to 0: the last joint's history times 4, then biquad of the new filter.
        {
            stage_t                 stage(shelf, 0);
            typename stage_t::state st{};
            catenae::stage_traits<stage_t>::reset(stage, st);
            std::vector<raw_t<format_t>> out(in.size());
            std::vector<raw_t<format_t>> want(in.size());
            run(stage, st, in, out, 0, frames);
            joints_of<format_t, 2, 1> z = st.z;
            rescale<format_t, 1, 2, biquad_overflow::unchecked>(z, 2);
            const plain_t           plain(low);
            typename plain_t::state st_plain = histories<format_t, 2, 1, biquad_overflow::unchecked>(z);
            stage.set_design(stage.design().with_filter(low));
            run(stage, st, in, out, frames, frames);
            run(plain, st_plain, in, want, frames, frames);
            EXPECT_TRUE(std::equal(out.begin() + frames * 2, out.end(), want.begin() + frames * 2));
            EXPECT_EQ(st.shift, 0);
            EXPECT_EQ(st.z, st_plain.z);
        }
    }

    // A ramp that ends inside a call hands over to the buffer's kernel in the same call, and from the
    // frame after the ramp's last the stage is biquad of the new filter on the histories as they
    // stand, in place or apart.
    // @relation(CAT-RAMPED-BIQUAD-003, scope=function)
    TYPED_TEST(ramped_fixed, AfterTheRampItIsBiquadOfTheNewFilter) {
        using format_t                 = TypeParam;
        constexpr std::size_t   ch     = 2;
        constexpr std::uint32_t length = 37;
        constexpr std::size_t   after  = 400;
        const auto              first  = cookbook<format_t>(biquad_response::high_shelf, 0.03, 0.7071, 3.0);
        const auto              second = cookbook<format_t>(biquad_response::peaking, 0.11, 0.8, -6.0);
        EXPECT_EQ(first.gain_shift(), 1);
        EXPECT_EQ(second.gain_shift(), 0);
        using stage_t = catenae::ramped_biquad<format_t, ch>;
        using plain_t = catenae::biquad<format_t, ch>;
        stage_t                 stage(first, length);
        typename stage_t::state whole{};
        typename stage_t::state split{};
        typename stage_t::state in_place{};
        catenae::stage_traits<stage_t>::reset(stage, whole);
        catenae::stage_traits<stage_t>::reset(stage, split);
        catenae::stage_traits<stage_t>::reset(stage, in_place);
        stage.set_design(stage.design().with_filter(second));
        const std::vector<raw_t<format_t>> in = half_noise<format_t>((length + after) * ch, 13);
        std::vector<raw_t<format_t>>       out(in.size());
        std::vector<raw_t<format_t>>       want(in.size());
        std::vector<raw_t<format_t>>       same = in;
        run(stage, whole, in, out, 0, length + after);
        run(stage, in_place, same, same, 0, length + after);
        run(stage, split, in, want, 0, length);
        EXPECT_EQ(split.remaining, 0u);
        const plain_t           plain(second);
        typename plain_t::state st_plain = histories<format_t, ch, 1, biquad_overflow::unchecked>(split.z);
        run(plain, st_plain, in, want, length, after);
        EXPECT_EQ(out, want);
        EXPECT_EQ(same, want);
        EXPECT_EQ(whole.z, st_plain.z);
    }

    // @relation(CAT-RAMPED-BIQUAD-004, scope=function)
    TYPED_TEST(ramped_fixed, AnySplitIsTheSame) {
        using format_t                        = TypeParam;
        constexpr std::size_t   ch            = 3;
        constexpr std::uint32_t length        = 200;
        constexpr std::size_t   before        = 150;
        constexpr std::size_t   after         = 450;
        const auto              first         = butterworth_at<format_t, 8>(0.04);
        const auto              second        = butterworth_at<format_t, 8>(0.3);
        using stage_t                         = catenae::ramped_butterworth<format_t, ch, 8>;
        const std::vector<raw_t<format_t>> in = half_noise<format_t>((before + after) * ch, 17);
        const auto by = [&](std::uint32_t seed, std::size_t largest) -> std::vector<raw_t<format_t>> {
            stage_t                 stage(first, length);
            typename stage_t::state st{};
            catenae::stage_traits<stage_t>::reset(stage, st);
            std::vector<raw_t<format_t>> out(in.size());
            std::size_t                  at = 0;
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
        const std::vector<raw_t<format_t>> whole = by(1, before + after);
        for (std::uint32_t seed = 20; seed < 26; ++seed) {
            EXPECT_EQ(whole, by(seed, seed == 20 ? 1 : (seed - 19) * 23)) << seed;
        }
    }

    // Another filter set while a ramp runs starts from the rows reached, at the shift they are at;
    // the same filter set again changes nothing.
    // @relation(CAT-RAMPED-BIQUAD-005, CAT-RAMPED-BIQUAD-016, scope=function)
    TYPED_TEST(ramped_fixed, AFilterSetWhileARampRunsStartsFromWhereTheRowsAre) {
        using format_t                 = TypeParam;
        constexpr std::uint32_t length = 16;
        const auto              first  = cookbook<format_t>(biquad_response::lowpass, 0.02, 0.7);
        const auto              second = cookbook<format_t>(biquad_response::high_shelf, 0.01, 0.7071, 12.0);
        const auto              third  = cookbook<format_t>(biquad_response::high_shelf, 0.03, 0.7071, 3.0);
        using stage_t                  = catenae::ramped_biquad<format_t, 1>;
        stage_t                 stage(first, length);
        typename stage_t::state st{};
        catenae::stage_traits<stage_t>::reset(stage, st);
        const std::vector<raw_t<format_t>> in = half_noise<format_t>(64, 19);
        std::vector<raw_t<format_t>>       out(in.size());
        stage.set_design(stage.design().with_filter(second));
        run(stage, st, in, out, 0, 5);
        const rows_of<1> reached = st.current; // five frames into the first ramp, at a shift of 2
        EXPECT_EQ(reached, ramp_rows<1>(at_shift<1>(first.table(), 2), second.table(), length, 5));
        EXPECT_EQ(st.shift, 2);
        const auto steps = st.step;
        stage.set_design(stage.design().with_filter(second)); // the same filter: nothing changes
        run(stage, st, in, out, 5, 1);
        EXPECT_EQ(st.step, steps);
        EXPECT_EQ(st.remaining, length - 6);
        const rows_of<1> again = st.current;
        stage.set_design(stage.design().with_filter(third)); // a shift of 1: the ramp stays at 2
        const rows_of<1> target = at_shift<1>(third.table(), 1);
        for (std::uint32_t k = 1; k < length; ++k) {
            run(stage, st, in, out, 6 + k - 1, 1);
            EXPECT_EQ(st.current, ramp_rows<1>(again, target, length, k)) << k;
            EXPECT_EQ(st.shift, 2);
        }
        run(stage, st, in, out, 6 + length - 1, 1);
        EXPECT_EQ(st.current, third.table());
        EXPECT_EQ(st.shift, 1);
    }

    // A shorter length runs the rest from the rows reached; a length of 0 jumps to the filter,
    // the last joint's history taken to its shift.
    // @relation(CAT-RAMPED-BIQUAD-006, scope=function)
    TYPED_TEST(ramped_fixed, ALengthShorterThanWhatIsLeftShortensARunningRamp) {
        using format_t                        = TypeParam;
        constexpr std::size_t   ch            = 2;
        constexpr std::uint32_t length        = 200;
        constexpr std::uint32_t shorter       = 20;
        const auto              shelf         = cookbook<format_t>(biquad_response::high_shelf, 0.01, 0.7071, 12.0);
        const auto              low           = cookbook<format_t>(biquad_response::lowpass, 0.1, 0.7);
        using stage_t                         = catenae::ramped_biquad<format_t, ch>;
        using plain_t                         = catenae::biquad<format_t, ch>;
        const std::vector<raw_t<format_t>> in = half_noise<format_t>(400 * ch, 31);
        std::vector<raw_t<format_t>>       out(in.size());
        std::vector<raw_t<format_t>>       want(in.size());
        // Shortened: from the rows reached, at the ramp's shift, to the goal there.
        {
            stage_t                 stage(shelf, length);
            typename stage_t::state st{};
            catenae::stage_traits<stage_t>::reset(stage, st);
            run(stage, st, in, out, 0, 10);
            stage.set_design(stage.design().with_filter(low));
            run(stage, st, in, out, 10, 50);
            EXPECT_EQ(st.remaining, 150u);
            const rows_of<1> reached = st.current;
            stage.set_design(stage.design().with_ramp_frames(shorter));
            for (std::uint32_t k = 1; k < shorter; ++k) {
                run(stage, st, in, out, 60 + k - 1, 1);
                EXPECT_EQ(st.current, ramp_rows<1>(reached, at_shift<1>(low.table(), 2), shorter, k)) << k;
                EXPECT_EQ(st.remaining, shorter - k);
            }
            run(stage, st, in, out, 60 + shorter - 1, 1);
            EXPECT_EQ(st.current, low.table());
            EXPECT_EQ(st.shift, 0);
        }
        // Ended: biquad of the filter from the next frame, the last joint's history times 4.
        {
            stage_t                 stage(shelf, length);
            typename stage_t::state st{};
            catenae::stage_traits<stage_t>::reset(stage, st);
            stage.set_design(stage.design().with_filter(low));
            run(stage, st, in, out, 0, 100);
            EXPECT_EQ(st.remaining, 100u);
            joints_of<format_t, ch, 1> z = st.z;
            rescale<format_t, 1, ch, biquad_overflow::unchecked>(z, 2);
            const plain_t           plain(low);
            typename plain_t::state st_plain = histories<format_t, ch, 1, biquad_overflow::unchecked>(z);
            stage.set_design(stage.design().with_ramp_frames(0));
            run(stage, st, in, out, 100, 300);
            run(plain, st_plain, in, want, 100, 300);
            EXPECT_EQ(st.remaining, 0u);
            EXPECT_TRUE(std::equal(out.begin() + 100 * ch, out.end(), want.begin() + 100 * ch));
        }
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
        catenae::no_workspace   ws{};
        std::array<raw_t<S>, 1> frame{};
        for (std::uint32_t k = 1; k <= length; ++k) {
            static_cast<void>(stage.run(st, ws, catenae::span<const raw_t<S>>(frame), catenae::span<raw_t<S>>(frame)));
            ASSERT_TRUE(cd::stable_table(st.current)) << what << ", frame " << k << " of " << length;
        }
        ASSERT_EQ(st.current, to.table()) << what;
    }

    // Each pair both ways, at ramps short and long: every frame's rows pass the check a table does.
    // @relation(CAT-RAMPED-BIQUAD-007, scope=function)
    TYPED_TEST(ramped_fixed, EveryFramesRowsAreAStableFilters) {
        using format_t   = TypeParam;
        const double low = catenae::min_frequency<format_t>;
#if defined(CATENAE_TEST_EMULATED)
        const std::array<std::uint32_t, 2> lengths = {1, 7};
#else
        const std::array<std::uint32_t, 4> lengths = {1, 7, 480, 4800};
#endif
        const std::array<catenae::biquad_design<format_t>, 10> sections = {
            cookbook<format_t>(biquad_response::lowpass, low, 0.7),
            cookbook<format_t>(biquad_response::highpass, low, 0.5),
            cookbook<format_t>(biquad_response::lowpass, 0.45, 0.7),
            cookbook<format_t>(biquad_response::highpass, 0.45, 2.0),
            cookbook<format_t>(biquad_response::peaking, 0.001, 8.0, 11.0),
            cookbook<format_t>(biquad_response::notch, 0.25, 40.0),
            cookbook<format_t>(biquad_response::allpass, 0.01, 0.3),
            cookbook<format_t>(biquad_response::low_shelf, 0.002, 0.7, -12.0),
            cookbook<format_t>(biquad_response::bandpass_peak, 0.3, 5.0),
            cookbook<format_t>(biquad_response::high_shelf, 0.4, 0.7, 11.0)};
        for (const std::uint32_t length : lengths) {
            for (std::size_t a = 0; a < sections.size(); ++a) {
                for (std::size_t b = 0; b < sections.size(); ++b) {
                    if (a != b) {
                        rows_stay_stable(sections[a], sections[b], length, "a section");
                    }
                }
            }
            rows_stay_stable(butterworth_at<format_t, 16>(low), butterworth_at<format_t, 16>(0.45), length,
                             "order 16 up");
            rows_stay_stable(butterworth_at<format_t, 16>(0.45), butterworth_at<format_t, 16>(low), length,
                             "order 16 down");
        }
    }

    // @relation(CAT-RAMPED-BIQUAD-009, scope=function)
    TYPED_TEST(ramped_fixed, ItReportsItsFiltersNumbersAndTheRamp) {
        using format_t = TypeParam;
        const auto d   = butterworth_at<format_t, 4>(0.1);
        using stage_t  = catenae::ramped_butterworth<format_t, 2, 4>;
        stage_t stage(d, 480);
        EXPECT_EQ(stage.latency().nominal, d.latency().nominal);
        EXPECT_EQ(stage.tail_frames(), d.tail_frames() + 480);
        EXPECT_EQ(stage.practical_tail_frames(), d.practical_tail_frames() + 480);
        EXPECT_EQ(stage.flush_residue(), 0.0f);
        const auto next = butterworth_at<format_t, 4>(0.02);
        stage.set_design(stage.design().with_filter(next).with_ramp_frames(48));
        EXPECT_EQ(stage.latency().nominal, next.latency().nominal);
        EXPECT_EQ(stage.tail_frames(), next.tail_frames() + 48);
    }

    /// A full-scale square wave, a redesign, and the input ending `into` frames into the ramp,
    /// where the length is set to `then`: after the tail the stage reports, of zeros, its output
    /// is zero.
    template <typename S, std::size_t K>
    void flush_is_covered(const catenae::biquad_design<S, K>& from, const catenae::biquad_design<S, K>& to,
                          std::uint32_t length, std::size_t into, std::uint32_t then, const char* what) {
        using stage_t = catenae::ramped_biquad<S, 1, K>;
        stage_t                 stage(from, length);
        typename stage_t::state st{};
        catenae::stage_traits<stage_t>::reset(stage, st);
        const raw_t<S>        top = std::numeric_limits<raw_t<S>>::max();
        std::vector<raw_t<S>> in(4096 + into);
        for (std::size_t n = 0; n < in.size(); ++n) {
            in[n] = (n / 32) % 2 == 0 ? top : static_cast<raw_t<S>>(-top);
        }
        std::vector<raw_t<S>> out(in.size());
        run(stage, st, in, out, 0, 4096);
        stage.set_design(stage.design().with_filter(to));
        run(stage, st, in, out, 4096, into);
        stage.set_design(stage.design().with_ramp_frames(then));
        const std::vector<raw_t<S>> zeros(stage.tail_frames(), raw_t<S>{0});
        std::vector<raw_t<S>>       tail(zeros.size());
        run(stage, st, zeros, tail, 0, zeros.size());
        EXPECT_EQ(st.remaining, 0u) << what << ", " << into << " frames in, then " << then;
        const std::vector<raw_t<S>> silent(256, raw_t<S>{0});
        std::vector<raw_t<S>>       after(256, raw_t<S>{1});
        run(stage, st, silent, after, 0, 256);
        EXPECT_EQ(after, silent) << what << ", " << into << " frames in, then " << then;
    }

    template <typename S, std::size_t K>
    void flush_is_covered(const catenae::biquad_design<S, K>& from, const catenae::biquad_design<S, K>& to,
                          std::uint32_t length, std::size_t into, const char* what) {
        flush_is_covered(from, to, length, into, length, what);
    }

    // The tail covers a ramp that has just begun: full-scale squares, zeros from inside the ramp,
    // and the output after the tail is the residue's, zero.
    // @relation(CAT-RAMPED-BIQUAD-009, scope=function)
    TYPED_TEST(ramped_fixed, AFlushThatBeginsInsideARampIsCovered) {
        using format_t                           = TypeParam;
        const std::array<double, 3>      cutoffs = {0.05, 0.25, 0.45};
        const std::array<std::size_t, 6> into    = {0, 1, 100, 240, 479, 480};
        std::size_t                      next    = 0;
        for (const double from : cutoffs) {
            for (const double to : cutoffs) {
                flush_is_covered(butterworth_at<format_t, 4>(from), butterworth_at<format_t, 4>(to), 480,
                                 into[next++ % into.size()], "order 4");
                flush_is_covered(butterworth_at<format_t, 8>(from), butterworth_at<format_t, 8>(to), 480,
                                 into[next++ % into.size()], "order 8");
            }
        }
        for (const std::size_t at : {std::size_t{1}, std::size_t{2400}, std::size_t{4799}}) {
            flush_is_covered(cookbook<format_t>(biquad_response::peaking, 0.05, 3.0, 9.0),
                             cookbook<format_t>(biquad_response::notch, 0.15, 8.0), 4800, at, "peaking to notch");
        }
    }

    // The tail covers a ramp whose length is set again while it runs: shorter than what is left,
    // which gives its rest that length, or longer, which leaves it as it is.
    // @relation(CAT-RAMPED-BIQUAD-006, CAT-RAMPED-BIQUAD-009, scope=function)
    TYPED_TEST(ramped_fixed, AFlushAfterTheLengthIsChangedInsideARampIsCovered) {
        using format_t = TypeParam;
        for (const std::uint32_t then : {0u, 1u, 16u, 4700u, 4800u, 48000u}) {
            flush_is_covered(butterworth_at<format_t, 4>(0.05), butterworth_at<format_t, 4>(0.25), 4800, 100, then,
                             "order 4 up");
            flush_is_covered(butterworth_at<format_t, 8>(0.45), butterworth_at<format_t, 8>(0.05), 4800, 100, then,
                             "order 8 down");
            flush_is_covered(cookbook<format_t>(biquad_response::peaking, 0.05, 3.0, 9.0),
                             cookbook<format_t>(biquad_response::notch, 0.15, 8.0), 4800, 2400, then,
                             "peaking to notch");
        }
    }

    // ---- The limits ----

    /// A constant of half scale settled in a low-pass at `a` and ramped to one at `b` over
    /// `length` frames at frame 10,000: the most the output leaves it by in the 10,000 frames
    /// after, in LSB.
    template <typename S>
    long constant_left_by(double a, double b, std::uint32_t length) {
        const auto                      from = cookbook<S>(biquad_response::lowpass, a, 0.7071);
        const auto                      to   = cookbook<S>(biquad_response::lowpass, b, 0.7071);
        catenae::ramped_biquad<S, 1>    stage(from, length);
        typename decltype(stage)::state st{};
        catenae::stage_traits<catenae::ramped_biquad<S, 1>>::reset(stage, st);
        const std::vector<raw_t<S>> in(20000, static_cast<raw_t<S>>(std::numeric_limits<raw_t<S>>::max() / 2));
        std::vector<raw_t<S>>       out(in.size());
        run(stage, st, in, out, 0, 10000);
        stage.set_design(stage.design().with_filter(to));
        run(stage, st, in, out, 10000, 10000);
        long most = 0;
        for (std::size_t i = 9000; i < out.size(); ++i) {
            most = std::max(most, std::labs(static_cast<long>(out[i]) - static_cast<long>(in[0])));
        }
        return most;
    }

    // Direct form I's histories are the signal's own past, and every row of a ramp between two
    // low-passes of unity gain at DC has nearly that gain: a constant is all but left alone, where
    // the floating stage, transposed, swells.
    // @relation(CAT-RAMPED-BIQUAD-018, scope=function)
    TEST(ramped_biquad_fixed, AConstantIsAllButLeftAlone) {
        std::array<long, 8> q15{};
        std::array<long, 8> q31{};
        std::size_t         i = 0;
        for (const std::uint32_t length : {0u, 48u, 480u, 4800u}) {
            q15[i]     = constant_left_by<catenae::q15>(0.01, 0.1, length);
            q31[i]     = constant_left_by<catenae::q31>(0.01, 0.1, length);
            q15[i + 1] = constant_left_by<catenae::q15>(0.1, 0.01, length);
            q31[i + 1] = constant_left_by<catenae::q31>(0.1, 0.01, length);
            i += 2;
        }
        std::printf("[ measured ] a half-scale constant through a low-pass at 0.01 that becomes one at 0.1 and back, "
                    "LSB from it: q15 %ld %ld, %ld %ld, %ld %ld, %ld %ld; q31 %ld %ld, %ld %ld, %ld %ld, %ld %ld at "
                    "ramps of 0, 48, 480 and 4,800 frames\n",
                    q15[0], q15[1], q15[2], q15[3], q15[4], q15[5], q15[6], q15[7], q31[0], q31[1], q31[2], q31[3],
                    q31[4], q31[5], q31[6], q31[7]);
        long most = 0;
        for (std::size_t k = 0; k < 8; ++k) {
            EXPECT_EQ(q15[k], 0) << k;
            most = std::max(most, q31[k]);
        }
        EXPECT_EQ(q31[0], 0);
        EXPECT_EQ(q31[1], 0);
        // The requirement's figure: at most 102 LSB in q31, through the ramp of 4,800 frames.
        EXPECT_EQ(most, 102);
        EXPECT_EQ(q31[6], 102);
    }

    /// Whether a ramp from `a` to `b` leaves every joint in its word under `in`: the unchecked and
    /// the saturating stage give the same bits (CAT-BIQUAD-018); and the largest joint, in full
    /// scales of the format.
    template <typename S, std::size_t K>
    bool stays_inside(const catenae::biquad_design<S, K>& a, const catenae::biquad_design<S, K>& b,
                      std::uint32_t length, const std::vector<raw_t<S>>& in, double& largest) {
        using wraps_t                 = catenae::ramped_biquad<S, 1, K, biquad_overflow::unchecked>;
        using clamp_t                 = catenae::ramped_biquad<S, 1, K, biquad_overflow::saturates>;
        const double            scale = std::ldexp(1.0, cd::iir_ladder<raw_t<S>>::k_joint_frac_bits);
        wraps_t                 wraps(a, length);
        clamp_t                 clamps(a, length);
        typename wraps_t::state sw{};
        typename clamp_t::state sc{};
        catenae::stage_traits<wraps_t>::reset(wraps, sw);
        catenae::stage_traits<clamp_t>::reset(clamps, sc);
        catenae::no_workspace ws{};
        bool                  same = true;
        for (std::size_t i = 0; i < in.size(); ++i) {
            if (i == 2000) {
                wraps.set_design(wraps.design().with_filter(b));
                clamps.set_design(clamps.design().with_filter(b));
            }
            raw_t<S> yw = 0;
            raw_t<S> yc = 0;
            static_cast<void>(
                wraps.run(sw, ws, catenae::span<const raw_t<S>>(&in[i], 1), catenae::span<raw_t<S>>(&yw, 1)));
            static_cast<void>(
                clamps.run(sc, ws, catenae::span<const raw_t<S>>(&in[i], 1), catenae::span<raw_t<S>>(&yc, 1)));
            same = same && yw == yc;
            for (std::size_t j = 0; j <= K; ++j) {
                largest = std::max(largest, std::fabs(static_cast<double>(sw.z[j])) / scale);
            }
        }
        return same && sw.z == sc.z;
    }

    template <typename S>
    std::pair<std::size_t, double> adjustments() {
        std::vector<std::vector<raw_t<S>>> ins;
        catenae_test::signal               noise(3);
        std::vector<raw_t<S>>              full(8000);
        for (raw_t<S>& x : full) {
            x = noise.next<raw_t<S>>();
        }
        ins.push_back(full);
        ins.push_back(sine<S>(8000, 0.02));
        double      largest = 0.0;
        std::size_t left    = 0;
#if defined(CATENAE_TEST_EMULATED)
        const std::array<std::uint32_t, 1> lengths = {480};
#else
        const std::array<std::uint32_t, 2> lengths = {48, 4800};
#endif
        const auto each = [&](const auto& a, const auto& b) {
            for (const std::uint32_t length : lengths) {
                for (const auto& in : ins) {
                    left += stays_inside(a, b, length, in, largest) ? 0u : 1u;
                }
            }
        };
        for (const double f : {0.005, 0.1}) {
            for (const double q : {0.7, 8.0}) {
                for (const double g : {-12.0, -6.0, 0.0, 6.0, 10.0}) {
                    each(cookbook<S>(biquad_response::peaking, f, q, g),
                         cookbook<S>(biquad_response::peaking, f, q, g + 1.0));
                }
            }
            for (const double g : {-12.0, 0.0, 8.0}) {
                each(cookbook<S>(biquad_response::low_shelf, f, 0.7, g),
                     cookbook<S>(biquad_response::low_shelf, f, 0.7, g + 1.0));
                each(cookbook<S>(biquad_response::high_shelf, f, 0.7, g),
                     cookbook<S>(biquad_response::high_shelf, f, 0.7, g + 1.0));
            }
        }
        for (const double f : {0.003, 0.05}) {
            for (const double ratio : {1.0595, 2.0}) {
                each(cookbook<S>(biquad_response::lowpass, f, 2.0),
                     cookbook<S>(biquad_response::lowpass, f * ratio, 2.0));
                each(cookbook<S>(biquad_response::highpass, f, 0.7071),
                     cookbook<S>(biquad_response::highpass, f * ratio, 0.7071));
                each(butterworth_at<S, 8>(f), butterworth_at<S, 8>(f * ratio));
                each(butterworth_at<S, 8>(f * ratio), butterworth_at<S, 8>(f));
            }
        }
        return {left, largest};
    }

    // For a change a listener would call an adjustment, +1 dB on a peak or a shelf or a cutoff
    // moved by a semitone or an octave, the rows on the way ask the joints for no more than the
    // filters do: under full-scale noise and a full-scale sine no joint leaves its word.
    // @relation(CAT-RAMPED-BIQUAD-019, scope=function)
    TEST(ramped_biquad_fixed, AnAdjustmentKeepsEveryJointInItsWord) {
        const auto q15 = adjustments<catenae::q15>();
        const auto q31 = adjustments<catenae::q31>();
        std::printf("[ measured ] adjustments: %zu ramps leave a joint's word in q15, %zu in q31; the largest joint "
                    "%.3f and %.3f full scales\n",
                    q15.first, q31.first, q15.second, q31.second);
        EXPECT_EQ(q15.first, 0u);
        EXPECT_EQ(q31.first, 0u);
        EXPECT_LT(q15.second, 3.6);
        EXPECT_LT(q31.second, 3.6);
#if !defined(CATENAE_TEST_EMULATED)
        // The requirement's figures, to their hundredth, at the hosted lengths of 48 and 4,800 frames
        // (an emulated leg runs 480 alone): the largest joint 3.14 full scales in q15 and 2.94 in q31.
        EXPECT_NEAR(q15.second, 3.14, 0.005);
        EXPECT_NEAR(q31.second, 2.94, 0.005);
#endif
    }

    /// A ramp from `a` to `b` over 480 frames at frame 4,000 of a full-scale sine at `f`: the
    /// largest |output - b's stage alone| over the last 2,000 of 24,000 frames, in full scales.
    template <typename S, biquad_overflow O, std::size_t K>
    double away_after_a_ramp(const catenae::biquad_design<S, K>& a, const catenae::biquad_design<S, K>& b, double f) {
        using stage_t                  = catenae::ramped_biquad<S, 1, K, O>;
        const std::vector<raw_t<S>> in = sine<S>(24000, f);
        std::vector<raw_t<S>>       out(in.size());
        std::vector<raw_t<S>>       alone(in.size());
        stage_t                     stage(a, 480);
        const stage_t               only(b, 480);
        typename stage_t::state     st{};
        typename stage_t::state     st_only{};
        catenae::stage_traits<stage_t>::reset(stage, st);
        catenae::stage_traits<stage_t>::reset(only, st_only);
        run(stage, st, in, out, 0, 4000);
        stage.set_design(stage.design().with_filter(b));
        run(stage, st, in, out, 4000, 20000);
        run(only, st_only, in, alone, 0, 24000);
        double away = 0.0;
        for (std::size_t i = 22000; i < in.size(); ++i) {
            away = std::max(away,
                            std::fabs(static_cast<double>(out[i]) - static_cast<double>(alone[i])) / full_scale<S>());
        }
        return away;
    }

    template <typename S>
    std::array<double, 4> unlike() {
        constexpr auto unchecked = biquad_overflow::unchecked;
        constexpr auto saturates = biquad_overflow::saturates;
        const auto     high      = butterworth_at<S, 8>(0.4);
        const auto     low       = butterworth_at<S, 8>(0.01);
        const auto     band      = cookbook<S>(biquad_response::bandpass_peak, 0.45, 20.0);
        const auto     peak      = cookbook<S>(biquad_response::peaking, 0.01, 4.0, 11.0);
        return {away_after_a_ramp<S, unchecked>(high, low, 0.07), away_after_a_ramp<S, saturates>(high, low, 0.07),
                away_after_a_ramp<S, unchecked>(band, peak, 0.1), away_after_a_ramp<S, saturates>(band, peak, 0.1)};
    }

    // Between unlike filters the rows on the way can ask a joint for more than its word, and the
    // section then holds a state of its own, wrapped or clamped, until it is reset.
    // @relation(CAT-RAMPED-BIQUAD-020, scope=function)
    TEST(ramped_biquad_fixed, BetweenUnlikeFiltersAJointCanLeaveItsWordAndStayWrong) {
        const auto q15 = unlike<catenae::q15>();
        const auto q31 = unlike<catenae::q31>();
        std::printf("[ measured ] full scales from the new filter 18,000 frames after a ramp of 480: a Butterworth of "
                    "order 8 from 0.4 to 0.01 under a sine at 0.07, q15 %.3f unchecked and %.3f saturating, q31 %.3f "
                    "and %.3f; a band-pass of Q 20 at 0.45 to a +11 dB peak at 0.01 under a sine at 0.1, q15 %.3f "
                    "and %.3f, q31 %.3f and %.3f\n",
                    q15[0], q15[1], q31[0], q31[1], q15[2], q15[3], q31[2], q31[3]);
        // The requirement's figures: the Butterworth's a full scale away unchecked, and the
        // band-pass's 1.96 full scales, to its hundredth, in both formats and both arithmetics.
        EXPECT_GT(q15[0], 0.9);
        EXPECT_LT(q15[0], 1.5);
        EXPECT_GT(q31[0], 0.9);
        EXPECT_LT(q31[0], 1.5);
        EXPECT_LT(q15[1], 1e-3);
        EXPECT_LT(q31[1], 1e-6);
        for (const double away : {q15[2], q15[3], q31[2], q31[3]}) {
            EXPECT_NEAR(away, 1.96, 0.005);
        }
    }

} // namespace
