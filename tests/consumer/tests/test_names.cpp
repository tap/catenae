/// @file test_names.cpp
/// @brief catenae's own calls beside the outside library's functions of the same names.
//
// Copyright 2026 Timothy Place
//
// The outside library declares a function of each name catenae's templates call with a type of a
// caller's, and a call that finds one does not compile (outside/names.h). So each test forms what
// makes those calls with this library's types (a stage, a name, a container, a handler, a queue's
// item, a control's function), and that it builds is what it asks; what it runs says that the chain
// formed is the one written.

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <tuple>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/delay.h"
#include "catenae/each_band.h"
#include "catenae/feedback_delay.h"
#include "catenae/frame_clock.h"
#include "catenae/gain.h"
#include "catenae/map.h"
#include "catenae/named.h"
#include "catenae/play.h"
#include "catenae/queue.h"
#include "catenae_test/analysis.h"
#include "catenae_test/analyzer_harness.h"
#include "catenae_test/harness.h"
#include "outside/crossings.h"
#include "outside/scrub.h"
#include "outside/swell.h"
#include "outside/trim.h"

OUTSIDE_BEGIN_NAMESPACE

struct fader; ///< a name of this library's
struct tape;  ///< another

/// A container of this library's, which a span views.
template <std::size_t N>
struct samples : std::array<float, N> {};


/// A function of a sample.
struct halve {
    float operator()(float x) const noexcept {
        return 0.5f * x;
    }
};


/// A value every frame, for a key or a control.
struct constant {
    float value;

    float operator()(std::size_t) const noexcept {
        return value;
    }
};


/// A value that moves every frame and leaves [0, 1] both ways.
struct moving {
    float operator()(std::size_t i) const noexcept {
        return static_cast<float>(i % 13) * 0.125f - 0.25f;
    }
};


/// A key's clamp, none, and a control's.
struct as_given {
    float operator()(float x) const noexcept {
        return x;
    }
};


struct held_to_one {
    float operator()(float g) const noexcept {
        return g >= 0.0f ? (g <= 1.0f ? g : 1.0f) : 0.0f;
    }
};


/// What an item asks for, and the item.
struct note {
    float level;
};


struct stamped_note {
    std::uint32_t stamp;
    note          what;
};


/// A handler of this library's: it sets a level from the frame it is given on.
struct player {
    std::array<float, 8>* level;

    void operator()(const note& n, std::size_t at) const noexcept {
        for (std::size_t f = at; f < level->size(); ++f) {
            (*level)[f] = n.level;
        }
    }
};


/// A result of this library's.
struct mark {
    std::uint32_t count;
};


/// What a result of `crossings` says, as this library's own values.
struct marks_of {
    std::vector<mark> operator()(const std::array<std::uint32_t, 1>& result) const {
        return {mark{result[0]}};
    }
};


OUTSIDE_END_NAMESPACE


namespace {

    using catenae::operator|;

    template <typename C>
    std::array<float, 4> through(const C& c, const std::array<float, 4>& in) {
        catenae::memory_of<C> memory{};
        std::array<float, 4>  out{};
        c.reset(memory.state);
        c.process(memory, in, out);
        return out;
    }

    constexpr std::array<float, 4> k_in{1.0f, -1.0f, 0.5f, 0.25f};

    void expect_same(const std::array<float, 4>& a, const std::array<float, 4>& b) {
        EXPECT_EQ(std::memcmp(a.data(), b.data(), sizeof a), 0);
    }

    // Two chains joined, a longer one rechunked, and a stage found, by place, by type and by a name
    // of the library's: the parts are the ones written, in their order.
    // @relation(CAT-OUTSIDE-006, CAT-CHAIN-020, scope=function)
    TEST(outside_names, AChainsPartsAreItsOwn) {
        using level_t = catenae::gain<float, 1>;
        auto c        = (outside::trim<1>{32} | catenae::name<outside::fader>(level_t{0.5f, 0}))
                 | (catenae::map<float, 1, outside::halve>{outside::halve{}} | outside::trim<1>{64});
        expect_same(through(c, k_in), {0.125f, -0.125f, 0.0625f, 0.03125f});
        expect_same(through(catenae::with_chunk<16>(c), k_in), {0.125f, -0.125f, 0.0625f, 0.03125f});
        catenae::apply_design<1>(c, catenae::gain_design<float>{1.0f, 0});
        expect_same(through(c, k_in), {0.25f, -0.25f, 0.125f, 0.0625f});
        catenae::apply_design<outside::fader>(c, catenae::gain_design<float>{0.25f, 0});
        expect_same(through(c, k_in), {0.0625f, -0.0625f, 0.03125f, 0.015625f});
        const decltype(outside::swell<1>{} | catenae::delay<float, 1, 3>{}) of_defaults{};
        EXPECT_EQ(of_defaults.latency().nominal, 3.0f);
    }

    // A key and a control given in the library's own containers, to its stage.
    // @relation(CAT-OUTSIDE-006, CAT-CONTROL-012, scope=function)
    TEST(outside_names, AKeyAndAControlAreItsOwnContainers) {
        const auto                      c = outside::trim<1>{32} | outside::swell<1>{};
        catenae::memory_of<decltype(c)> memory{};
        const outside::samples<4>       key{{{1.0f, 1.0f, 0.5f, 2.0f}}};
        const outside::samples<4>       level{{{1.0f, 0.5f, 0.5f, 2.0f}}};
        const outside::samples<4>       in{{{1.0f, -1.0f, 0.5f, 0.25f}}};
        std::array<float, 4>            out{};
        c.reset(memory.state);
        c.process(memory, in, out, catenae::control<outside::swell<1>, catenae::unit::level>(level),
                  catenae::key<outside::swell<1>>(key));
        expect_same(out, {0.5f, -0.25f, 0.0625f, 0.25f});
    }

    // Two lines bound at a chain's reset, one inside a holder by the library's name for it.
    // @relation(CAT-OUTSIDE-006, CAT-NAMED-005, CAT-CHAIN-025, scope=function)
    TEST(outside_names, EachBackingReachesItsStage) {
        const outside::scrub_design late{4u, 1.0f, 0.0f, false};
        const auto                  c =
            catenae::name<outside::fader>(outside::scrub<1>{late})
            | catenae::name<outside::tape>(catenae::each_band_by_caller<outside::scrub<1>>{outside::scrub<1>{late}});
        catenae::memory_of<decltype(c)> memory{};
        const auto                      sizes = c.backing_sizes();
        std::vector<float>              first(sizes[0], 9.0f);
        std::vector<float>              second(sizes[1], 9.0f);
        std::array<float, 4>            out{};
        c.reset(memory.state, catenae::backing<outside::tape>(second), catenae::backing<outside::fader>(first));
        c.process(memory, k_in, out);
        expect_same(out, {0.0f, 0.0f, 1.0f, -1.0f});
    }

    // A chain that holds a line, named: its own reset, called on it const and not, takes the name.
    // @relation(CAT-OUTSIDE-006, CAT-NAMED-005, scope=function)
    TEST(outside_names, ANamedHolderIsResetByItsName) {
        const outside::scrub_design     late{4u, 1.0f, 0.0f, false};
        auto                            c = catenae::name<outside::tape>(catenae::chain(outside::scrub<1>{late}));
        catenae::memory_of<decltype(c)> memory{};
        std::vector<float>              line(c.backing_sizes()[0], 9.0f);
        std::array<float, 4>            out{};
        c.reset(memory.state, catenae::backing<outside::tape>(line));
        c.process(memory, k_in, out);
        expect_same(out, {0.0f, 1.0f, -1.0f, 0.5f});
        std::as_const(c).reset(memory, catenae::backing<outside::tape>(line));
        c.process(memory, k_in, out);
        expect_same(out, {0.0f, 1.0f, -1.0f, 0.5f});
    }

    // A stage made over one of the library's: a feedback delay whose repeats pass through its trim.
    // @relation(CAT-OUTSIDE-006, scope=function)
    TEST(outside_names, AFeedbackDelayIsMadeOverItsStage) {
        using echo_t    = catenae::feedback_delay<float, 1, catenae::delay_read::truncated, outside::trim<1>>;
        const auto made = echo_t::from_spec({}, outside::trim<1>{32});
        ASSERT_TRUE(made.has_value());
        EXPECT_EQ(made->design().longest_frames(),
                  echo_t::from_spec({}, outside::trim<1>{64})->design().longest_frames());
    }

    // Its chain played from a queue of its items, by its handler.
    // @relation(CAT-OUTSIDE-006, CAT-PLAY-001, scope=function)
    TEST(outside_names, ItsChainIsPlayedFromItsQueue) {
        using queue_t                         = catenae::queue<outside::stamped_note, 4>;
        const auto                      c     = outside::trim<1>{64} | outside::swell<1>{};
        const auto                      clock = catenae::frame_clock::from_spec({1u, 1u, 8u}).value();
        catenae::frame_clock_state      clock_state{};
        queue_t::state                  notes{};
        catenae::sources_of<queue_t>    src{&clock, &clock_state, {&notes}, 0u};
        catenae::memory_of<decltype(c)> memory{};
        std::array<float, 8>            in{};
        std::array<float, 8>            out{};
        std::array<float, 8>            key{};
        std::array<float, 8>            level{};
        in.fill(1.0f);
        key.fill(1.0f);
        c.reset(memory.state);
        ASSERT_TRUE(queue_t{}.push(notes, outside::stamped_note{std::uint32_t{0} - 5u, {0.5f}})); // frame 3
        catenae::play(c, memory, in, out, src, 0u, outside::player{&level}, catenae::key<outside::swell<1>>(key),
                      catenae::control<outside::swell<1>, catenae::unit::level>(level));
        const std::array<float, 8> expect{0.0f, 0.0f, 0.0f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f};
        EXPECT_EQ(std::memcmp(out.data(), expect.data(), sizeof out), 0);
        EXPECT_EQ(src.late, 0u);
    }

    // The stage harness over its keyed and controlled stage, driven by its functions.
    // @relation(CAT-OUTSIDE-006, CAT-OUTSIDE-001, scope=function)
    TEST(outside_names, TheHarnessDrivesItsStageByItsFunctions) {
        const outside::swell<2> stage{};
        const auto              sig = catenae_test::signals(outside::constant{0.5f}, outside::moving{});
        EXPECT_TRUE(catenae_test::reset_ignores_storage(stage, 300, sig));
        EXPECT_TRUE(catenae_test::counts_are_exact(stage, 300, sig));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(stage, true, 64, sig));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(stage, 300, sig));
        const auto steady = catenae_test::signals(outside::constant{1.0f}, outside::constant{0.5f});
        EXPECT_TRUE(catenae_test::steady_control_is_its_design(stage, steady, outside::trim<2>{32}, 0.0));
        const auto rest = catenae_test::signals(outside::constant{0.0f}, outside::constant{1.0f});
        EXPECT_TRUE(catenae_test::held_is_run_repeating(stage, sig, rest));
        const std::tuple<outside::as_given, outside::held_to_one> clamps{};
        EXPECT_TRUE(catenae_test::wild_control_is_clamped(stage, sig, clamps));
        using state         = outside::swell<2>::state;
        const auto to_quiet = [](const outside::swell<2>&, state& st) noexcept { st.level = 0.0f; };
        EXPECT_TRUE(catenae_test::events_are_exact_at_a_split(stage, std::make_tuple(to_quiet), sig));
    }

    // The analyzer's harness with a reader of its own, and results of its own compared.
    // @relation(CAT-OUTSIDE-006, CAT-OUTSIDE-004, scope=function)
    TEST(outside_names, TheAnalyzersHarnessReadsItsResults) {
        const outside::crossings<1, 32> analyzer{};
        EXPECT_TRUE(catenae_test::results_ignore_storage(analyzer, 12, outside::marks_of{}));
        EXPECT_TRUE(catenae_test::results_complete_each_hop(analyzer));
        EXPECT_TRUE(catenae_test::reading_changes_nothing(analyzer));
        EXPECT_TRUE(catenae_test::splitting_gives_the_same_results(analyzer, 12, outside::marks_of{}));
        const std::vector<outside::mark> marks{{1u}, {2u}};
        EXPECT_TRUE(catenae_test::same_results(marks, marks));
    }

    // An instrument given a container of its own.
    // @relation(CAT-OUTSIDE-006, scope=function)
    TEST(outside_names, AnInstrumentReadsItsContainer) {
        outside::samples<64> tone{};
        for (std::size_t i = 0; i < tone.size(); ++i) {
            tone[i] = (i % 4 == 1) ? 0.5f : ((i % 4 == 3) ? -0.5f : 0.0f);
        }
        EXPECT_NEAR(catenae_test::analysis::fit_sine(tone, 0.25).amplitude, 0.5, 1e-6);
        EXPECT_NEAR(catenae_test::analysis::fit_sine_tracked(tone, 0.25).amplitude, 0.5, 1e-6);
    }

    // The instrument that fits a comb of tones, given a container of its own: three tones as float
    // holds them, read to float's quantisation.
    // @relation(CAT-OUTSIDE-006, scope=function)
    TEST(outside_names, ACombsInstrumentReadsItsContainer) {
        namespace an                      = catenae_test::analysis;
        const an::tone_comb          comb = an::tone_comb::pink(3, 1000.0, 8000.0, 0.5);
        static outside::samples<512> tail{};
        for (std::size_t i = 0; i < tail.size(); ++i) {
            tail[i] = static_cast<float>(comb.sample_at(i, 48000.0));
        }
        EXPECT_GT(an::program_weighted_snr_db(tail, comb, 48000.0), 90.0);
    }

} // namespace
