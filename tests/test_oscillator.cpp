/// @file test_oscillator.cpp
/// @brief oscillator's contract (include/catenae/oscillator.h): its shapes, its kernel against
/// the shape's path through a triangle, its controls, its design and its generator contract.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <tuple>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/emit.h"
#include "catenae/named.h"
#include "catenae/oscillator.h"
#include "catenae/phasor.h"
#include "catenae/tone.h"
#include "catenae_test/harness.h"
#include "oscillator_fingerprints.h"
#include "oscillator_support.h"

namespace {

    using catenae::oscillator_control;
    using catenae::oscillator_shape;
    using oscillator_test::reference;
    using oscillator_test::reference_controls;
    using oscillator_test::run;

    template <typename S>
    class oscillator : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(oscillator, formats, );

    template <typename S>
    using design = catenae::oscillator_design<S>;

    constexpr oscillator_control k_frequency = oscillator_control::frequency;
    constexpr oscillator_control k_sync      = oscillator_control::sync;
    constexpr oscillator_control k_both      = oscillator_control::frequency | oscillator_control::sync;

    /// The format's rounding against the reference, of the amplitude (CAT-OSCILLATOR-012).
    template <typename S>
    constexpr double rounding = sizeof(S) == sizeof(float) ? 4.0e-7 : 1.0e-15;

    /// What the reference resolves of that: it is in long double, and where that is no wider than
    /// double (32-bit Arm's, Apple's arm64, MSVC's) it cannot resolve double's rounding, so there
    /// the double stage is held to float's bound here, and its bits to the host's by the pins.
    template <typename S>
    constexpr double reference_rounding = LDBL_MANT_DIG > DBL_MANT_DIG ? rounding<S> : rounding<float>;

    /// In a frame a restart touches, and the next, a word of phase over the increment in words
    /// moves a step by that fraction of a frame (CAT-OSCILLATOR-012).
    constexpr double k_restart_words = 2.5;

    /// The searches' counts: fewer under an emulator, where the reference's long double is a
    /// software double.
#if defined(CATENAE_TEST_EMULATED)
    constexpr int k_designs = 40;
#else
    constexpr int k_designs = 400;
#endif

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

    /// The sample bits of a value.
    template <typename S>
    bool same_bits(S a, S b) {
        return std::memcmp(&a, &b, sizeof a) == 0;
    }

    /// The control and sync signals of one search: a frequency control that is a sine over the
    /// range or noise with its ends, and a sync source that runs either way.
    template <typename S>
    struct signals {
        std::vector<S> frequency;
        std::vector<S> sync;
    };

    template <typename S>
    signals<S> signals_of(uniform& u, std::size_t frames, double span, bool noise) {
        signals<S>   s{std::vector<S>(frames), std::vector<S>(frames)};
        const double centre = 0.5 * span * (2.0 * u() - 1.0);
        const double depth  = 0.5 * span * u();
        const double rate   = 0.5 * u();
        const double source = span * (u() - 0.5);
        const double start  = u();
        for (std::size_t i = 0; i < frames; ++i) {
            double f = noise ? span * (2.0 * u() - 1.0)
                             : centre + depth * std::sin(6.283185307179586 * rate * static_cast<double>(i));
            if (noise && i % 61 == 0) {
                f = i % 122 == 0 ? 1.0 : -1.0;
            }
            s.frequency[i]     = static_cast<S>(f);
            const double turns = start + source * static_cast<double>(i + 1);
            s.sync[i]          = static_cast<S>(2.0 * (turns - std::floor(turns + 0.5)));
        }
        return s;
    }

    /// Whether frame n is one a restart touches: its own or the frame before's.
    template <typename S>
    std::vector<bool> restarted(const std::vector<S>& sync, std::size_t frames) {
        std::vector<bool> touched(frames + 1, false);
        std::int32_t      before = 0;
        for (std::size_t n = 0; n < frames; ++n) {
            const std::int32_t m = oscillator_test::phase_word_of(sync[n]);
            if (oscillator_test::rose(before, m)) {
                touched[n] = touched[n + 1] = true;
            }
            before = m;
        }
        return touched;
    }

    /// The largest increment's magnitude over a run, in words, the frame's own: the stage's, or
    /// a frequency control's at that frame.
    template <typename S>
    double words_at(std::int32_t increment, const S* frequency, std::size_t n) {
        const std::int32_t inc = frequency != nullptr ? oscillator_test::increment_of(frequency[n]) : increment;
        return std::fabs(static_cast<double>(inc));
    }

    /// The worst of a run against the reference, of the amplitude, beyond the tolerance: 0 where
    /// every frame is within it.
    template <typename S, oscillator_control Control>
    double beyond_reference(const design<S>& d, const signals<S>& sig, std::size_t frames,
                            const std::vector<std::size_t>& sizes, double* worst_seen) {
        const catenae::oscillator<S, 1, Control> osc(d);
        constexpr bool                           fm   = (static_cast<unsigned>(Control) & 1u) != 0u;
        constexpr bool                           sync = (static_cast<unsigned>(Control) & 2u) != 0u;
        std::vector<S>                           out;
        if constexpr (Control == oscillator_control::none) {
            out = run(osc, frames, sizes);
        }
        else if constexpr (Control == k_frequency) {
            out = run(osc, frames, sizes, sig.frequency.data());
        }
        else if constexpr (Control == k_sync) {
            out = run(osc, frames, sizes, sig.sync.data());
        }
        else {
            out = run(osc, frames, sizes, sig.frequency.data(), sig.sync.data());
        }
        const reference_controls<S> rc{fm ? sig.frequency.data() : nullptr, sync ? sig.sync.data() : nullptr};
        const auto                  y       = reference<S>(osc.design(), frames, rc, fm);
        const std::vector<bool>     touched = sync ? restarted(sig.sync, frames) : std::vector<bool>(frames + 1);
        const double                a       = std::fabs(static_cast<double>(d.amplitude));
        double                      beyond  = 0.0;
        for (std::size_t n = 0; n < frames; ++n) {
            const double e         = std::fabs(static_cast<double>(out[n]) - static_cast<double>(y[n])) / a;
            double       tolerance = reference_rounding<S>;
            if (touched[n]) {
                const double words =
                    std::max(1.0, std::min(words_at(osc.increment(), rc.frequency, n),
                                           n > 0 ? words_at(osc.increment(), rc.frequency, n - 1) : 1e300));
                tolerance += k_restart_words / words;
            }
            else if (worst_seen != nullptr) {
                *worst_seen = std::max(*worst_seen, e);
            }
            beyond = std::max(beyond, e - tolerance);
            if (!(std::fabs(static_cast<double>(out[n])) <= a)) {
                return 1.0; // the bound, CAT-OSCILLATOR-004
            }
        }
        return beyond;
    }

    /// A design at random: a straight shape, any frequency either way, any phase and width.
    template <typename S>
    design<S> straight(uniform& u, int i, double span) {
        design<S> d{};
        d.shape     = static_cast<oscillator_shape>(i % 3);
        d.frequency = span * (u() - 0.5);
        d.phase     = u();
        d.width     = 0.02 + 0.96 * u();
        d.amplitude = static_cast<S>((i % 7 == 0 ? -1.0 : 1.0) * (0.1 + 0.9 * u()));
        return d;
    }


    // @relation(CAT-OSCILLATOR-001, scope=function)
    TYPED_TEST(oscillator, AnUntouchedFrameIsTheShape) {
        using sample = TypeParam;
        for (const oscillator_shape shape :
             {oscillator_shape::saw, oscillator_shape::pulse, oscillator_shape::triangle}) {
            const design<sample>                 d{shape, 0.0021, sample(0.75), 0.3, 0.37};
            const catenae::oscillator<sample, 2> osc(d);
            const std::vector<sample>            out = run(osc, 4000, {});
            const auto    r         = oscillator_test::rows_of(oscillator_test::realised_of(osc.design()));
            std::uint32_t u         = static_cast<std::uint32_t>(osc.design().phase * 4294967296.0);
            const auto    inc       = static_cast<std::uint32_t>(osc.design().frequency * 4294967296.0);
            const auto    w         = static_cast<std::uint64_t>(r.w * 4294967296.0L); // 2^32 for a saw
            int           untouched = 0;
            for (std::size_t n = 1; n + 1 < 4000; ++n) {
                const std::uint32_t at = u + static_cast<std::uint32_t>(n) * inc;
                // No edge in the move into this frame or out of it.
                const auto passes = [&](std::uint32_t from) {
                    const std::uint32_t to = from + inc;
                    return to < from || (shape != oscillator_shape::saw && from < w && to >= w);
                };
                if (passes(at - inc) || passes(at)) {
                    continue;
                }
                const long double p    = static_cast<long double>(at) / oscillator_test::k_cycle;
                const long double want = oscillator_test::shape_at(r, p, p) * 0.75L;
                ASSERT_NEAR(static_cast<double>(out[2 * n]), static_cast<double>(want), 0.75 * rounding<sample>) << n;
                ASSERT_TRUE(same_bits(out[2 * n], out[2 * n + 1])) << "every channel alike, frame " << n;
                ++untouched;
            }
            EXPECT_GT(untouched, 3900);
        }
        // A cycle starts at phase 0: a saw at its lowest, a pulse going high, a triangle at its lowest.
        for (const oscillator_shape shape : {oscillator_shape::saw, oscillator_shape::triangle}) {
            const catenae::oscillator<sample, 1> osc(design<sample>{shape, 0.0});
            EXPECT_EQ(run(osc, 3, {})[1], sample(-1));
        }
        EXPECT_EQ(run(catenae::oscillator<sample, 1>(design<sample>{oscillator_shape::pulse, 0.0}), 3, {})[1],
                  sample(1));
    }


    // An edge a fraction d before sample n + 1 changes samples n and n + 1 by the kernel's two
    // expressions and no other sample: a saw of 1/8 cycle a frame from 5/16 passes its step of -2
    // between frames 5 and 6 and between 13 and 14, each time half a frame before the later.
    // @relation(CAT-OSCILLATOR-002, CAT-OSCILLATOR-003, scope=function)
    TYPED_TEST(oscillator, AnEdgeChangesTwoSamplesAndNoOther) {
        using sample = TypeParam;
        const catenae::oscillator<sample, 1> osc(design<sample>{oscillator_shape::saw, 0.125, sample(1), 0.3125});
        const std::vector<sample>            out = run(osc, 16, {});
        for (std::size_t n = 0; n < 16; ++n) {
            const double p    = 0.3125 + 0.125 * static_cast<double>(n);
            double       want = 2.0 * (p - std::floor(p)) - 1.0;
            const double d    = 0.5;
            const double h    = -2.0;
            if (n == 5 || n == 13) {
                want += h * d * d / 2.0; // the sample before the edge
            }
            if (n == 6 || n == 14) {
                want += -h * (1.0 - d) * (1.0 - d) / 2.0; // the sample after it
            }
            EXPECT_EQ(static_cast<double>(out[n]), want) << n;
        }
    }


    // A sync source that rises through 0 `ahead` frames on, `dm` of a frame before the frame's
    // end, from `reach` below 0.
    template <typename S>
    signals<S> rising_after(std::size_t ahead, double dm, double reach) {
        signals<S> sig{std::vector<S>(ahead + 3u), std::vector<S>(ahead + 3u)};
        for (std::size_t k = 0; k < ahead; ++k) {
            sig.sync[k] = static_cast<S>(-(1.0 - 0.999 * dm) * reach);
        }
        sig.sync[ahead] = static_cast<S>(0.999 * dm * reach);
        for (std::size_t k = ahead + 1u; k < sig.sync.size(); ++k) {
            sig.sync[k] = S(0.96);
        }
        return sig;
    }


    // A design i whose increment is from `low` to `high` words that begins a frame or three
    // ahead of an edge and is restarted there, backwards and forwards; and again with a
    // frequency control turning there.
    template <typename S>
    void on_an_edge(uniform& u, std::uint32_t low, std::uint32_t high, int i) {
        const double        size = low * std::exp(std::log(static_cast<double>(high) / static_cast<double>(low)) * u());
        const auto          words = std::max(low, std::min(high, static_cast<std::uint32_t>(size + 0.5)));
        const auto          shape = static_cast<oscillator_shape>(i % 3);
        const auto          width = shape == oscillator_shape::triangle
                                        ? 0x80000000u
                                        : static_cast<std::uint32_t>((0.02 + 0.96 * u()) * 4294967296.0);
        const std::uint32_t edge  = shape == oscillator_shape::saw || (i / 3) % 2 == 0 ? 0u : width;
        const std::uint32_t lead  = 1u + static_cast<std::uint32_t>(u() * 3.0); // the frames ahead
        const std::size_t   ahead = lead;
        const double        dm    = i % 4 == 0 ? 0.25 * static_cast<double>(i % 5) : u();
        const double        reach = 0.05 + 0.9 * u();
        signals<S>          sig   = rising_after<S>(ahead, dm, reach);
        for (int direction = 0; direction < 2; ++direction) {
            const double        sign = direction == 0 ? -1.0 : 1.0;
            const std::uint32_t step = direction == 0 ? 0u - words : words;
            const std::uint32_t back = edge - step * lead;
            design<S>           d{shape, sign * words / 4294967296.0, S(1), back / 4294967296.0, width / 4294967296.0};
            EXPECT_LE((beyond_reference<S, k_sync>(d, sig, sig.sync.size(), {}, nullptr)), 0.0)
                << "on an edge, " << words << " words, " << (direction == 0 ? "backwards" : "forwards");
            const double c = sign * words / 2147483648.0;
            for (std::size_t k = 0; k < sig.frequency.size(); ++k) {
                sig.frequency[k] = static_cast<S>(k < ahead ? -c : c);
            }
            const std::uint32_t on = edge + step * lead;
            d.phase                = on / 4294967296.0;
            EXPECT_LE((beyond_reference<S, k_both>(d, sig, sig.sync.size(), {}, nullptr)), 0.0)
                << "turning on an edge, " << words << " words";
        }
    }


    // Each sample is the shape's path through the triangle, whatever the controls do; the
    // searches of the bound begin on an edge, run backwards and restart there.
    // @relation(CAT-OSCILLATOR-002, CAT-OSCILLATOR-003, CAT-OSCILLATOR-004, CAT-OSCILLATOR-012, scope=function)
    TYPED_TEST(oscillator, EverySampleIsTheShapeThroughTheTriangle) {
        using sample            = TypeParam;
        constexpr std::size_t N = 384;
        uniform               u{0x12345678u + static_cast<std::uint32_t>(sizeof(sample))};
        double                seen = 0.0;
        for (int i = 0; i < k_designs; ++i) {
            const design<sample>           d   = straight<sample>(u, i, i % 5 == 0 ? 0.02 : 1.0);
            const signals<sample>          sig = signals_of<sample>(u, N, i % 5 == 0 ? 0.02 : 1.0, i % 2 == 0);
            const std::vector<std::size_t> sizes{1u + static_cast<std::size_t>(i % 17), 5u, 1u};
            EXPECT_LE((beyond_reference<sample, oscillator_control::none>(d, sig, N, sizes, &seen)), 0.0)
                << "free, " << i;
            EXPECT_LE((beyond_reference<sample, k_frequency>(d, sig, N, sizes, &seen)), 0.0) << "frequency, " << i;
            EXPECT_LE((beyond_reference<sample, k_sync>(d, sig, N, sizes, &seen)), 0.0) << "sync, " << i;
            EXPECT_LE((beyond_reference<sample, k_both>(d, sig, N, sizes, &seen)), 0.0) << "both, " << i;
        }
        // Begin on an edge, a frame or three ahead of it, and be restarted there, backwards and
        // forwards, the increment from a word up; and with a frequency control turning there too.
        const std::uint32_t bands[4][2] = {{1u, 16u}, {17u, 1000u}, {1001u, 1u << 20}, {(1u << 20) + 1u, 0x7FFFFFFFu}};
        for (const auto& band : bands) {
            for (int i = 0; i < k_designs; ++i) {
                on_an_edge<sample>(u, band[0], band[1], i);
            }
        }
        ::testing::Test::RecordProperty("worst_untouched", std::to_string(seen));
#if !defined(CATENAE_TEST_EMULATED)
        // The requirement's figures, to their last digit; double's where the reference resolves it.
        if (sizeof(sample) == sizeof(float)) {
            EXPECT_NEAR(seen, 3.153e-7, 0.0005e-7);
        }
        else if (LDBL_MANT_DIG > DBL_MANT_DIG) {
            EXPECT_NEAR(seen, 4.923e-16, 0.0005e-16);
        }
#endif
        std::printf("[ measure ] %s: the worst sample against the path through the triangle, away from a restart, "
                    "%.3e of the amplitude\n",
                    sizeof(sample) == 4 ? "float" : "double", seen);
    }


    // The first frame after a reset turns nothing; a later change of increment adds a sixth of
    // the turn on that sample.
    // @relation(CAT-OSCILLATOR-002, CAT-OSCILLATOR-003, scope=function)
    TYPED_TEST(oscillator, ATurnOfTheIncrementAddsASixthOfIt) {
        using sample     = TypeParam;
        using controlled = catenae::oscillator<sample, 1, k_frequency>;
        const controlled osc(design<sample>{oscillator_shape::triangle, 0.0, sample(1), 0.1});
        // A control at Nyquist from a design at rest: the first sample is the shape's.
        const std::vector<sample> first{sample(0.001), sample(0.001), sample(0.003), sample(0.003)};
        const std::vector<sample> out   = run(osc, 4, {}, first.data());
        const double              start = osc.design().phase; // the word nearest 0.1
        EXPECT_NEAR(static_cast<double>(out[0]), 4.0 * start - 1.0, rounding<sample>)
            << "the first frame turns nothing";
        // Frame 2's increment is 0.003 of Nyquist where frame 1's was 0.001: the slope, 4 a cycle,
        // times the change in cycles a frame, a sixth of it on sample 2.
        const double inc1 = oscillator_test::increment_of(sample(0.001)) / 4294967296.0;
        const double inc3 = oscillator_test::increment_of(sample(0.003)) / 4294967296.0;
        const double p2   = start + 2.0 * inc1;
        EXPECT_NEAR(static_cast<double>(out[2]), 4.0 * p2 - 1.0 + 4.0 * (inc3 - inc1) / 6.0, rounding<sample>);
        EXPECT_NEAR(static_cast<double>(out[3]), 4.0 * (p2 + inc3) - 1.0, rounding<sample>)
            << "and the next is the shape";
    }


    // @relation(CAT-OSCILLATOR-004, scope=function)
    TYPED_TEST(oscillator, NoSampleExceedsTheAmplitude) {
        using sample            = TypeParam;
        constexpr std::size_t N = 2048;
        uniform               u{99u};
        for (int i = 0; i < k_designs; ++i) {
            design<sample>        d   = straight<sample>(u, i, 1.0);
            const signals<sample> sig = signals_of<sample>(u, N, 1.0, i % 2 == 1);
            if (i % 4 == 3) {
                d.shape = oscillator_shape::sine;
            }
            const catenae::oscillator<sample, 1, k_both> osc(d);
            const double                                 a = std::fabs(static_cast<double>(d.amplitude));
            for (const sample v : run(osc, N, {1, 17, 3}, sig.frequency.data(), sig.sync.data())) {
                ASSERT_LE(std::fabs(static_cast<double>(v)), a) << i;
            }
            // A design set between calls, unlike the last: what its edge left is added and held.
            catenae::oscillator<sample, 1>                 free(d);
            typename catenae::oscillator<sample, 1>::state st{};
            free.reset(st);
            std::vector<sample> out(37);
            for (int call = 0; call < 8; ++call) {
                free.generate(st, catenae::span<sample>(out));
                for (const sample v : out) {
                    ASSERT_LE(std::fabs(static_cast<double>(v)),
                              std::fabs(static_cast<double>(free.design().amplitude)));
                }
                free.set_design(straight<sample>(u, i + call, 1.0));
            }
        }
    }


    // @relation(CAT-OSCILLATOR-005, scope=function)
    TYPED_TEST(oscillator, TheDesignsFrequencyIsTonesWord) {
        using sample        = TypeParam;
        const auto realised = [](double f) {
            return catenae::oscillator<sample, 1>(design<sample>{oscillator_shape::saw, f}).design().frequency;
        };
        for (const double f : {0.0, 0.01, 0.123456789, 0.25, 0.5, 0.75, -0.25, 3.0001, -7.9}) {
            EXPECT_EQ(realised(f), (catenae::tone<sample, 1>(f).frequency())) << f;
        }
        EXPECT_EQ(realised(std::numeric_limits<double>::infinity()), 0.0);
        EXPECT_EQ(realised(std::numeric_limits<double>::quiet_NaN()), 0.0);
        EXPECT_EQ(realised(1e9), 0.0);
        // 0.75 is -0.25: the saw runs backwards, falling.
        const catenae::oscillator<sample, 1> back(design<sample>{oscillator_shape::saw, 0.75, sample(1), 0.6});
        const catenae::oscillator<sample, 1> minus(design<sample>{oscillator_shape::saw, -0.25, sample(1), 0.6});
        EXPECT_EQ(run(back, 64, {}), run(minus, 64, {}));
        EXPECT_LT(run(back, 2, {})[1], run(back, 2, {})[0]) << "falling";
        EXPECT_LT(back.increment(), 0);
        // A width held a word inside either end, and the lowest where it is not a number.
        const auto width = [](double w) {
            return catenae::oscillator<sample, 1>(design<sample>{oscillator_shape::pulse, 0.01, sample(1), 0.0, w})
                .design()
                .width;
        };
        EXPECT_EQ(width(0.0), 1.0 / 4294967296.0);
        EXPECT_EQ(width(-3.0), 1.0 / 4294967296.0);
        EXPECT_EQ(width(1.0), 1.0 - 1.0 / 4294967296.0);
        EXPECT_EQ(width(std::numeric_limits<double>::quiet_NaN()), 1.0 / 4294967296.0);
        EXPECT_EQ(width(0.25), 0.25);
        // A negative amplitude inverts the shape, every sample the positive one's negation.
        for (const oscillator_shape shape :
             {oscillator_shape::saw, oscillator_shape::pulse, oscillator_shape::triangle, oscillator_shape::sine}) {
            const auto up =
                run(catenae::oscillator<sample, 1>(design<sample>{shape, 0.0371, sample(0.5), 0.2, 0.3}), 512, {});
            const auto down =
                run(catenae::oscillator<sample, 1>(design<sample>{shape, 0.0371, sample(-0.5), 0.2, 0.3}), 512, {});
            for (std::size_t n = 0; n < up.size(); ++n) {
                ASSERT_EQ(down[n], -up[n]) << n;
            }
        }
        // The design given back is the one realised, and makes the same oscillator.
        const design<sample>                 asked{oscillator_shape::pulse, 0.0123456, sample(0.3), 0.77777, 0.3333};
        const catenae::oscillator<sample, 2> a(asked);
        const catenae::oscillator<sample, 2> b(a.design());
        EXPECT_EQ(run(a, 999, {}), run(b, 999, {}));
        EXPECT_EQ(a.design().shape, oscillator_shape::pulse);
        EXPECT_EQ(a.design().amplitude, sample(0.3));
        static_assert(std::is_trivially_copyable<catenae::oscillator<sample, 2, k_both>>::value, "a configuration");
    }


    // @relation(CAT-OSCILLATOR-006, scope=function)
    TYPED_TEST(oscillator, AFrequencyControlIsItsIncrement) {
        using sample = TypeParam;
        EXPECT_EQ(catenae::detail::oscillator_increment(sample(1)), 0x7FFFFFFF);
        EXPECT_EQ(catenae::detail::oscillator_increment(sample(7)), 0x7FFFFFFF);
        EXPECT_EQ(catenae::detail::oscillator_increment(std::numeric_limits<sample>::infinity()), 0x7FFFFFFF);
        EXPECT_EQ(catenae::detail::oscillator_increment(sample(-1)), -0x7FFFFFFF - 1);
        EXPECT_EQ(catenae::detail::oscillator_increment(-std::numeric_limits<sample>::infinity()), -0x7FFFFFFF - 1);
        EXPECT_EQ(catenae::detail::oscillator_increment(std::numeric_limits<sample>::quiet_NaN()), 0);
        EXPECT_EQ(catenae::detail::oscillator_increment(-std::numeric_limits<sample>::quiet_NaN()), 0);
        EXPECT_EQ(catenae::detail::oscillator_increment(sample(0.5)), 0x40000000);
        EXPECT_EQ(catenae::detail::oscillator_increment(sample(-0.5)), -0x40000000);
        EXPECT_EQ(catenae::detail::oscillator_increment(sample(1.5) / sample(2147483648.0)), 1)
            << "its fraction dropped";
        EXPECT_EQ(catenae::detail::oscillator_increment(sample(-1.5) / sample(2147483648.0)), -1) << "toward zero";
        uniform u{7u};
        for (int i = 0; i < 100000; ++i) {
            const auto c = static_cast<sample>(2.4 * u() - 1.2);
            ASSERT_EQ(catenae::detail::oscillator_increment(c), oscillator_test::increment_of(c)) << c;
        }
        // A control that does not move is the free oscillator of its increment, bit for bit.
        for (const double c : {0.0183, -0.0183, 0.6, -0.97, 0.0}) {
            const sample         value = static_cast<sample>(c);
            const auto           inc   = oscillator_test::increment_of(value);
            const design<sample> d{oscillator_shape::pulse, 0.3, sample(0.8), 0.4, 0.2};
            design<sample>       free = d;
            free.frequency            = static_cast<double>(inc) / 4294967296.0;
            const std::vector<sample> held(777, value);
            EXPECT_EQ(run(catenae::oscillator<sample, 2, k_frequency>(d), 777, {5, 64}, held.data()),
                      run(catenae::oscillator<sample, 2>(free), 777, {}))
                << c;
        }
    }


    // @relation(CAT-OSCILLATOR-007, scope=function)
    TYPED_TEST(oscillator, AFrequencyControlRestsWhereItsConversionPutsTheDesign) {
        using sample   = TypeParam;
        int  unlike    = 0;
        long most_from = 0;
        for (const double rate : {44100.0, 48000.0, 96000.0}) {
            for (int hz = 20; hz <= 20000; hz += 7) {
                const design<sample>                              d{oscillator_shape::saw, hz / rate};
                const catenae::oscillator<sample, 1, k_frequency> controlled(d);
                const catenae::oscillator<sample, 1>              free(d);
                // The rest is the value whose conversion is the controlled type's increment.
                ASSERT_EQ(oscillator_test::increment_of(controlled.rest_frequency()), controlled.increment()) << hz;
                ASSERT_EQ(controlled.rest_frequency(),
                          static_cast<sample>(static_cast<double>(free.increment()) / 2147483648.0 * 1.0))
                    << hz;
                const long from =
                    std::labs(static_cast<long>(controlled.increment()) - static_cast<long>(free.increment()));
                most_from = std::max(most_from, from);
                unlike += from != 0 ? 1 : 0;
                // The held form from a reset is the free oscillator of that increment.
                typename catenae::oscillator<sample, 1, k_frequency>::state st{};
                controlled.reset(st);
                std::array<sample, 8> held{};
                controlled.generate_held(st, catenae::span<sample>(held));
                design<sample> rest = d;
                rest.frequency      = static_cast<double>(controlled.increment()) / 4294967296.0;
                const auto want     = run(catenae::oscillator<sample, 1>(rest), 8, {});
                ASSERT_TRUE(std::equal(held.begin(), held.end(), want.begin())) << hz;
            }
        }
        if (sizeof(sample) == sizeof(double)) {
            EXPECT_EQ(unlike, 0) << "in double the controlled type rests at the free one's increment";
        }
        else {
            EXPECT_EQ(unlike, 8154) << "the requirement's count in float";
        }
        // A controlled oscillator and phasor of a constant design are constants, their rest made
        // in a constant expression.
        constexpr catenae::oscillator<sample, 1, k_both> constant(
            design<sample>{oscillator_shape::saw, 440.0 / 48000.0});
        constexpr catenae::phasor<sample, catenae::phasor_control::frequency> source(440.0 / 48000.0);
        static_assert(constant.increment() == source.increment(), "one rest, made at compile time");
        EXPECT_EQ(constant.increment(), oscillator_test::increment_of(constant.rest_frequency()));
        EXPECT_LE(most_from, 64) << "in float up to 64 words from it";
        std::printf("[ measure ] %s: a controlled type's rest, %d designs of whole hertz unlike the free one's, at "
                    "most %ld words from it\n",
                    sizeof(sample) == 4 ? "float" : "double", unlike, most_from);
    }


    // @relation(CAT-OSCILLATOR-008, scope=function)
    TYPED_TEST(oscillator, ASyncSourceRisingThroughZeroRestartsIt) {
        using sample = TypeParam;
        using synced = catenae::oscillator<sample, 1, k_sync>;
        const synced osc(design<sample>{oscillator_shape::saw, 0.01, sample(1), 0.25});
        // From a reset the source is taken at 0: -1e-9 is the word -2 and restarts it at 0.25.
        const auto restarted_at = [&](sample first, sample second) {
            typename synced::state st{};
            osc.reset(st);
            std::array<sample, 3>       out{};
            const std::array<sample, 3> sync{first, second, second};
            osc.generate(st, catenae::span<sample>(out), catenae::span<const sample>(sync));
            return st.phase;
        };
        const std::uint32_t free_phase = 0x40000000u + 3u * static_cast<std::uint32_t>(osc.increment());
        EXPECT_NE(restarted_at(sample(-1e-9), sample(0.25)), free_phase) << "the word -2 is below 0";
        EXPECT_EQ(restarted_at(sample(-4e-10), sample(0.25)), free_phase) << "the word 0 is not below 0";
        EXPECT_EQ(catenae::detail::oscillator_phase(sample(-1e-9)), -2);
        EXPECT_EQ(catenae::detail::oscillator_phase(sample(-4e-10)), 0);
        // A value out of the range wraps, not finite is -1, and past the last odd integer is 0.
        uniform u{11u};
        for (int i = 0; i < 100000; ++i) {
            const sample c = static_cast<sample>((u() - 0.5) * (i % 3 == 0 ? 2e6 : 9.0));
            ASSERT_EQ(catenae::detail::oscillator_phase(c), oscillator_test::phase_word_of(c)) << c;
        }
        EXPECT_EQ(catenae::detail::oscillator_phase(std::numeric_limits<sample>::infinity()), -0x7FFFFFFF - 1);
        EXPECT_EQ(catenae::detail::oscillator_phase(std::numeric_limits<sample>::quiet_NaN()), -0x7FFFFFFF - 1);
        EXPECT_EQ(catenae::detail::oscillator_phase(sample(1)), -0x7FFFFFFF - 1);
        EXPECT_EQ(catenae::detail::oscillator_phase(sample(2.5)), 0x40000000);
        EXPECT_EQ(
            catenae::detail::oscillator_phase(sizeof(sample) == 4 ? sample(33554432.0) : sample(18014398509481984.0)),
            0);
        // A restart a quarter of a frame before sample 2 puts the phase at the design's and moves
        // it the rest of the frame: the part after the restart, a quarter of the increment.
        typename synced::state st{};
        osc.reset(st);
        std::array<sample, 2>       out{};
        const std::array<sample, 2> sync{sample(-0.375), sample(0.125)}; // half a cycle less a word would be the most
        osc.generate(st, catenae::span<sample>(out), catenae::span<const sample>(sync));
        EXPECT_EQ(st.phase, 0x40000000u + static_cast<std::uint32_t>(osc.increment() / 4));
    }


    // @relation(CAT-OSCILLATOR-009, scope=function)
    TYPED_TEST(oscillator, WhatDoesNotRestartIt) {
        using sample = TypeParam;
        using synced = catenae::oscillator<sample, 1, k_sync>;
        const design<sample> d{oscillator_shape::triangle, 0.0137, sample(1), 0.6};
        const auto           free = run(catenae::oscillator<sample, 1>(d), 600, {});
        const auto under = [&](const std::vector<sample>& sync) { return run(synced(d), 600, {7}, sync.data()); };
        std::vector<sample> down(600), wide(600), wild(600);
        for (std::size_t i = 0; i < 600; ++i) {
            const double turns = 0.3 - 0.013 * static_cast<double>(i); // a source running backwards
            down[i]            = static_cast<sample>(2.0 * (turns - std::floor(turns + 0.5)));
            wide[i]            = static_cast<sample>(i % 2 == 0 ? -0.6 : 0.45); // half a cycle or more a frame
            wild[i]            = i % 3 == 0 ? std::numeric_limits<sample>::quiet_NaN()
                                            : (i % 3 == 1 ? std::numeric_limits<sample>::infinity() : sample(-0.25));
        }
        EXPECT_EQ(under(down), free) << "a source that falls through 0";
        EXPECT_EQ(under(wide), free) << "a source that moves half a cycle or more in a frame";
        EXPECT_EQ(under(wild), free) << "-1 from a value not finite, and back";
        // Held: the source stands still, and the synced oscillator runs free.
        typename synced::state st{};
        synced(d).reset(st);
        std::vector<sample> held(600);
        synced(d).generate_held(st, catenae::span<sample>(held));
        EXPECT_EQ(held, free);
        // A phasor at exactly half the rate is not seen.
        const catenae::phasor<sample> half(0.5);
        const auto                    source = run(half, 600, {});
        EXPECT_EQ(under(source), free) << "a phasor at half the rate";
    }


    // @relation(CAT-OSCILLATOR-010, scope=function)
    TYPED_TEST(oscillator, TheSineIsTone) {
        using sample             = TypeParam;
        const double inf         = std::numeric_limits<double>::infinity();
        const double stated[][2] = {{0.01, 0.0}, {0.5, 0.0},  {0.5, 0.25},
                                    {0.75, 0.1}, {-0.3, 0.9}, {1.25, -2.0},
                                    {inf, 0.3},  {-inf, 0.0}, {std::numeric_limits<double>::quiet_NaN(), 0.5},
                                    {0.2, inf},  {1e9, 0.1},  {0.123456789, 0.987654321}};
        for (const auto& fp : stated) {
            const design<sample>           d{oscillator_shape::sine, fp[0], sample(0.7), fp[1]};
            const catenae::tone<sample, 2> t(fp[0], sample(0.7), fp[1]);
            ASSERT_EQ(run(catenae::oscillator<sample, 2>(d), 777, {13}), run(t, 777, {})) << fp[0] << " at " << fp[1];
        }
        uniform u{2024u};
        for (int i = 0; i < 20 * k_designs; ++i) {
            const double f = 4.0 * u() - 2.0;
            const double p = 4.0 * u() - 2.0;
            ASSERT_EQ(
                run(catenae::oscillator<sample, 1>(design<sample>{oscillator_shape::sine, f, sample(1), p}), 64, {}),
                run(catenae::tone<sample, 1>(f, sample(1), p), 64, {}))
                << f << " at " << p;
        }
    }


    // @relation(CAT-OSCILLATOR-011, scope=function)
    TYPED_TEST(oscillator, ADesignSetBetweenCallsKeepsThePhase) {
        using sample = TypeParam;
        using osc_t  = catenae::oscillator<sample, 1>;
        // A triangle's ten frames from 0.1 pass no edge; a saw set in its place starts from the
        // running phase, 0.2, and its first move passes none either.
        osc_t                 osc(design<sample>{oscillator_shape::triangle, 0.01, sample(1), 0.1});
        typename osc_t::state st{};
        osc.reset(st);
        std::array<sample, 10> out{};
        osc.generate(st, catenae::span<sample>(out));
        const std::uint32_t at = st.phase;
        osc.set_design(design<sample>{oscillator_shape::saw, 0.02, sample(0.5), 0.9});
        EXPECT_EQ(st.phase, at) << "set_design leaves the state alone";
        osc.generate(st, catenae::span<sample>(out.data(), 1));
        EXPECT_NEAR(static_cast<double>(out[0]), 0.5 * (2.0 * at / 4294967296.0 - 1.0), 0.5 * rounding<sample>)
            << "the new shape at the running phase";
        // The design given back makes the same oscillator, bit for bit.
        osc_t again(osc.design());
        EXPECT_EQ(run(again, 333, {}), run(osc, 333, {}));
        // What the old design's last edge left goes to the new design's first frame, and is held to
        // the new amplitude: a bare change. A saw of 0.3 from 0 passes its edge in its fourth frame.
        osc_t                 a(design<sample>{oscillator_shape::saw, 0.3, sample(1), 0.0});
        typename osc_t::state sa{};
        a.reset(sa);
        std::array<sample, 4> four{};
        a.generate(sa, catenae::span<sample>(four));
        const sample        carry = sa.carry;
        const std::uint32_t u     = sa.phase;
        ASSERT_NE(carry, sample(0));
        a.set_design(design<sample>{oscillator_shape::pulse, 0.001, sample(0.25), 0.0, 0.5});
        std::array<sample, 1> one{};
        a.generate(sa, catenae::span<sample>(one));
        const sample naive = u < 0x80000000u ? sample(0.25) : sample(-0.25);
        EXPECT_EQ(one[0], std::max(sample(-0.25), std::min(sample(0.25), naive + carry)));
        // A sine set in a straight shape's place takes the carry on its first frame, once.
        a.set_design(design<sample>{oscillator_shape::saw, 0.3, sample(1), 0.0});
        a.reset(sa);
        a.generate(sa, catenae::span<sample>(four));
        const std::uint32_t before = sa.phase;
        const sample        left   = sa.carry;
        a.set_design(design<sample>{oscillator_shape::sine, 0.01, sample(1), 0.0});
        std::array<sample, 4> sine{};
        a.generate(sa, catenae::span<sample>(sine));
        EXPECT_EQ(sine[0],
                  std::max(sample(-1), std::min(sample(1), catenae::detail::tone_sine<sample>(before) + left)));
        EXPECT_EQ(sine[1], catenae::detail::tone_sine<sample>(before + static_cast<std::uint32_t>(a.increment())));
        EXPECT_EQ(sa.carry, sample(0));
        // A reset starts at the design's phase and drops what the frame before left.
        a.set_design(design<sample>{oscillator_shape::saw, 0.3, sample(1), 0.6});
        a.generate(sa, catenae::span<sample>(four));
        a.reset(sa);
        EXPECT_EQ(sa.phase, 0x9999999Au);
        EXPECT_EQ(sa.carry, sample(0));
    }


    // The harness's checks on emit of each type: reset, counts, arrivals, any division into calls,
    // and each control's steady, held and wild forms.
    // @relation(CAT-OSCILLATOR-006, CAT-OSCILLATOR-007, CAT-OSCILLATOR-008, CAT-OSCILLATOR-011, scope=function)
    TYPED_TEST(oscillator, MeetsTheGeneratorContract) {
        using sample = TypeParam;
        const design<sample> d{oscillator_shape::pulse, 0.0213, sample(0.9), 0.3, 0.3};
        const auto           moving_f = [](std::size_t i) {
            return static_cast<sample>(0.05 + 0.04 * std::sin(0.031 * static_cast<double>(i)));
        };
        const auto moving_s = [](std::size_t i) {
            const double turns = 0.0071 * static_cast<double>(i + 1);
            return static_cast<sample>(2.0 * (turns - std::floor(turns + 0.5)));
        };
        const auto wild = [](std::size_t i, sample calm) {
            switch (i % 6) {
            case 0:
                return sample(-3);
            case 1:
                return sample(9.25);
            case 2:
                return std::numeric_limits<sample>::quiet_NaN();
            case 3:
                return std::numeric_limits<sample>::infinity();
            case 4:
                return -std::numeric_limits<sample>::infinity();
            default:
                return calm;
            }
        };
        const auto clamp_f = [](sample c) { return oscillator_test::clamped_frequency(c); };
        const auto clamp_s = [](sample c) { return oscillator_test::wrapped_phase(c); };
        {
            const catenae::emit<2, catenae::oscillator<sample, 2>> e{catenae::oscillator<sample, 2>(d)};
            EXPECT_TRUE(catenae_test::reset_ignores_storage(e, 1000));
            EXPECT_TRUE(catenae_test::counts_are_exact(e, 2000));
            EXPECT_TRUE(catenae_test::arrival_numbers_hold(e, true, 64));
            EXPECT_TRUE(catenae_test::splitting_is_bit_exact(e, 1500));
        }
        {
            using osc_t = catenae::oscillator<sample, 2, k_frequency>;
            const catenae::emit<2, osc_t> e{osc_t(d)};
            const auto                    sig = catenae_test::signals(moving_f);
            EXPECT_TRUE(catenae_test::reset_ignores_storage(e, 1000, sig));
            EXPECT_TRUE(catenae_test::splitting_is_bit_exact(e, 1500, sig));
            const sample   steady = sample(0.0377);
            design<sample> free   = d;
            free.frequency        = oscillator_test::increment_of(steady) / 4294967296.0;
            EXPECT_TRUE(catenae_test::steady_control_is_its_design(
                e, catenae_test::signals([steady](std::size_t) { return steady; }),
                catenae::emit<2, catenae::oscillator<sample, 2>>{catenae::oscillator<sample, 2>(free)}, 0.0));
            const sample rest = osc_t(d).rest_frequency();
            EXPECT_TRUE(catenae_test::held_is_run_repeating(
                e, sig, catenae_test::signals([rest](std::size_t) { return rest; })));
            EXPECT_TRUE(catenae_test::wild_control_is_clamped(
                e, catenae_test::signals([&](std::size_t i) { return wild(i, moving_f(i)); }),
                std::make_tuple(clamp_f)));
        }
        {
            using osc_t = catenae::oscillator<sample, 2, k_sync>;
            const catenae::emit<2, osc_t> e{osc_t(d)};
            const auto                    sig = catenae_test::signals(moving_s);
            EXPECT_TRUE(catenae_test::reset_ignores_storage(e, 1000, sig));
            EXPECT_TRUE(catenae_test::splitting_is_bit_exact(e, 1500, sig));
            EXPECT_TRUE(catenae_test::steady_control_is_its_design(
                e, catenae_test::signals([](std::size_t) { return sample(0.4); }),
                catenae::emit<2, catenae::oscillator<sample, 2>>{catenae::oscillator<sample, 2>(d)}, 0.0));
            EXPECT_TRUE(catenae_test::held_is_run_repeating(
                e, sig, catenae_test::signals([](std::size_t) { return sample(0); })));
            EXPECT_TRUE(catenae_test::wild_control_is_clamped(
                e, catenae_test::signals([&](std::size_t i) { return wild(i, moving_s(i)); }),
                std::make_tuple(clamp_s)));
        }
        {
            using osc_t = catenae::oscillator<sample, 2, k_both>;
            const catenae::emit<2, osc_t> e{osc_t(d)};
            const auto                    sig = catenae_test::signals(moving_f, moving_s);
            EXPECT_TRUE(catenae_test::reset_ignores_storage(e, 1000, sig));
            EXPECT_TRUE(catenae_test::splitting_is_bit_exact(e, 1500, sig));
            const sample rest = osc_t(d).rest_frequency();
            EXPECT_TRUE(catenae_test::held_is_run_repeating(
                e, sig,
                catenae_test::signals([rest](std::size_t) { return rest; }, [](std::size_t) { return sample(0); })));
            EXPECT_TRUE(catenae_test::wild_control_is_clamped(
                e,
                catenae_test::signals([&](std::size_t i) { return wild(i, moving_f(i)); },
                                      [&](std::size_t i) { return wild(i + 3, moving_s(i)); }),
                std::make_tuple(clamp_f, clamp_s)));
        }
    }


    // The traits cannot tell the order of the controls from the order of generate's views: each
    // is given by name, in the other order, and moves its own parameter.
    // @relation(CAT-OSCILLATOR-006, CAT-OSCILLATOR-008, CAT-OSCILLATOR-019, scope=function)
    TYPED_TEST(oscillator, EachControlMovesItsOwnParameter) {
        using sample = TypeParam;
        using osc_t  = catenae::oscillator<sample, 1, k_both>;
        static_assert(
            std::is_same<typename osc_t::controls,
                         catenae::control_list<catenae::control_port_for<sample, catenae::unit::frequency>,
                                               catenae::control_port_for<sample, catenae::unit::phase>>>::value,
            "the frequency, then the phase");
        static_assert(
            std::is_same<typename catenae::oscillator<sample, 1, k_frequency>::controls,
                         catenae::control_list<catenae::control_port_for<sample, catenae::unit::frequency>>>::value,
            "the frequency alone");
        static_assert(
            std::is_same<typename catenae::oscillator<sample, 1, k_sync>::controls,
                         catenae::control_list<catenae::control_port_for<sample, catenae::unit::phase>>>::value,
            "the phase alone");
        static_assert(!catenae::generator_traits<catenae::oscillator<sample, 1>>::has_controls, "none");
        struct voice;
        const auto        lead   = catenae::chain(catenae::name<voice>(catenae::emit{osc_t(design<sample>{})}));
        const std::size_t frames = 64;
        // A quarter of Nyquist, an eighth of a cycle a frame, and a source that rises through 0
        // at frame 20 alone.
        const std::vector<sample> f(frames, sample(0.25));
        std::vector<sample>       m(frames, sample(-0.5));
        for (std::size_t n = 20; n < frames; ++n) {
            m[n] = sample(0.25);
        }
        std::vector<sample> buffer(frames, sample(7));
        auto                mem = std::make_unique<catenae::memory_of<decltype(lead)>>();
        lead.reset(mem->state);
        EXPECT_EQ(lead.process(*mem, catenae::span<const sample>(buffer), catenae::span<sample>(buffer),
                               catenae::control<voice, catenae::unit::phase>(m),
                               catenae::control<voice, catenae::unit::frequency>(f)),
                  frames);
        EXPECT_EQ(buffer, run(osc_t(design<sample>{}), frames, {}, f.data(), m.data()));
        const auto free = run(catenae::oscillator<sample, 1>(design<sample>{oscillator_shape::saw, 0.125}), frames, {});
        EXPECT_TRUE(std::equal(free.begin(), free.begin() + 20, buffer.begin())) << "the frequency's";
        EXPECT_FALSE(std::equal(free.begin() + 21, free.end(), buffer.begin() + 21)) << "and a restart, the source's";
    }


    /// One pinned case: the run of an oscillator of its type over its controls, from reset.
    template <typename S>
    std::vector<S> pinned_run(int index) {
        constexpr std::size_t  N        = 4096;
        const oscillator_shape shapes[] = {oscillator_shape::saw, oscillator_shape::pulse, oscillator_shape::triangle,
                                           oscillator_shape::sine};
        const oscillator_shape shape    = shapes[index % 4];
        std::vector<S>         fm(N), sync(N);
        for (std::size_t n = 0; n < N; ++n) {
            fm[n] = static_cast<S>(0.02 + 0.015 * std::sin(0.0021 * static_cast<double>(n)));
        }
        sync = run(catenae::phasor<S>(110.0 / 48000.0), N, {});
        const design<S> d{shape, 440.0 / 48000.0, S(0.9), 0.1, 0.3};
        switch (index / 4) {
        case 0:
            return run(catenae::oscillator<S, 1>(d), N, {});
        case 1:
            return run(catenae::oscillator<S, 1>(design<S>{shape, 7040.0 / 48000.0, S(0.9), 0.1, 0.3}), N, {});
        case 2:
            return run(catenae::oscillator<S, 1, k_frequency>(d), N, {}, fm.data());
        case 3:
            return run(catenae::oscillator<S, 1, k_sync>(design<S>{shape, 347.0 / 48000.0, S(0.9), 0.0, 0.3}), N, {},
                       sync.data());
        case 4:
            return run(catenae::oscillator<S, 1, k_both>(design<S>{shape, 347.0 / 48000.0, S(0.9), 0.0, 0.3}), N, {},
                       fm.data(), sync.data());
        default:
            return run(catenae::oscillator<S, 1>(design<S>{shape, -0.0123, S(-0.6), 0.7, 0.05}), N, {});
        }
    }

    /// The pinned cases' names, in their index's order.
    std::string pinned_name(int index) {
        const char* shapes[] = {"saw", "pulse", "triangle", "sine"};
        const char* kinds[]  = {"440", "7040", "fm", "sync", "both", "backwards"};
        return std::string(shapes[index % 4]) + "_" + kinds[index / 4];
    }


    // @relation(CAT-OSCILLATOR-010, CAT-OSCILLATOR-012, scope=function)
    TEST(oscillator, ThePinsHold) {
        namespace pins = catenae_test::oscillator_fingerprints;
        for (int i = 0; i < 24; ++i) {
            const std::string   name = pinned_name(i);
            const std::uint64_t f32  = oscillator_test::fingerprint(pinned_run<float>(i));
            const std::uint64_t f64  = oscillator_test::fingerprint(pinned_run<double>(i));
            std::printf("[ pin oscillator ] {\"%s\", 0x%016llxull, 0x%016llxull},\n", name.c_str(),
                        static_cast<unsigned long long>(f32), static_cast<unsigned long long>(f64));
            const pins::row* row = nullptr;
            for (const pins::row& r : pins::rows) {
                if (name == r.name) {
                    row = &r;
                }
            }
            if (row == nullptr) {
                ADD_FAILURE() << name << " has no pin";
                continue;
            }
            EXPECT_EQ(f32, row->f32) << name << " in float";
            EXPECT_EQ(f64, row->f64) << name << " in double";
        }
    }

} // namespace
