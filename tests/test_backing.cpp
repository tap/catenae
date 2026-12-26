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
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/delay_line.h"
#include "catenae/feedback_delay.h"
#include "catenae/gain.h"
#include "catenae/multitap.h"
#include "catenae/named.h"
#include "catenae/parallel.h"
#include "catenae/steady.h"
#include "catenae_fixtures/backed.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/harness.h"

namespace backing_test {

    /// A holder of an author's own over `steady`, which publishes the member `backings` of what it
    /// holds and not the traits' list.
    template <typename Held>
    struct republished : catenae::steady<Held> {
        using catenae::steady<Held>::steady;
        using backings = typename Held::backings;
    };


    /// A holder that says it is a chain, to be free of a configuration's limit of 512 bytes, and has
    /// a reset of its own over a span.
    struct own_reset : catenae::steady<catenae_fixtures::lagged<float, 2>> {
        using base = catenae::steady<catenae_fixtures::lagged<float, 2>>;
        using base::base;
        using base::reset;

        void reset(state& st, catenae::span<float> line) const noexcept {
            base::reset_backings(st, catenae::backing<catenae_fixtures::lagged<float, 2>>(line));
        }
    };


    using strip_base = catenae::chain<catenae::gain<float, 2>, catenae_fixtures::lagged<float, 2>>;


    /// An author's chain, with a reset over a span beside the chain's own.
    struct strip_beside : strip_base {
        using strip_base::reset;

        explicit constexpr strip_beside(const strip_base& c) noexcept
        : strip_base(c) {}

        void reset(state& st, catenae::span<float> line) const noexcept {
            strip_base::reset(st, catenae::backing<catenae_fixtures::lagged<float, 2>>(line));
        }
    };


    /// The same with the chain's reset hidden: a container converts to the span. And one that is not
    /// const.
    struct strip_instead : strip_base {
        explicit constexpr strip_instead(const strip_base& c) noexcept
        : strip_base(c) {}

        void reset(state&) const noexcept {}

        void reset(state& st, catenae::span<float> line) const noexcept {
            strip_base::reset(st, catenae::backing<catenae_fixtures::lagged<float, 2>>(line));
        }

        void reset(state& st, std::uint32_t flushed) noexcept {
            st.flushed = flushed;
        }
    };


    /// The chain's reset beside a helper of the author's own, private and of the same name.
    struct strip_helped : strip_base {
        using strip_base::reset;

        explicit constexpr strip_helped(const strip_base& c) noexcept
        : strip_base(c) {}

      private:
        void reset(state& st, int flushed) const noexcept {
            st.flushed = static_cast<std::uint32_t>(flushed);
        }
    };


    /// A reset of the author's own that takes any backings, by value.
    struct strip_by_value : strip_base {
        explicit constexpr strip_by_value(const strip_base& c) noexcept
        : strip_base(c) {}

        template <typename... Bs>
        void reset(state& st, Bs... bs) const noexcept {
            strip_base::reset(st, bs...);
        }
    };


    /// The same, each as it is given.
    struct strip_forwarding : strip_base {
        explicit constexpr strip_forwarding(const strip_base& c) noexcept
        : strip_base(c) {}

        template <typename... Bs>
        void reset(state& st, Bs&&... bs) const noexcept {
            strip_base::reset(st, std::forward<Bs>(bs)...);
        }
    };


    /// A reset of the chain's own form that answers.
    struct strip_answering : strip_base {
        explicit constexpr strip_answering(const strip_base& c) noexcept
        : strip_base(c) {}

        void reset(state&) const noexcept {}

        template <typename... Bs>
        bool reset(state& st, const Bs&... bs) const noexcept {
            strip_base::reset(st, bs...);
            return true;
        }
    };


    /// A reset of one backing, whose form is a closer match than a chain's.
    struct strip_of_one : strip_base {
        explicit constexpr strip_of_one(const strip_base& c) noexcept
        : strip_base(c) {}

        void reset(state&) const noexcept {}

        template <typename B>
        void reset(state& st, const B& b) const noexcept {
            strip_base::reset(st, b);
        }
    };


    /// An author's stage that is a chain in private, and publishes the contract by its names.
    class strip_within : strip_base {
      public:
        using strip_base::backing_sizes;
        using strip_base::backings;
        using strip_base::exact_latency;
        using strip_base::flush_residue;
        using strip_base::frames_needed;
        using strip_base::has_exact_latency;
        using strip_base::input_group;
        using strip_base::input_port;
        using strip_base::is_in_place;
        using strip_base::latency;
        using strip_base::max_lead;
        using strip_base::max_outputs_for;
        using strip_base::max_shortfall;
        using strip_base::output_port;
        using strip_base::output_quantum;
        using strip_base::outputs_for;
        using strip_base::practical_tail_frames;
        using strip_base::rate_ratio;
        using strip_base::reset;
        using strip_base::reset_backings;
        using strip_base::run;
        using strip_base::state;
        using strip_base::tail_frames;
        using strip_base::workspace;

        explicit constexpr strip_within(const strip_base& c) noexcept
        : strip_base(c) {}
    };


    /// Two resets by a backing, the one that is not const marking what it reset; one whose answer is
    /// constant; and a trusted reset that takes each view as the chain hands it on.
    struct strip_marking : strip_base {
        explicit constexpr strip_marking(const strip_base& c) noexcept
        : strip_base(c) {}

        void reset(state&) const noexcept {}

        template <typename B>
        void reset(state& st, const B& b) const noexcept {
            strip_base::reset(st, b);
        }

        template <typename B>
        void reset(state& st, const B& b) noexcept {
            strip_base::reset(st, b);
            st.flushed = 7;
        }

        constexpr int reset(int frames) const noexcept {
            return frames + 1;
        }

        template <typename... Bs>
        void reset_backings(state& st, Bs&... bs) const noexcept {
            strip_base::reset_backings(st, bs...);
        }
    };

} // namespace backing_test


namespace catenae {

    template <typename Held>
    struct is_stage<backing_test::republished<Held>> : std::true_type {};

    template <>
    struct is_stage<backing_test::own_reset> : std::true_type {};

    template <>
    struct is_chain<backing_test::own_reset> : std::true_type {};

    template <>
    struct is_stage<backing_test::strip_beside> : std::true_type {};

    template <>
    struct is_chain<backing_test::strip_beside> : std::true_type {};

    template <>
    struct is_stage<backing_test::strip_instead> : std::true_type {};

    template <>
    struct is_chain<backing_test::strip_instead> : std::true_type {};

    template <>
    struct is_stage<backing_test::strip_within> : std::true_type {};

    template <>
    struct is_stage<backing_test::strip_helped> : std::true_type {};

    template <>
    struct is_chain<backing_test::strip_helped> : std::true_type {};

    template <>
    struct is_stage<backing_test::strip_by_value> : std::true_type {};

    template <>
    struct is_chain<backing_test::strip_by_value> : std::true_type {};

    template <>
    struct is_stage<backing_test::strip_forwarding> : std::true_type {};

    template <>
    struct is_chain<backing_test::strip_forwarding> : std::true_type {};

    template <>
    struct is_stage<backing_test::strip_answering> : std::true_type {};

    template <>
    struct is_chain<backing_test::strip_answering> : std::true_type {};

    template <>
    struct is_stage<backing_test::strip_of_one> : std::true_type {};

    template <>
    struct is_chain<backing_test::strip_of_one> : std::true_type {};

    template <>
    struct is_stage<backing_test::strip_marking> : std::true_type {};

    template <>
    struct is_chain<backing_test::strip_marking> : std::true_type {};

} // namespace catenae


namespace {

    using catenae::steady;
    using catenae_fixtures::lagged;
    using catenae_fixtures::lagged_design;

    using lag2 = lagged<float, 2>;
    using lag1 = lagged<float, 1>;

    struct slap {};
    struct echo {};
    struct group {};
    struct outer {};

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


    // Fails if the name binds nothing, or hides the type of the stage inside.
    //
    // @relation(CAT-NAMED-005, CAT-CHAIN-025, CAT-CHAIN-031, scope=function)
    TEST(backing, AHoldersNameBindsTheBackingInside) {
        const auto         x    = input(2048, 2);
        const auto         c    = catenae::gain<float, 2>(0.5f, 0) | catenae::name<slap>(steady(lag2({480, 1000})));
        const auto         want = delayed(x, 2, 480, 0.5f);
        std::vector<float> line(c.backing_sizes()[0]);
        EXPECT_TRUE(same_bits(through(c, no_change, 0, x, 2, 64, catenae::backing<slap>(line)), want));
        EXPECT_TRUE(same_bits(through(c, no_change, 0, x, 2, 64, catenae::backing<lag2>(line)), want));

        // One entry, a holder's still, of the stage inside; the holder's member lists it too.
        using holder = std::remove_const_t<std::remove_reference_t<decltype(c.stage<1>())>>;
        using traits = catenae::stage_traits<holder>;
        static_assert(traits::has_backing && !traits::owns_backing && traits::backings::size == 1, "a holder's one");
        static_assert(std::is_same<traits::backings, holder::backings>::value, "its member");
        static_assert(sizeof(holder) == sizeof(lag2) && std::is_standard_layout<holder>::value
                          && std::is_trivially_copyable<holder>::value,
                      "the name adds no byte");
        // A holder with no backing is named as it was: its base is the holder itself.
        static_assert(std::is_base_of<steady<catenae::gain<float, 2>>,
                                      catenae::named<slap, steady<catenae::gain<float, 2>>>>::value,
                      "a steady");
    }


    // Two of one stage type, which neither the type nor, before the holders' names bound, a name
    // could tell apart. Fails if both names bind one storage.
    //
    // @relation(CAT-NAMED-005, CAT-CHAIN-025, scope=function)
    TEST(backing, TwoNamedSteadysOfOneTypeAreEachGivenTheirs) {
        const auto x = input(2048, 2);
        const auto c = catenae::name<slap>(steady(lag2({300, 400}))) | catenae::name<echo>(steady(lag2({70, 90})));
        std::vector<float> s0(c.backing_sizes()[0], 9.0f);
        std::vector<float> s1(c.backing_sizes()[1], 9.0f);
        const auto         want = delayed(x, 2, 370);
        EXPECT_TRUE(same_bits(
            through(c, no_change, 0, x, 2, 64, catenae::backing<slap>(s0), catenae::backing<echo>(s1)), want));
        EXPECT_TRUE(same_bits(
            through(c, no_change, 0, x, 2, 64, catenae::backing<echo>(s1), catenae::backing<slap>(s0)), want));
        // Each line has the last frames of what reached it, so neither was the other's.
        EXPECT_TRUE(std::none_of(s0.begin(), s0.end(), [](float v) { return same(v, 9.0f); }));
        EXPECT_TRUE(std::none_of(s1.begin(), s1.end(), [](float v) { return same(v, 9.0f); }));
    }


    // Every holder that carries a backing, by each name on the way to it.
    //
    // @relation(CAT-NAMED-005, CAT-CHAIN-031, scope=function)
    TEST(backing, EachNameOnTheWayToABackingBindsIt) {
        const lagged_design a{480, 1000};
        const auto          x    = input(2048, 2);
        const auto          want = delayed(x, 2, 480);
        std::vector<float>  line(lag2(a).backing_size());
        const auto          binds = [&](const auto& c, const auto& given) {
            return same_bits(through(c, no_change, 0, x, 2, 64, given), want);
        };
        // A name on a name, over a steady in a steady.
        const auto deep =
            catenae::chain(catenae::name<slap>(catenae::name<echo>(steady<steady<lag2>>(steady(lag2(a))))));
        EXPECT_TRUE(binds(deep, catenae::backing<slap>(line)));
        EXPECT_TRUE(binds(deep, catenae::backing<echo>(line)));
        // A chain's name, and the name of a steady and of the stage inside it.
        const auto in_a_chain =
            catenae::name<group>(catenae::gain<float, 2>(1.0f, 0) | steady(lag2(a))) | catenae::gain<float, 2>(1.0f, 0);
        EXPECT_TRUE(binds(in_a_chain, catenae::backing<group>(line)));
        const auto both = catenae::chain(catenae::name<slap>(steady(catenae::name<echo>(lag2(a)))));
        EXPECT_TRUE(binds(both, catenae::backing<slap>(line)));
        EXPECT_TRUE(binds(both, catenae::backing<echo>(line)));
        // Through chains of their own chunk.
        const auto chunked = catenae::with_chunk<16>(catenae::name<group>(catenae::with_chunk<48>(both)));
        EXPECT_TRUE(binds(chunked, catenae::backing<group>(line)));
        EXPECT_TRUE(binds(chunked, catenae::backing<slap>(line)));
        // One name on the holder and on the stage inside it is one backing.
        const auto twice = catenae::chain(catenae::name<slap>(steady(catenae::name<slap>(lag2(a)))));
        EXPECT_TRUE(binds(twice, catenae::backing<slap>(line)));
        // An author's own holder that publishes the member of what it holds keeps the name.
        const auto held   = catenae::name<slap>(steady(lag2(a)));
        using republishes = backing_test::republished<std::remove_const_t<decltype(held)>>;
        EXPECT_TRUE(binds(catenae::chain(republishes(held)), catenae::backing<slap>(line)));
        EXPECT_TRUE(binds(catenae::chain(republishes(held)), catenae::backing<lag2>(line)));
    }


    // @relation(CAT-NAMED-005, CAT-CHAIN-031, scope=function)
    TEST(backing, ANamedParallelBindsItsArms) {
        const auto x2  = input(2048, 2);
        const auto one = catenae::parallel<lag1, catenae::gain<float, 1>, catenae::align::by_caller>(
            lag1({480, 1000}), catenae::gain<float, 1>(1.0f, 0));
        const auto         c = catenae::chain(catenae::name<group>(one));
        std::vector<float> line(c.backing_sizes()[0]);
        EXPECT_TRUE(same_bits(through(c, no_change, 0, x2, 2, 64, catenae::backing<group>(line)),
                              through(catenae::chain(one), no_change, 0, x2, 2, 64, catenae::backing<lag1>(line))));
        // Two arms, each a named steady of one type; the parallel's name would find both, so it
        // binds neither (the compile-fail battery), and each arm's binds its own.
        using slap_arm = catenae::named<slap, steady<lag1>>;
        using echo_arm = catenae::named<echo, steady<lag1>>;
        const auto two =
            catenae::chain(catenae::name<group>(catenae::parallel<slap_arm, echo_arm, catenae::align::by_caller>(
                slap_arm(steady(lag1({5, 9}))), echo_arm(steady(lag1({7, 9}))))));
        std::vector<float> s0(two.backing_sizes()[0]);
        std::vector<float> s1(two.backing_sizes()[1]);
        const auto got = through(two, no_change, 0, x2, 2, 64, catenae::backing<echo>(s1), catenae::backing<slap>(s0));
        bool       ok  = true;
        for (std::size_t f = 7; f < 2048; ++f) {
            ok = ok && same(got[f * 2], x2[(f - 5) * 2]) && same(got[(f * 2) + 1], x2[((f - 7) * 2) + 1]);
        }
        EXPECT_TRUE(ok);
    }


    // The name is on the chain that is reset itself. Fails if its reset is the chain's, which the
    // name does not reach.
    //
    // @relation(CAT-NAMED-005, scope=function)
    TEST(backing, ANamedChainIsResetByItsOwnName) {
        const auto x    = input(2048, 2);
        const auto want = delayed(x, 2, 480);
        const auto c    = catenae::name<slap>(catenae::gain<float, 2>(1.0f, 0) | lag2({480, 1000}));
        using named_t   = std::remove_const_t<decltype(c)>;
        static_assert(sizeof(named_t) == sizeof(named_t::stage_type) && std::is_standard_layout<named_t>::value
                          && std::is_trivially_copyable<named_t>::value,
                      "the size and the layout of the chain");
        std::vector<float> line(c.backing_sizes()[0]);
        EXPECT_TRUE(same_bits(through(c, no_change, 0, x, 2, 64, catenae::backing<slap>(line)), want));
        EXPECT_TRUE(same_bits(through(c, no_change, 0, x, 2, 64, catenae::backing<lag2>(line)), want));
        // Over one instance's memory; and with two more names over chains, by the outermost and by the
        // innermost.
        auto m = std::make_unique<catenae::memory_of<named_t>>();
        c.reset(*m, catenae::backing<slap>(line));
        std::vector<float> out(x.size());
        static_cast<void>(c.process(*m, catenae::span<const float>(x), catenae::span<float>(out)));
        EXPECT_TRUE(same_bits(out, want));
        const auto more = catenae::name<outer>(catenae::with_chunk<16>(catenae::name<echo>(c)));
        EXPECT_TRUE(same_bits(through(more, no_change, 0, x, 2, 64, catenae::backing<outer>(line)), want));
        EXPECT_TRUE(same_bits(through(more, no_change, 0, x, 2, 64, catenae::backing<slap>(line)), want));

        // A holder that says it is a chain and is none keeps the reset it has, under a name too.
        const auto own = catenae::name<slap>(backing_test::own_reset(lag2({480, 1000})));
        auto       st  = std::make_unique<catenae::state_of<decltype(own)>>();
        own.reset(*st, catenae::span<float>(line));
        EXPECT_EQ(st->inner.line, line.data());
    }


    // Fails to compile if a name hides a reset an author's type has, or asks it for a base it keeps
    // private.
    //
    // @relation(CAT-NAMED-001, CAT-NAMED-005, scope=function)
    TEST(backing, ANameLeavesAnAuthorsOwnResets) {
        const backing_test::strip_base c(catenae::gain<float, 2>(1.0f, 0), lag2({480, 1000}));
        const auto                     beside  = catenae::name<slap>(backing_test::strip_beside(c));
        const auto                     instead = catenae::name<slap>(backing_test::strip_instead(c));
        const auto                     within  = catenae::name<slap>(backing_test::strip_within(c));
        std::vector<float>             line(c.backing_sizes()[0]);
        const auto                     bound = [&line](const auto& strip, const auto& reset) {
            auto st = std::make_unique<catenae::state_of<std::decay_t<decltype(strip)>>>();
            reset(strip, *st);
            return backing_test::strip_base::stage_state<1>(*st).line == line.data();
        };
        // By the author's own form, and, where the chain's is there beside it, by the name and the type.
        const auto by_span = [&line](const auto& strip, auto& st) { strip.reset(st, catenae::span<float>(line)); };
        const auto by_name = [&line](const auto& strip, auto& st) { strip.reset(st, catenae::backing<slap>(line)); };
        const auto by_type = [&line](const auto& strip, auto& st) { strip.reset(st, catenae::backing<lag2>(line)); };
        EXPECT_TRUE(bound(beside, by_span) && bound(beside, by_name) && bound(beside, by_type));
        EXPECT_TRUE(bound(instead, by_span));
        EXPECT_TRUE(bound(instead, [&line](const auto& strip, auto& st) { strip.reset(st, line); }));
        EXPECT_TRUE(bound(within, by_name) && bound(within, by_type));

        auto changed = instead;
        auto st      = std::make_unique<catenae::state_of<decltype(changed)>>();
        changed.reset(*st, 3u);
        EXPECT_EQ(st->flushed, 3u);

        // Each in a chain, by the name.
        const auto x    = input(2048, 2);
        const auto want = delayed(x, 2, 480);
        EXPECT_TRUE(
            same_bits(through(catenae::chain(beside), no_change, 0, x, 2, 64, catenae::backing<slap>(line)), want));
        EXPECT_TRUE(
            same_bits(through(catenae::chain(instead), no_change, 0, x, 2, 64, catenae::backing<slap>(line)), want));
        EXPECT_TRUE(
            same_bits(through(catenae::chain(within), no_change, 0, x, 2, 64, catenae::backing<slap>(line)), want));
    }


    // The same of a reset that takes a backing as a chain's does and is not of a chain's form exactly:
    // with a private one beside it, by value, as given, with an answer, and of one backing alone.
    // Fails to compile if the name's own reset is an overload beside any of the five.
    //
    // @relation(CAT-NAMED-001, CAT-NAMED-005, scope=function)
    TEST(backing, ANameLeavesAnAuthorsOwnResetOfBackings) {
        const backing_test::strip_base c(catenae::gain<float, 2>(1.0f, 0), lag2({480, 1000}));
        std::vector<float>             line(c.backing_sizes()[0]);
        const auto                     x     = input(2048, 2);
        const auto                     want  = delayed(x, 2, 480);
        const auto                     holds = [&](const auto& strip) {
            auto       st    = std::make_unique<catenae::state_of<std::decay_t<decltype(strip)>>>();
            const auto bound = [&](const auto& view) {
                st->ready = 0;
                strip.reset(*st, view);
                return st->ready != 0 && backing_test::strip_base::stage_state<1>(*st).line == line.data();
            };
            return bound(catenae::backing<slap>(line)) && bound(catenae::backing<lag2>(line))
                   && same_bits(through(catenae::chain(strip), no_change, 0, x, 2, 64, catenae::backing<slap>(line)),
                                                    want)
                   && same_bits(through(catenae::chain(strip), no_change, 0, x, 2, 64, catenae::backing<lag2>(line)),
                                                    want);
        };
        EXPECT_TRUE(holds(catenae::name<slap>(backing_test::strip_helped(c))));
        EXPECT_TRUE(holds(catenae::name<slap>(backing_test::strip_by_value(c))));
        EXPECT_TRUE(holds(catenae::name<slap>(backing_test::strip_forwarding(c))));
        EXPECT_TRUE(holds(catenae::name<slap>(backing_test::strip_of_one(c))));

        const auto answering = catenae::name<slap>(backing_test::strip_answering(c));
        EXPECT_TRUE(holds(answering));
        auto st = std::make_unique<catenae::state_of<std::decay_t<decltype(answering)>>>();
        EXPECT_TRUE(answering.reset(*st, catenae::backing<slap>(line)));
        EXPECT_TRUE(answering.reset(*st, catenae::backing<lag2>(line)));
    }


    // A configuration that is not const reaches the author's reset that is not, by the name as by the
    // type; an answer known when the program is compiled still is; and a chain hands a trusted
    // reset the views that do not name the holder as it was given them.
    //
    // @relation(CAT-NAMED-001, CAT-NAMED-005, scope=function)
    TEST(backing, ANamedHolderThatIsNotConstReachesItsOwnReset) {
        const backing_test::strip_base c(catenae::gain<float, 2>(1.0f, 0), lag2({480, 1000}));
        std::vector<float>             line(c.backing_sizes()[0]);
        const auto                     steadfast = catenae::name<slap>(backing_test::strip_marking(c));
        auto                           moving    = steadfast;
        const auto                     flushed   = [](auto& strip, const auto& view) {
            auto st = std::make_unique<catenae::state_of<std::decay_t<decltype(strip)>>>();
            strip.reset(*st, view);
            return st->flushed;
        };
        EXPECT_EQ(flushed(steadfast, catenae::backing<slap>(line)), 0u);
        EXPECT_EQ(flushed(moving, catenae::backing<slap>(line)), 7u);
        EXPECT_EQ(flushed(moving, catenae::backing<lag2>(line)), 7u);

        constexpr auto fixed = catenae::name<slap>(
            backing_test::strip_marking(backing_test::strip_base(catenae::gain<float, 2>(1.0f, 0), lag2({4, 8}))));
        static_assert(fixed.reset(4) == 5, "a constant answer through the name");

        const auto x = input(2048, 2);
        EXPECT_TRUE(same_bits(through(catenae::chain(steadfast), no_change, 0, x, 2, 64, catenae::backing<lag2>(line)),
                              delayed(x, 2, 480)));
    }


    // Made as its holder is: by the holder's own constructors, from a holder, and by default where
    // the holder is.
    //
    // @relation(CAT-NAMED-001, CAT-NAMED-005, scope=function)
    TEST(backing, ANamedHolderIsMadeAsItsHolderIs) {
        using unity      = catenae::gain<float, 2>;
        using held       = steady<lag2>;
        using strip      = catenae::chain<unity, lag2>;
        using arms       = catenae::parallel<lag1, catenae::gain<float, 1>, catenae::align::by_caller>;
        using held_n     = catenae::named<slap, held>;
        using strip_n    = catenae::named<slap, strip>;
        const auto sizes = [](const auto& c) { return c.backing_sizes()[0]; };

        constexpr held_n                       in_a_steady{lag2({4, 8})};
        constexpr catenae::named<echo, held_n> twice{lag2({4, 8})};
        constexpr strip_n                      in_a_chain{unity{0.5f, 0}, lag2({4, 8})};
        constexpr catenae::named<slap, arms>   in_a_parallel{lag1({4, 8}), catenae::gain<float, 1>{1.0f, 0}};
        const auto                             asked = lag2({4, 8}).backing_size();
        EXPECT_EQ(sizes(in_a_steady), asked);
        EXPECT_EQ(sizes(twice), asked);
        EXPECT_EQ(sizes(in_a_chain), asked);
        EXPECT_EQ(sizes(in_a_parallel), lag1({4, 8}).backing_size());
        EXPECT_EQ(in_a_chain.stage<unity>().design().level, 0.5f);

        static_assert(std::is_constructible<held_n, const held&>::value
                          && !std::is_convertible<const held&, held_n>::value,
                      "from a holder, explicitly");
        static_assert(std::is_default_constructible<catenae::chain<lag2>>::value
                          && std::is_default_constructible<catenae::named<slap, catenae::chain<lag2>>>::value,
                      "by default, as the chain is");
        static_assert(!std::is_default_constructible<held>::value && !std::is_default_constructible<held_n>::value
                          && !std::is_default_constructible<strip>::value
                          && !std::is_default_constructible<strip_n>::value,
                      "and not where the holder is not");
    }


    // The library's own stages with a line, each in a steady with a name.
    //
    // @relation(CAT-NAMED-005, CAT-CHAIN-020, scope=function)
    TEST(backing, TheLibrarysLinesAreBoundByTheirHoldersNames) {
        using taps_t = catenae::multitap<float, 2, 2>;
        using line_t = catenae::delay_line<float, 2>;
        using echo_t = catenae::feedback_delay<float, 2>;
        catenae::delay_line_spec<float> fixed;
        fixed.frames         = 20;
        fixed.longest_frames = 64;
        catenae::feedback_delay_spec<float> echoing;
        echoing.frames         = 100;
        echoing.longest_frames = 200;
        const auto line        = *line_t::from_spec(fixed);
        const auto repeats     = *echo_t::from_spec(echoing);
        const auto taps        = *taps_t::from_spec({{{{7, 0.0f}, {20, 0.0f}}}, 40, 0});
        const auto bare        = line | repeats | taps;
        const auto c           = catenae::name<slap>(steady(line)) | catenae::name<echo>(steady(repeats))
                       | catenae::name<group>(steady(taps));
        EXPECT_EQ(c.backing_sizes(), bare.backing_sizes());
        const auto run = [](const auto& chain, const std::vector<float>& in,
                            const auto&... given) -> std::vector<float> {
            auto m = std::make_unique<catenae::memory_of<std::decay_t<decltype(chain)>>>();
            chain.reset(*m, given...);
            std::vector<float> out(in.size() * 2);
            static_cast<void>(chain.process(*m, catenae::span<const float>(in), catenae::span<float>(out)));
            return out;
        };
        const auto         sizes = c.backing_sizes();
        const auto         x     = input(1024, 2);
        std::vector<float> s0(sizes[0]);
        std::vector<float> s1(sizes[1]);
        std::vector<float> s2(sizes[2]);
        const auto         want =
            run(bare, x, catenae::backing<line_t>(s0), catenae::backing<echo_t>(s1), catenae::backing<taps_t>(s2));
        EXPECT_TRUE(same_bits(
            run(c, x, catenae::backing<group>(s2), catenae::backing<slap>(s0), catenae::backing<echo>(s1)), want));
        // And the name that binds the line takes the stage's design.
        auto later = c;
        catenae::apply_design<slap>(later, line_t::from_spec(fixed.with_frames(40))->design());
        EXPECT_FALSE(same_bits(
            run(later, x, catenae::backing<group>(s2), catenae::backing<slap>(s0), catenae::backing<echo>(s1)), want));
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


    // Two named holders of one stage type: the driver gives each backing by a name that finds it
    // alone, as a caller does. Fails where it names each by its stage's type, which finds both, so
    // that the two stages share one storage and the output is wrong.
    //
    // @relation(CAT-STAGE-026, CAT-NAMED-005, scope=function)
    TEST(backing_harness, EachBackingIsGivenByANameThatFindsItAlone) {
        const auto two = catenae::name<slap>(steady(lag2({48, 100}))) | catenae::name<echo>(steady(lag2({5, 9})));
        every_check_passes(two);
        // Inside a third name, which finds both; beside another; and a name on a name.
        every_check_passes(catenae::chain(catenae::name<group>(two)));
        every_check_passes(catenae::name<group>(two) | catenae::name<outer>(steady(lag2({3, 4}))));
        every_check_passes(catenae::name<group>(catenae::name<slap>(steady(lag2({48, 100})))) | lag2({5, 9}));
    }


    // @relation(CAT-STAGE-026, scope=function)
    TEST(backing_harness, AResetFindsAStageThatLeavesItsBackingAsItWas) {
        EXPECT_FALSE(catenae_test::reset_ignores_storage(lagged<float, 2, false>({7, 40}), 1000));
        EXPECT_FALSE(catenae_test::reset_ignores_storage(
            catenae::gain<float, 2>(0.5f, 0) | lagged<float, 2, false>({7, 40}), 1000));
    }

} // namespace
