/// @file host_check.cpp
/// @brief What steady<> does with steady.patch applied: ports that differ, the type it holds and
/// its design, and a holder's name that binds the backing inside. Each fact prints ok or FAIL.
//
// Copyright 2026 Timothy Place
//
// Throwaway evidence. The groups are the maintainer's answers of 2026-12-24: R4, steady<> is in
// place only where the configuration has one port type; R5, it answers to the type it holds and
// takes its design; R6, a holder's name binds the backing of what it holds.

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <tuple>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/catenae.h"
#include "catenae_fixtures/backed.h"
#include "catenae_fixtures/controlled.h"
#include "catenae_fixtures/keyed.h"
#include "catenae_fixtures/stages.h"
#include "catenae_test/harness.h"

namespace {

    namespace unit = catenae::unit;
    using catenae::operator|;
    using catenae::layout;
    using catenae::span;
    using catenae::steady;
    using catenae_fixtures::lagged;
    using catenae_fixtures::lagged_design;
    using catenae_fixtures::leveled;
    using catenae_fixtures::segmented_stage;
    using catenae_fixtures::swept;

    struct first;
    struct second;
    struct third;

    int s_failed = 0;

    void fact(bool holds, const char* what) {
        std::printf("%s  %s\n", holds ? "ok  " : "FAIL", what);
        s_failed += holds ? 0 : 1;
    }

    void fact(const ::testing::AssertionResult& r, const char* what) {
        fact(static_cast<bool>(r), what);
        if (!r) {
            std::printf("      %s\n", r.message());
        }
    }

    std::vector<float> noise(std::size_t values, std::uint32_t seed = 1) {
        catenae_test::signal s(seed);
        std::vector<float>   v(values);
        for (float& x : v) {
            x = s.next<float>();
        }
        return v;
    }

    bool same_bits(const std::vector<float>& a, const std::vector<float>& b) {
        return a.size() == b.size()
               && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0;
    }

    /// A chain over `in` from reset, in calls of `call` frames, with what `more(done, n)` gives
    /// after `out` for the frames of each call and `between` called after each.
    template <typename C, typename M, typename More, typename Between>
    std::vector<float> over(C& c, M& m, const std::vector<float>& in, std::size_t call,
                            const More& more, const Between& between) {
        constexpr std::size_t in_w  = C::input_port::values_per_frame;
        constexpr std::size_t out_w = C::output_port::values_per_frame;
        const std::size_t     total = in.size() / in_w;
        std::vector<float>    out;
        for (std::size_t done = 0; done < total; done += call) {
            const std::size_t  n = std::min(call, total - done);
            std::vector<float> part(C::max_outputs_for(n) * out_w);
            const std::size_t  made = std::apply(
                [&](const auto&... cs) {
                    return c.process(m, span<const float>(in.data() + done * in_w, n * in_w),
                                      span<float>(part), cs...);
                },
                more(done, n));
            out.insert(out.end(), part.begin(),
                       part.begin() + static_cast<std::ptrdiff_t>(made * out_w));
            between(done);
        }
        return out;
    }

    const auto k_nothing = [](std::size_t, std::size_t) { return std::tuple<>(); };
    const auto k_leave   = [](std::size_t) {};

    template <typename C>
    std::vector<float> plain(const C& c, const std::vector<float>& in, std::size_t call) {
        auto m = std::make_unique<catenae::memory_of<C>>();
        c.reset(*m);
        return over(c, *m, in, call, k_nothing, k_leave);
    }

    /// Whether a steady of `config` is `config`'s output after the priming, at four sizes of call.
    template <typename Config>
    bool is_config_primed(const Config& config, const std::vector<float>& in) {
        constexpr std::size_t w      = Config::output_port::values_per_frame;
        constexpr std::size_t primed = steady<Config>::added_latency_frames;
        const std::size_t     total  = in.size() / Config::input_port::values_per_frame;
        const auto            bare   = plain(catenae::with_chunk<64>(config), in, total);
        const auto            even   = catenae::chain(steady<Config>(config));
        for (const std::size_t call : {std::size_t{1}, std::size_t{37}, std::size_t{64}, total}) {
            const auto got = plain(even, in, call);
            if (got.size() != total * w) {
                return false;
            }
            for (std::size_t i = 0; i < got.size(); ++i) {
                const std::size_t at   = i - primed * w;
                const float       owed = i < primed * w || at >= bare.size() ? 0.0f : bare[at];
                if (i >= primed * w && at >= bare.size()) {
                    break;
                }
                if (std::memcmp(&got[i], &owed, sizeof(float)) != 0) {
                    return false;
                }
            }
        }
        return true;
    }

    template <typename Stage, typename... S>
    ::testing::AssertionResult harness(const Stage& stage, const S&... sig) {
        for (const auto& r : {catenae_test::reset_ignores_storage(stage, 1000, sig...),
                              catenae_test::counts_are_exact(stage, 2000, sig...),
                              catenae_test::splitting_is_bit_exact(stage, 1500, sig...)}) {
            if (!r) {
                return r;
            }
        }
        return ::testing::AssertionSuccess();
    }

    template <typename T>
    constexpr bool in_place = catenae::stage_traits<T>::is_in_place;

    /// The size, the layout and the triviality of what it holds.
    template <typename Config>
    constexpr bool is_as_its_held =
        sizeof(steady<Config>) == sizeof(Config) && alignof(steady<Config>) == alignof(Config)
        && std::is_trivially_copyable<steady<Config>>::value
        && std::is_standard_layout<steady<Config>>::value;

    template <typename T, typename = void>
    struct names_a_design : std::false_type {};

    template <typename T>
    struct names_a_design<T, std::void_t<typename T::design_type>> : std::true_type {};

    template <typename T, typename = void>
    struct has_design : std::false_type {};

    template <typename T>
    struct has_design<T, std::void_t<decltype(std::declval<const T&>().design())>>
    : std::true_type {};


    void ports_that_differ() {
        const catenae::mix<float, 1, 2> fan{{0.5f, -0.25f}, 0};
        const catenae::mix<float, 2, 1> sum{{0.5f, 0.25f}, 0};

        const auto wider    = segmented_stage<1, 128>{} | fan;
        const auto narrower = segmented_stage<2, 96>{} | sum;
        const auto fanned   = steady(wider);
        static_assert(!in_place<decltype(fanned)>, "out of place: one channel to two");
        static_assert(!in_place<decltype(steady(narrower))>, "out of place: two channels to one");
        static_assert(in_place<steady<segmented_stage<2, 128>>>,
                      "one port type: in place, as it was");
        fact(is_config_primed(wider, noise(1500)),
             "R4  1 channel to 2: the configuration's bits after the priming");
        fact(is_config_primed(narrower, noise(2 * 1500)), "R4  2 channels to 1: the same");
        fact(harness(fanned), "R4  1 to 2 passes the generic tests");
        fact(harness(catenae::gain<float, 1>(0.5f, 0) | fanned | catenae::gain<float, 2>(0.5f, 0)),
             "R4  1 to 2 between in-place stages passes them");
        fact(harness(fanned | steady(narrower)), "R4  1 to 2 | 2 to 1, both steady, pass them");
        static_assert(!in_place<std::remove_const_t<decltype(catenae::chain(fanned))>>,
                      "nor is a chain of it in place");

        // The layout and the type.
        const auto planar = segmented_stage<2, 32>{} | catenae::deinterleave<float, 2>{};
        static_assert(!in_place<decltype(steady(planar))>, "interleaved to planar");
        const auto and_back = steady(planar) | catenae::interleave<float, 2>{};
        fact(
            same_bits(plain(and_back, noise(2 * 1000), 37),
                      plain(catenae::chain(steady(segmented_stage<2, 32>{})), noise(2 * 1000), 64)),
            "R4  interleaved to planar and back is the interleaved steady's bits");
        const auto from_planar = catenae::interleave<float, 2>{} | segmented_stage<2, 32>{};
        static_assert(!in_place<decltype(steady(from_planar))>, "planar to interleaved");
        fact(harness(and_back), "R4  and passes the generic tests");
        fact(harness(catenae::deinterleave<float, 2>{} | steady(from_planar)),
             "R4  planar to interleaved, behind a deinterleave, passes them");
        const catenae::unpack<catenae::wire::s24le_packed, 2> bytes;
        static_assert(!in_place<decltype(steady(bytes))>, "bytes to samples");
        fact(harness(steady(bytes)), "R4  bytes to samples passes them");
        fact(harness(steady(catenae::octaves_to_frequency<float>{})),
             "R4  an octave control to a frequency passes them");
        const auto planar_both = catenae::interleave<float, 2>{} | segmented_stage<2, 32>{}
                                 | catenae::deinterleave<float, 2>{};
        static_assert(in_place<decltype(steady(planar_both))>,
                      "planar to planar, one port type: in place, as it was");
        fact(harness(catenae::deinterleave<float, 2>{} | steady(planar_both)
                     | catenae::interleave<float, 2>{}),
             "R4  planar to planar passes them, in place");

        // A stage whose ports differ, with a backing.
        using taps_t = catenae::multitap<float, 1, 3>;
        const taps_t taps(*taps_t::from_spec({{{{7, 0.37f}, {20, 0.0f}, {33, 0.5f}}}, 40, 0}));
        static_assert(!in_place<steady<taps_t>>, "a multitap of three taps");
        fact(harness(steady(taps)),
             "R4  a multitap of three taps, 1 channel to 3, passes the generic tests");

        // Controls ahead of a segmented stage whose ports then differ.
        using swept_t    = swept<1>;
        const auto moved = steady(swept_t{} | segmented_stage<1, 48>{} | fan);
        fact(harness(moved, catenae_test::signals(
                                [](std::size_t i) { return 0.01f * static_cast<float>(i % 100); })),
             "R4  a control ahead of a 1 to 2 region passes them");
        const auto arms = catenae::parallel(steady(wider), catenae::gain<float, 1>(1.0f, 0));
        fact(harness(steady(catenae::chain(arms))),
             "R4  steady of a parallel of 2 channels to 3 passes them");
    }


    void the_type_it_holds() {
        using region_t     = segmented_stage<2, 32>;
        using lag_t        = lagged<float, 2>;
        const auto x       = noise(2 * 700);
        const auto region  = segmented_stage<2, 32>{} | catenae::gain<float, 2>(0.5f, 0);
        using region_chain = std::remove_const_t<decltype(region)>;
        auto c             = catenae::delay<float, 2, 7>{} | steady(region)
                 | steady(catenae::gain<float, 2>(1.0f, 0));
        using gain_t      = catenae::gain<float, 2>;
        using memory_t    = catenae::memory_of<decltype(c)>;
        auto        m     = std::make_unique<memory_t>();
        const auto& state = m->state;
        fact(static_cast<const void*>(&catenae::stage<region_chain>(c)) == &c.stage<1>()
                 && static_cast<const void*>(&c.stage<steady<region_chain>>()) == &c.stage<1>(),
             "R5  stage<Config>() is the steady that holds a chain, stage<steady<Config>>() still");
        fact(static_cast<const void*>(&c.stage_state<region_chain>(state))
                     == &c.stage_state<1>(state)
                 && static_cast<const void*>(&c.stage_state<gain_t>(state).inner)
                        == &c.stage_state<2>(state).inner,
             "R5  stage_state<Config>() is the steady's state, its inner the configuration's");
        fact(c.latency_before<region_chain>().nominal == 7.0f
                 && c.latency_before<gain_t>().nominal == 7.0f + 31.0f,
             "R5  latency_before<Config>() is what is ahead of the steady");

        // The design.
        static_assert(
            names_a_design<steady<gain_t>>::value && has_design<steady<gain_t>>::value
                && std::is_constructible<steady<gain_t>, const gain_t::design_type&>::value,
            "the whole of a gain's surface");
        static_assert(!names_a_design<steady<region_t>>::value
                          && !has_design<steady<region_t>>::value
                          && !names_a_design<steady<region_chain>>::value,
                      "none where the stage or the chain it holds has none");
        static_assert(is_as_its_held<gain_t> && is_as_its_held<steady<gain_t>>
                          && is_as_its_held<steady<steady<gain_t>>> && is_as_its_held<region_t>
                          && is_as_its_held<steady<region_t>> && is_as_its_held<region_chain>
                          && is_as_its_held<catenae::delay<float, 2, 3>> && is_as_its_held<lag_t>,
                      "the size and the layout of what it holds, nested too");
        catenae::apply_design<gain_t>(c, catenae::stage<gain_t>(c).design().with_level(0.25f));
        fact(c.stage<2>().inner().design().level == 0.25f,
             "R5  apply_design<Config>() is the configuration's set_design()");
        const steady<gain_t> made(gain_t::design_type{0.125f, 3});
        fact(made.design().level == 0.125f && made.inner().design().ramp_frames == 3,
             "R5  and a steady made from a design holds the stage made from it");
        static_assert(
            std::is_same<decltype(steady(steady(gain_t(1.0f, 0)))), steady<gain_t>>::value,
            "deduced, a steady of a steady is a copy of it: the nest is written out");
        steady<steady<gain_t>> twice{steady<gain_t>(gain_t(1.0f, 0))};
        twice.set_design(gain_t::design_type{0.5f, 0});
        fact(twice.inner().inner().design().level == 0.5f, "R5  through a steady in a steady");

        // A control and a key: the entries the steady publishes are what it holds.
        using swept_t              = swept<2>;
        const std::vector<float> g = [] {
            std::vector<float> v(700);
            for (std::size_t i = 0; i < v.size(); ++i) {
                v[i] = 0.3f + 0.001f * static_cast<float>(i);
            }
            return v;
        }();
        const auto drive = [&](const auto& chain, auto give) {
            auto mem = std::make_unique<catenae::memory_of<
                std::remove_const_t<std::remove_reference_t<decltype(chain)>>>>();
            chain.reset(*mem);
            return over(chain, *mem, x, 100, give, k_leave);
        };
        const auto by_type = [&](std::size_t done, std::size_t n) {
            return std::make_tuple(
                catenae::control<swept_t, unit::level>(span<const float>(g.data() + done, n)));
        };
        const auto of_swept = catenae::delay<float, 2, 5>{} | steady(swept_t{});
        fact(same_bits(drive(of_swept, by_type),
                       drive(catenae::delay<float, 2, 5>{} | swept_t{}, by_type))
                 && of_swept.latency_before<swept_t>().nominal == 5.0f
                 && static_cast<const void*>(&catenae::stage<swept_t>(of_swept))
                        == &of_swept.stage<1>(),
             "R5  one type is one stage to control<T>, latency_before<T>() and stage<T>()");
        using added_t     = catenae_fixtures::added<float, 2, 1>;
        const auto by_key = [&](std::size_t done, std::size_t n) {
            return std::make_tuple(catenae::key<added_t>(span<const float>(g.data() + done, n)));
        };
        const auto of_added = catenae::chain(steady(added_t{}));
        fact(same_bits(drive(of_added, by_key), drive(catenae::chain(added_t{}), by_key))
                 && static_cast<const void*>(&catenae::stage<added_t>(of_added))
                        == &of_added.stage<0>(),
             "R5  and to key<T>");
        const auto ahead    = steady(swept_t{} | segmented_stage<2, 16>{});
        const auto of_ahead = catenae::delay<float, 2, 5>{} | ahead;
        fact(of_ahead.latency_before<swept_t>().nominal == 5.0f
                 && drive(of_ahead, by_type).size() == x.size(),
             "R5  a stage ahead of a segmented stage inside is driven by its type, as it was");
        using voice_t       = leveled<2>;
        const auto of_emit  = catenae::chain(steady(catenae::emit<2, voice_t>(voice_t{})));
        const auto by_voice = [&](std::size_t done, std::size_t n) {
            return std::make_tuple(
                catenae::control<voice_t, unit::level>(span<const float>(g.data() + done, n)));
        };
        fact(same_bits(drive(of_emit, by_voice),
                       drive(catenae::chain(catenae::emit<2, voice_t>(voice_t{})), by_voice)),
             "R5  a generator's type drives the emit inside a steady, as it did");

        // Where a call's control of T reaches another stage, latency_before<T>() is that stage's.
        const auto apart = steady(gain_t(0.5f, 0)) | catenae::delay<float, 2, 7>{}
                           | steady(catenae::name<gain_t>(swept_t{}));
        fact(
            apart.latency_before<gain_t>().nominal == 7.0f,
            "R5  latency_before<T>() is the stage's a control of T reaches, not the steady's");

        // What a design does not hold: a seed, and a loop stage no default makes.
        using hiss_t = catenae::emit<2, catenae::noise<float, 2>>;
        const hiss_t   seeded(catenae::noise<float, 2>(catenae::noise_design<float>{0.5f}, 77u));
        steady<hiss_t> kept(seeded);
        kept.set_design(catenae::noise_design<float>{0.25f});
        const steady<hiss_t> remade(seeded.design());
        fact(kept.inner().generator().seed() == 77u && kept.design().amplitude == 0.25f
                 && remade.inner().generator().seed() == hiss_t(seeded.design()).generator().seed()
                 && remade.inner().generator().seed() != 77u,
             "R5  set_design() keeps a seed, and a steady made from a design has the default one");
        using dark_t = catenae::feedback_delay<float, 2, catenae::delay_read::hermite,
                                               catenae::svf<float, 2, 1>>;
        static_assert(has_design<dark_t>::value
                          && !std::is_constructible<dark_t, const dark_t::design_type&>::value
                          && !has_design<steady<dark_t>>::value
                          && !names_a_design<steady<dark_t>>::value,
                      "a stage that no design alone makes: its steady has none of the four");
        using bare_t = catenae::feedback_delay<float, 2>;
        static_assert(
            has_design<steady<bare_t>>::value
                && std::is_constructible<steady<bare_t>, const bare_t::design_type&>::value,
            "over the default loop stage, all four");

        // A name hides the type; the named steady's design is the stage's.
        auto two = catenae::name<first>(steady(gain_t(1.0f, 0)))
                   | catenae::name<second>(steady(gain_t(1.0f, 0)));
        catenae::apply_design<second>(two, gain_t::design_type{0.5f, 0});
        fact(two.stage<0>().design().level == 1.0f && two.stage<1>().design().level == 0.5f,
             "R5  two steadys of one type, each by its name, each design its own");
        const auto beside = catenae::name<first>(steady(gain_t(0.5f, 0))) | gain_t(0.25f, 0);
        fact(catenae::stage<gain_t>(beside).design().level == 0.25f,
             "R5  beside a named steady of one, a stage is found by its type");
        const auto inside = catenae::chain(steady(catenae::name<first>(gain_t(0.5f, 0))));
        fact(catenae::stage<catenae::named<first, gain_t>>(inside).design().level == 0.5f,
             "R5  a steady of a named stage is found by that stage's whole type");
    }


    template <typename C, typename... Bs>
    std::vector<float> bound(C& c, const std::vector<float>& x, const Bs&... bs) {
        auto m = std::make_unique<catenae::memory_of<std::remove_const_t<C>>>();
        c.reset(*m, bs...);
        return over(c, *m, x, 64, k_nothing, k_leave);
    }

    void the_backing_under_a_name() {
        using lag_t = lagged<float, 2>;
        const lagged_design a{48, 100};
        const lagged_design b{5, 9};
        const auto          x    = noise(2 * 600);
        const auto          bare = [&](const lagged_design& d) {
            const auto         c = catenae::chain(lag_t(d));
            std::vector<float> line(c.backing_sizes()[0]);
            return bound(c, x, catenae::backing<lag_t>(line));
        };
        const auto want = bare(a);
        const auto both = bare({53, 60});
        {
            const auto         c = catenae::chain(catenae::name<first>(steady(lag_t(a))));
            std::vector<float> line(c.backing_sizes()[0], 9.0f);
            fact(same_bits(bound(c, x, catenae::backing<first>(line)), want),
                 "R6  a steady's name binds the backing inside");
            fact(same_bits(bound(c, x, catenae::backing<lag_t>(line)), want),
                 "R6  and the stage's own type still does");
            using traits = catenae::stage_traits<
                std::remove_const_t<std::remove_reference_t<decltype(c.stage<0>())>>>;
            fact(traits::backings::size == 1 && traits::has_backing && !traits::owns_backing
                     && c.backing_sizes()[0] == 202,
                 "R6  one entry, a holder's, its size the stage's");
        }
        {
            const auto c =
                catenae::name<first>(steady(lag_t(a))) | catenae::name<second>(steady(lag_t(b)));
            std::vector<float> s0(c.backing_sizes()[0], 9.0f);
            std::vector<float> s1(c.backing_sizes()[1], 9.0f);
            fact(same_bits(bound(c, x, catenae::backing<second>(s1), catenae::backing<first>(s0)),
                           both),
                 "R6  two steadys of one stage type, each by its name, in either order");
            fact(s0[0] != 9.0f && s1[0] != 9.0f && s1[19] != 9.0f, "R6  each its own storage");
        }
        {
            const auto         c = catenae::chain(catenae::name<first>(
                catenae::name<second>(steady<steady<lag_t>>(steady(lag_t(a))))));
            std::vector<float> line(c.backing_sizes()[0]);
            fact(same_bits(bound(c, x, catenae::backing<first>(line)), want)
                     && same_bits(bound(c, x, catenae::backing<second>(line)), want),
                 "R6  through a name on a name and a steady in a steady, by either name");
        }
        {
            const auto         inner = catenae::gain<float, 2>(1.0f, 0) | steady(lag_t(a));
            const auto         c = catenae::name<first>(inner) | catenae::gain<float, 2>(1.0f, 0);
            std::vector<float> line(c.backing_sizes()[0]);
            fact(same_bits(bound(c, x, catenae::backing<first>(line)), want),
                 "R6  a chain's name, over its one backing");
            const auto d =
                catenae::chain(catenae::name<first>(steady(catenae::name<second>(lag_t(a)))));
            fact(same_bits(bound(d, x, catenae::backing<first>(line)), want)
                     && same_bits(bound(d, x, catenae::backing<second>(line)), want),
                 "R6  a steady's name and the name of the stage inside, either");
            const auto e =
                catenae::with_chunk<16>(catenae::name<third>(catenae::with_chunk<48>(d)));
            fact(same_bits(bound(e, x, catenae::backing<third>(line)), want)
                     && same_bits(bound(e, x, catenae::backing<first>(line)), want),
                 "R6  through chains of their own chunk, by the outer name or the inner");
        }
        {
            using lag1 = lagged<float, 1>;
            const auto p =
                catenae::parallel<lag1, catenae::gain<float, 1>, catenae::align::by_caller>(
                    lag1(a), catenae::gain<float, 1>(1.0f, 0));
            const auto         c = catenae::chain(catenae::name<first>(p));
            const auto         q = catenae::chain(p);
            std::vector<float> line(c.backing_sizes()[0]);
            fact(same_bits(bound(c, x, catenae::backing<first>(line)),
                           bound(q, x, catenae::backing<lag1>(line))),
                 "R6  a parallel's name, over its one arm with a backing");
            const auto two =
                catenae::parallel<catenae::named<second, steady<lag1>>,
                                  catenae::named<third, steady<lag1>>, catenae::align::by_caller>(
                    catenae::name<second>(steady(lag1(a))), catenae::name<third>(steady(lag1(a))));
            const auto         r = catenae::chain(catenae::name<first>(two));
            std::vector<float> s0(r.backing_sizes()[0]);
            std::vector<float> s1(r.backing_sizes()[1]);
            fact(same_bits(bound(r, x, catenae::backing<third>(s1), catenae::backing<second>(s0)),
                           want),
                 "R6  two named steadys on a named parallel's arms, each by its own name");
        }
        {
            // The library's own: a multitap, a delay_line and a feedback_delay.
            using taps_t = catenae::multitap<float, 2, 2>;
            using line_t = catenae::delay_line<float, 2>;
            using echo_t = catenae::feedback_delay<float, 2>;
            catenae::delay_line_spec<float> fixed;
            fixed.frames         = 20;
            fixed.longest_frames = 64;
            catenae::feedback_delay_spec<float> echoing;
            echoing.frames         = 100;
            echoing.longest_frames = 200;
            const auto c           = catenae::name<first>(steady(*line_t::from_spec(fixed)))
                           | catenae::name<second>(steady(*echo_t::from_spec(echoing)))
                           | catenae::name<third>(
                               steady(*taps_t::from_spec({{{{7, 0.0f}, {20, 0.0f}}}, 40, 0})));
            const auto d = *line_t::from_spec(fixed) | *echo_t::from_spec(echoing)
                           | *taps_t::from_spec({{{{7, 0.0f}, {20, 0.0f}}}, 40, 0});
            const auto         sizes = c.backing_sizes();
            std::vector<float> s0(sizes[0]);
            std::vector<float> s1(sizes[1]);
            std::vector<float> s2(sizes[2]);
            const auto got = bound(c, x, catenae::backing<third>(s2), catenae::backing<first>(s0),
                                   catenae::backing<second>(s1));
            fact(
                sizes == d.backing_sizes()
                    && same_bits(got,
                                 bound(d, x, catenae::backing<line_t>(s0),
                                       catenae::backing<echo_t>(s1), catenae::backing<taps_t>(s2))),
                "R6  a delay_line, a feedback_delay, a two-tap multitap, each in a named steady");
            auto k = c;
            catenae::apply_design<first>(k, line_t::from_spec(fixed.with_frames(40))->design());
            fact(k.stage<0>().inner().latency().nominal != c.stage<0>().inner().latency().nominal,
                 "R5  and the name that binds the backing takes the design");
        }
        {
            // A chain with a name, reset itself: the name is on the chain that is reset.
            const auto c  = catenae::name<first>(catenae::gain<float, 2>(1.0f, 0) | lag_t(a));
            using named_t = std::remove_const_t<decltype(c)>;
            using chain_t = named_t::stage_type;
            const auto d =
                catenae::name<second>(catenae::name<first>(steady(lag_t(a)) | lag_t({5, 9})));
            const auto e = catenae::name<third>(catenae::with_chunk<16>(catenae::name<first>(c)));
            const auto by_view = [&](const auto& chain, auto name, std::vector<float>& line) {
                return bound(chain, x, catenae::backing<decltype(name)>(line));
            };
            struct outer {};
            const auto         f = catenae::name<outer>(catenae::chain(c));
            std::vector<float> line(c.backing_sizes()[0], 9.0f);
            fact(
                same_bits(bound(c, x, catenae::backing<first>(line)), want)
                    && same_bits(bound(c, x, catenae::backing<lag_t>(line)), want)
                    && same_bits(bound(e, x, catenae::backing<third>(line)), want)
                    && same_bits(bound(e, x, catenae::backing<first>(line)), want)
                    && same_bits(by_view(f, outer{}, line), want),
                "R6  a named chain reset by its own name, one inside it and the stage's type");
            auto m = std::make_unique<catenae::memory_of<named_t>>();
            c.reset(m->state, catenae::backing<first>(line));
            fact(same_bits(over(c, *m, x, 64, k_nothing, k_leave), want),
                 "R6  and over its state alone");
            using twice_t = std::remove_const_t<decltype(d)>;
            static_assert(sizeof(named_t) == sizeof(chain_t)
                              && std::is_standard_layout<named_t>::value
                              && std::is_trivially_copyable<named_t>::value
                              && sizeof(twice_t) == sizeof(twice_t::stage_type::stage_type)
                              && std::is_standard_layout<twice_t>::value,
                          "a named chain is the size and the layout of the chain, twice named too");
        }
    }

} // namespace


int main() {
    ports_that_differ();
    the_type_it_holds();
    the_backing_under_a_name();
    std::printf("%d failed\n", s_failed);
    return s_failed == 0 ? 0 : 1;
}
