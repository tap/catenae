/// @file test_guard_band_limits.cpp
/// @brief The guard band filter's honest limits in floating point (include/catenae/guard_band.h):
/// a NaN or an infinity stays in the Chebyshev II until reset and leaves the FIR with its
/// history, and the Chebyshev II's zero-input limit cycle is within the residue its card states.
//
// Copyright 2026 Timothy Place
//
// Carried from SampleRateTap's rational/tests/test_guard_band.cpp at 4496888
// (NonFiniteInputPoisonsTheChebyshevUntilReset, NonFiniteInputClearsFromTheLinearFormAfterItsWindow
// and TheChebyshevLimitCycleIsBounded), as tests of catenae's filter through the chain's entry.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/guard_band.h"
#include "catenae/profile.h"
#include "test_iir_measure.h"

namespace {

    namespace m = catenae_test::iir_measure;
    using catenae::guard_phase;

#if defined(CATENAE_TEST_EMULATED)
    constexpr std::uint32_t k_start_stride = 4; // under an emulator: five of the twenty starts
    constexpr std::size_t   k_start_frames = 500;
#else
    constexpr std::uint32_t k_start_stride = 1;
    constexpr std::size_t   k_start_frames = 2000;
#endif

    template <typename S>
    class guard_band_limits : public ::testing::Test {};

    using floating_formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(guard_band_limits, floating_formats, );

    // ---- Non-finite input ----------------------------------------------------------------------

    /// `bad` at frame 3 of 64 otherwise silent ones, then 4096 frames of zeros: the last frame out
    /// is still not finite; after reset the same zeros give exactly zero.
    template <typename Filter>
    void poisoned_until_reset(typename Filter::input_port::value_type bad) {
        using v = typename Filter::input_port::value_type;
        m::instance<catenae::chain<Filter>> c;
        std::vector<v>                      x(64, v{});
        x[3] = bad;
        static_cast<void>(c.run(x));
        const std::vector<v> poisoned = c.run_zeros(4096);
        EXPECT_FALSE(std::isfinite(poisoned.back())) << "still poisoned after 4096 frames of zeros";
        c.reset();
        for (const v e : c.run_zeros(4096)) {
            ASSERT_EQ(e, v{}) << "reset clears it";
        }
    }

    // SampleRateTap's guard_band_float_test.NonFiniteInputPoisonsTheChebyshevUntilReset, at every
    // setting and with the infinities beside its NaN: a recursive state never clears a non-finite
    // input on its own, and no check is paid per frame.
    // @relation(CAT-GUARD-BAND-009, scope=function)
    TYPED_TEST(guard_band_limits, NonFiniteInputPoisonsTheChebyshevUntilReset) {
        m::for_each_guard_setting([](auto s) {
            using chebyshev = typename decltype(s)::template filter<TypeParam, guard_phase::nonlinear>;
            poisoned_until_reset<chebyshev>(std::numeric_limits<TypeParam>::quiet_NaN());
            poisoned_until_reset<chebyshev>(std::numeric_limits<TypeParam>::infinity());
            poisoned_until_reset<chebyshev>(-std::numeric_limits<TypeParam>::infinity());
        });
    }

    // SampleRateTap's guard_band_float_test.NonFiniteInputClearsFromTheLinearFormAfterItsWindow: a
    // NaN, +infinity, -infinity burst reaches exactly the outputs whose N inputs cover it, and
    // every output after them is the burst-free twin's, bit for bit.
    // @relation(CAT-GUARD-BAND-009, scope=function)
    TYPED_TEST(guard_band_limits, NonFiniteInputClearsFromTheLinearFormAfterItsTail) {
        m::for_each_guard_setting([](auto s) {
            using setting = decltype(s);
            using fir     = typename setting::template filter<TypeParam, guard_phase::linear>;
            using v       = TypeParam;
            m::instance<catenae::chain<fir>> c;
            m::instance<catenae::chain<fir>> twin;
            const std::vector<v>             clean = m::noise<v>(400, 0x4242u);
            std::vector<v>                   x     = clean;
            ASSERT_EQ(x.size(), 400u);
            if (x.size() > 102) { // GCC's null-dereference analysis wants the size in sight
                x[100] = std::numeric_limits<v>::quiet_NaN();
                x[101] = std::numeric_limits<v>::infinity();
                x[102] = -std::numeric_limits<v>::infinity();
            }
            const std::vector<v> y  = c.run(x);
            const std::vector<v> yt = twin.run(clean);
            const std::size_t    n  = fir::table().size();
            EXPECT_EQ(fir::tail_frames(), n - 1);
            for (std::size_t i = 0; i < y.size(); ++i) {
                if (i < 100 || i >= 103 + n - 1) {
                    ASSERT_EQ(y[i], yt[i]) << setting::name << " order " << setting::order << " output " << i;
                }
                else {
                    ASSERT_FALSE(std::isfinite(y[i])) << "inside the burst's reach, output " << i;
                }
            }
        });
    }

    // ---- The zero-input limit cycle ------------------------------------------------------------

    /// The largest state left after a drive and then `silence` frames of zeros: a full-scale
    /// square wave of a period of 3 + 4 `start` frames (start < 10) or noise.
    template <typename Filter>
    double settled_state(std::uint32_t start, std::size_t silence) {
        using v       = typename Filter::input_port::value_type;
        using chain_t = catenae::chain<Filter>;
        std::vector<v> x;
        if (start < 10) {
            const std::size_t period = 3 + 4 * static_cast<std::size_t>(start);
            x.resize(k_start_frames);
            for (std::size_t k = 0; k < x.size(); ++k) {
                x[k] = (k % period) < period / 2 ? v{1} : v{-1};
            }
        }
        else {
            x = m::noise<v>(k_start_frames, 0x1234u + 77u * start, 1.0);
        }
        m::instance<chain_t> c;
        static_cast<void>(c.run(x));
        c.skip_zeros(silence);
        return m::peak_of(chain_t::template stage_state<0>(c.state()).z);
    }

    // SampleRateTap's guard_band_float_test.TheChebyshevLimitCycleIsBounded, at the six settings
    // catenae carries and against the residue catenae's card states for the build: under
    // flush-to-zero the floating Chebyshev II of order 7 or more holds a zero-input limit cycle
    // from some states, within 16 times the smallest normal, and order 5 drains to an exactly zero
    // state. Twenty starts a setting (square waves and noise), settled over two tails.
    // @relation(CAT-GUARD-BAND-002, scope=function)
    TYPED_TEST(guard_band_limits, TheChebyshevsLimitCycleIsWithinTheResidue) {
        using v                = TypeParam;
        constexpr bool flushed = CATENAE_FLUSH_TO_ZERO != 0 && catenae::detail::k_subnormal_control<v>;
        const double   normal  = static_cast<double>(std::numeric_limits<v>::min());
        int            cycling = 0;
        m::for_each_guard_setting([&](auto s) {
            using setting            = decltype(s);
            using chebyshev          = typename setting::template filter<v, guard_phase::nonlinear>;
            constexpr double residue = static_cast<double>(chebyshev::flush_residue());
            double           worst   = 0.0;
            int              holding = 0;
            for (std::uint32_t start = 0; start < 20; start += k_start_stride) {
                const double left = settled_state<chebyshev>(start, 2 * chebyshev::tail_frames());
                worst             = std::max(worst, left);
                holding += left > 0.0 ? 1 : 0;
            }
            std::printf("[ measured ] %s %s, order %u: %d of the starts hold a cycle, at most %.1f x the smallest "
                        "normal\n",
                        std::is_same<v, float>::value ? "float" : "double", setting::name, setting::order, holding,
                        worst / normal);
            EXPECT_LE(worst, residue) << setting::name << " order " << setting::order;
            if (setting::order >= 7) {
                EXPECT_LE(worst, 16.0 * normal) << setting::name << " order " << setting::order;
                cycling += holding;
            }
            else if (flushed) {
                EXPECT_LE(worst, 0.0) << "order 5 drains under flush-to-zero, " << setting::name;
            }
        });
#if !defined(CATENAE_TEST_EMULATED)
        if (flushed) {
            EXPECT_GT(cycling, 0) << "the limit cycle the card states, from some starts";
        }
#endif
        static_cast<void>(cycling);
    }

} // namespace
