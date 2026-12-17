/// @file test_backing.cpp
/// @brief A stage's backing, the chain's reset that binds it, its checks and the holders that carry
/// it (include/catenae/stage_traits.h, chain.h, steady.h, parallel.h, named.h;
/// docs/contracts/stage.md and chain.md).
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae/parallel.h"
#include "catenae/steady.h"
#include "catenae_fixtures/backed.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/harness.h"

namespace {

    using catenae_fixtures::lagged;
    using catenae_fixtures::lagged_design;

    using lag2 = lagged<float, 2>;
    using lag1 = lagged<float, 1>;

    struct slap {};
    struct echo {};
    struct group {};

    /// Frames of `ch` channels, each value distinct and none zero.
    std::vector<float> input(std::size_t frames, std::size_t ch) {
        std::vector<float> in(frames * ch);
        for (std::size_t i = 0; i < in.size(); ++i) {
            in[i] = 1.0f + static_cast<float>(i % 977) * 0.001f;
        }
        return in;
    }

    /// `x` delayed by `d` frames of `ch` channels, each value times `g`, the frames before it 0;
    /// from frame `change` on, delayed by `later` frames.
    std::vector<float> delayed(const std::vector<float>& x, std::size_t ch, std::size_t d, float g = 1.0f,
                               std::size_t change = ~std::size_t{0}, std::size_t later = 0) {
        std::vector<float> y(x.size(), 0.0f);
        const std::size_t  frames = x.size() / ch;
        for (std::size_t f = 0; f < frames; ++f) {
            const std::size_t lag = f >= change ? later : d;
            for (std::size_t c = 0; c < ch; ++c) {
                y[(f * ch) + c] = f >= lag ? x[((f - lag) * ch) + c] * g : 0.0f;
            }
        }
        return y;
    }

    /// The signal through a chain reset with `bs`, in calls of `chunk` frames, `retune` applied
    /// to the chain before frame `change`.
    template <typename Chain, typename Retune, typename... Bs>
    std::vector<float> through(const Chain& c0, Retune retune, std::size_t change, const std::vector<float>& in,
                               std::size_t ch, std::size_t chunk, const Bs&... bs) {
        auto c = c0;
        auto m = std::make_unique<catenae::memory_of<decltype(c)>>();
        c.reset(m->state, bs...);
        std::vector<float> out(in.size());
        const std::size_t  frames = in.size() / ch;
        for (std::size_t done = 0; done < frames; done += chunk) {
            if (done == change) {
                retune(c);
            }
            const std::size_t n = std::min(chunk, frames - done);
            static_cast<void>(c.process(*m, catenae::span<const float>(in.data() + (done * ch), n * ch),
                                        catenae::span<float>(out.data() + (done * ch), n * ch)));
        }
        return out;
    }

    bool same_bits(const std::vector<float>& a, const std::vector<float>& b) {
        return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0;
    }

    /// Whether two values are the same bits: the battery compares no float with ==.
    bool same(float a, float b) {
        return std::memcmp(&a, &b, sizeof(float)) == 0;
    }

    constexpr auto no_change = [](auto&) {};


    // @relation(CAT-STAGE-025, scope=function)
    TEST(backing, TheTraitsPublishEachBacking) {
        using traits = catenae::stage_traits<lag2>;
        static_assert(traits::has_backing && traits::owns_backing, "its own");
        static_assert(std::is_same<traits::backings, catenae::backing_list<catenae::backing_at<lag2, float>>>::value,
                      "one entry, of its values");
        using gain_traits = catenae::stage_traits<catenae::gain<float, 2>>;
        static_assert(!gain_traits::has_backing && !gain_traits::owns_backing && gain_traits::backings::size == 0,
                      "none");
        using two          = decltype(catenae::name<slap>(lag2{}) | catenae::name<echo>(lag2{}));
        using chain_traits = catenae::stage_traits<two>;
        static_assert(chain_traits::has_backing && !chain_traits::owns_backing && chain_traits::backings::size == 2,
                      "a holder's members'");
        EXPECT_EQ(lag2(lagged_design{3, 10}).backing_size(), 22u);
    }


    // @relation(CAT-CHAIN-025, scope=function)
    TEST(backing, AChainGivesEachStageItsBacking) {
        const lagged_design a{480, 1000};
        const auto          x = input(4096, 2);
        const auto          c = catenae::gain<float, 2>(0.5f, 0) | lag2(a);
        std::vector<float>  line(lag2(a).backing_size());
        // By the stage's type, and over one instance's memory.
        EXPECT_TRUE(
            same_bits(through(c, no_change, 0, x, 2, 100, catenae::backing<lag2>(line)), delayed(x, 2, 480, 0.5f)));
        auto m = std::make_unique<catenae::memory_of<decltype(c)>>();
        c.reset(*m, catenae::backing<lag2>(line));
        std::vector<float> out(x.size());
        static_cast<void>(c.process(*m, catenae::span<const float>(x), catenae::span<float>(out)));
        EXPECT_TRUE(same_bits(out, delayed(x, 2, 480, 0.5f)));
        // By a name, in a chain of its own chunk, called in pieces of 37, a new time from frame 1110.
        const auto named = catenae::with_chunk<16>(catenae::name<slap>(lag2(a)));
        const auto got   = through(
            named, [](auto& k) { catenae::stage<slap>(k).set_design(lagged_design{100, 1000}); }, 1110, x, 2, 37,
            catenae::backing<slap>(line));
        EXPECT_TRUE(same_bits(got, delayed(x, 2, 480, 1.0f, 1110, 100)));
    }


    // @relation(CAT-CHAIN-025, scope=function)
    TEST(backing, TwoBackingsAreGivenInEitherOrder) {
        const auto         x = input(4096, 2);
        const auto         c = catenae::name<slap>(lag2({300, 400})) | catenae::name<echo>(lag2({70, 90}));
        std::vector<float> l1(lag2({300, 400}).backing_size());
        std::vector<float> l2(lag2({70, 90}).backing_size());
        const auto         want = delayed(x, 2, 370);
        EXPECT_TRUE(same_bits(
            through(c, no_change, 0, x, 2, 64, catenae::backing<slap>(l1), catenae::backing<echo>(l2)), want));
        EXPECT_TRUE(same_bits(
            through(c, no_change, 0, x, 2, 64, catenae::backing<echo>(l2), catenae::backing<slap>(l1)), want));
    }


    // @relation(CAT-CHAIN-025, scope=function)
    TEST(backing, ALongerBackingIsUsedFromItsFirstValue) {
        const lagged_design a{480, 1000};
        const auto          x    = input(4096, 2);
        const std::size_t   size = lag2(a).backing_size();
        std::vector<float>  line(size + 10, 7.0f);
        EXPECT_TRUE(same_bits(through(catenae::chain(lag2(a)), no_change, 0, x, 2, 64, catenae::backing<lag2>(line)),
                              delayed(x, 2, 480)));
        EXPECT_TRUE(std::all_of(line.begin() + static_cast<std::ptrdiff_t>(size), line.end(),
                                [](float v) { return same(v, 7.0f); }));
        // A span given by value views the caller's values, and is taken.
        std::vector<float> other(size);
        EXPECT_TRUE(same_bits(through(catenae::chain(lag2(a)), no_change, 0, x, 2, 64,
                                      catenae::backing<lag2>(catenae::span<float>(other))),
                              delayed(x, 2, 480)));
    }


    // @relation(CAT-CHAIN-031, scope=function)
    TEST(backing, TheHoldersCarryIt) {
        const lagged_design a{480, 1000};
        const auto          x2 = input(4096, 2);
        // Inside steady<>, its design changed through it.
        {
            const auto         c = catenae::chain(catenae::steady<lag2>(lag2(a)));
            std::vector<float> line(lag2(a).backing_size());
            const auto         got = through(
                c, [](auto& k) { catenae::stage<0>(k).inner().set_design(lagged_design{100, 1000}); }, 1000, x2, 2, 50,
                catenae::backing<lag2>(line));
            EXPECT_TRUE(same_bits(got, delayed(x2, 2, 480, 1.0f, 1000, 100)));
        }
        // On one arm of parallel<>, a gain on the other.
        {
            const auto x3 = input(4096, 3);
            const auto p  = catenae::parallel<lag1, catenae::gain<float, 2>, catenae::align::by_caller>(
                lag1(a), catenae::gain<float, 2>(0.25f, 0));
            std::vector<float> line(lag1(a).backing_size());
            const auto         got = through(catenae::chain(p), no_change, 0, x3, 3, 64, catenae::backing<lag1>(line));
            bool               ok  = true;
            for (std::size_t f = 0; f < 4096; ++f) {
                const float lagged_a = f >= 480 ? x3[(f - 480) * 3] : 0.0f;
                ok = ok && same(got[f * 3], lagged_a) && same(got[(f * 3) + 1], 0.25f * x3[(f * 3) + 1])
                     && same(got[(f * 3) + 2], 0.25f * x3[(f * 3) + 2]);
            }
            EXPECT_TRUE(ok);
        }
        // A chain holding a named chain that holds it: chain(inner) would flatten.
        {
            const auto inner = catenae::gain<float, 2>(0.5f, 0) | catenae::name<slap>(lag2(a));
            const auto c     = catenae::name<group>(inner) | catenae::gain<float, 2>(1.0f, 0);
            static_assert(
                catenae::is_chain<std::remove_const_t<std::remove_reference_t<decltype(c.stage<0>())>>>::value,
                "the inner chain is the outer chain's first stage");
            std::vector<float> line(lag2(a).backing_size());
            EXPECT_TRUE(same_bits(through(c, no_change, 0, x2, 2, 64, catenae::backing<slap>(line)),
                                  delayed(x2, 2, 480, 0.5f)));
        }
    }


    // @relation(CAT-CHAIN-025, scope=function)
    TEST(backing, AFlushRunsTheTailThroughTheLine) {
        const auto         c = catenae::chain(lag2({480, 1000}));
        auto               m = std::make_unique<catenae::memory_of<decltype(c)>>();
        std::vector<float> line(c.backing_sizes()[0]);
        c.reset(*m, catenae::backing<lag2>(line));
        std::array<float, 2> one{1.0f, 1.0f};
        std::array<float, 2> out{};
        static_cast<void>(c.process(*m, catenae::span<const float>(one), catenae::span<float>(out)));
        ASSERT_EQ(c.tail_frames(), 480u);
        std::vector<float> rest(2 * 490);
        const std::size_t  written = c.flush(*m, catenae::span<float>(rest));
        ASSERT_EQ(written, 480u);
        for (std::size_t f = 0; f < written; ++f) {
            EXPECT_TRUE(same(rest[f * 2], f == 479 ? 1.0f : 0.0f)) << f;
        }
    }


    // @relation(CAT-CHAIN-030, scope=function)
    TEST(backing, TheChainGivesEachBackingsSize) {
        const lagged_design a{480, 1000};
        const lagged_design d{100, 333};
        const auto          c = catenae::gain<float, 2>(0.5f, 0) | catenae::name<slap>(lag2(a))
                       | catenae::steady<catenae::named<echo, lag2>>(catenae::name<echo>(lag2(d)));
        const auto sizes = c.backing_sizes();
        static_assert(std::is_same<std::remove_const_t<decltype(sizes)>, std::array<std::size_t, 2>>::value,
                      "one entry for each backing");
        EXPECT_EQ(sizes[0], 2002u);
        EXPECT_EQ(sizes[1], 668u);
        std::vector<float> s0(sizes[0]);
        std::vector<float> s1(sizes[1]);
        const auto         x = input(2048, 2);
        EXPECT_TRUE(
            same_bits(through(c, no_change, 0, x, 2, 64, catenae::backing<echo>(s1), catenae::backing<slap>(s0)),
                      delayed(x, 2, 580, 0.5f)));
        const auto p = catenae::parallel<lag1, lag1, catenae::align::by_caller>(lag1(a), lag1(d));
        EXPECT_EQ(p.backing_sizes()[0], 1001u);
        EXPECT_EQ(p.backing_sizes()[1], 334u);
    }


    // @relation(CAT-CHAIN-027, scope=function)
    TEST(backing, ABackingTooShortIsTheCallersError) {
        const auto         c = catenae::chain(lag2({10, 20}));
        auto               m = std::make_unique<catenae::memory_of<decltype(c)>>();
        std::vector<float> line(42);
        CATENAE_EXPECT_CHECK(catenae::check::backing_length,
                             c.reset(*m, catenae::backing<lag2>(catenae::span<float>(line.data(), 41))));
        CATENAE_EXPECT_NO_CHECK(c.reset(*m, catenae::backing<lag2>(catenae::span<float>(line.data(), 42))));
        // Through a holder, its own check.
        const auto s = catenae::chain(catenae::steady<lag2>(lag2({10, 20})));
        auto       n = std::make_unique<catenae::memory_of<decltype(s)>>();
        CATENAE_EXPECT_CHECK(catenae::check::backing_length,
                             s.reset(*n, catenae::backing<lag2>(catenae::span<float>(line.data(), 41))));
    }


    // @relation(CAT-CHAIN-028, scope=function)
    TEST(backing, ADesignThatAsksAnotherBackingIsCaughtAtTheAuditLevel) {
        const auto         c = catenae::chain(lag2({480, 1000}));
        std::vector<float> line(c.backing_sizes()[0] + 2000);
        std::vector<float> in(2 * 64, 0.25f);
        std::vector<float> out(in.size());
        std::vector<float> tail(2 * 2048);
        const auto         call = [&](auto& k, auto& m) {
            static_cast<void>(k.process(m, catenae::span<const float>(in), catenae::span<float>(out)));
        };
        for (const std::uint32_t longest : {2000u, 500u, 1000u}) {
            auto k = c;
            auto m = std::make_unique<catenae::memory_of<decltype(k)>>();
            k.reset(*m, catenae::backing<lag2>(line));
            CATENAE_EXPECT_NO_CHECK(call(k, *m));
            catenae::apply_design<0>(k, lagged_design{100, longest});
            if (catenae::detail::k_audit_level && longest != 1000u) {
                CATENAE_EXPECT_CHECK(catenae::check::backing_changed, call(k, *m));
                CATENAE_EXPECT_CHECK(catenae::check::backing_changed,
                                     static_cast<void>(k.flush(*m, catenae::span<float>(tail))));
            }
            else {
                CATENAE_EXPECT_NO_CHECK(call(k, *m));
            }
        }
        // The second of two, inside steady<>.
        auto s = catenae::name<slap>(lag2({480, 1000}))
                 | catenae::steady<catenae::named<echo, lag2>>(catenae::name<echo>(lag2({480, 1000})));
        const auto         sizes = s.backing_sizes();
        std::vector<float> s0(sizes[0]);
        std::vector<float> s1(sizes[1]);
        auto               m = std::make_unique<catenae::memory_of<decltype(s)>>();
        s.reset(*m, catenae::backing<slap>(s0), catenae::backing<echo>(s1));
        CATENAE_EXPECT_NO_CHECK(call(s, *m));
        s.stage<1>().inner().set_design(lagged_design{100, 999});
        if (catenae::detail::k_audit_level) {
            CATENAE_EXPECT_CHECK(catenae::check::backing_changed, call(s, *m));
        }
        else {
            CATENAE_EXPECT_NO_CHECK(call(s, *m));
        }
    }


    // @relation(CAT-CHAIN-029, scope=function)
    TEST(backing, ABackingOverAnothersMemoryIsCaughtAtTheAuditLevel) {
        if constexpr (catenae::detail::k_audit_level) {
            const auto         c = catenae::name<slap>(lag2({10, 20})) | catenae::name<echo>(lag2({10, 20}));
            auto               m = std::make_unique<catenae::memory_of<decltype(c)>>();
            std::vector<float> both(84 + 42);
            const auto         at = [&](std::size_t from) { return catenae::span<float>(both.data() + from, 42); };
            // Two backings that share a value, and two that meet end to end.
            CATENAE_EXPECT_CHECK(catenae::check::buffers_overlap,
                                 c.reset(*m, catenae::backing<slap>(at(0)), catenae::backing<echo>(at(41))));
            CATENAE_EXPECT_NO_CHECK(c.reset(*m, catenae::backing<slap>(at(0)), catenae::backing<echo>(at(42))));
            // A longer backing's unused values may be another's.
            CATENAE_EXPECT_NO_CHECK(c.reset(*m, catenae::backing<slap>(catenae::span<float>(both.data(), 84)),
                                            catenae::backing<echo>(at(42))));
            // A backing over the state.
            auto* const over_state = reinterpret_cast<float*>(&m->state);
            CATENAE_EXPECT_CHECK(catenae::check::buffers_overlap,
                                 c.reset(*m, catenae::backing<slap>(at(0)),
                                         catenae::backing<echo>(catenae::span<float>(over_state, 42))));
            // A call's input or output over a backing, and a flush's output.
            c.reset(*m, catenae::backing<slap>(at(0)), catenae::backing<echo>(at(42)));
            std::vector<float> buffer(16);
            CATENAE_EXPECT_CHECK(catenae::check::buffers_overlap,
                                 static_cast<void>(c.process(*m, catenae::span<const float>(both.data() + 80, 8),
                                                             catenae::span<float>(buffer.data(), 8))));
            CATENAE_EXPECT_CHECK(catenae::check::buffers_overlap,
                                 static_cast<void>(c.process(*m, catenae::span<const float>(buffer.data(), 8),
                                                             catenae::span<float>(both.data() + 40, 8))));
            CATENAE_EXPECT_CHECK(catenae::check::buffers_overlap,
                                 static_cast<void>(c.flush(*m, catenae::span<float>(both.data() + 2, 40))));
            CATENAE_EXPECT_NO_CHECK(static_cast<void>(c.process(*m, catenae::span<const float>(buffer.data(), 8),
                                                                catenae::span<float>(buffer.data() + 8, 8))));
            CATENAE_EXPECT_NO_CHECK(static_cast<void>(c.process(*m, catenae::span<const float>(both.data() + 84, 8),
                                                                catenae::span<float>(buffer.data(), 8))));
        }
    }


    // @relation(CAT-CHAIN-025, scope=function)
    TEST(backing, EachStateIsResetWithABackingOfItsOwn) {
        // One configuration, two instances: each state views its own line, and neither disturbs the other.
        const auto         c = catenae::chain(lag1({5, 8}));
        auto               m = std::make_unique<catenae::memory_of<decltype(c)>>();
        auto               n = std::make_unique<catenae::memory_of<decltype(c)>>();
        std::vector<float> a(c.backing_sizes()[0]);
        std::vector<float> b(c.backing_sizes()[0]);
        c.reset(*m, catenae::backing<lag1>(a));
        c.reset(*n, catenae::backing<lag1>(b));
        const auto         x = input(64, 1);
        std::vector<float> zero(64, 0.0f);
        std::vector<float> ya(64);
        std::vector<float> yb(64);
        static_cast<void>(c.process(*m, catenae::span<const float>(x), catenae::span<float>(ya)));
        static_cast<void>(c.process(*n, catenae::span<const float>(zero), catenae::span<float>(yb)));
        EXPECT_TRUE(same_bits(ya, delayed(x, 1, 5)));
        EXPECT_TRUE(std::all_of(yb.begin(), yb.end(), [](float v) { return same(v, 0.0f); }));
    }


    template <typename Stage>
    void every_check_passes(const Stage& stage) {
        EXPECT_TRUE(catenae_test::reset_ignores_storage(stage, 1000));
        EXPECT_TRUE(catenae_test::counts_are_exact(stage, 2000));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(stage, true, 64));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(stage, 1500));
    }


    // @relation(CAT-STAGE-026, scope=function)
    TEST(backing_harness, EveryCheckPassesOnAStageWithABacking) {
        every_check_passes(lag2({7, 40}));
        every_check_passes(lagged<float, 1>({0, 3}));
        every_check_passes(lagged<double, 3>({33, 33}));
        every_check_passes(lagged<catenae::q15, 2>({9, 12}));
        every_check_passes(lagged<catenae::q31, 1>({1, 2}));
        // Through holders, which the driver resets by their trusted reset.
        every_check_passes(catenae::gain<float, 2>(0.5f, 0) | lag2({7, 40}));
        every_check_passes(catenae::steady<lag2>(lag2({7, 40})));
        every_check_passes(catenae::name<slap>(lag2({7, 40})) | catenae::name<echo>(lag2({3, 9})));
    }


    // @relation(CAT-STAGE-026, scope=function)
    TEST(backing_harness, AResetFindsAStageThatLeavesItsBackingAsItWas) {
        EXPECT_FALSE(catenae_test::reset_ignores_storage(lagged<float, 2, false>({7, 40}), 1000));
        EXPECT_FALSE(catenae_test::reset_ignores_storage(
            catenae::gain<float, 2>(0.5f, 0) | lagged<float, 2, false>({7, 40}), 1000));
    }

} // namespace
