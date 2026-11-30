/// @file test_iir_chain_reference.cpp
/// @brief The recursive cascades against SampleRateTap's (CAT-IIR-HALFBAND-005): down and up by
/// 4, 8 and 16, both variants, at every profile, run from rest over the fingerprints' 480 frames
/// and then flushed.
// Copyright 2026 Timothy Place and the catenae contributors
//
// DspTap's chain flushes stage by stage: each stage its window of zeros in turn, run through the
// stages after it. catenae's chain flushes by zeros at its input. The pins are checked against
// DspTap's rule run over catenae's own stages (stagewise, below); catenae's flush is then the
// zero-padded stream, which is the same frames wherever a stage's state is exactly zero after its
// window, and differs by its residue where one cycles: the near-linear stage at transparent and
// divisor 1 in floating point (its card), first in the cascades going up.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/iir_halfband.h"
#include "iir_chain_fingerprints.h"
#include "test_rational_chain_reference.h"

namespace {

    namespace fp = catenae_test::iir_chain_fingerprints;
    namespace rr = catenae_test::rational_reference;
    namespace rc = catenae_test::rational_chain_reference;
    using catenae::iir_phase;

    const fp::row* find(iir_phase phase, bool up, std::size_t factor, std::size_t profile) {
        for (const fp::row& r : fp::rows) {
            if (r.phase == (phase == iir_phase::near_linear ? 1 : 0) && r.up == (up ? 1 : 0) && r.factor == factor
                && r.profile == profile) {
                return &r;
            }
        }
        return nullptr;
    }

    template <typename S, iir_phase Phase, std::size_t Factor, bool Up, typename Profile>
    using cascade = std::conditional_t<Up, catenae::basic_iir_up_by<S, rr::channels, Factor, Profile, Phase>,
                                       catenae::basic_iir_down_by<S, rr::channels, Factor, Profile, Phase>>;

    /// DspTap's chain over catenae's stages: the input through every stage, then each stage's tail
    /// of zeros in turn through the stages after it.
    template <typename V, typename... St>
    class stagewise {
      public:
        std::vector<V> run(const std::vector<V>& in) {
            std::vector<V> out = through<0>(in);
            flush_from<0>(out);
            return out;
        }

      private:
        using stages = std::tuple<St...>;
        std::tuple<std::unique_ptr<typename St::state>...> m_states{std::make_unique<typename St::state>()...};

        template <std::size_t I>
        std::vector<V> through(std::vector<V> x) {
            if constexpr (I == sizeof...(St)) {
                return x;
            }
            else {
                using stage = std::tuple_element_t<I, stages>;
                const stage            s{};
                catenae::no_workspace  ws{};
                typename stage::state& st = *std::get<I>(m_states);
                std::vector<V>         y(stage::outputs_for(st, x.size() / rr::channels) * rr::channels);
                const std::size_t      made =
                    s.run(st, ws, catenae::span<const V>(x.data(), x.size()), catenae::span<V>(y.data(), y.size()));
                y.resize(made * rr::channels);
                return through<I + 1>(std::move(y));
            }
        }

        template <std::size_t I>
        void flush_from(std::vector<V>& out) {
            if constexpr (I < sizeof...(St)) {
                using stage            = std::tuple_element_t<I, stages>;
                const std::vector<V> y = through<I>(std::vector<V>(stage::tail_frames() * rr::channels, V{0}));
                out.insert(out.end(), y.begin(), y.end());
                flush_from<I + 1>(out);
            }
        }
    };

    /// A cascade's stages, as catenae's chain holds them, run by DspTap's rule.
    template <typename S, iir_phase Phase, std::size_t Factor, bool Up, typename Profile, typename Index>
    struct stagewise_of;
    template <typename S, iir_phase Phase, std::size_t Factor, bool Up, typename Profile, std::size_t... I>
    struct stagewise_of<S, Phase, Factor, Up, Profile, std::index_sequence<I...>> {
        using type = stagewise<
            catenae::storage_t<S>,
            std::conditional_t<Up,
                               catenae::basic_iir_up2<S, rr::channels, Profile,
                                                      static_cast<std::uint32_t>(std::size_t{1} << I), Phase>,
                               catenae::basic_iir_down2<S, rr::channels, Profile,
                                                        static_cast<std::uint32_t>((Factor / 2) >> I), Phase>>...>;
    };

    /// The cascade run from rest over the input and flushed by DspTap's rule.
    template <typename S, iir_phase Phase, std::size_t Factor, bool Up, typename Profile>
    std::vector<catenae::storage_t<S>> by_stage() {
        using v = catenae::storage_t<S>;
        typename stagewise_of<S, Phase, Factor, Up, Profile,
                              std::make_index_sequence<catenae::detail::iir_cascade_stages(Factor)>>::type run;
        return run.run(rr::input<v>(rc::frames));
    }

    /// The largest |a - b| over their common length.
    template <typename V>
    double largest_difference(const std::vector<V>& a, const std::vector<V>& b) {
        double d = 0.0;
        for (std::size_t i = 0; i < std::min(a.size(), b.size()); ++i) {
            d = std::max(d, std::fabs(static_cast<double>(a[i]) - static_cast<double>(b[i])));
        }
        return d;
    }

    /// One cascade's checks: by DspTap's rule, double, Q15 and Q31 are SampleRateTap's run and flush
    /// bit for bit and Q4.27 Q31's words; catenae's own flush, the zero-padded stream, is those
    /// frames bit for bit, but within the stated residue where a stage cycles; float is within
    /// `float_bound` of the peak from double; its nominal latency is SampleRateTap's, and its
    /// deviation, the stages' summed, bounds SampleRateTap's.
    template <iir_phase Phase, std::size_t Factor, bool Up, typename Profile>
    void check(std::size_t profile, double float_bound, double& worst) {
        const fp::row* pin = find(Phase, Up, Factor, profile);
        ASSERT_NE(pin, nullptr);
        const char* what   = Phase == iir_phase::near_linear ? "near-linear" : "nonlinear";
        const char* way    = Up ? "up" : "down";
        const bool  cycles = Phase == iir_phase::near_linear && Profile::attenuation_db == 120;
        {
            using q15_chain                     = cascade<catenae::q15, Phase, Factor, Up, Profile>;
            const std::vector<std::int16_t> s   = by_stage<catenae::q15, Phase, Factor, Up, Profile>();
            const std::vector<std::int16_t> q   = rc::padded<q15_chain, std::int16_t>(pin->frames_q15);
            const std::vector<std::int16_t> own = rc::flushed<q15_chain, std::int16_t>();
            const std::size_t               n   = std::min(own.size(), q.size());
            EXPECT_EQ(s.size(), pin->frames_q15 * rr::channels) << what << " " << way << " by " << Factor;
            EXPECT_EQ(rr::fingerprint(s), pin->q15) << what << " " << way << " by " << Factor << " in Q15";
            EXPECT_EQ(q, s) << what << " " << way << " by " << Factor << ": Q15's padded stream";
            EXPECT_EQ(std::memcmp(own.data(), q.data(), n * sizeof(std::int16_t)), 0)
                << what << " " << way << " by " << Factor << "'s flush";
        }
        {
            const std::vector<std::int32_t> s = by_stage<catenae::q31, Phase, Factor, Up, Profile>();
            EXPECT_EQ(rr::fingerprint(s), pin->q31) << what << " " << way << " by " << Factor << " in Q31";
            EXPECT_EQ((rc::padded<cascade<catenae::q31, Phase, Factor, Up, Profile>, std::int32_t>(pin->frames_q31)), s)
                << what << " " << way << " by " << Factor << ": Q31's padded stream";
            EXPECT_EQ(rr::fingerprint(by_stage<catenae::q4_27, Phase, Factor, Up, Profile>()), pin->q31)
                << what << " " << way << " by " << Factor << " in Q4.27";
        }
        using d_chain               = cascade<double, Phase, Factor, Up, Profile>;
        const std::vector<double> s = by_stage<double, Phase, Factor, Up, Profile>();
        const std::vector<double> d = rc::padded<d_chain, double>(pin->frames_f64);
        EXPECT_EQ(rr::fingerprint(s), pin->f64) << what << " " << way << " by " << Factor << " in double";
        if (cycles) {
            const double gap = largest_difference(d, s);
            EXPECT_LE(gap, 8.0 * std::numeric_limits<double>::min())
                << what << " " << way << " by " << Factor << ": the residue";
            std::printf("[ residue ] %s %s by %u at profile %u: padded and stagewise within %.3g\n", what, way,
                        static_cast<unsigned>(Factor), static_cast<unsigned>(profile), gap);
        }
        else {
            EXPECT_EQ(d, s) << what << " " << way << " by " << Factor << ": double's padded stream";
        }
        const std::vector<float> f = rc::padded<cascade<float, Phase, Factor, Up, Profile>, float>(pin->frames_f64);
        const double             e = rr::error_of_peak(f, d.data(), d.size());
        EXPECT_LE(e, float_bound) << what << " " << way << " by " << Factor << " in float";
        worst                          = e > worst ? e : worst;
        const catenae::stage_latency l = d_chain{}.latency();
        EXPECT_NEAR(l.nominal, pin->nominal, 1e-6 * pin->nominal) << what << " " << way << " by " << Factor;
        EXPECT_GE(l.deviation, pin->deviation * (1.0 - 1e-6)) << what << " " << way << " by " << Factor;
        std::printf("[ floor ] %s %s by %u at profile %u: float within %.3g of the peak from double\n", what, way,
                    static_cast<unsigned>(Factor), static_cast<unsigned>(profile), e);
    }

    template <iir_phase Phase, typename Profile>
    void check_profile(std::size_t profile, double float_bound) {
        double worst = 0.0;
        check<Phase, 4, false, Profile>(profile, float_bound, worst);
        check<Phase, 8, false, Profile>(profile, float_bound, worst);
        check<Phase, 16, false, Profile>(profile, float_bound, worst);
        check<Phase, 4, true, Profile>(profile, float_bound, worst);
        check<Phase, 8, true, Profile>(profile, float_bound, worst);
        check<Phase, 16, true, Profile>(profile, float_bound, worst);
        std::printf("[ floor ] profile %u: float's largest %.3g\n", static_cast<unsigned>(profile), worst);
    }

    // Float's bounds are twice each profile's largest measured floor over its six cascades (the
    // [ floor ] lines print them); the residue's is the cycling stage's stated 8 times double's
    // smallest normal, measured at 9.15e-308, 4.1 times it.

    // Verifies CAT-IIR-HALFBAND-005.
    TEST(iir_chain_reference, NonlinearCascadesAreSampleRateTaps) {
        check_profile<iir_phase::nonlinear, catenae::super_economy>(0, 3.06e-7);
        check_profile<iir_phase::nonlinear, catenae::economy>(1, 3.1e-7);
        check_profile<iir_phase::nonlinear, catenae::balanced>(2, 3.62e-7);
        check_profile<iir_phase::nonlinear, catenae::transparent>(3, 4.76e-7);
    }

    // Verifies CAT-IIR-HALFBAND-005.
    TEST(iir_chain_reference, NearLinearCascadesAreSampleRateTaps) {
        check_profile<iir_phase::near_linear, catenae::super_economy>(0, 3.34e-7);
        check_profile<iir_phase::near_linear, catenae::economy>(1, 4.48e-7);
        check_profile<iir_phase::near_linear, catenae::balanced>(2, 3.32e-7);
        check_profile<iir_phase::near_linear, catenae::transparent>(3, 5.72e-7);
    }

} // namespace
