/// @file test_filter_bank_ramp.cpp
/// @brief The filter bank's moving form against its static one: at rest, each frame of a ramp as a
/// static bank of that frame's words, where a ramp starts and what it starts from, a jump, a state
/// that is not finite, a word a long ramp rounds under its lower end, a table written again, and
/// any split (include/catenae/filter_bank.h).
//
// Copyright 2026 Timothy Place
//
// The oracle is the static form: while a bank ramps, each of its frames is one frame of a static bank
// whose words are that frame's, worked here from the header's words, both outputs and both memories
// compared bit for bit.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "filter_bank_support.h"

namespace {

    using filter_bank_support::band_section;
    using filter_bank_support::bits_of;
    using filter_bank_support::count;
    using filter_bank_support::differing;
    using filter_bank_support::filter_bank_numbers;
    using filter_bank_support::filter_of;
    using filter_bank_support::noise_of;
    using filter_bank_support::place;
    using filter_bank_support::rig;
    using filter_bank_support::rows_of;
    using filter_bank_support::shape;
    using filter_bank_support::sized;
    using filter_bank_support::spec_at;

    /// Whether the two forms' memories hold the same bits, 0 for the same.
    template <typename A, typename B>
    std::size_t other_memory(const A& a, const B& b) {
        static_assert(sizeof(a.st.ic) == sizeof(b.st.ic), "one memory in both forms");
        return std::memcmp(&a.st.ic, &b.st.ic, sizeof(a.st.ic)) != 0 ? std::size_t{1} : std::size_t{0};
    }

    /// Both forms of one shape side by side over one noise, and how far they have differed.
    template <typename Shape>
    class oracle {
      public:
        using sample = typename Shape::sample;
        using filter = typename Shape::filter;
        using rows   = typename Shape::rows;

        /// Both at `first`, the moving one's length `ramp_frames`.
        oracle(const filter& first, std::uint32_t ramp_frames, std::uint32_t seed)
        : mine(first, ramp_frames)
        , fixed(first)
        , m_in(noise_of<sample>(k_frames * Shape::ch, seed)) {}

        /// `frames` frames in one call on both.
        void together(std::size_t frames) {
            std::vector<sample> a(frames * Shape::wide + 1);
            std::vector<sample> b(frames * Shape::wide + 1);
            mine.run(next(frames), frames, a.data());
            fixed.run(m_in.data() + (m_at - frames) * Shape::ch, frames, b.data());
            wrong += differing(a, b) + other_memory(mine, fixed);
        }

        /// The frames of `words`, a call each: the static one is given each frame's words as a design.
        template <typename Words>
        void frame_by_frame(const Words& words, std::uint32_t first, std::uint32_t last) {
            std::vector<sample> a(Shape::wide);
            std::vector<sample> b(Shape::wide);
            for (std::uint32_t i = first; i < last; ++i) {
                m_words = words.at(i); // the static one may view these, and runs them after this returns
                fixed.set(filter::from_table(m_words, filter_bank_numbers{}));
                mine.run(next(1), 1, a.data());
                fixed.run(m_in.data() + (m_at - 1) * Shape::ch, 1, b.data());
                wrong += differing(a, b) + other_memory(mine, fixed);
            }
        }

        rig<typename Shape::ramps> mine;      ///< the moving form
        rig<typename Shape::steps> fixed;     ///< its oracle
        std::size_t                wrong = 0; ///< values and memories that differed

      private:
        static constexpr std::size_t k_frames = 2400;

        const sample* next(std::size_t frames) {
            EXPECT_LE(m_at + frames, k_frames);
            m_at += frames;
            return m_in.data() + (m_at - frames) * Shape::ch;
        }

        std::vector<sample> m_in;
        std::size_t         m_at = 0;
        rows                m_words{};
    };

    /// The words of a ramp from `from` to `to` over `length` frames, written again from the header's words:
    /// frame i, counted from 0, is the goal less the step times the frames then left, `g` and `k` not under
    /// the lower of their ends.
    template <typename Shape>
    struct ramp {
        using sample = typename Shape::sample;

        typename Shape::rows from;
        typename Shape::rows goal;
        std::uint32_t        length;

        static sample word(sample now, sample to, std::uint32_t frames, std::uint32_t left, bool is_floored) {
            const sample step = (to - now) / static_cast<sample>(frames);
            const sample got  = to - step * static_cast<sample>(left);
            return is_floored && got < std::min(now, to) ? std::min(now, to) : got;
        }

        typename Shape::rows at(std::uint32_t i) const {
            const std::uint32_t left = length - 1 - i;
            if (left == 0) {
                return goal;
            }
            typename Shape::rows out{};
            for (std::size_t s = 0; s < Shape::count; ++s) {
                const sample g  = word(from[s].g, goal[s].g, length, left, true);
                const sample k  = word(from[s].k, goal[s].k, length, left, true);
                const sample a1 = sample(1) / (sample(1) + g * (g + k));
                out[s]          = {g, k, word(from[s].m1, goal[s].m1, length, left, false), a1, g * a1};
            }
            return out;
        }
    };

    template <typename Shape>
    class filter_bank_ramps : public ::testing::Test {
      protected:
        using filter = typename Shape::filter;

        /// The design at a place, its words in the fixture's storage at `Slot`.
        template <std::size_t Slot>
        filter at(place where) {
            return filter_of<typename Shape::sample, Shape::bands, Shape::sections>(
                spec_at<typename Shape::sample, Shape::bands>(where), m_rows[Slot]);
        }

      private:
        std::array<typename Shape::rows, 3> m_rows{};
    };
#if defined(CATENAE_TEST_EMULATED)
    using shapes = ::testing::Types<shape<float, 2, 10, 1>, shape<double, 1, 3, 2>, shape<float, 1, 31, 3>>;
#else
    using shapes = ::testing::Types<shape<float, 1, 1, 1>, shape<double, 1, 1, 1>, shape<float, 2, 10, 1>,
                                    shape<double, 2, 10, 1>, shape<float, 1, 10, 3>, shape<double, 1, 10, 3>,
                                    shape<float, 2, 24, 1>, shape<double, 1, 24, 2>, shape<float, 1, 31, 3>,
                                    shape<double, 1, 31, 3>, shape<float, 2, 31, 2>, shape<float, 1, 2, 4>>;
#endif
    TYPED_TEST_SUITE(filter_bank_ramps, shapes, );


    // --- At rest ---------------------------------------------------------------------------------

    // And a new length alone, at rest, is no new design.
    //
    // @relation(CAT-FILTER-BANK-009, CAT-FILTER-BANK-014, scope=function)
    TYPED_TEST(filter_bank_ramps, AtRestItIsTheStaticForm) {
        const auto        first = this->template at<0>(place::list);
        oracle<TypeParam> both(first, 480, 5);
        for (const std::size_t n : {1U, 63U, 64U, 0U, 172U, 400U}) {
            both.together(n);
            EXPECT_EQ(both.mine.st.remaining, 0U);
        }
        both.mine.set(first, 7);
        both.together(300);
        EXPECT_EQ(both.mine.st.remaining, 0U);
        EXPECT_EQ(both.wrong, 0U);
    }

    // A reset is at the design held then with no ramp running, mid-ramp too.
    //
    // @relation(CAT-FILTER-BANK-010, scope=function)
    TYPED_TEST(filter_bank_ramps, AResetIsAtItsDesignWithNoRampRunning) {
        using sample            = typename TypeParam::sample;
        const auto        first = this->template at<0>(place::list);
        const auto        next  = this->template at<1>(place::up);
        oracle<TypeParam> both(first, 480, 6);
        both.together(50);
        both.mine.set(next, 480);
        const std::vector<sample> in = noise_of<sample>(100 * TypeParam::ch, 19);
        static_cast<void>(both.mine.run(in));
        EXPECT_EQ(both.mine.st.remaining, 380U);
        both.mine.reset();
        rig<typename TypeParam::steps> fresh(next);
        EXPECT_EQ(both.mine.st.remaining, 0U);
        EXPECT_EQ(differing(both.mine.run(in), fresh.run(in)), 0U);
        EXPECT_EQ(both.mine.st.remaining, 0U);
        EXPECT_EQ(both.wrong, 0U);
    }


    // --- While it moves --------------------------------------------------------------------------

    // To each of three designs and back, at four lengths, and 100 frames at rest after each: landed, it is
    // the static form of the new design, memory and all.
    //
    // @relation(CAT-FILTER-BANK-011, scope=function)
    TYPED_TEST(filter_bank_ramps, EveryFrameOfARampIsAStaticBankOfItsWords) {
        const auto first = this->template at<0>(place::list);
        for (const place where : {place::up, place::down, place::sharp}) {
            const auto next = this->template at<1>(where);
            for (const std::uint32_t length :
                 {std::uint32_t{2}, std::uint32_t{3}, std::uint32_t{64}, sized<std::uint32_t>(480, 97)}) {
                oracle<TypeParam> both(first, length, 7 + length);
                both.together(50);
                both.mine.set(next, length);
                both.frame_by_frame(ramp<TypeParam>{rows_of(first), rows_of(next), length}, 0, length);
                EXPECT_EQ(both.mine.st.remaining, 0U);
                both.together(100);
                both.mine.set(first, length);
                both.frame_by_frame(ramp<TypeParam>{rows_of(next), rows_of(first), length}, 0, length);
                both.together(100);
                EXPECT_EQ(both.wrong, 0U) << "length " << length;
            }
        }
    }

    // The design's own words, its `a1` and `a2` as its table holds them and not as they are derived: with an
    // `a2` three last bits over its row's, as another compiler's table may be, the ramp's last frame is the
    // static form's of that table, where the static form of the derived words is another.
    //
    // @relation(CAT-FILTER-BANK-011, scope=function)
    TYPED_TEST(filter_bank_ramps, TheLastFrameRunsTheDesignsOwnWords) {
        using sample                     = typename TypeParam::sample;
        const std::uint32_t      length  = 8;
        const auto               first   = this->template at<0>(place::list);
        const auto               derived = this->template at<1>(place::up);
        typename TypeParam::rows held    = rows_of(derived);
        for (band_section<sample>& row : held) {
            row.a2 += row.a2 * sample(3) * std::numeric_limits<sample>::epsilon() / sample(2);
        }
        const auto goal = TypeParam::filter::from_table(held, derived.numbers());

        // Two filters this close may round a frame alike, so thirty-two frames are tried.
        const auto  in    = noise_of<sample>(200 * TypeParam::ch, 41);
        std::size_t heard = 0;
        for (std::size_t from = 0; from < 32; ++from) {
            const sample*             at = in.data() + from * TypeParam::ch;
            const std::vector<sample> ramped(at, at + 7 * TypeParam::ch);
            const std::vector<sample> last(at + 7 * TypeParam::ch, at + 8 * TypeParam::ch);
            const std::vector<sample> all(at, at + 8 * TypeParam::ch);

            // One bank runs the ramp in one call, and one in two, the last frame alone in the second.
            rig<typename TypeParam::ramps> whole(first, length);
            rig<typename TypeParam::ramps> split(first, length);
            for (rig<typename TypeParam::ramps>* one : {&whole, &split}) {
                static_cast<void>(one->run(in));
                one->set(goal, length);
            }
            static_cast<void>(split.run(ramped));
            rig<typename TypeParam::steps> stepped(goal);
            rig<typename TypeParam::steps> other(derived);
            std::memcpy(static_cast<void*>(&stepped.st.ic), &split.st.ic, sizeof(stepped.st.ic));
            std::memcpy(static_cast<void*>(&other.st.ic), &split.st.ic, sizeof(other.st.ic));

            static_cast<void>(other.run(last));
            const std::vector<sample> want = stepped.run(last);
            EXPECT_EQ(differing(split.run(last), want), 0U);
            EXPECT_EQ(std::memcmp(&stepped.st.ic, &split.st.ic, sizeof(stepped.st.ic)), 0);
            const std::vector<sample> got = whole.run(all);
            EXPECT_EQ(
                differing(std::vector<sample>(got.end() - static_cast<std::ptrdiff_t>(want.size()), got.end()), want),
                0U);
            EXPECT_EQ(std::memcmp(&stepped.st.ic, &whole.st.ic, sizeof(stepped.st.ic)), 0);
            heard += std::memcmp(&other.st.ic, &stepped.st.ic, sizeof(other.st.ic)) != 0 ? 1U : 0U;
            EXPECT_EQ(whole.st.remaining, 0U);
            EXPECT_EQ(split.st.remaining, 0U);
        }
        EXPECT_GT(heard, 0U) << "the words differ, and nothing of it is seen";
    }

    // @relation(CAT-FILTER-BANK-012, scope=function)
    TYPED_TEST(filter_bank_ramps, AnyOneWordMovedStartsARamp) {
        using sample     = typename TypeParam::sample;
        const auto first = this->template at<0>(place::list);
        const auto in    = noise_of<sample>(TypeParam::ch, 8);
        for (const std::size_t s : {std::size_t{0}, TypeParam::count / 2, TypeParam::count - 1}) {
            for (int which = 0; which < 3; ++which) {
                typename TypeParam::rows moved = rows_of(first);
                band_section<sample>&    row   = moved[s];
                sample&                  word  = which == 0 ? row.g : (which == 1 ? row.k : row.m1);
                word                           = std::nextafter(word, sample(1));
                const auto derived             = catenae::detail::svf_derived(row.g, row.k);
                row.a1                         = derived[0];
                row.a2                         = derived[1];
                rig<typename TypeParam::ramps> mine(first, 8);
                static_cast<void>(mine.run(in));
                mine.set(TypeParam::filter::from_table(moved, first.numbers()), 8);
                static_cast<void>(mine.run(in));
                EXPECT_EQ(mine.st.remaining, 7U) << "section " << s << ", word " << which;
            }
        }
    }

    // A design set and replaced before a frame ran is never ramped from, a call of no frames starts nothing,
    // and a new one in mid-ramp starts from the words the last frame ran, over its own length.
    //
    // @relation(CAT-FILTER-BANK-012, CAT-FILTER-BANK-013, scope=function)
    TYPED_TEST(filter_bank_ramps, ADesignInMidRampStartsFromTheLastFramesWords) {
        const auto          a      = this->template at<0>(place::list);
        const auto          b      = this->template at<1>(place::up);
        const auto          c      = this->template at<2>(place::down);
        const std::uint32_t length = 40;
        oracle<TypeParam>   both(a, length, 9);
        both.together(20);
        both.mine.set(b, length);
        const ramp<TypeParam> up{rows_of(a), rows_of(b), length};
        both.frame_by_frame(up, 0, 13);
        both.mine.set(a, length);
        both.mine.run(nullptr, 0, nullptr);
        EXPECT_EQ(both.mine.st.remaining, length - 13) << "a call of no frames";
        both.mine.set(c, 25);
        both.frame_by_frame(ramp<TypeParam>{up.at(12), rows_of(c), 25}, 0, 25);
        both.together(60);
        both.mine.set(a, length);
        both.mine.set(c, length);
        both.together(60);
        EXPECT_EQ(both.mine.st.remaining, 0U) << "set and set back";
        EXPECT_EQ(both.wrong, 0U);
    }

    // A reset takes its design's words, so it is the one place a ramp starts from that no frame ran.
    //
    // @relation(CAT-FILTER-BANK-012, scope=function)
    TYPED_TEST(filter_bank_ramps, ADesignSetAfterAResetIsRampedToFromTheResets) {
        const auto          a      = this->template at<0>(place::list);
        const auto          b      = this->template at<1>(place::up);
        const auto          c      = this->template at<2>(place::down);
        const std::uint32_t length = 40;
        oracle<TypeParam>   both(a, length, 23);
        both.mine.set(b, length);
        both.mine.set(c, length);
        const ramp<TypeParam> from_a{rows_of(a), rows_of(c), length};
        both.frame_by_frame(from_a, 0, 1);
        EXPECT_EQ(both.mine.st.remaining, length - 1);
        both.frame_by_frame(from_a, 1, length);
        both.together(60);
        EXPECT_EQ(both.wrong, 0U);
    }

    // A length set under a running ramp leaves that ramp as it was.
    //
    // @relation(CAT-FILTER-BANK-014, scope=function)
    TYPED_TEST(filter_bank_ramps, ALengthAloneUnderARampStartsNothing) {
        const auto        a = this->template at<0>(place::list);
        const auto        b = this->template at<1>(place::sharp);
        oracle<TypeParam> both(a, 50, 25);
        both.mine.set(b, 50);
        const ramp<TypeParam> way{rows_of(a), rows_of(b), 50};
        both.frame_by_frame(way, 0, 20);
        both.mine.set(b, 5);
        both.frame_by_frame(way, 20, 50);
        both.together(20);
        EXPECT_EQ(both.wrong, 0U);
    }

    // A length of 0 is the static form's step, and one of 1, one frame at rest, is the same.
    //
    // @relation(CAT-FILTER-BANK-015, scope=function)
    TYPED_TEST(filter_bank_ramps, ALengthOfZeroJumps) {
        using sample        = typename TypeParam::sample;
        const auto        a = this->template at<0>(place::list);
        const auto        b = this->template at<1>(place::sharp);
        oracle<TypeParam> both(a, 0, 6);
        both.together(133);
        both.mine.set(b, 0);
        both.fixed.set(b);
        both.together(200);
        EXPECT_EQ(both.mine.st.remaining, 0U);
        for (const auto& r : both.mine.st.ramp) { // it divided by no length: every step is 0
            EXPECT_EQ(std::count_if(r.step.begin(), r.step.end(), [](sample s) { return bits_of(s) == 0; }), 3);
        }
        both.mine.set(a, 1);
        both.fixed.set(a);
        both.together(67);
        EXPECT_EQ(both.mine.st.remaining, 0U);
        EXPECT_EQ(both.wrong, 0U);
    }

    // A word of a section at each end of the bank, at rest and with a ramp running.
    //
    // @relation(CAT-FILTER-BANK-016, scope=function)
    TYPED_TEST(filter_bank_ramps, AStateThatIsNotFiniteJumps) {
        using sample = typename TypeParam::sample;
        const auto a = this->template at<0>(place::list);
        const auto b = this->template at<1>(place::up);
        for (const sample bad : {std::numeric_limits<sample>::quiet_NaN(), std::numeric_limits<sample>::infinity(),
                                 -std::numeric_limits<sample>::infinity()}) {
            for (std::size_t word = 0; word < 3; ++word) {
                oracle<TypeParam> both(a, 50, 11);
                both.together(20);
                both.mine.st.ramp[word == 0 ? 0 : TypeParam::count - 1].goal[word] = bad;
                both.mine.set(b, 50);
                both.fixed.set(b);
                both.together(80);
                EXPECT_EQ(both.wrong, 0U) << word;
                EXPECT_EQ(both.mine.st.remaining, 0U);
            }
        }
    }

    // One storage serves every design of a bank that views: written again between two calls it is noticed by
    // its words, and under a running ramp the new one starts from the last frame's. A design held by value is
    // its caller's no longer, so there the test sets it.
    //
    // @relation(CAT-FILTER-BANK-023, scope=function)
    TYPED_TEST(filter_bank_ramps, ATableWrittenAgainIsANewDesign) {
        using held                       = typename TypeParam::filter;
        typename TypeParam::rows storage = rows_of(this->template at<0>(place::list));
        const auto               a       = storage;
        const auto               b       = rows_of(this->template at<1>(place::up));
        const auto               c       = rows_of(this->template at<1>(place::sharp));
        typename TypeParam::rows frozen  = a;
        const held               viewed  = held::from_table(storage, {});
        oracle<TypeParam>        both(held::from_table(frozen, {}), 32, 10);
        both.mine.set(viewed, 32);
        const auto rewrite = [&](const typename TypeParam::rows& to) {
            storage = to;
            if constexpr (held::holds_by_value) {
                both.mine.set(held::from_table(storage, {}), 32);
            }
        };
        both.together(30);
        rewrite(b);
        const ramp<TypeParam> up{a, b, 32};
        both.frame_by_frame(up, 0, 11);
        rewrite(c);
        both.frame_by_frame(ramp<TypeParam>{up.at(10), c, 32}, 0, 32);
        both.together(50);
        EXPECT_EQ(both.wrong, 0U);
    }

    // The static form reads its table at each call, so one written again is its design from the next.
    //
    // @relation(CAT-FILTER-BANK-023, scope=function)
    TEST(filter_bank_static_table, WrittenAgainIsRunFromTheNextCall) {
        using form = shape<float, 1, 31, 3>;
        form::rows       rows{};
        form::rows       spare{};
        const auto       filter = filter_of<float, 31, 3>(spec_at<float, 31>(place::list), rows);
        const auto       other  = filter_of<float, 31, 3>(spec_at<float, 31>(place::down), spare);
        const auto       first  = rows;
        const auto       in     = noise_of<float>(100, 29);
        rig<form::steps> mine(filter);
        rig<form::steps> want(form::filter::from_table(first, {}));
        EXPECT_EQ(differing(mine.run(in), want.run(in)), 0U);
        rows = spare;
        want.set(other);
        EXPECT_EQ(differing(mine.run(in), want.run(in)), 0U);
    }

    // @relation(CAT-FILTER-BANK-019, scope=function)
    TYPED_TEST(filter_bank_ramps, AnySplitOfARampIsTheSameBits) {
        using sample                   = typename TypeParam::sample;
        const auto                a    = this->template at<0>(place::list);
        const auto                b    = this->template at<1>(place::down);
        const std::vector<sample> in   = noise_of<sample>(310 * TypeParam::ch, 12);
        const auto                over = [&](const std::vector<std::size_t>& split) -> std::vector<sample> {
            rig<typename TypeParam::ramps> mine(a, 129);
            mine.set(b, 129);
            return mine.run(in, split);
        };
        const std::vector<sample> whole = over({310});
        for (const std::vector<std::size_t>& split :
             std::vector<std::vector<std::size_t>>{{1}, {128, 1}, {129}, {64}, {7, 0, 31}, {130}}) {
            EXPECT_EQ(differing(whole, over(split)), 0U);
        }
    }


    // --- Where a long ramp rounds ----------------------------------------------------------------

    /// One section of a float bank of one band at `g` and `k`.
    std::array<band_section<float>, 1> section_of(float g, float k) {
        const auto derived = catenae::detail::svf_derived(g, k);
        return {{{g, k, k, derived[0], derived[1]}}};
    }

    // Near 2^24 frames the step times the frames left can round past the ramp's whole way, and the frame's
    // `g`, or its `k`, under the lower of its two ends. Each rises here in its turn, from near the least a
    // table holds, and the other stands still.
    //
    // @relation(CAT-FILTER-BANK-017, scope=function)
    TEST(filter_bank_long_ramps, AWordRoundedUnderItsLowerEndIsHeldThere) {
        using form                        = shape<float, 1, 1, 1>;
        constexpr std::uint32_t    length = (std::uint32_t{1} << 24U) - 1;
        const std::array<float, 1> x{0.7F};
        for (const bool is_g : {false, true}) {
            const float least = is_g ? 0.0005F : 0.01005F;
            std::size_t under = 0;
            std::size_t heard = 0;
            std::size_t wrong = 0;
            for (std::size_t i = 0; i < 256; ++i) {
                const auto       of  = [is_g](float v) { return is_g ? section_of(v, 0.25F) : section_of(0.0655F, v); };
                const float      low = least + 0.0000001F * static_cast<float>(i);
                const float      up  = 10.0F + 0.01F * static_cast<float>(i);
                const ramp<form> r{of(low), of(up), length};
                const float      bare = ramp<form>::word(low, up, length, length - 1, false);
                under += bare < low ? std::size_t{1} : std::size_t{0};
                rig<form::ramps> mine(form::filter::from_table(r.from, {}), length);
                float            y = 0.0F;
                mine.run(x.data(), 1, &y);
                mine.set(form::filter::from_table(r.goal, {}), length);
                mine.run(x.data(), 1, &y);
                // The same two frames on the static form, the second at the held words and at the bare one.
                const auto still_at = [&](const form::rows& words) -> std::pair<float, form::steps::state> {
                    rig<form::steps> still(form::filter::from_table(r.from, {}));
                    float            out = 0.0F;
                    still.run(x.data(), 1, &out);
                    still.set(form::filter::from_table(words, {}));
                    still.run(x.data(), 1, &out);
                    return {out, still.st};
                };
                const auto due = still_at(r.at(0));
                wrong += differing(y, due.first);
                wrong += std::memcmp(&mine.st.ic, &due.second.ic, sizeof(mine.st.ic)) != 0 ? 1U : 0U;
                if (is_g || bare >= 0.01F) { // a k under 1/100 is no table's
                    heard += differing(still_at(of(bare)).first, due.first);
                }
            }
            std::printf("[ filter bank ] floor: of 256 ramps of %lu frames whose %s rises, the first word of %lu is "
                        "under its start, and is held there\n",
                        static_cast<unsigned long>(length), is_g ? "g" : "k", count(under));
            EXPECT_EQ(wrong, 0U) << (is_g ? "g" : "k");
            EXPECT_GT(under, 0U) << (is_g ? "g" : "k");
            EXPECT_GT(heard, 0U) << "a word under its end moves an output";
        }
    }

    // @relation(CAT-FILTER-BANK-018, scope=function)
    TEST(filter_bank_long_ramps, ALengthPastTheLongestWrittenByHandRunsAsTheLongest) {
        using form                      = shape<float, 1, 1, 1>;
        constexpr std::uint32_t    most = std::uint32_t{1} << 24U;
        form::rows                 rows{};
        const auto                 a = filter_of<float, 1, 1>(spec_at<float, 1>(place::list), rows);
        const auto                 b = filter_of<float, 1, 1>(spec_at<float, 1>(place::up), rows);
        const std::array<float, 1> x{0.5F};
        for (const std::uint32_t length : {most, most + 5, std::numeric_limits<std::uint32_t>::max()}) {
            rig<form::ramps> mine(a, 480);
            float            y = 0.0F;
            mine.run(x.data(), 1, &y);
            mine.stage.set_design(mine.stage.design().with_filter(b).with_ramp_frames(length));
            mine.run(x.data(), 1, &y);
            EXPECT_EQ(mine.st.remaining, most - 1);
            EXPECT_EQ(bits_of(mine.st.ramp[0].step[0]),
                      bits_of((b.section(0, 0).g - a.section(0, 0).g) / static_cast<float>(most)));
        }
    }

} // namespace
