/// @file test_iir_thirdband_reference.cpp
/// @brief The recursive stage by 3 against its pins (CAT-IIR-THIRDBAND-004): both directions at
/// every profile and design divisor, run from rest over the fingerprints' input and then its tail
/// of zeros.
//
// Copyright 2026 Timothy Place
//
// Each stage prints its row as the pins' file writes one (the "[ pin ]" lines), with the double
// fingerprint this build computes: the flushed one where the build flushes double's subnormals,
// else the gradual one. A pin that means to move is copied from there.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/iir_thirdband.h"
#include "catenae/profile.h"
#include "iir_thirdband_fingerprints.h"
#include "test_rational_reference.h"

namespace {

    namespace fp = catenae_test::iir_thirdband_fingerprints;
    namespace rr = catenae_test::rational_reference;

    /// Whether this build flushes double's subnormals (the host's flush-to-zero, where a control bit
    /// governs double): the double pins recorded under it, else those with it off, IEEE's gradual
    /// underflow, as the soft-float M4, double on the M4F and M33, and Hexagon compute.
    constexpr bool k_double_flushes = CATENAE_FLUSH_TO_ZERO != 0 && catenae::detail::k_subnormal_control<double>;

    /// A count as printf's %u takes it, whatever integer type holds it on the target.
    unsigned printable(std::uint64_t n) noexcept {
        return static_cast<unsigned>(n);
    }

    /// The pin of a stage.
    const fp::row* find(std::uint32_t up, std::size_t profile, std::size_t divisor) {
        for (const fp::row& r : fp::rows) {
            if (r.up == up && r.profile == profile && r.divisor == divisor) {
                return &r;
            }
        }
        return nullptr;
    }

    /// FNV-1a-64 over sample words as they are written, rr::fingerprint's a block at a time.
    template <typename V>
    void mix(std::uint64_t& h, const V* frames, std::size_t count) {
        using bits = std::conditional_t<sizeof(V) == 8u, std::uint64_t,
                                        std::conditional_t<sizeof(V) == 4u, std::uint32_t, std::uint16_t>>;
        for (std::size_t i = 0; i < count; ++i) {
            bits b = 0;
            std::memcpy(&b, &frames[i], sizeof b);
            h ^= b;
            h *= 0x100000001b3u;
        }
    }

    /// What one run and its tail wrote.
    template <typename V>
    struct flushed_run {
        std::vector<V> run;                               ///< the run's frames
        std::size_t    processed   = 0;                   ///< their count
        std::size_t    frames      = 0;                   ///< the run's and the tail's
        std::uint64_t  fingerprint = 0xcbf29ce484222325u; ///< of both, in the order written
    };

    /// The stage from rest over the input in one call, then its tail of zeros a block at a time: a
    /// double recursion's runs to more than a hundred thousand frames, more than a target's heap,
    /// and the stage writes the same bits however its input is divided (CAT-IIR-THIRDBAND-001).
    template <typename Stage>
    flushed_run<typename Stage::input_port::value_type> flushed() {
        using v                     = typename Stage::input_port::value_type;
        constexpr std::size_t block = 768;
        const Stage           s     = {};
        const auto            st    = std::make_unique<typename Stage::state>();
        catenae::no_workspace ws{};
        catenae::stage_traits<Stage>::reset(s, *st);
        flushed_run<v>       r;
        const std::vector<v> in = rr::input<v>();
        r.run.resize(Stage::outputs_for(*st, rr::frames) * rr::channels);
        r.processed =
            s.run(*st, ws, catenae::span<const v>(in.data(), in.size()), catenae::span<v>(r.run.data(), r.run.size()));
        r.run.resize(r.processed * rr::channels);
        r.frames = r.processed;
        mix(r.fingerprint, r.run.data(), r.run.size());
        const std::vector<v> zeros(block * rr::channels, v{0});
        std::vector<v>       rest(3 * block * rr::channels);
        for (std::size_t at = 0; at < Stage::tail_frames(); at += block) {
            const std::size_t frames = std::min(block, Stage::tail_frames() - at);
            const std::size_t room   = Stage::outputs_for(*st, frames) * rr::channels;
            const std::size_t made   = s.run(*st, ws, catenae::span<const v>(zeros.data(), frames * rr::channels),
                                             catenae::span<v>(rest.data(), room));
            mix(r.fingerprint, rest.data(), made * rr::channels);
            r.frames += made;
        }
        return r;
    }

    /// The nonlinear stage in S.
    template <typename S, typename Ratio, typename Profile, std::uint32_t Divisor>
    using stage_in = catenae::iir_thirdband<S, rr::channels, Ratio, Profile, Divisor, catenae::iir_phase::nonlinear>;

    /// One stage's checks: double, Q15 and Q31 are the pinned bits through the run and the tail,
    /// Q4.27 Q31's words, float within `float_bound` of the run's peak from double; the tails in
    /// every format and the latency are the pinned numbers.
    template <typename Profile, std::uint32_t Divisor, std::uint32_t Up>
    void check(std::size_t profile, double float_bound, double& worst) {
        constexpr std::uint32_t down   = Up == 3 ? 1 : 3;
        using ratio                    = catenae::ratio_t<Up, down>;
        using d_stage                  = stage_in<double, ratio, Profile, Divisor>;
        using f_stage                  = stage_in<float, ratio, Profile, Divisor>;
        using a_stage                  = stage_in<catenae::q15, ratio, Profile, Divisor>;
        using b_stage                  = stage_in<catenae::q31, ratio, Profile, Divisor>;
        using c_stage                  = stage_in<catenae::q4_27, ratio, Profile, Divisor>;
        const catenae::stage_latency l = d_stage{}.latency();
        const flushed_run<double>    d = flushed<d_stage>();
        const std::uint64_t          h = d.fingerprint;
        const std::uint64_t          a = flushed<a_stage>().fingerprint;
        const std::uint64_t          b = flushed<b_stage>().fingerprint;
#if !defined(CATENAE_TEST_EMULATED)
        // A hosted leg alone prints the row: newlib's printf on the bare-metal legs parses no %a
        // (nor %zu, nor PRIx64, so a fingerprint is two halves in plain unsigned everywhere).
        std::printf("[ pin ] {%u, %u, %u, %u, %u, %u, %u, %u, %u, %u, %a, %a, %s = 0x%08x%08xu, q15 = 0x%08x%08xu, "
                    "q31 = 0x%08x%08xu},\n",
                    printable(Up), printable(down), printable(profile), printable(Divisor), printable(d.processed),
                    printable(d.frames), printable(f_stage::tail_frames()), printable(d_stage::tail_frames()),
                    printable(a_stage::tail_frames()), printable(b_stage::tail_frames()),
                    static_cast<double>(l.nominal), static_cast<double>(l.deviation),
                    k_double_flushes ? "f64" : "f64_gradual", printable(h >> 32), printable(h & 0xffffffffu),
                    printable(a >> 32), printable(a & 0xffffffffu), printable(b >> 32), printable(b & 0xffffffffu));
#endif
        const fp::row* pin = find(Up, profile, Divisor);
        ASSERT_NE(pin, nullptr) << Up << " d" << Divisor;
        EXPECT_EQ(f_stage::tail_frames(), pin->window_f32) << Up << " d" << Divisor;
        EXPECT_EQ(d_stage::tail_frames(), pin->window_f64) << Up << " d" << Divisor;
        EXPECT_EQ(a_stage::tail_frames(), pin->window_q15) << Up << " d" << Divisor;
        EXPECT_EQ(b_stage::tail_frames(), pin->window_q31) << Up << " d" << Divisor;
        EXPECT_EQ(c_stage::tail_frames(), pin->window_q31) << Up << " d" << Divisor;
        EXPECT_EQ(l.nominal, static_cast<float>(pin->nominal)) << Up << " d" << Divisor;
        EXPECT_EQ(l.deviation, static_cast<float>(pin->deviation)) << Up << " d" << Divisor;
        EXPECT_EQ(d.processed, pin->processed) << Up << " d" << Divisor;
        EXPECT_EQ(d.frames, pin->frames) << Up << " d" << Divisor;
        EXPECT_EQ(h, k_double_flushes ? pin->f64 : pin->f64_gradual) << Up << " d" << Divisor << " in double";
        EXPECT_EQ(a, pin->q15) << Up << " d" << Divisor << " in Q15";
        EXPECT_EQ(b, pin->q31) << Up << " d" << Divisor << " in Q31";
        EXPECT_EQ(flushed<c_stage>().fingerprint, pin->q31) << Up << " d" << Divisor << " in Q4.27";
        const flushed_run<float> f = flushed<f_stage>();
        const std::size_t        n = d.processed * rr::channels;
        ASSERT_EQ(f.processed, d.processed);
        const double e = rr::error_of_peak(f.run, d.run.data(), n);
        EXPECT_LE(e, float_bound) << Up << " d" << Divisor << " in float";
        worst = e > worst ? e : worst;
        std::printf("[ floor ] up %u down %u at profile %u, divisor %u: float within %.3g of the peak from double\n",
                    printable(Up), printable(down), printable(profile), printable(Divisor), e);
    }

    /// A profile's eight stages: up and down at the divisors 1, 2, 4 and 8.
    template <typename Profile>
    void check_profile(std::size_t profile, double float_bound) {
        double worst = 0.0;
        check<Profile, 1, 3>(profile, float_bound, worst);
        check<Profile, 1, 1>(profile, float_bound, worst);
        check<Profile, 2, 3>(profile, float_bound, worst);
        check<Profile, 2, 1>(profile, float_bound, worst);
        check<Profile, 4, 3>(profile, float_bound, worst);
        check<Profile, 4, 1>(profile, float_bound, worst);
        check<Profile, 8, 3>(profile, float_bound, worst);
        check<Profile, 8, 1>(profile, float_bound, worst);
        std::printf("[ floor ] profile %u: float's largest %.3g\n", printable(profile), worst);
    }

    // Float's bounds are twice each profile's largest measured floor over its eight stages, the
    // run's frames as a fraction of their peak (the [ floor ] lines print them).

    // Verifies CAT-IIR-THIRDBAND-004.
    TEST(iir_thirdband_reference, StagesReproduceTheirPins) {
        check_profile<catenae::super_economy>(0, 3.22e-7);
        check_profile<catenae::economy>(1, 3.54e-7);
        check_profile<catenae::balanced>(2, 4.62e-7);
        check_profile<catenae::transparent>(3, 4.46e-7);
    }

} // namespace
