// Copyright 2026 Timothy Place

/// @file test_filter_bank_ramp.cpp
/// @brief The ramping form against the static one, bit for bit: at rest, after a jump, at every
/// frame of a ramp against a static bank of that frame's words, which the test works out itself,
/// after the ramp lands, with a third design set while a ramp runs, with a viewed table written again
/// under one, and in any split into calls; its contract, its makers, and what a ramp does to a tone.
///
/// Throwaway (docs/sketches/multiband). A line that opens "[ bank ]" is a number bank/README.md
/// quotes.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "bank_support.h"
#include "catenae/chain.h"
#include "catenae/gain.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/harness.h"
#include "sketch/filter_bank.h"

namespace {

    using bank_test::count;
    using bank_test::name_of;
    using bank_test::plain;
    using sketch::band_fit;
    using sketch::redesign;

#if defined(__arm__)
    constexpr bool k_board = true;
#else
    constexpr bool k_board = false;
#endif

    /// One shape of bank the oracle runs. Its designs are lists of one kind, `Bands` bands side by side.
    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections>
    struct shape {
        using sample                          = S;
        static constexpr std::size_t ch       = Ch;
        static constexpr std::size_t bands    = Bands;
        static constexpr std::size_t sections = Sections;

        using fixed_t  = sketch::filter_bank<S, Ch, Bands, Sections>;
        using moving_t = sketch::filter_bank<S, Ch, Bands, Sections, redesign::ramps>;
        using filter_t = typename fixed_t::design_type;
        using design_t = typename moving_t::design_type;
        using rows_t   = bank_test::rows_of<S, Bands, Sections>;
        using spec_t   = sketch::filter_bank_spec<S, Bands>;
    };

    /// Four bands' worth of places a design may stand: the default list, the list a third of an octave
    /// up, one an octave down and twice as sharp, and one read by its centres at a Q of 8.
    enum class place { list, up, down, sharp };

    template <typename S, std::size_t Bands>
    sketch::filter_bank_spec<S, Bands> spec_at(place where) {
        sketch::filter_bank_spec<S, Bands> spec{};
        for (std::size_t b = 0; b < Bands; ++b) {
            S& c = spec.bands.centre[b];
            S& q = spec.bands.q[b];
            switch (where) {
            case place::list:
                break;
            case place::up:
                // The top band's centre is kept under the held edge, where a shift would take it past.
                c = std::min(c * S(1.25), S(0.47));
                break;
            case place::down:
                c = c * S(0.5);
                q = q * S(2);
                break;
            case place::sharp:
                q = S(8);
                break;
            }
        }
        return where == place::sharp ? spec.with_fit(band_fit::centre) : spec;
    }

    /// A stage and its state, whose storage holds rubbish until it is reset.
    template <typename Stage>
    struct rig {
        Stage                 stage;
        typename Stage::state st;
        catenae::no_workspace ws{};

        explicit rig(const Stage& s)
        : stage(s) {
            std::memset(static_cast<void*>(&st), 0x5a, sizeof(st));
            if constexpr (Stage::redesigns == redesign::ramps) {
                stage.reset(st);
            }
            else {
                st = {};
            }
        }

        void run(const typename Stage::input_port::value_type* in, std::size_t frames,
                 typename Stage::input_port::value_type* out) {
            using S = typename Stage::input_port::value_type;
            ASSERT_EQ(stage.run(st, ws, catenae::span<const S>(in, frames * Stage::input_port::channels),
                                catenae::span<S>(out, frames * Stage::output_port::channels)),
                      frames);
        }
    };

    template <typename S>
    std::size_t differing(const std::vector<S>& a, const std::vector<S>& b) {
        std::size_t n = a.size() == b.size() ? 0 : 1;
        for (std::size_t i = 0; i < a.size() && i < b.size(); ++i) {
            n += bank_test::bits_of(a[i]) != bank_test::bits_of(b[i]) ? 1u : 0u;
        }
        return n;
    }

    /// Both forms of one shape and the storage their designs view.
    template <typename Shape>
    struct oracle {
        using S        = typename Shape::sample;
        using filter_t = typename Shape::filter_t;
        using design_t = typename Shape::design_t;
        using rows_t   = typename Shape::rows_t;

        static constexpr std::size_t ch      = Shape::ch;
        static constexpr std::size_t outs    = Shape::bands * Shape::ch;
        static constexpr std::size_t section = Shape::bands * Shape::sections;

        /// The words of a design of `where`, in storage of the caller's.
        static filter_t filter_of(place where, rows_t& rows) {
            const auto made = bank_test::made_of<typename Shape::fixed_t>(spec_at<S, Shape::bands>(where), rows);
            EXPECT_TRUE(made.has_value());
            return made->design();
        }

        /// A design's rows as an array of its own.
        static rows_t copy_of(const filter_t& design) {
            rows_t out{};
            std::copy_n(design.data(), section, out.begin());
            return out;
        }

        /// The words the ramping form runs, written again from the header's words: `from` to `to` over
        /// `length` frames, frame i counted from 0.
        struct ramp {
            rows_t        from;
            rows_t        goal;
            std::uint32_t length;

            static S word(S now, S to, std::uint32_t frames, std::uint32_t left, bool is_floored) {
                const S step = (to - now) / static_cast<S>(frames);
                const S got  = to - step * static_cast<S>(left);
                const S low  = now < to ? now : to;
                return is_floored && got < low ? low : got;
            }

            rows_t at(std::uint32_t i) const {
                const std::uint32_t left = length - 1 - i;
                if (left == 0) {
                    return goal;
                }
                rows_t out{};
                for (std::size_t s = 0; s < section; ++s) {
                    const S g  = word(from[s].g, goal[s].g, length, left, true);
                    const S k  = word(from[s].k, goal[s].k, length, left, true);
                    const S a1 = S{1} / (S{1} + g * (g + k));
                    out[s]     = {g, k, word(from[s].m1, goal[s].m1, length, left, false), a1, g * a1};
                }
                return out;
            }
        };

        /// Frames `first` to `last` of a ramp on both, a frame a call: each of the static one's is one
        /// frame of a static bank of that frame's words, made by from_table(). Returns how many
        /// values, or bytes of the sections' memory, differed.
        static std::size_t frames_of(rig<typename Shape::moving_t>& mine, rig<typename Shape::fixed_t>& reference,
                                     const ramp& r, const sketch::filter_bank_numbers& numbers, std::uint32_t first,
                                     std::uint32_t last, const std::vector<S>& in, std::size_t& at) {
            // The reference may view these words and runs them again after this returns.
            static rows_t  words{};
            std::size_t    wrong = 0;
            std::vector<S> a(outs);
            std::vector<S> b(outs);
            for (std::uint32_t i = first; i < last; ++i, ++at) {
                mine.run(in.data() + at * ch, 1, a.data());
                words = r.at(i);
                reference.stage.set_design(filter_t::from_table(words, numbers));
                reference.run(in.data() + at * ch, 1, b.data());
                wrong += differing(a, b);
                wrong += std::memcmp(&mine.st.ic, &reference.st.ic, sizeof(mine.st.ic)) != 0 ? 1u : 0u;
            }
            return wrong;
        }

        /// `frames` frames in one call on both; how many values differed, and whether the memory did.
        static std::size_t together(rig<typename Shape::moving_t>& mine, rig<typename Shape::fixed_t>& reference,
                                    const std::vector<S>& in, std::size_t& at, std::size_t frames) {
            std::vector<S> a(frames * outs);
            std::vector<S> b(frames * outs);
            mine.run(in.data() + at * ch, frames, a.data());
            reference.run(in.data() + at * ch, frames, b.data());
            at += frames;
            return differing(a, b) + (std::memcmp(&mine.st.ic, &reference.st.ic, sizeof(mine.st.ic)) != 0 ? 1u : 0u);
        }
    };

    template <typename Shape>
    class ramping_banks : public ::testing::Test {};
    using shapes = ::testing::Types<shape<float, 1, 1, 1>, shape<double, 1, 1, 1>, shape<float, 2, 10, 1>,
                                    shape<double, 2, 10, 1>, shape<float, 1, 10, 3>, shape<double, 1, 10, 3>,
                                    shape<float, 2, 24, 1>, shape<double, 1, 24, 2>, shape<float, 1, 31, 3>,
                                    shape<double, 1, 31, 3>, shape<float, 2, 31, 2>, shape<float, 1, 2, 4>>;
    TYPED_TEST_SUITE(ramping_banks, shapes, );

    // --- The contract and the makers ----------------------------------------------------------------

    TYPED_TEST(ramping_banks, the_stage_contract_holds) {
        using S        = typename TypeParam::sample;
        using bank_t   = typename TypeParam::moving_t;
        using traits   = catenae::stage_traits<bank_t>;
        using filter_t = typename TypeParam::filter_t;
        using design_t = typename TypeParam::design_t;
        static_assert(traits::opted_in && traits::is_frame_synchronous && !traits::is_in_place, "a stage, 1:1");
        static_assert(!traits::rests_at_zero, "its words are not zero at rest, so it writes reset()");
        static_assert(sizeof(bank_t) <= catenae::max_configuration_bytes, "within a stage's bytes");
        static_assert(std::is_same<typename design_t::filter_type, filter_t>::value, "the static form's design");
        static_assert(catenae::holds_view<bank_t>::value != filter_t::holds_by_value, "a view is said to be one");
        static_assert(catenae::holds_view<design_t>::value != filter_t::holds_by_value, "by the design too");
        static_assert(!std::is_default_constructible<design_t>::value, "no design without a length");
        static typename TypeParam::rows_t rows{};
        const auto                        spec = spec_at<S, TypeParam::bands>(place::list);
        const auto                        made = [&] {
            if constexpr (filter_t::holds_by_value) {
                return bank_t::from_spec(spec, 64);
            }
            else {
                return bank_t::from_spec(spec, rows, 64);
            }
        }();
        ASSERT_TRUE(made.has_value());
        EXPECT_EQ(made->design().ramp_frames, 64u);
        EXPECT_TRUE(catenae_test::reset_ignores_storage(*made, k_board ? 200 : 1000));
        EXPECT_TRUE(catenae_test::counts_are_exact(*made, k_board ? 200 : 2000));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(*made, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(*made, k_board ? 200 : 1500));
        // What it reports is its filter's: no ramp is in it.
        const filter_t& filter = made->design().filter;
        for (const std::uint32_t length :
             std::array<std::uint32_t, 4>{0, 1, 4800, sketch::filter_bank_max_ramp_frames}) {
            const bank_t bank(filter, length);
            EXPECT_EQ(bank.tail_frames(), filter.tail_frames());
            EXPECT_EQ(bank.practical_tail_frames(), filter.practical_tail_frames());
            EXPECT_EQ(bank_test::bits_of(bank.latency().nominal), bank_test::bits_of(filter.latency().nominal));
            EXPECT_EQ(bank_test::bits_of(bank.latency().deviation), bank_test::bits_of(filter.latency().deviation));
            EXPECT_EQ(bank_test::bits_of(bank.flush_residue()), bank_test::bits_of(filter.flush_residue()));
        }
    }

    TYPED_TEST(ramping_banks, a_length_past_2_to_the_24_is_refused_and_leaves_the_table) {
        using S        = typename TypeParam::sample;
        using filter_t = typename TypeParam::filter_t;
        using design_t = typename TypeParam::design_t;
        using o        = oracle<TypeParam>;
        static typename TypeParam::rows_t rows{};
        const auto                        spec  = spec_at<S, TypeParam::bands>(place::list);
        const auto                        other = spec_at<S, TypeParam::bands>(place::down);
        const auto                        make  = [&](const auto& from, std::uint32_t frames) {
            if constexpr (filter_t::holds_by_value) {
                return design_t::from_spec(from, frames);
            }
            else {
                return design_t::from_spec(from, rows, frames);
            }
        };
        const auto most = make(spec, sketch::filter_bank_max_ramp_frames);
        ASSERT_TRUE(most.has_value());
        const auto before = o::copy_of(most->filter);
        const auto past   = make(other, sketch::filter_bank_max_ramp_frames + 1);
        ASSERT_FALSE(past.has_value());
        EXPECT_EQ(static_cast<int>(past.error()), static_cast<int>(catenae::status::out_of_range));
        EXPECT_EQ(std::memcmp(before.data(), most->filter.data(), sizeof(before)), 0) << "no row written";
        // A table at a length: the filter's own words, and the length checked as they are.
        const design_t table = design_t::from_table(before, most->filter.numbers(), 480);
        EXPECT_EQ(table.ramp_frames, 480u);
        EXPECT_EQ(std::memcmp(table.filter.data(), before.data(), sizeof(before)), 0);
        EXPECT_EQ(table.with_ramp_frames(0).ramp_frames, 0u);
        EXPECT_EQ(table.with_filter(most->filter).ramp_frames, 480u);
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(design_t::from_table(before, most->filter.numbers(),
                                                                    sketch::filter_bank_max_ramp_frames + 1)));
    }

    TEST(ramping_bank, a_design_and_its_bank_are_constants_and_stand_in_a_chain) {
        using filter_t                                       = sketch::filter_bank_design<float, 1, 1>;
        using bank_t                                         = sketch::filter_bank<float, 1, 1, 1, redesign::ramps>;
        static constexpr sketch::filter_bank_numbers numbers = {1.0f, 0.0f, 1000, 500, 1e-30f};
        static constexpr float                       g       = 0.0655f;
        static constexpr float                       k       = 0.25f;
        static constexpr float                       a1      = 1.0f / (1.0f + g * (g + k));
        static constexpr filter_t::rows_type         rows    = {{{g, k, k, a1, g * a1}}};
        constexpr auto   design = sketch::ramped_filter_bank_design<float, 1>::from_table(rows, numbers, 480);
        constexpr bank_t bank(design);
        static_assert(bank.design().ramp_frames == 480, "a constant");
        // A trait reads the declaration of the constructor a filter alone is refused in, and not its body.
        static_assert(std::is_constructible<sketch::ramped_filter_bank_design<float, 1>, filter_t>::value
                          && std::is_constructible<bank_t, filter_t>::value,
                      "the traits do not see the refusal");
        constexpr auto chain = catenae::gain<float, 1>(catenae::gain_design<float>{0.5f, 0}) | bank;
        static_assert(!catenae::holds_view<std::remove_const_t<decltype(chain)>>::value, "held by value");
        EXPECT_EQ(chain.stage<1>().design().ramp_frames, 480u);
    }

    // --- At rest ------------------------------------------------------------------------------------

    TYPED_TEST(ramping_banks, at_rest_it_is_the_static_form) {
        using S = typename TypeParam::sample;
        using o = oracle<TypeParam>;
        static typename TypeParam::rows_t rows{};
        const auto                        filter = o::filter_of(place::list, rows);
        rig<typename TypeParam::moving_t> mine(typename TypeParam::moving_t(filter, 480));
        rig<typename TypeParam::fixed_t>  reference{typename TypeParam::fixed_t(filter)};
        const std::vector<S>              x     = bank_test::noise<S>(700 * o::ch, 5);
        std::size_t                       at    = 0;
        std::size_t                       wrong = 0;
        for (const std::size_t n : {1u, 63u, 64u, 0u, 172u, 400u}) {
            wrong += o::together(mine, reference, x, at, n);
        }
        EXPECT_EQ(wrong, 0u);
        EXPECT_EQ(mine.st.remaining, 0u);
        // A new length alone is no new design.
        mine.stage.set_design(mine.stage.design().with_ramp_frames(7));
        at = 0;
        EXPECT_EQ(o::together(mine, reference, x, at, 300), 0u);
        EXPECT_EQ(mine.st.remaining, 0u);
    }

    TYPED_TEST(ramping_banks, a_length_of_zero_jumps) {
        using S = typename TypeParam::sample;
        using o = oracle<TypeParam>;
        static typename TypeParam::rows_t rows_a{};
        static typename TypeParam::rows_t rows_b{};
        const auto                        a = o::filter_of(place::list, rows_a);
        const auto                        b = o::filter_of(place::sharp, rows_b);
        rig<typename TypeParam::moving_t> mine(typename TypeParam::moving_t(a, 0));
        rig<typename TypeParam::fixed_t>  reference{typename TypeParam::fixed_t(a)};
        const std::vector<S>              x  = bank_test::noise<S>(400 * o::ch, 6);
        std::size_t                       at = 0;
        EXPECT_EQ(o::together(mine, reference, x, at, 133), 0u);
        mine.stage.set_design(mine.stage.design().with_filter(b));
        reference.stage.set_design(b);
        EXPECT_EQ(o::together(mine, reference, x, at, 200), 0u);
        EXPECT_EQ(mine.st.remaining, 0u);
        // It divided by no length: every step is 0, as after a reset.
        for (const auto& r : mine.st.ramp) {
            EXPECT_EQ(std::count(r.step.begin(), r.step.end(), S(0)), 3);
        }
        // A length of 1 is one frame at rest too, so it is the same jump.
        mine.stage.set_design({a, 1});
        reference.stage.set_design(a);
        EXPECT_EQ(o::together(mine, reference, x, at, 67), 0u);
        EXPECT_EQ(mine.st.remaining, 0u);
    }

    // --- While it moves -----------------------------------------------------------------------------

    TYPED_TEST(ramping_banks, every_ramp_frame_is_a_static_bank_of_its_words) {
        using S = typename TypeParam::sample;
        using o = oracle<TypeParam>;
        static typename TypeParam::rows_t rows_a{};
        static typename TypeParam::rows_t rows_b{};
        const auto                        a = o::filter_of(place::list, rows_a);
        for (const place where : {place::up, place::down, place::sharp}) {
            const auto b = o::filter_of(where, rows_b);
            for (const std::uint32_t length : std::array<std::uint32_t, 4>{2, 3, 64, k_board ? 97 : 480}) {
                rig<typename TypeParam::moving_t> mine(typename TypeParam::moving_t(a, length));
                rig<typename TypeParam::fixed_t>  reference{typename TypeParam::fixed_t(a)};
                const std::vector<S>              x     = bank_test::noise<S>((2 * length + 200) * o::ch, 7 + length);
                std::size_t                       at    = 0;
                std::size_t                       wrong = o::together(mine, reference, x, at, 50);
                mine.stage.set_design(mine.stage.design().with_filter(b));
                const typename o::ramp up{o::copy_of(a), o::copy_of(b), length};
                wrong += o::frames_of(mine, reference, up, b.numbers(), 0, length, x, at);
                EXPECT_EQ(mine.st.remaining, 0u);
                // Landed, it is the static form of the new design, memory and all, and so back.
                wrong += o::together(mine, reference, x, at, 100);
                mine.stage.set_design(mine.stage.design().with_filter(a));
                const typename o::ramp back{o::copy_of(b), o::copy_of(a), length};
                wrong += o::frames_of(mine, reference, back, a.numbers(), 0, length, x, at);
                EXPECT_EQ(wrong, 0u) << "length " << length;
            }
        }
    }

    TYPED_TEST(ramping_banks, any_one_word_moved_starts_a_ramp) {
        using S = typename TypeParam::sample;
        using o = oracle<TypeParam>;
        static typename TypeParam::rows_t rows_a{};
        static typename TypeParam::rows_t moved{};
        const auto                        a = o::filter_of(place::list, rows_a);
        const std::vector<S>              x = bank_test::noise<S>(12 * o::ch, 8);
        for (const std::size_t s : {std::size_t{0}, o::section / 2, o::section - 1}) {
            for (int which = 0; which < 3; ++which) {
                moved              = o::copy_of(a);
                S& word            = which == 0 ? moved[s].g : (which == 1 ? moved[s].k : moved[s].m1);
                word               = std::nextafter(word, S(1));
                const auto derived = sketch::two_pole_derived(moved[s].g, moved[s].k);
                moved[s].a1        = derived[0];
                moved[s].a2        = derived[1];
                rig<typename TypeParam::moving_t> mine(typename TypeParam::moving_t(a, 8));
                std::vector<S>                    y(2 * o::outs);
                mine.run(x.data(), 1, y.data());
                mine.stage.set_design(
                    mine.stage.design().with_filter(TypeParam::filter_t::from_table(moved, a.numbers())));
                mine.run(x.data() + o::ch, 1, y.data());
                EXPECT_EQ(mine.st.remaining, 7u) << "section " << s << " word " << which;
            }
        }
    }

    TYPED_TEST(ramping_banks, a_third_design_mid_ramp_starts_from_the_last_frame_s_words) {
        using S = typename TypeParam::sample;
        using o = oracle<TypeParam>;
        static typename TypeParam::rows_t rows_a{};
        static typename TypeParam::rows_t rows_b{};
        static typename TypeParam::rows_t rows_c{};
        const auto                        a      = o::filter_of(place::list, rows_a);
        const auto                        b      = o::filter_of(place::up, rows_b);
        const auto                        c      = o::filter_of(place::down, rows_c);
        const std::uint32_t               length = 40;
        rig<typename TypeParam::moving_t> mine(typename TypeParam::moving_t(a, length));
        rig<typename TypeParam::fixed_t>  reference{typename TypeParam::fixed_t(a)};
        const std::vector<S>              x     = bank_test::noise<S>(300 * o::ch, 9);
        std::size_t                       at    = 0;
        std::size_t                       wrong = o::together(mine, reference, x, at, 20);
        const auto                        old   = mine.stage.design();
        mine.stage.set_design(old.with_filter(b));
        const typename o::ramp first{o::copy_of(a), o::copy_of(b), length};
        wrong += o::frames_of(mine, reference, first, b.numbers(), 0, 13, x, at);
        // A design set and replaced before a frame ran is never ramped from, and a call of no frames
        // starts nothing.
        mine.stage.set_design(old);
        std::vector<S> none(1);
        mine.run(x.data(), 0, none.data());
        EXPECT_EQ(mine.st.remaining, length - 13);
        // A new length counts for the ramp it starts, every band's from one count.
        mine.stage.set_design({c, 25});
        const typename o::ramp second{first.at(12), o::copy_of(c), 25};
        wrong += o::frames_of(mine, reference, second, c.numbers(), 0, 25, x, at);
        wrong += o::together(mine, reference, x, at, 60);
        EXPECT_EQ(wrong, 0u);
        // Set and set back with no frame between: nothing moves.
        mine.stage.set_design(old.with_filter(a));
        mine.stage.set_design(old.with_filter(c));
        wrong += o::together(mine, reference, x, at, 60);
        EXPECT_EQ(wrong, 0u);
        EXPECT_EQ(mine.st.remaining, 0u);
    }

    TYPED_TEST(ramping_banks, a_design_set_after_a_reset_is_ramped_to_from_the_reset_s_words) {
        // A reset takes its design's words, so it is the one place a ramp starts from that no frame ran: a
        // design set after it and before a frame is ramped to over its whole length. Of two designs set
        // before a frame the first is never ramped from.
        using S = typename TypeParam::sample;
        using o = oracle<TypeParam>;
        static typename TypeParam::rows_t rows_a{};
        static typename TypeParam::rows_t rows_b{};
        static typename TypeParam::rows_t rows_c{};
        const auto                        a      = o::filter_of(place::list, rows_a);
        const auto                        b      = o::filter_of(place::up, rows_b);
        const auto                        c      = o::filter_of(place::down, rows_c);
        const std::uint32_t               length = 40;
        rig<typename TypeParam::moving_t> mine(typename TypeParam::moving_t(a, length));
        rig<typename TypeParam::fixed_t>  reference{typename TypeParam::fixed_t(a)};
        mine.stage.set_design({b, length});
        mine.stage.set_design({c, length});
        const std::vector<S>   x  = bank_test::noise<S>(100 * o::ch, 23);
        std::size_t            at = 0;
        const typename o::ramp from_a{o::copy_of(a), o::copy_of(c), length};
        std::size_t            wrong = o::frames_of(mine, reference, from_a, c.numbers(), 0, 1, x, at);
        EXPECT_EQ(mine.st.remaining, length - 1);
        wrong += o::frames_of(mine, reference, from_a, c.numbers(), 1, length, x, at);
        wrong += o::together(mine, reference, x, at, 60);
        EXPECT_EQ(wrong, 0u);
    }

    TYPED_TEST(ramping_banks, a_table_written_again_is_a_new_design_whenever_it_is_written) {
        // The one storage serves every design of a bank that views: written again between two calls it
        // is noticed by its words, whether set_design() is called or not, and under a running ramp the
        // new one starts from the last frame's words. A design held by value is the caller's no
        // longer, so there the test sets it.
        using S        = typename TypeParam::sample;
        using o        = oracle<TypeParam>;
        using filter_t = typename TypeParam::filter_t;
        static typename TypeParam::rows_t one{};
        static typename TypeParam::rows_t spare{};
        const auto                        first  = o::filter_of(place::list, one);
        const auto                        a      = o::copy_of(first);
        const auto                        b      = o::copy_of(o::filter_of(place::up, spare));
        const auto                        c      = o::copy_of(o::filter_of(place::sharp, spare));
        const std::uint32_t               length = 32;
        rig<typename TypeParam::moving_t> mine(typename TypeParam::moving_t(first, length));
        typename TypeParam::rows_t        frozen = a;
        rig<typename TypeParam::fixed_t>  reference{
            typename TypeParam::fixed_t(filter_t::from_table(frozen, first.numbers()))};
        const std::vector<S> x       = bank_test::noise<S>(200 * o::ch, 10);
        std::size_t          at      = 0;
        const auto           rewrite = [&](const typename TypeParam::rows_t& to) {
            one = to;
            if constexpr (filter_t::holds_by_value) {
                mine.stage.set_design(mine.stage.design().with_filter(filter_t::from_table(one, first.numbers())));
            }
        };
        std::size_t wrong = o::together(mine, reference, x, at, 30);
        rewrite(b);
        const typename o::ramp up{a, b, length};
        wrong += o::frames_of(mine, reference, up, first.numbers(), 0, 11, x, at);
        rewrite(c);
        const typename o::ramp on{up.at(10), c, length};
        wrong += o::frames_of(mine, reference, on, first.numbers(), 0, length, x, at);
        wrong += o::together(mine, reference, x, at, 50);
        EXPECT_EQ(wrong, 0u);
    }

    TYPED_TEST(ramping_banks, a_state_that_is_not_finite_jumps) {
        using S = typename TypeParam::sample;
        using o = oracle<TypeParam>;
        static typename TypeParam::rows_t rows_a{};
        static typename TypeParam::rows_t rows_b{};
        const auto                        a = o::filter_of(place::list, rows_a);
        const auto                        b = o::filter_of(place::up, rows_b);
        const std::vector<S>              x = bank_test::noise<S>(100 * o::ch, 11);
        for (const S bad : {std::numeric_limits<S>::quiet_NaN(), std::numeric_limits<S>::infinity()}) {
            for (std::size_t w = 0; w < 3; ++w) {
                rig<typename TypeParam::moving_t> mine(typename TypeParam::moving_t(a, 50));
                rig<typename TypeParam::fixed_t>  reference{typename TypeParam::fixed_t(a)};
                std::size_t                       at    = 0;
                std::size_t                       wrong = o::together(mine, reference, x, at, 20);
                mine.st.ramp[o::section - 1].goal[w]    = bad;
                mine.stage.set_design(mine.stage.design().with_filter(b));
                reference.stage.set_design(b);
                wrong += o::together(mine, reference, x, at, 80);
                EXPECT_EQ(wrong, 0u);
                EXPECT_EQ(mine.st.remaining, 0u);
            }
        }
    }

    TYPED_TEST(ramping_banks, any_split_of_a_ramp_is_the_same_bits) {
        using S = typename TypeParam::sample;
        using o = oracle<TypeParam>;
        static typename TypeParam::rows_t rows_a{};
        static typename TypeParam::rows_t rows_b{};
        const auto                        a      = o::filter_of(place::list, rows_a);
        const auto                        b      = o::filter_of(place::down, rows_b);
        const std::size_t                 frames = 300;
        const std::vector<S>              x      = bank_test::noise<S>((frames + 10) * o::ch, 12);
        const auto                        over   = [&](const std::vector<std::size_t>& sizes) {
            rig<typename TypeParam::moving_t> mine(typename TypeParam::moving_t(a, 129));
            std::vector<S>                    y((frames + 10) * o::outs);
            mine.run(x.data(), 10, y.data());
            mine.stage.set_design(mine.stage.design().with_filter(b));
            std::size_t at = 10;
            for (std::size_t i = 0; at < frames + 10; ++i) {
                const std::size_t n = std::min(sizes[i % sizes.size()], frames + 10 - at);
                mine.run(x.data() + at * o::ch, n, y.data() + at * o::outs);
                at += n;
            }
            return y;
        };
        const std::vector<S> whole = over({frames});
        for (const std::vector<std::size_t>& sizes :
             std::vector<std::vector<std::size_t>>{{1}, {128, 1}, {129}, {64}, {7, 0, 31}, {130}}) {
            EXPECT_EQ(differing(whole, over(sizes)), 0u);
        }
    }

    TEST(ramping_bank, a_word_a_long_ramp_rounds_under_its_lower_end_is_held_there) {
        // Near 2^24 frames the step times the frames left can round past the ramp's whole way, and the
        // frame's k, or its g, under the lower of its two ends. Each rises here in its turn, from near the
        // least the kernel takes, and the other stands still.
        using o      = oracle<shape<float, 1, 1, 1>>;
        using bank_t = sketch::filter_bank<float, 1, 1, 1, redesign::ramps>;
        o::rows_t                  rows{};
        const auto                 numbers = o::filter_of(place::list, rows).numbers();
        constexpr std::uint32_t    length  = sketch::filter_bank_max_ramp_frames - 1;
        const std::array<float, 1> x{0.7F};
        for (const bool is_g : {false, true}) {
            const float least = is_g ? 0.0005F : 0.01005F;
            std::size_t under = 0;
            std::size_t seen  = 0;
            std::size_t wrong = 0;
            for (std::size_t i = 0; i < 256; ++i) {
                const auto section_of = [&](float moving) {
                    const float g       = is_g ? moving : 1.0F;
                    const float k       = is_g ? 1.0F : moving;
                    const auto  derived = sketch::two_pole_derived(g, k);
                    return o::rows_t{{{g, k, k, derived[0], derived[1]}}};
                };
                const float     low = least + 0.0000001F * static_cast<float>(i);
                const float     up  = 10.0F + 0.01F * static_cast<float>(i);
                const o::ramp   r{section_of(low), section_of(up), length};
                const float     bare = o::ramp::word(low, up, length, length - 1, false);
                const o::rows_t held = r.at(0);
                under += bare < low ? 1u : 0u;
                rig<bank_t> mine(bank_t(o::filter_t::from_table(r.from, numbers), length));
                float       before = 0;
                mine.run(x.data(), 1, &before);
                mine.stage.set_design(mine.stage.design().with_filter(o::filter_t::from_table(r.goal, numbers)));
                // The same two frames on the static form, the second at the held words and at the bare one:
                // the output, and what it leaves in the memory.
                const auto of = [&](const o::rows_t& words) {
                    rig<bank_t> still(bank_t(o::filter_t::from_table(r.from, numbers), 0));
                    float       y = 0;
                    still.run(x.data(), 1, &y);
                    still.stage.set_design(still.stage.design().with_filter(o::filter_t::from_table(words, numbers)));
                    still.run(x.data(), 1, &y);
                    return std::make_pair(bank_test::bits_of(y), still.st.ic);
                };
                float y = 0;
                mine.run(x.data(), 1, &y);
                const auto due = of(held);
                wrong += bank_test::bits_of(y) != due.first ? 1u : 0u;
                wrong += std::memcmp(&mine.st.ic, &due.second, sizeof(mine.st.ic)) != 0 ? 1u : 0u;
                if (is_g || bare >= 0.01F) { // a k under 1/100 is no table's
                    seen += of(section_of(bare)).first != due.first ? 1u : 0u;
                }
            }
            std::printf("[ bank ] floor: of 256 ramps of %lu frames whose %s rises, the first word of %lu is under its "
                        "start, and is held there\n",
                        static_cast<unsigned long>(length), is_g ? "g" : "k", count(under));
            EXPECT_EQ(wrong, 0u) << (is_g ? "g" : "k");
            EXPECT_GT(under, 0u) << (is_g ? "g" : "k");
            EXPECT_GT(seen, 0u) << "a word under its end moves an output";
        }
    }

    TEST(ramping_bank, a_length_past_the_longest_in_a_design_written_by_hand_runs_as_the_longest) {
        using bank_t = sketch::filter_bank<float, 1, 1, 1, redesign::ramps>;
        const auto a = bank_t::from_spec(spec_at<float, 1>(place::list), 480);
        const auto b = bank_t::from_spec(spec_at<float, 1>(place::up), 480);
        ASSERT_TRUE(a.has_value() && b.has_value());
        const std::array<float, 1> x{0.5F};
        float                      y = 0;
        rig<bank_t>                r(*a);
        r.run(x.data(), 1, &y);
        r.stage.set_design(b->design().with_ramp_frames(sketch::filter_bank_max_ramp_frames + 5));
        r.run(x.data(), 1, &y);
        EXPECT_EQ(r.st.remaining, sketch::filter_bank_max_ramp_frames - 1);
    }

    // --- What a ramp does ---------------------------------------------------------------------------

    TEST(ramping_bank, a_ramp_holds_a_sharp_band_s_leap_down) {
        // The static form's worst case, a_step_under_a_tone_clicks: a band at 1 kHz under a tone at its
        // centre, Q 20 to Q 5, which a step takes 11.96 dB over.
        using bank_t      = sketch::filter_bank<double, 1, 1, 1, redesign::ramps>;
        const double f    = 1000.0 / 48000.0;
        const auto   over = [&](std::uint32_t length) {
            const auto spec_of = [&](double q) {
                return bank_t::spec_type{sketch::normalized_bands<double, 1>{{f}, {q}}, band_fit::centre};
            };
            const auto          sharp  = bank_t::from_spec(spec_of(20.0), length);
            const auto          wide   = bank_t::from_spec(spec_of(5.0), length);
            const std::size_t   before = 48012;
            const std::size_t   after  = 9600;
            std::vector<double> x(before + after);
            for (std::size_t n = 0; n < x.size(); ++n) {
                x[n] = std::sin(2.0 * static_cast<double>(bank_test::k_pi) * static_cast<double>(n % 48) / 48.0);
            }
            std::vector<double> y(x.size());
            rig<bank_t>         r(*sharp);
            r.run(x.data(), before, y.data());
            r.stage.set_design(wide->design());
            r.run(x.data() + before, after, y.data() + before);
            double peak = 0;
            for (std::size_t n = before; n < y.size(); ++n) {
                peak = std::max(peak, std::fabs(y[n]));
            }
            return plain(bank_test::db(static_cast<long double>(peak)));
        };
        const double step = over(0);
        const double mid  = over(480);
        const double slow = over(4800);
        std::printf("[ bank ] ramp: a band at 1 kHz under a tone at its centre, Q 20 to Q 5: the output rises to "
                    "%+.2f dB in a step, %+.2f over 480 frames and %+.2f over 4,800\n",
                    step, mid, slow);
        EXPECT_GT(step, 11.8);
        EXPECT_LT(mid, step);
        EXPECT_LT(slow, mid);
    }

    /// What a band moved from one centre and Q to another comes to under one tone, in decibels, through
    /// `designs` designs even in the logarithms of both, each over `length` frames: the output's envelope,
    /// from the move's first frame to a fifth of a second after its last.
    template <std::size_t Sections>
    double moved_through(double hertz, double from_q, double to_hertz, double to_q, std::size_t designs,
                         std::uint32_t length, double tone) {
        using bank_t      = sketch::filter_bank<float, 2, 1, Sections, redesign::ramps>;
        const double rate = 48000.0;
        const auto   at   = [&](double along) {
            const double f = hertz * std::pow(to_hertz / hertz, along) / rate;
            const double q = from_q * std::pow(to_q / from_q, along);
            const auto   made =
                bank_t::from_spec({{{static_cast<float>(f)}, {static_cast<float>(q)}}, band_fit::centre}, length);
            EXPECT_TRUE(made.has_value());
            return *made;
        };
        // The two channels are the tone a quarter turn apart, so their magnitude is its envelope.
        // A second before the move: with half of one the tone's own start is still 0.02 dB of what four sections give.
        const std::size_t    before = 48000;
        const std::size_t    after  = 9600;
        rig<bank_t>          r(at(0.0));
        std::array<float, 2> y{};
        double               peak = 0.0;
        for (std::size_t n = 0; n < before + designs * length + after; ++n) {
            if (n >= before && (n - before) % length == 0 && (n - before) / length < designs) {
                r.stage.set_design(
                    at(static_cast<double>((n - before) / length + 1) / static_cast<double>(designs)).design());
            }
            const double w = 2.0 * static_cast<double>(bank_test::k_pi) * tone / rate * static_cast<double>(n);
            const std::array<float, 2> x = {static_cast<float>(std::cos(w)), static_cast<float>(std::sin(w))};
            r.run(x.data(), 1, y.data());
            if (n >= before) {
                peak = std::max(peak, std::hypot(static_cast<double>(y[0]), static_cast<double>(y[1])));
            }
        }
        return plain(bank_test::db(static_cast<long double>(peak)));
    }

    // The rule for a host sets a least length for each design, whichever way the Q goes: a low band whose Q
    // rises is loud through designs a third of an octave apart where each has a buffer of 64 frames, and
    // those moves are not where each has 480.
    TEST(ramping_bank, a_rising_q_is_loud_through_designs_of_64_frames_and_not_of_480) {
        const double two   = moved_through<2>(20.0, 0.35, 20.0, 0.8819, 4, 64, 7.1);
        const double three = moved_through<3>(20.0, 0.35, 20.0, 0.8819, 4, 64, 7.3);
        const double four  = moved_through<4>(20.0, 0.35, 20.0, 0.7, 3, 64, 7.6);
        const double long2 = moved_through<2>(20.0, 0.35, 20.0, 0.8819, 4, 480, 7.1);
        const double long3 = moved_through<3>(20.0, 0.35, 20.0, 0.8819, 4, 480, 7.3);
        const double long4 = moved_through<4>(20.0, 0.35, 20.0, 0.7, 3, 480, 7.6);
        std::printf("[ bank ] ramp: a band at 20 Hz whose Q rises from 0.35, through designs a third of an octave "
                    "apart, at two, three and four sections: %+.2f, %+.2f and %+.2f dB with 64 frames each, %+.2f, "
                    "%+.2f and %+.2f with 480\n",
                    two, three, four, long2, long3, long4);
        EXPECT_NEAR(two, 7.30, 0.05);
        EXPECT_NEAR(three, 9.13, 0.05);
        EXPECT_NEAR(four, 10.58, 0.05);
        EXPECT_LT(long2, 2.6);
        EXPECT_LT(long3, 3.9);
        EXPECT_LT(long4, 4.8);
    }

} // namespace
