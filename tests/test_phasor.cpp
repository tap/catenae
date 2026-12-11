/// @file test_phasor.cpp
/// @brief phasor's contract (include/catenae/phasor.h): its phase as a signal, its design, its
/// frequency control and where it rests, and an oscillator kept beside it.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <tuple>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/emit.h"
#include "catenae/oscillator.h"
#include "catenae/phasor.h"
#include "catenae_test/harness.h"
#include "oscillator_support.h"

namespace {

    using catenae::phasor_control;
    using oscillator_test::run;

    template <typename S>
    class phasor : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(phasor, formats, );

    /// A deterministic uniform value on [0, 1).
    struct uniform {
        std::uint32_t s;

        double operator()() {
            s ^= s << 13;
            s ^= s >> 17;
            s ^= s << 5;
            return static_cast<double>(s) / 4294967296.0;
        }
    };

    /// A phase word as the phasor writes it (CAT-PHASOR-001): the word times 2^-31 as a signed
    /// value, in float its top 24 bits.
    template <typename S>
    S written(std::uint32_t u) {
        const std::uint32_t kept = sizeof(S) == sizeof(float) ? (u & 0xFFFFFF00u) : u;
        return static_cast<S>(static_cast<double>(static_cast<std::int32_t>(kept)) / 2147483648.0);
    }

    /// The word a phasor's design realises its frequency or phase as: tone's.
    std::uint32_t word_of(double cycles) {
        return catenae::detail::tone_phase(cycles);
    }


    // @relation(CAT-PHASOR-001, scope=function)
    TYPED_TEST(phasor, FrameNIsThePhaseAfterItsIncrement) {
        using sample = TypeParam;
        uniform u{31u};
        for (int i = 0; i < 200; ++i) {
            const double                  f = u() - 0.5;
            const double                  p = u();
            const catenae::phasor<sample> g(f, p);
            const std::vector<sample>     out   = run(g, 3000, {1, 64, 7});
            const auto                    inc   = static_cast<std::uint32_t>(g.increment());
            std::uint32_t                 phase = word_of(p);
            for (const sample v : out) {
                phase += inc;
                ASSERT_EQ(v, written<sample>(phase)) << f << " at " << p;
                ASSERT_GE(v, sample(-1));
                ASSERT_LT(v, sample(1));
            }
        }
        // The largest word below a wrap is below 1 in either format; in float it is 1 - 2^-23.
        const catenae::phasor<sample> high(0.0, 0.5 - 1.0 / 4294967296.0);
        const sample                  top = run(high, 1, {})[0];
        EXPECT_LT(top, sample(1));
        EXPECT_EQ(top, sizeof(sample) == sizeof(float) ? sample(1) - sample(1.0 / 8388608.0)
                                                       : sample(1) - sample(1.0 / 2147483648.0));
        // A phase at a half is -1: the first value of a cycle in half-cycles.
        EXPECT_EQ(run(catenae::phasor<sample>(0.0, 0.5), 1, {})[0], sample(-1));
    }


    // @relation(CAT-PHASOR-002, scope=function)
    TYPED_TEST(phasor, TheDesignIsRealisedAsAnOscillatorsIs) {
        using sample = TypeParam;
        for (const double f : {0.0, 0.01, 0.123456789, 0.5, 0.75, -0.25, 3.0001, 1e9,
                               std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN()}) {
            const catenae::phasor<sample>        design(catenae::phasor_design{f, 0.3});
            const catenae::oscillator<sample, 1> osc(
                catenae::oscillator_design<sample>{catenae::oscillator_shape::saw, f, sample(1), 0.3});
            EXPECT_EQ(design.design().frequency, osc.design().frequency) << f;
            EXPECT_EQ(design.design().phase, osc.design().phase) << f;
            EXPECT_EQ(design.increment(), osc.increment()) << f;
            const catenae::phasor<sample> again(design.design());
            EXPECT_EQ(run(again, 500, {}), run(design, 500, {})) << f;
        }
        // A design between calls: the frequency from the next frame, the running phase kept.
        catenae::phasor<sample>                 g(catenae::phasor_design{}.with_frequency(0.01).with_phase(0.2));
        typename catenae::phasor<sample>::state st{};
        g.reset(st);
        std::vector<sample> out(10);
        g.generate(st, catenae::span<sample>(out));
        const std::uint32_t at = st.phase;
        g.set_design(catenae::phasor_design{0.03, 0.9});
        EXPECT_EQ(st.phase, at);
        g.generate(st, catenae::span<sample>(out.data(), 1));
        EXPECT_EQ(out[0], written<sample>(at + static_cast<std::uint32_t>(g.increment())));
        // A reset starts at the design's phase.
        g.reset(st);
        EXPECT_EQ(st.phase, word_of(0.9));
    }


    // @relation(CAT-PHASOR-003, scope=function)
    TYPED_TEST(phasor, AFrequencyControlIsItsIncrement) {
        using sample     = TypeParam;
        using controlled = catenae::phasor<sample, phasor_control::frequency>;
        uniform             u{77u};
        std::vector<sample> c(4000);
        for (std::size_t i = 0; i < c.size(); ++i) {
            c[i] = i % 97 == 0 ? std::numeric_limits<sample>::quiet_NaN() : static_cast<sample>(2.4 * u() - 1.2);
        }
        const controlled          g(0.01, 0.4);
        const std::vector<sample> out   = run(g, c.size(), {13, 64, 1}, c.data());
        std::uint32_t             phase = word_of(0.4);
        for (std::size_t i = 0; i < c.size(); ++i) {
            phase += static_cast<std::uint32_t>(oscillator_test::increment_of(c[i]));
            ASSERT_EQ(out[i], written<sample>(phase)) << i;
        }
        // Held: the last frame's increment.
        typename controlled::state st{};
        g.reset(st);
        std::vector<sample> some(5);
        g.generate(st, catenae::span<sample>(some), catenae::span<const sample>(c.data(), 5));
        const std::uint32_t before = st.phase;
        std::vector<sample> held(3);
        g.generate_held(st, catenae::span<sample>(held));
        const auto last = static_cast<std::uint32_t>(oscillator_test::increment_of(c[4]));
        EXPECT_EQ(held[2], written<sample>(before + 3u * last));
    }


    // @relation(CAT-PHASOR-004, scope=function)
    TYPED_TEST(phasor, AFrequencyControlRestsWhereItsConversionPutsTheDesign) {
        using sample     = TypeParam;
        using controlled = catenae::phasor<sample, phasor_control::frequency>;
        for (int hz = 20; hz <= 20000; hz += 101) {
            const double     f = hz / 48000.0;
            const controlled g(f);
            ASSERT_EQ(oscillator_test::increment_of(g.rest_frequency()), g.increment()) << hz;
            ASSERT_EQ(g.increment(), (catenae::oscillator<sample, 1, catenae::oscillator_control::frequency>(
                                          catenae::oscillator_design<sample>{catenae::oscillator_shape::saw, f})
                                          .increment()))
                << hz;
            typename controlled::state st{};
            g.reset(st);
            std::vector<sample> held(16);
            g.generate_held(st, catenae::span<sample>(held));
            ASSERT_EQ(held[15], written<sample>(16u * static_cast<std::uint32_t>(g.increment()))) << hz;
        }
    }


    // A phasor and an oscillator given one frequency control make the same increments, so the
    // phasor's frame n is the oscillator's phase at frame n + 1, at every frame.
    // @relation(CAT-PHASOR-005, scope=function)
    TYPED_TEST(phasor, APhasorAndAnOscillatorStayTogether) {
        using sample = TypeParam;
        using osc    = catenae::oscillator<sample, 1, catenae::oscillator_control::frequency>;
        using ph     = catenae::phasor<sample, phasor_control::frequency>;
#if defined(CATENAE_TEST_EMULATED)
        constexpr std::size_t frames = 20000;
#else
        constexpr std::size_t frames = 1000000;
#endif
        uniform             u{5u};
        const osc           o(catenae::oscillator_design<sample>{catenae::oscillator_shape::triangle, 0.02});
        const ph            p(0.02);
        typename osc::state os{};
        typename ph::state  ps{};
        o.reset(os);
        p.reset(ps);
        std::vector<sample> a(512);
        std::vector<sample> b(512);
        std::vector<sample> c(512);
        std::size_t         done = 0;
        while (done < frames) {
            const auto n = static_cast<std::size_t>(1.0 + 511.0 * u());
            for (std::size_t i = 0; i < n; ++i) {
                c[i] = static_cast<sample>(0.03 + 0.029 * std::sin(1e-4 * static_cast<double>(done + i))
                                           + 1e-3 * (u() - 0.5));
            }
            o.generate(os, catenae::span<sample>(a.data(), n), catenae::span<const sample>(c.data(), n));
            p.generate(ps, catenae::span<sample>(b.data(), n), catenae::span<const sample>(c.data(), n));
            ASSERT_EQ(os.phase, ps.phase) << done;
            ASSERT_EQ(b[n - 1], written<sample>(os.phase)) << done;
            done += n;
        }
    }


    // The harness's checks on emit of each type, and the control each declares.
    // @relation(CAT-PHASOR-001, CAT-PHASOR-003, CAT-PHASOR-004, CAT-PHASOR-006, scope=function)
    TYPED_TEST(phasor, MeetsTheGeneratorContract) {
        using sample = TypeParam;
        static_assert(
            std::is_same<typename catenae::phasor<sample, phasor_control::frequency>::controls,
                         catenae::control_list<catenae::control_port_for<sample, catenae::unit::frequency>>>::value,
            "the frequency");
        static_assert(!catenae::generator_traits<catenae::phasor<sample>>::has_controls, "none");
        {
            const auto e = catenae::emit{catenae::phasor<sample>(0.0137, 0.2)};
            EXPECT_TRUE(catenae_test::reset_ignores_storage(e, 1000));
            EXPECT_TRUE(catenae_test::counts_are_exact(e, 2000));
            EXPECT_TRUE(catenae_test::arrival_numbers_hold(e, true, 64));
            EXPECT_TRUE(catenae_test::splitting_is_bit_exact(e, 1500));
        }
        {
            using controlled  = catenae::phasor<sample, phasor_control::frequency>;
            const auto e      = catenae::emit{controlled(0.0137, 0.2)};
            const auto moving = [](std::size_t i) {
                return static_cast<sample>(0.05 + 0.04 * std::sin(0.031 * static_cast<double>(i)));
            };
            const auto sig = catenae_test::signals(moving);
            EXPECT_TRUE(catenae_test::reset_ignores_storage(e, 1000, sig));
            EXPECT_TRUE(catenae_test::splitting_is_bit_exact(e, 1500, sig));
            const sample steady = sample(0.0377);
            EXPECT_TRUE(catenae_test::steady_control_is_its_design(
                e, catenae_test::signals([steady](std::size_t) { return steady; }),
                catenae::emit{catenae::phasor<sample>(oscillator_test::increment_of(steady) / 4294967296.0, 0.2)},
                0.0));
            const sample rest = controlled(0.0137).rest_frequency();
            EXPECT_TRUE(catenae_test::held_is_run_repeating(
                e, sig, catenae_test::signals([rest](std::size_t) { return rest; })));
            const auto wild = [&](std::size_t i) {
                return i % 4 == 0 ? std::numeric_limits<sample>::quiet_NaN() : (i % 4 == 1 ? sample(5) : moving(i));
            };
            EXPECT_TRUE(catenae_test::wild_control_is_clamped(
                e, catenae_test::signals(wild),
                std::make_tuple([](sample c) { return oscillator_test::clamped_frequency(c); })));
        }
    }

} // namespace
