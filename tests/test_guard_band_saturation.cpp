/// @file test_guard_band_saturation.cpp
/// @brief The guard band filter driven to full scale in each fixed format
/// (include/catenae/guard_band.h): full-scale DC through both forms, the Chebyshev II's joints
/// under square waves and clipped sines, both forms' saturation at the output, and the frames to
/// an exactly zero state afterwards.
//
// Copyright 2026 Timothy Place
//
// Carried from SampleRateTap's rational/tests/test_guard_band.cpp at 4496888 (its fixed-point
// section), as tests of catenae's filter through the chain's entry: the bounds are
// SampleRateTap's, the numbers printed are catenae's own.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/guard_band.h"
#include "catenae/profile.h"
#include "catenae/sample_traits.h"
#include "test_iir_measure.h"

namespace {

    namespace m = catenae_test::iir_measure;
    using catenae::guard_phase;

#if defined(CATENAE_TEST_EMULATED)
    constexpr std::size_t k_drive_frames = 300; // under an emulator: shorter drives,
    constexpr std::size_t k_drive_stride = 4;   // and the first, fifth and ninth of them
#else
    constexpr std::size_t k_drive_frames = 1200;
    constexpr std::size_t k_drive_stride = 1;
#endif

    template <typename S>
    class guard_band_saturation : public ::testing::Test {};

    using fixed_formats = ::testing::Types<catenae::q15, catenae::q31, catenae::q4_27>;
    TYPED_TEST_SUITE(guard_band_saturation, fixed_formats, );

    template <typename S>
    constexpr const char* k_format =
        std::is_same<S, catenae::q15>::value ? "Q15" : (std::is_same<S, catenae::q31>::value ? "Q31" : "Q4.27");

    /// The headroom drives: SampleRateTap's square waves and clipped sines, one near Nyquist.
    template <typename V>
    std::vector<std::vector<V>> drives() {
        const std::vector<std::vector<V>> all =
            m::full_scale_drives<V>(k_drive_frames, {0.011, 0.13, 0.23, 0.37, 0.45});
        std::vector<std::vector<V>> kept;
        for (std::size_t i = 0; i < all.size(); i += k_drive_stride) {
            kept.push_back(all[i]);
        }
        return kept;
    }

    template <typename Array>
    bool all_zero(const Array& a) {
        return std::all_of(a.begin(), a.end(), [](auto v) { return v == 0; });
    }

    // SampleRateTap's guard_band_fixed_test.DcGainIsTheDesignsAndSaturatesAtTheOutput: the
    // Chebyshev II passes DC at unity (each section at unity DC gain), full scale of either sign
    // within 1 LSB. The FIR passes DC at its taps' sum (within the 0.01 dB ripple), so a full-scale
    // DC comes out at the sum times it, saturated at the rail where the sum is above 1, never
    // wrapped.
    // @relation(CAT-GUARD-BAND-008, scope=function)
    TYPED_TEST(guard_band_saturation, DcGainIsTheDesignsAndSaturatesAtTheOutput) {
        m::for_each_guard_setting([](auto s) {
            using setting   = decltype(s);
            using chebyshev = typename setting::template filter<TypeParam, guard_phase::nonlinear>;
            using fir       = typename setting::template filter<TypeParam, guard_phase::linear>;
            using v         = catenae::storage_t<TypeParam>;
            using traits    = catenae::sample_traits<v>;
            double sum      = 0.0;
            for (const auto c : fir::table()) {
                sum += static_cast<double>(c) / traits::coeff_scale;
            }
            for (const v level : {std::numeric_limits<v>::max(), std::numeric_limits<v>::min(), v{12345}}) {
                m::instance<catenae::chain<chebyshev>> nl;
                m::instance<catenae::chain<fir>>       li;
                const std::vector<v>                   x(3000, level);
                const std::vector<v>                   yn     = nl.run(x);
                const std::vector<v>                   yl     = li.run(x);
                const double                           expect = std::min(
                    static_cast<double>(std::numeric_limits<v>::max()),
                    std::max(static_cast<double>(std::numeric_limits<v>::min()), static_cast<double>(level) * sum));
                for (std::size_t i = x.size() / 2; i < x.size(); ++i) {
                    ASSERT_LE(std::llabs(static_cast<long long>(yn[i]) - static_cast<long long>(level)), 1)
                        << setting::name << " order " << setting::order;
                    ASSERT_LE(std::fabs(static_cast<double>(yl[i]) - expect), 1.0)
                        << setting::name << " order " << setting::order;
                }
            }
        });
    }

    // SampleRateTap's guard_band_fixed_test.FullScaleDriveNeverWrapsInside. The Chebyshev II:
    // every joint inside its two guard bits (below 4 full scales) and every output within 2 LSB
    // (Q15) or 2e-8 (Q31, where the Q2.30 coefficients' own quantization shows) of the double
    // filter clamped to the format. The FIR: every output the exact sum of its quantized taps'
    // products rounded once and clamped, within half an LSB in Q15 and one LSB in Q31. Past full
    // scale both saturate at the output, never wrap.
    // @relation(CAT-GUARD-BAND-008, scope=function)
    TYPED_TEST(guard_band_saturation, FullScaleDriveNeverWrapsInside) {
        using v              = catenae::storage_t<TypeParam>;
        double       largest = 0.0;
        double       error   = 0.0;
        std::size_t  clipped = 0;
        const double lsb     = 1.0 / m::full_scale<v>;
        const bool   narrow  = sizeof(v) == 2;
        m::for_each_guard_setting([&](auto s) {
            using setting   = decltype(s);
            using chebyshev = typename setting::template filter<TypeParam, guard_phase::nonlinear>;
            using oracle    = typename setting::template filter<double, guard_phase::nonlinear>;
            using fir       = typename setting::template filter<TypeParam, guard_phase::linear>;
            using chain_t   = catenae::chain<chebyshev>;
            using traits    = catenae::sample_traits<v>;
            const auto& q   = fir::table();
            for (const std::vector<v>& x : drives<v>()) {
                m::instance<chain_t>                c;
                m::instance<catenae::chain<oracle>> ref;
                m::instance<catenae::chain<fir>>    li;
                std::vector<double>                 xd(x.size());
                for (std::size_t i = 0; i < x.size(); ++i) {
                    xd[i] = m::to_unit(x[i]);
                }
                std::vector<v> y(x.size());
                double         peak = 0.0;
                for (std::size_t i = 0; i < x.size(); i += 8) {
                    static_cast<void>(c.process(x.data() + i, std::min<std::size_t>(8, x.size() - i), y.data() + i));
                    peak = std::max(peak, m::peak_of(chain_t::template stage_state<0>(c.state()).z));
                }
                const std::vector<double> yd = ref.run(xd);
                const std::vector<v>      yl = li.run(x);
                largest                      = std::max(largest, peak / m::joint_unit<v>);
                ASSERT_LT(peak / m::joint_unit<v>, 4.0) << "two guard bits, " << setting::name;
                for (std::size_t i = 0; i < y.size(); ++i) {
                    const double clamped = std::min(1.0 - lsb, std::max(-1.0, yd[i]));
                    error                = std::max(error, std::fabs(m::to_unit(y[i]) - clamped));
                    ASSERT_LE(std::fabs(m::to_unit(y[i]) - clamped), narrow ? 2.0 * lsb : 2e-8)
                        << setting::name << " order " << setting::order << " output " << i;
                    double exact = 0.0;
                    for (std::size_t k = 0; k < q.size() && k <= i; ++k) {
                        exact += static_cast<double>(q[k]) / traits::coeff_scale * xd[i - k];
                    }
                    const double sum = std::min(1.0 - lsb, std::max(-1.0, exact));
                    ASSERT_LE(std::fabs(m::to_unit(yl[i]) - sum), (narrow ? 0.5 : 1.0) * lsb)
                        << setting::name << " order " << setting::order << " FIR output " << i;
                    if (std::fabs(yd[i]) > 1.0) {
                        ASSERT_EQ(y[i], m::rail<v>(yd[i])) << "saturated, never wrapped, at " << i;
                        ++clipped;
                    }
                    if (std::fabs(exact) > 1.0) {
                        ASSERT_EQ(yl[i], m::rail<v>(exact)) << "the FIR saturated, never wrapped, at " << i;
                        ++clipped;
                    }
                }
            }
        });
        const unsigned past = m::printable(clipped);
        std::printf("[ measured ] %s: the Chebyshev II's largest joint under full-scale drive is %.3f of full scale "
                    "(limit 4), its outputs within %.3g of the double filter's; %u outputs past full scale, every "
                    "one at the rail\n",
                    k_format<TypeParam>, largest, error, past);
        EXPECT_GT(clipped, 0u) << "the drives reach the output's saturation";
    }

    // SampleRateTap's guard_band_fixed_test.FixedPointSilenceIsExactlyZeroAfterTheWindow, at the
    // six settings catenae carries: after a full-scale drive, zeros leave the Chebyshev II's state
    // exactly zero within its tail (magnitude truncation leaves no limit cycle).
    // @relation(CAT-GUARD-BAND-002, scope=function)
    TYPED_TEST(guard_band_saturation, AfterFullScaleDriveTheChebyshevIsZeroWithinItsTail) {
        using v            = catenae::storage_t<TypeParam>;
        std::size_t margin = std::numeric_limits<std::size_t>::max();
        std::size_t most   = 0;
        m::for_each_guard_setting([&](auto s) {
            using setting   = decltype(s);
            using chebyshev = typename setting::template filter<TypeParam, guard_phase::nonlinear>;
            using chain_t   = catenae::chain<chebyshev>;
            for (const std::vector<v>& x : drives<v>()) {
                m::instance<chain_t> c;
                static_cast<void>(c.run(x));
                const auto&       st     = chain_t::template stage_state<0>(c.state());
                const std::size_t tail   = chebyshev::tail_frames();
                std::size_t       frames = 0;
                const v           zero{};
                v                 sink{};
                while (!all_zero(st.z) && frames <= tail) {
                    static_cast<void>(c.process(&zero, 1, &sink));
                    ++frames;
                }
                ASSERT_LE(frames, tail) << setting::name << " order " << setting::order;
                margin = std::min(margin, tail - frames);
                most   = std::max(most, frames);
            }
        });
        const unsigned within = m::printable(most);
        const unsigned slack  = m::printable(margin);
        std::printf("[ measured ] %s: every Chebyshev II state reaches exactly zero within %u frames, inside its "
                    "tail (least slack %u frames)\n",
                    k_format<TypeParam>, within, slack);
    }

} // namespace
