/// @file test_steady.cpp
/// @brief steady<>'s contract (include/catenae/steady.h).
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/check.h"
#include "catenae/gain.h"
#include "catenae/interleave.h"
#include "catenae/mix.h"
#include "catenae/multitap.h"
#include "catenae/named.h"
#include "catenae/octaves_to_frequency.h"
#include "catenae/parallel.h"
#include "catenae/steady.h"
#include "catenae/unpack.h"
#include "catenae/wire.h"
#include "catenae_fixtures/controlled.h"
#include "catenae_fixtures/stages.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/harness.h"

namespace {

    using catenae::chain;
    using catenae::ratio;
    using catenae::steady;
    using catenae::operator|;
    using catenae_fixtures::down2_first;
    using catenae_fixtures::down2_last;
    using catenae_fixtures::segmented_stage;
    using catenae_fixtures::up2_toy;

    constexpr bool same_terms(ratio a, ratio b) noexcept {
        return a.up == b.up && a.down == b.down;
    }

    // The chains the plan names (C1): input groups that do not nest, one that leads, one that trails.
    constexpr auto k_96_128  = segmented_stage<1, 96>{} | segmented_stage<1, 128>{};
    constexpr auto k_480_512 = segmented_stage<1, 480>{} | segmented_stage<1, 512>{};
    constexpr auto k_7_5     = segmented_stage<1, 7>{} | segmented_stage<1, 5>{};
    constexpr auto k_leads   = down2_first<1>{} | up2_toy<1>{};
    constexpr auto k_trails  = down2_last<1>{} | up2_toy<1>{};
    using nest_96_128        = std::remove_const_t<decltype(k_96_128)>;
    using nest_480_512       = std::remove_const_t<decltype(k_480_512)>;
    using nest_7_5           = std::remove_const_t<decltype(k_7_5)>;
    using leads              = std::remove_const_t<decltype(k_leads)>;
    using trails             = std::remove_const_t<decltype(k_trails)>;

    /// A pattern of calls: the first call's frames, then the size every later call has.
    struct pattern {
        std::size_t first;
        std::size_t then;
    };

    /// Runs a chain over `in`, from reset, in calls of the pattern (the last call shorter).
    template <typename C>
    std::vector<float> run_pattern(const C& c, const std::vector<float>& in, pattern calls) {
        constexpr std::size_t in_ch  = C::input_port::values_per_frame;
        constexpr std::size_t out_ch = C::output_port::values_per_frame;
        auto                  m      = std::make_unique<catenae::memory_of<C>>();
        c.reset(m->state);
        std::vector<float> out;
        const std::size_t  frames = in.size() / in_ch;
        std::size_t        call   = calls.first;
        for (std::size_t at = 0; at < frames; at += call, call = calls.then) {
            const std::size_t  n = std::min(call, frames - at);
            std::vector<float> part(C::max_outputs_for(n) * out_ch);
            const std::size_t  made = c.process(*m, catenae::span<const float>(in.data() + at * in_ch, n * in_ch),
                                                catenae::span<float>(part));
            out.insert(out.end(), part.begin(), part.begin() + static_cast<std::ptrdiff_t>(made * out_ch));
        }
        return out;
    }

    std::vector<float> ramp_input(std::size_t values) {
        std::vector<float> in(values);
        for (std::size_t i = 0; i < values; ++i) {
            in[i] = static_cast<float>(i % 97) * 0.01f - 0.4f + 0.001f * static_cast<float>(i % 13);
        }
        return in;
    }

    /// The wrapped form's output is the bare form's after `delay` frames of silence, bit for
    /// bit, and n frames for n, in each pattern of calls.
    template <typename Inner>
    ::testing::AssertionResult reproduces_at_its_delay(const Inner& inner, std::size_t frames) {
        constexpr std::size_t ch       = Inner::output_port::values_per_frame;
        const auto            wrapped  = chain(steady<Inner>{inner});
        const std::size_t     delay    = steady<Inner>::added_latency_frames;
        const auto            in       = ramp_input(frames * Inner::input_port::values_per_frame);
        const auto            straight = run_pattern(chain(inner), in, pattern{frames, frames});
        for (const pattern calls :
             {pattern{37, 64}, pattern{1, 1}, pattern{64, 64}, pattern{5, 128}, pattern{63, 1000}}) {
            const auto out = run_pattern(wrapped, in, calls);
            if (out.size() != frames * ch) {
                return ::testing::AssertionFailure()
                       << "calls of " << calls.first << " then " << calls.then << ": " << out.size() / ch << " frames";
            }
            for (std::size_t i = 0; i < out.size(); ++i) {
                const std::size_t frame = i / ch;
                if (frame >= delay && i - delay * ch >= straight.size()) {
                    break; // beyond what the straight run wrote
                }
                const float owed = frame < delay ? 0.0f : straight[i - delay * ch];
                if (!catenae::detail::same_bits(out[i], owed)) {
                    return ::testing::AssertionFailure()
                           << "calls of " << calls.first << " then " << calls.then << ": value " << i << " differs";
                }
            }
        }
        return ::testing::AssertionSuccess();
    }

    // @relation(CAT-STEADY-001, scope=function)
    TEST(steady, IsFrameSynchronousAroundAnyOneToOne) {
        using wrapped = steady<nest_96_128>;
        static_assert(wrapped::input_group == 1 && wrapped::output_quantum == 1
                          && same_terms(wrapped::max_shortfall, ratio{0, 1})
                          && same_terms(wrapped::max_lead, ratio{0, 1}),
                      "frame by frame, never behind or ahead");
        static_assert(catenae::stage_traits<wrapped>::is_frame_synchronous, "the traits derive it");
        static_assert(decltype(chain(wrapped{k_96_128}))::is_frame_synchronous, "and so does a chain of it");
        static_assert(!nest_96_128::is_frame_synchronous, "the bare form is not");
        static_assert(std::is_same<decltype(steady{segmented_stage<1, 8>{}}), steady<segmented_stage<1, 8>>>::value,
                      "steady{c} wraps c");
        EXPECT_TRUE(catenae_test::counts_are_exact(wrapped{k_96_128}));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(wrapped{k_96_128}, true));
    }

    // @relation(CAT-STEADY-002, scope=function)
    TEST(steady, PrimesByTheShortfall) {
        static_assert(steady<segmented_stage<1, 128>>::added_latency_frames == 127, "a 128-frame block: 127");
        static_assert(steady<nest_96_128>::added_latency_frames == 191, "96 before 128: 191");
        static_assert(steady<nest_480_512>::added_latency_frames == 959, "480 before 512: 959");
        static_assert(steady<nest_7_5>::added_latency_frames == 10, "7 before 5: 10");
        static_assert(steady<trails>::added_latency_frames == 1, "a chain that trails by a frame: 1");
        static_assert(steady<leads>::added_latency_frames == 0, "a chain that only leads: none");
        SUCCEED();
    }

    // Input groups that do not nest.
    // @relation(CAT-STEADY-002, scope=function)
    TEST(steady, ReproducesNonNestingBlocksAtItsDelay) {
        EXPECT_TRUE(reproduces_at_its_delay(k_96_128, 3000));
        EXPECT_TRUE(reproduces_at_its_delay(k_480_512, 6000));
        EXPECT_TRUE(reproduces_at_its_delay(k_7_5, 1000));
        EXPECT_TRUE(reproduces_at_its_delay(segmented_stage<2, 128>{}, 1500));
    }

    // A chain that leads and one that trails.
    // @relation(CAT-STEADY-002, scope=function)
    TEST(steady, ReproducesLeadingAndTrailingChainsAtItsDelay) {
        EXPECT_TRUE(reproduces_at_its_delay(k_leads, 1001));
        EXPECT_TRUE(reproduces_at_its_delay(k_trails, 1001));
    }

    // Regions whose input and output are not one port type: from one channel to two, and from two to
    // one. The output's frame is the wider in the one and the narrower in the other.
    constexpr auto k_widens  = segmented_stage<1, 128>{} | catenae::mix<float, 1, 2>{{0.5f, -0.25f}, 0};
    constexpr auto k_narrows = segmented_stage<2, 96>{} | catenae::mix<float, 2, 1>{{0.5f, 0.25f}, 0};
    using widens             = std::remove_const_t<decltype(k_widens)>;
    using narrows            = std::remove_const_t<decltype(k_narrows)>;

    // Two channels in and out by either layout, and by one of each.
    constexpr auto k_to_planar   = segmented_stage<2, 32>{} | catenae::deinterleave<float, 2>{};
    constexpr auto k_from_planar = catenae::interleave<float, 2>{} | segmented_stage<2, 32>{};
    constexpr auto k_planar      = k_from_planar | catenae::deinterleave<float, 2>{};

    template <typename T>
    constexpr bool k_in_place = catenae::stage_traits<T>::is_in_place;

    // Fails if it is in place whatever its ports are, or never.
    // @relation(CAT-STEADY-001, scope=function)
    TEST(steady, IsInPlaceWhereItsPortsAreOneType) {
        using bytes  = catenae::unpack<catenae::wire::s24le_packed, 2>;
        using octave = catenae::octaves_to_frequency<float>;
        static_assert(k_in_place<steady<segmented_stage<2, 128>>> && k_in_place<steady<nest_96_128>>,
                      "one port type, interleaved: in place");
        static_assert(k_in_place<decltype(steady(k_planar))>, "one port type, planar: in place");
        static_assert(!k_in_place<steady<widens>> && !k_in_place<steady<narrows>>, "another channel count: not");
        static_assert(!k_in_place<decltype(steady(k_to_planar))> && !k_in_place<decltype(steady(k_from_planar))>,
                      "another layout: not");
        static_assert(!k_in_place<steady<bytes>>, "bytes to samples: not");
        static_assert(!k_in_place<steady<octave>>, "octaves to a frequency, one format and two units: not");
        static_assert(!k_in_place<steady<catenae::multitap<float, 1, 3>>>, "three taps of one channel: not");
        static_assert(!decltype(chain(steady(k_widens)))::is_in_place, "nor is a chain of one in place");
        static_assert(std::is_same<steady<widens>::input_port, catenae::port<float, 1>>::value
                          && std::is_same<steady<widens>::output_port, catenae::port<float, 2>>::value,
                      "its ports are the configuration's");
        SUCCEED();
    }

    // In calls of up to 1000 frames, past the chunk of 64, the output apart from the input, where a
    // frame of the output is wider than the input's, narrower, or of another layout.
    // @relation(CAT-STEADY-001, CAT-STEADY-002, scope=function)
    TEST(steady, ReproducesARegionWhosePortsDiffer) {
        EXPECT_TRUE(reproduces_at_its_delay(k_widens, 3000));
        EXPECT_TRUE(reproduces_at_its_delay(k_narrows, 3000));
        // Through the planar layout and back is the interleaved segmented stage in steady<>.
        const auto in = ramp_input(2 * 1000);
        EXPECT_EQ(run_pattern(steady(k_to_planar) | catenae::interleave<float, 2>{}, in, pattern{37, 100}),
                  run_pattern(chain(steady(segmented_stage<2, 32>{})), in, pattern{64, 64}));
    }

    /// The generic tests that drive a stage from its reset, with its controls' signals.
    template <typename Stage, typename... Signals>
    void passes_the_generic_tests(const Stage& stage, const Signals&... sig) {
        EXPECT_TRUE(catenae_test::reset_ignores_storage(stage, 700, sig...));
        EXPECT_TRUE(catenae_test::counts_are_exact(stage, 1000, sig...));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(stage, 1000, sig...));
    }

    // @relation(CAT-STEADY-001, CAT-STAGE-009, CAT-STAGE-010, CAT-STAGE-012, scope=function)
    TEST(steady, PassesTheGenericTestsWherePortsDiffer) {
        // Alone, between stages in place, and one after the other.
        passes_the_generic_tests(steady(k_widens));
        passes_the_generic_tests(catenae::gain<float, 1>{0.5f, 0} | steady(k_widens)
                                 | catenae::gain<float, 2>{0.5f, 0});
        passes_the_generic_tests(steady(k_widens) | steady(k_narrows));
        // The layouts: to planar and from it, each beside its other half, and planar both ways.
        passes_the_generic_tests(steady(k_to_planar) | catenae::interleave<float, 2>{});
        passes_the_generic_tests(catenae::deinterleave<float, 2>{} | steady(k_from_planar));
        passes_the_generic_tests(catenae::deinterleave<float, 2>{} | steady(k_planar)
                                 | catenae::interleave<float, 2>{});
        // Bytes to samples, and a control of one unit to a control of another.
        passes_the_generic_tests(steady(catenae::unpack<catenae::wire::s24le_packed, 2>{}));
        passes_the_generic_tests(steady(catenae::octaves_to_frequency<float>{}));
        // Over an arm of parallel<> that widens, two channels to three.
        passes_the_generic_tests(steady(chain(catenae::parallel(steady(k_widens), catenae::gain<float, 1>{1.0f, 0}))));
    }

    // @relation(CAT-STEADY-001, CAT-STEADY-006, scope=function)
    TEST(steady, HandsAControlOnWherePortsDiffer) {
        const auto level = [](std::size_t i) { return 0.01f * static_cast<float>(i % 100); };
        passes_the_generic_tests(steady(catenae_fixtures::swept<1>{} | segmented_stage<1, 48>{}
                                        | catenae::mix<float, 1, 2>{{1.0f, 0.5f}, 0}),
                                 catenae_test::signals(level));
    }

    // @relation(CAT-STAGE-009, CAT-STAGE-010, CAT-STAGE-011, CAT-STAGE-012, scope=function)
    TEST(steady, PassesTheGenericTests) {
        const steady<segmented_stage<2, 24>> blocks{segmented_stage<2, 24>{}};
        EXPECT_TRUE(catenae_test::reset_ignores_storage(blocks));
        EXPECT_TRUE(catenae_test::counts_are_exact(blocks));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(blocks, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(blocks));
        const steady<trails> trailing{k_trails};
        EXPECT_TRUE(catenae_test::reset_ignores_storage(trailing));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(trailing));
        const auto in_a_chain = steady<nest_7_5>{k_7_5} | catenae::gain<float, 1>{0.5f, 0};
        EXPECT_TRUE(catenae_test::reset_ignores_storage(in_a_chain));
        EXPECT_TRUE(catenae_test::counts_are_exact(in_a_chain));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(in_a_chain));
    }

    // @relation(CAT-STEADY-003, scope=function)
    TEST(steady, LatencyAndTailsAddThePriming) {
        using wrapped_block = steady<segmented_stage<1, 128>>;
        static_assert(wrapped_block::has_exact_latency && same_terms(wrapped_block::exact_latency, ratio{127, 1}),
                      "the block's 0 and 127 frames of priming");
        static_assert(same_terms(trails::exact_latency, ratio{3, 2}), "the bare chain's");
        static_assert(same_terms(steady<trails>::exact_latency, ratio{5, 2}), "and the priming's frame");
        const wrapped_block w{segmented_stage<1, 128>{}};
        EXPECT_EQ(w.latency().nominal, 127.0f);
        EXPECT_EQ(w.latency().deviation, 0.0f);
        EXPECT_EQ(w.tail_frames(), 127u + 127u);
        EXPECT_EQ(w.practical_tail_frames(), 127u + 127u);
        EXPECT_EQ(w.flush_residue(), 0.0f);

        // Fed its whole tail of zeros, the wrapped form has written everything the bare form
        // writes when fed its own: nothing is left in the FIFO.
        const std::vector<float> in      = ramp_input(300);
        std::vector<float>       padded  = in;
        std::vector<float>       wpadded = in;
        padded.resize(in.size() + segmented_stage<1, 128>{}.tail_frames(), 0.0f);
        wpadded.resize(in.size() + w.tail_frames(), 0.0f);
        const auto bare = run_pattern(chain(segmented_stage<1, 128>{}), padded, pattern{64, 64});
        const auto out  = run_pattern(chain(w), wpadded, pattern{64, 64});
        ASSERT_EQ(out.size(), wpadded.size());
        ASSERT_GE(out.size(), 127u + bare.size());
        for (std::size_t i = 0; i < bare.size(); ++i) {
            ASSERT_TRUE(catenae::detail::same_bits(out[127 + i], bare[i])) << i;
        }

        // A chain that leads writes a frame ahead, which waits in the FIFO: its tail is one frame
        // though the chain's own is none. 301 frames make 302; fed one zero, all 302 are out.
        const steady<leads> l{k_leads};
        EXPECT_EQ(k_leads.tail_frames(), 0u);
        EXPECT_EQ(l.tail_frames(), 1u);
        const std::vector<float> odd     = ramp_input(301);
        std::vector<float>       odd_fed = odd;
        odd_fed.resize(302, 0.0f);
        const auto ahead = run_pattern(chain(k_leads), odd, pattern{301, 301});
        const auto all   = run_pattern(chain(l), odd_fed, pattern{64, 64});
        ASSERT_EQ(ahead.size(), 302u);
        ASSERT_EQ(all.size(), 302u);
        for (std::size_t i = 0; i < ahead.size(); ++i) {
            ASSERT_TRUE(catenae::detail::same_bits(all[i], ahead[i])) << i;
        }
    }

    // A segmented stage of 128 frames in calls of one frame: every call writes its frame, but the
    // configuration writes its whole group in the one call that completes it and nothing in the
    // 127 before, so that call does the group's work.
    // @relation(CAT-STEADY-005, scope=function)
    TEST(steady, EvensOutTheFramesNotTheWork) {
        using wrapped = steady<segmented_stage<1, 128>>;
        const wrapped w{segmented_stage<1, 128>{}};
        auto          st = std::make_unique<wrapped::state>();
        auto          ws = std::make_unique<wrapped::workspace>();
        w.reset(*st);
        const std::vector<float> in = ramp_input(3 * 128);
        for (std::size_t f = 0; f < in.size(); ++f) {
            const std::size_t before = st->held;
            float             out    = 0.0f;
            ASSERT_EQ(w.run(*st, *ws, catenae::span<const float>(&in[f], 1), catenae::span<float>(&out, 1)), 1u);
            // What joined the FIFO in this call, one frame having left it.
            const std::size_t written = st->held + std::size_t{1} - before;
            EXPECT_EQ(written, f % 128 == 127 ? 128u : 0u) << f;
        }
    }

    /// A 1:1 stage that says it never trails and does: the FIFO, primed by nothing, runs short.
    struct trails_unannounced : segmented_stage<1, 8> {
        static constexpr ratio max_shortfall{0, 1};
    };

    /// A 1:1 stage that says it never leads, and gains a frame on every call: the FIFO runs over.
    struct gains_a_frame : segmented_stage<1, 1> {
        std::size_t run(state& st, workspace& ws, catenae::span<const float> in,
                        catenae::span<float> out) const noexcept {
            const std::size_t made = segmented_stage<1, 1>::run(st, ws, in, out);
            out[made]              = made > 0 ? out[made - 1] : 0.0f;
            return made + 1;
        }

        static constexpr std::size_t max_outputs_for(std::size_t n) noexcept {
            return n + 1;
        }
    };

} // namespace


namespace catenae {

    template <>
    struct is_stage<trails_unannounced> : std::true_type {};

    template <>
    struct is_stage<gains_a_frame> : std::true_type {};

} // namespace catenae


namespace {

    // @relation(CAT-STEADY-004, scope=function)
    TEST(steady, TheFifoNeverRunsShortOrOver) {
        // Every pattern the reproduction tests run passes the audit-level checks...
        CATENAE_EXPECT_NO_CHECK(EXPECT_TRUE(reproduces_at_its_delay(k_96_128, 1000)));
        CATENAE_EXPECT_NO_CHECK(EXPECT_TRUE(reproduces_at_its_delay(k_leads, 301)));
        CATENAE_EXPECT_NO_CHECK(EXPECT_TRUE(reproduces_at_its_delay(k_trails, 301)));
        // ...and a configuration whose numbers are wrong is caught there. The memory is made
        // outside the trapped call, which leaves by a jump.
        if constexpr (catenae::detail::k_audit_level) {
            const std::vector<float> in = ramp_input(128);
            std::vector<float>       out(128);

            const auto short_one = chain(steady<trails_unannounced>{trails_unannounced{}});
            auto       short_mem = std::make_unique<catenae::memory_of<decltype(short_one)>>();
            short_one.reset(short_mem->state);
            CATENAE_EXPECT_CHECK(catenae::check::fifo_short, static_cast<void>(short_one.process(
                                                                 *short_mem, catenae::span<const float>(in.data(), 4),
                                                                 catenae::span<float>(out.data(), 4))));

            const auto over_one = chain(steady<gains_a_frame>{gains_a_frame{}});
            auto       over_mem = std::make_unique<catenae::memory_of<decltype(over_one)>>();
            over_one.reset(over_mem->state);
            CATENAE_EXPECT_CHECK(catenae::check::fifo_over,
                                 static_cast<void>(over_one.process(*over_mem, catenae::span<const float>(in),
                                                                    catenae::span<float>(out))));
        }
    }

    // steady<> is as large as what it wraps, and exempt from a stage's size where that is: here a chain of
    // two matrices of 484 bytes ahead of a segmented stage.
    // @relation(CAT-STAGE-007, scope=function)
    TEST(steady, FollowsWhatItWrapsInSize) {
        using narrower = catenae::mix<float, 15, 8>;
        using wider    = catenae::mix<float, 8, 15>;
        using region   = catenae::chain<wider, narrower, segmented_stage<8, 4>>;
        static_assert(sizeof(steady<region>) > catenae::max_configuration_bytes, "past a stage's size");
        static_assert(catenae::is_size_exempt<steady<region>>::value && !catenae::is_chain<steady<region>>::value,
                      "exempt as its chain is, and no chain");
        static_assert(catenae::is_size_exempt<catenae::named<struct region_name, steady<region>>>::value,
                      "with a name, the same");
        // parallel is exempt and is no chain, so what steady asks of its stage is the size and not the chain.
        using arms = catenae::parallel<wider, wider>;
        static_assert(sizeof(steady<arms>) > catenae::max_configuration_bytes && !catenae::is_chain<arms>::value,
                      "around parallel, past a stage's size and no chain");
        static_assert(catenae::is_size_exempt<steady<arms>>::value
                          && catenae::stage_traits<steady<arms>>::input_port::channels == 16,
                      "exempt as parallel is, and a stage");
        static_assert(!catenae::is_size_exempt<steady<segmented_stage<1, 4>>>::value,
                      "around a single stage it is held to it");
        std::array<float, 8 * 15> gains{};
        for (std::size_t i = 0; i < gains.size(); ++i) {
            gains[i] = static_cast<float>(i) * 0.01f - 0.5f;
        }
        const steady<region> held{region{wider(gains, 0), narrower(gains, 0), segmented_stage<8, 4>{}}};
        EXPECT_TRUE(catenae_test::counts_are_exact(held));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(held));
    }

} // namespace
