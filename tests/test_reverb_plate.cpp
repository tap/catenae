// Copyright 2026 Timothy Place
//
// The battery's plate, Dattorro's from his paper (tests/support/cancellers/dattorro_plate.h), and
// the rows that put it behind the canceller: carried from MuTap's tests/test_reverb_mix.cpp,
// test_reverb_stage.cpp and test_howl_guard_host.cpp at c6ce7a7 (NOTICE.md) over that plate, where
// MuTap's ran its two FAUST plates, which are not carried. Each row's comment gives MuTap's number
// beside catenae's; the plate is not MuTap's, so a number of the plate's own is catenae's alone.
//
// The plate's contract, its figure and the plumbing of its mix run on every leg, in both formats,
// a small plate where the harness holds its state on the stack. The rows at 48 kHz are long checks
// on the hosted legs alone (transforms of 2^20 points and minutes of a 1024-tap canceller), in
// double, as MuTap's are: its T30 and its mix's level, what it costs a bare loop, the canceller's
// stable gain behind it, and the guard's bus gain behind it. The stable gain is a claim: built with
// CATENAE_TEST_CLAIMS, in `catenae_tests_feedback_claims`, its medians over the five seed sets;
// without it, its canary, set 0. Run alone on the host of this change (GCC 13, Release): the rows
// outside the long checks in 0.1 s, the long checks other than the canary in 12.5 s (the bus gain's
// 10.9 s of it), the canary in 49 s, and the claim in 117 s on four threads, 275 s of CPU.

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

#if defined(CATENAE_TEST_CLAIMS)
#include <atomic>
#include <thread>
#endif

#include <gtest/gtest.h>

#include "cancellers/reverb_rig.h"
#include "catenae_test/harness.h"

#if CATENAE_TEST_CANCELLER_LONG && !defined(CATENAE_TEST_EMULATED)
#define CATENAE_TEST_PLATE_HOSTED 1
#else
#define CATENAE_TEST_PLATE_HOSTED 0
#endif

namespace {

    namespace cn = catenae_test::cancellers;

#if !CATENAE_TEST_CANCELLER_CLAIMS

    template <typename S>
    class reverb_plate_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(reverb_plate_formats, formats, ); // the empty name generator: Clang asks for the third argument

    /// A plate small enough for the harness, which holds two states on the stack: 2 kHz.
    template <typename S, std::uint32_t MaxPredelay = 0>
    using small_plate = cn::dattorro_plate<S, 2000, MaxPredelay>;

    /// The plate the mix's rows run: 8 kHz.
    template <typename S>
    using mix_plate = cn::dattorro_plate<S, 8000>;


    /// A test signal: a slow sine, loud for 240 frames and soft for 240.
    template <typename S>
    std::vector<S> test_signal(std::size_t n) {
        std::vector<S> x(n);
        for (std::size_t i = 0; i < n; ++i) {
            x[i] = static_cast<S>(std::sin(0.013 * static_cast<double>(i)) * ((i % 480) < 240 ? 1.0 : 0.25));
        }
        return x;
    }


    /// x through a chain from rest, in calls of the sizes `calls` repeats.
    template <typename Chain, typename S>
    std::vector<S> run_chain(Chain& chain, const std::vector<S>& x, const std::vector<std::size_t>& calls) {
        using traits = catenae::stage_traits<Chain>;
        auto st      = std::make_unique<typename traits::state>();
        auto ws      = std::make_unique<typename traits::workspace>();
        traits::reset(chain, *st);
        std::vector<S> y(x.size(), S(0));
        std::size_t    at = 0;
        for (std::size_t c = 0; at < x.size(); ++c) {
            const std::size_t n = std::min(calls[c % calls.size()], x.size() - at);
            EXPECT_EQ(
                chain.process(*st, *ws, catenae::span<const S>(x.data() + at, n), catenae::span<S>(y.data() + at, n)),
                n);
            at += n;
        }
        return y;
    }


    /// The largest difference of y from dry x + wet r.
    template <typename S>
    double worst_from_crossfade(const std::vector<S>& y, const std::vector<S>& x, const std::vector<S>& r, S dry,
                                S wet) {
        double worst = 0.0;
        for (std::size_t i = 0; i < y.size(); ++i) {
            const double want = static_cast<double>(dry * x[i] + wet * r[i]);
            worst             = std::max(worst, std::fabs(static_cast<double>(y[i]) - want));
        }
        return worst;
    }


    /// The crossfade's allowance: MuTap's, 1e-5 in float and 1e-12 in double.
    template <typename S>
    constexpr double crossfade_allowance() {
        return std::is_same<S, float>::value ? 1e-5 : 1e-12;
    }


    // The plate meets the stage contract at the paper's values, and with a predelay and the mid
    // return.
    // @relation(CAT-STAGE-009, CAT-STAGE-010, CAT-STAGE-011, CAT-STAGE-012, scope=function)
    TYPED_TEST(reverb_plate_formats, PlateMeetsTheStageContract) {
        using sample = TypeParam;
        const small_plate<sample> plate(cn::plate_design<sample>::paper(2000));
        EXPECT_TRUE(catenae_test::reset_ignores_storage(plate));
        EXPECT_TRUE(catenae_test::counts_are_exact(plate));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(plate, false));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(plate));
        const small_plate<sample, 16> late(cn::plate_design<sample>::paper(2000)
                                               .with_predelay(7)
                                               .with_decay(sample(0.85))
                                               .with_output(cn::plate_return::mid));
        EXPECT_TRUE(catenae_test::reset_ignores_storage(late));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(late));
        static_assert(sizeof(small_plate<sample>) <= 512, "a stage's configuration is at most 512 bytes");
    }


    // The figure, at the paper's rate: its lengths are figure 1's and its taps table 2's, and an
    // impulse is silent on the left return until table 2's tap 266 of the right half's delay of
    // 4217 frames and on the right until tap 353 of the left half's of 4453, where each is 0.6
    // times the input filter's gain, the four diffusers' and decay diffusion 1's of the other sign;
    // a predelay delays both; the mid return is half their sum. from_design() takes the
    // paper's values and refuses a parameter outside its range.
    // @relation(CAT-FEEDBACK-LOOP-011, scope=function)
    TYPED_TEST(reverb_plate_formats, PlateIsThePapersFigure) {
        using sample      = TypeParam;
        using paper_at    = cn::dattorro_plate<sample, cn::plate_paper_rate, 32>;
        const auto design = cn::plate_design<sample>::paper(cn::plate_paper_rate);
        const auto plate  = paper_at::from_design(design);
        ASSERT_TRUE(plate.has_value());
        for (std::size_t i = 0; i < 12; ++i) {
            EXPECT_EQ(plate->length(i), cn::plate_paper_lengths[i]) << "line " << i;
        }
        const std::array<std::uint32_t, 14> taps = {266, 2974, 1913, 1996, 1990, 187, 1066,
                                                    353, 3627, 1228, 2673, 2111, 335, 121};
        for (std::size_t k = 0; k < 14; ++k) {
            EXPECT_EQ(plate->tap(k), taps[k]) << "tap " << k;
        }
        const cn::plate48<sample> at48(cn::plate_design<sample>::paper(48000));
        EXPECT_EQ(at48.length(5), 7182u); // 4453 x 48000 / 29761 = 7182.1
        EXPECT_EQ(at48.tap(0), 429u);     // 266 x 48000 / 29761 = 429.02

        const sample first = sample(0.6)
                             * (-design.decay_diffusion_1
                                * (design.input_diffusion_2
                                   * (design.input_diffusion_2
                                      * (design.input_diffusion_1 * (design.input_diffusion_1 * design.bandwidth)))));
        std::vector<sample> x(400, sample(0));
        x[0]                 = sample(1);
        const auto at_return = [&](cn::plate_return r, std::uint32_t predelay) {
            return cn::plate_run(paper_at(design.with_output(r).with_predelay(predelay)), x, 64);
        };
        for (const std::uint32_t predelay : {0u, 9u}) {
            const std::vector<sample> left  = at_return(cn::plate_return::left, predelay);
            const std::vector<sample> right = at_return(cn::plate_return::right, predelay);
            const std::vector<sample> mid   = at_return(cn::plate_return::mid, predelay);
            for (std::size_t i = 0; i < x.size(); ++i) {
                if (i <= 266 + predelay) {
                    EXPECT_EQ(left[i], i == 266 + predelay ? first : sample(0)) << "frame " << i;
                }
                if (i <= 353 + predelay) {
                    EXPECT_EQ(right[i], i == 353 + predelay ? first : sample(0)) << "frame " << i;
                }
                EXPECT_EQ(mid[i], sample(0.5) * (left[i] + right[i])) << "frame " << i;
            }
        }

        EXPECT_FALSE(paper_at::from_design(design.with_sample_rate(0)).has_value());
        EXPECT_FALSE(paper_at::from_design(design.with_sample_rate(cn::plate_paper_rate + 1)).has_value());
        EXPECT_FALSE(paper_at::from_design(design.with_predelay(33)).has_value());
        EXPECT_FALSE(paper_at::from_design(design.with_bandwidth(sample(0))).has_value());
        EXPECT_FALSE(paper_at::from_design(design.with_decay(sample(1))).has_value());
        EXPECT_FALSE(paper_at::from_design(design.with_damping(sample(1))).has_value());
        EXPECT_FALSE(paper_at::from_design(design.with_input_diffusion_1(sample(-0.1))).has_value());
        EXPECT_FALSE(paper_at::from_design(design.with_decay_diffusion_2(sample(1))).has_value());
        EXPECT_TRUE(
            paper_at::from_design(design.with_bandwidth(sample(1)).with_decay(sample(0)).with_damping(sample(0)))
                .has_value());
    }


    // The mix (MuTap's reverb_mix, the cancellers' design's composition): the fan-out, the dry
    // path at unity beside the plate, and the crossfade are the crossfade of the input and the
    // plate's own return, either return, over calls of any size.
    // @relation(CAT-PARALLEL-003, CAT-MIX-001, scope=function)
    TYPED_TEST(reverb_plate_formats, MixIsTheCrossfadeOfDryAndReturn) {
        using sample                         = TypeParam;
        const std::size_t              n     = 64 * 100;
        const std::vector<sample>      x     = test_signal<sample>(n);
        const std::vector<std::size_t> calls = {64, 200, 7, 64, 1, 300, 364};
        const auto                     paper = cn::plate_design<sample>::paper(8000).with_decay(sample(0.7));
        for (const cn::plate_return which : {cn::plate_return::left, cn::plate_return::mid}) {
            const mix_plate<sample>   plate(paper.with_output(which));
            const std::vector<sample> r     = cn::plate_run(plate, x, n);
            auto                      chain = cn::reverb_mix(plate, sample(0.7), sample(0.3));
            const std::vector<sample> y     = run_chain(chain, x, calls);
            EXPECT_LT(worst_from_crossfade(y, x, r, sample(0.7), sample(0.3)), crossfade_allowance<sample>())
                << (which == cn::plate_return::left ? "left" : "mid");
        }
    }


    // Wet 0 is the input and wet 1 the plate's return, bit for bit; a new crossfade set between
    // calls applies from the next frame, the plate running on; and the mix has no latency.
    // @relation(CAT-MIX-002, CAT-PARALLEL-003, scope=function)
    TYPED_TEST(reverb_plate_formats, WetEndpointsAndLiveChanges) {
        using sample                = TypeParam;
        const std::size_t         n = 64 * 100;
        const std::vector<sample> x = test_signal<sample>(n);
        const mix_plate<sample>   plate(cn::plate_design<sample>::paper(8000));
        const std::vector<sample> r   = cn::plate_run(plate, x, n);
        auto                      dry = cn::reverb_mix(plate, sample(1), sample(0));
        auto                      wet = cn::reverb_mix(plate, sample(0), sample(1));
        EXPECT_TRUE(catenae_test::bit_equal(run_chain(dry, x, {64}), x));
        EXPECT_TRUE(catenae_test::bit_equal(run_chain(wet, x, {64}), r));

        auto chain = cn::reverb_mix(plate, sample(0.7), sample(0.3));
        EXPECT_EQ(chain.latency().nominal, 0.0f);
        EXPECT_EQ(chain.latency().deviation, 0.0f);
        using traits = catenae::stage_traits<decltype(chain)>;
        auto st      = std::make_unique<typename traits::state>();
        auto ws      = std::make_unique<typename traits::workspace>();
        traits::reset(chain, *st);
        std::vector<sample> y(n, sample(0));
        const std::size_t   half = n / 2;
        EXPECT_EQ(
            chain.process(*st, *ws, catenae::span<const sample>(x.data(), half), catenae::span<sample>(y.data(), half)),
            half);
        catenae::apply_design<2>(chain, catenae::mix_design<sample, 2, 1>{{sample(0.5), sample(0.5)}, 0u});
        EXPECT_EQ(chain.process(*st, *ws, catenae::span<const sample>(x.data() + half, half),
                                catenae::span<sample>(y.data() + half, half)),
                  half);
        const std::vector<sample> first(y.begin(), y.begin() + static_cast<std::ptrdiff_t>(half));
        const std::vector<sample> second(y.begin() + static_cast<std::ptrdiff_t>(half), y.end());
        const std::vector<sample> x1(x.begin(), x.begin() + static_cast<std::ptrdiff_t>(half));
        const std::vector<sample> x2(x.begin() + static_cast<std::ptrdiff_t>(half), x.end());
        const std::vector<sample> r1(r.begin(), r.begin() + static_cast<std::ptrdiff_t>(half));
        const std::vector<sample> r2(r.begin() + static_cast<std::ptrdiff_t>(half), r.end());
        EXPECT_LT(worst_from_crossfade(first, x1, r1, sample(0.7), sample(0.3)), crossfade_allowance<sample>());
        EXPECT_LT(worst_from_crossfade(second, x2, r2, sample(0.5), sample(0.5)), crossfade_allowance<sample>());
    }


    // MuTap's dry-only shift (its shifted_dry_mix), over the library's shifter where MuTap's row ran a
    // stand-in: the dry path shifted and the plate beside it fed the input unshifted, so the chain
    // is the crossfade of the shifted input and the plate's own return of the input, over calls of
    // any size; its latency is the shifter's, the later arm's, where MuTap's stage reported 0.
    // @relation(CAT-FEEDBACK-LOOP-014, CAT-PARALLEL-003, scope=function)
    TYPED_TEST(reverb_plate_formats, DryOnlyShiftFeedsThePlateTheUnshiftedInput) {
        using sample                         = TypeParam;
        const std::size_t              n     = 64 * 100;
        const std::vector<sample>      x     = test_signal<sample>(n);
        const std::vector<std::size_t> calls = {64, 200, 7, 64, 1, 300, 364};
        const mix_plate<sample>        plate(cn::plate_design<sample>::paper(8000).with_output(cn::plate_return::mid));
        const auto                     shifter = cn::shifter_at<sample>(8000.0, 5.0);
        auto                           alone   = catenae::chain(shifter);
        const std::vector<sample>      shifted = run_chain(alone, x, {n});
        const std::vector<sample>      r       = cn::plate_run(plate, x, n);
        auto                           chain   = cn::shifted_dry_mix(plate, shifter, sample(0.75), sample(0.25));
        const std::vector<sample>      y       = run_chain(chain, x, calls);
        EXPECT_LT(worst_from_crossfade(y, shifted, r, sample(0.75), sample(0.25)), crossfade_allowance<sample>());
        EXPECT_EQ(chain.latency().nominal, shifter.latency().nominal);
        EXPECT_GT(chain.latency().nominal, 0.0f);
    }


    // With the shifter at 0 Hz, its bypass, and wet 0, the dry-only shift is the identity, bit for bit,
    // as MuTap's row has it.
    // @relation(CAT-FEEDBACK-LOOP-014, CAT-FREQUENCY-SHIFTER-002, scope=function)
    TYPED_TEST(reverb_plate_formats, DryOnlyShiftAtZeroHertzAndZeroWetIsTheIdentity) {
        using sample                = TypeParam;
        const std::size_t         n = 300;
        const std::vector<sample> x = test_signal<sample>(n);
        const mix_plate<sample>   plate(cn::plate_design<sample>::paper(8000));
        auto chain = cn::shifted_dry_mix(plate, cn::shifter_at<sample>(8000.0, 0.0), sample(1), sample(0));
        EXPECT_TRUE(catenae_test::bit_equal(run_chain(chain, x, {n}), x));
        EXPECT_EQ(chain.latency().nominal, 0.0f);
    }


    // The plate and its mix fit the loop's forward chain behind the gain K, with an aux channel or
    // without.
    // @relation(CAT-FEEDBACK-LOOP-001, scope=function)
    TYPED_TEST(reverb_plate_formats, StagesFitTheChainSlot) {
        using sample = TypeParam;
        static_assert(catenae::is_stage<cn::plate48<sample>>::value, "the plate is a stage");
        static_assert(catenae::stage_traits<cn::plate48<sample>>::input_group == 1, "frame by frame");
        static_assert(sizeof(cn::plate48<sample>) <= 512, "a stage's configuration is at most 512 bytes");
        using forward = cn::plate_forward_type<sample>;
        static_assert(
            std::is_same<typename catenae::stage_traits<forward>::input_port, catenae::port<sample, 3>>::value,
            "the references, the residuals and the estimates");
        static_assert(
            std::is_same<typename catenae::stage_traits<forward>::output_port, catenae::port<sample, 1>>::value,
            "the feeds");
        static_assert(std::is_same<typename catenae::stage_traits<cn::karaoke_loop<sample>>::input_port,
                                   catenae::port<sample, 1>>::value,
                      "the microphone");
        static_assert(std::is_same<typename catenae::stage_traits<cn::bus_loop<sample>>::input_port,
                                   catenae::port<sample, 2>>::value,
                      "the microphone and the backing track");
        const forward chain = cn::plate_forward<sample>(0.0, cn::plate_design<sample>::paper(48000), 0.7, 0.3);
        EXPECT_EQ(chain.latency().nominal, 0.0f);
    }

#if CATENAE_TEST_CANCELLER_LONG

    /// The plate's largest output after 1000 frames of full scale alternating and the tail, and
    /// after the practical tail, streamed a buffer at a time: at decay 0.85 the tail is longer than
    /// the M55's heap holds as a signal.
    template <typename Plate>
    std::pair<double, double> after_tails(const Plate& plate, std::size_t tail, std::size_t practical) {
        using sample = typename catenae::stage_traits<Plate>::input_port::value_type;
        auto st      = std::make_unique<typename Plate::state>();
        catenae::stage_traits<Plate>::reset(plate, *st);
        catenae::no_workspace   ws{};
        constexpr std::size_t   hop = 512;
        std::array<sample, hop> x{};
        std::array<sample, hop> y{};
        const std::size_t       total   = 1000 + tail + 1000;
        double                  after_p = 0.0;
        double                  after_t = 0.0;
        for (std::size_t at = 0; at < total; at += hop) {
            const std::size_t b = std::min(hop, total - at);
            for (std::size_t i = 0; i < b; ++i) {
                x[i] = at + i < 1000 ? ((at + i) % 2 == 0 ? sample(1) : sample(-1)) : sample(0);
            }
            static_cast<void>(
                plate.run(*st, ws, catenae::span<const sample>(x.data(), b), catenae::span<sample>(y.data(), b)));
            for (std::size_t i = 0; i < b; ++i) {
                const double v = std::fabs(static_cast<double>(y[i]));
                if (at + i >= 1000 + practical) {
                    after_p = std::max(after_p, v);
                }
                if (at + i >= 1000 + tail) {
                    after_t = std::max(after_t, v);
                }
            }
        }
        return {after_t, after_p};
    }


    // After any input within full scale and its tail of zeros the plate is within its residue,
    // float's smallest normal value, and after its practical tail within 120 dB of full scale.
    // @relation(CAT-STAGE-019, scope=function)
    TYPED_TEST(reverb_plate_formats, PlateFallsSilentWithinItsTail) {
        using sample = TypeParam;
        for (const double decay : {0.5, 0.85}) {
            const small_plate<sample> plate(
                cn::plate_design<sample>::paper(2000).with_decay(static_cast<sample>(decay)));
            const std::size_t tail      = plate.tail_frames();
            const std::size_t practical = plate.practical_tail_frames();
            ASSERT_LT(practical, tail);
            const auto   after   = after_tails(plate, tail, practical);
            const double after_t = after.first;
            const double after_p = after.second;
            std::printf("[ reverb plate ] 2 kHz, decay %.2f: tail %u frames, practical %u; largest after them %.3g, "
                        "%.3g\n",
                        decay, static_cast<unsigned>(tail), static_cast<unsigned>(practical), after_t, after_p);
            EXPECT_LE(after_t, static_cast<double>(plate.flush_residue())) << "decay " << decay;
            EXPECT_LE(after_p, 1e-6) << "decay " << decay;
        }
    }

#endif

#if CATENAE_TEST_PLATE_HOSTED

    /// The tank's own reverberation time: its loop, the eight lines of both halves, falls 60 dB in
    /// 60 / (80 log10(1 / decay)) passes, four gains of decay a pass.
    double tank_t60(const cn::plate48<double>& plate, double decay) {
        double pass = 0.0;
        for (std::size_t i = 4; i < 12; ++i) {
            pass += static_cast<double>(plate.length(i));
        }
        return pass / static_cast<double>(cn::reverb_rate) * 60.0 / (80.0 * std::log10(1.0 / decay));
    }


    // What the plate is at 48 kHz: its T60, extrapolated from its T30 by Schroeder's integration,
    // of the left return and the mid, against the tank's own figure, and the mix's broadband level
    // for a white input, the left return, damping 0.0005. MuTap's FAUST plate of the paper's
    // lengths measured 1.7252 / 1.5975 s at decay 0.3, 2.1186 / 2.3626 at 0.5, 3.7882 / 3.8598 at
    // 0.7 and 8.2457 / 8.1939 at 0.85, and the mix -1.687 dB at decay 0.5 and wet 0.30 and -1.134
    // at 0.85. The impulse response is the same bits on every host, so the allowances are for the
    // maths library alone.
    // @relation(CAT-FEEDBACK-LOOP-011, scope=function)
    TEST(reverb_plate, PlateDecayAndMixLevel) {
        struct row {
            double decay;
            double t60_left;
            double t60_mid;
            double level_030;
        };
        const row rows[] = {
            {0.3, 1.2005, 1.1984, -2.207},
            {0.5, 1.9810, 1.9837, -1.980},
            {0.7, 3.8713, 3.8707, -1.457},
            {0.85, 8.4821, 8.4854, -0.358},
        };
        for (const row& e : rows) {
            const cn::plate_response h    = cn::plate_ir(cn::paper_plate<double>(e.decay));
            const double             tl   = cn::t30_seconds(h.left);
            const double             tm   = cn::t30_seconds(cn::mono_return(h, cn::plate_return::mid));
            const double             tank = tank_t60(cn::plate48<double>(cn::paper_plate<double>(e.decay)), e.decay);
            std::printf("[ reverb plate ] decay %.2f: T60 left %.4f s, mid %.4f s, the tank's %.4f s; impulse response "
                        "%zu frames%s; mix level, left, w0.15 %+.3f w0.30 %+.3f w0.50 %+.3f dB\n",
                        e.decay, tl, tm, tank, h.left.size(), h.capped ? " (capped)" : "",
                        cn::mix_energy_db(h.left, 0.15), cn::mix_energy_db(h.left, 0.30),
                        cn::mix_energy_db(h.left, 0.50));
            EXPECT_FALSE(h.capped) << "decay " << e.decay;
            EXPECT_NEAR(tl, e.t60_left, 0.01) << "decay " << e.decay;
            EXPECT_NEAR(tm, e.t60_mid, 0.01) << "decay " << e.decay;
            EXPECT_NEAR(cn::mix_energy_db(h.left, 0.30), e.level_030, 0.005) << "decay " << e.decay;
        }
    }


    // The dry-only shift at 48 kHz, MuTap's row: the paper's plate at decay 0.5, the shifter at 5 Hz,
    // wet 0.3, in calls of 64 frames, is 0.7 times the shifted input and 0.3 times the plate's left
    // return of the input unshifted, within 1e-12: the tail is kept out of the shifter.
    // @relation(CAT-FEEDBACK-LOOP-014, scope=function)
    TEST(reverb_plate, DryOnlyShiftKeepsTheTailOutOfTheShifter) {
        const std::size_t         n = 64 * 200;
        const std::vector<double> x = test_signal<double>(n);
        const cn::plate48<double> plate(cn::paper_plate<double>(0.5));
        const auto                shifter = cn::shifter_at<double>(cn::reverb_rate, 5.0);
        auto                      alone   = catenae::chain(shifter);
        const std::vector<double> shifted = run_chain(alone, x, {n});
        const std::vector<double> r       = cn::plate_run(plate, x, cn::reverb_hop);
        auto                      chain   = cn::shifted_dry_mix(plate, shifter, 0.7, 0.3);
        const std::vector<double> y       = run_chain(chain, x, {cn::reverb_hop});
        EXPECT_LT(worst_from_crossfade(y, shifted, r, 0.7, 0.3), 1e-12);
    }


    // What the mix costs a loop with no canceller, by the magnitude's bound and by the exact
    // Nyquist crossing at a delay of 480 frames: the four fixtures at 4096 taps, the median of the
    // four (the mean of the middle two), the left return, wet 0.30, on a grid of 2^20 points.
    // MuTap's FAUST plate of the paper's lengths cost +0.2990 / +0.0625 dB at decay 0.5 and +1.6114 /
    // +1.1364 at 0.7 on a grid of 2^21 to 2^22. Deterministic, as the plate's response is.
    // @relation(CAT-FEEDBACK-LOOP-012, scope=function)
    TEST(reverb_plate, PaperPlateBareLoopCost) {
        struct row {
            double decay;
            double bound;
            double exact;
        };
        const row             rows[]  = {{0.5, 1.5314, 1.9698}, {0.7, 4.4001, 4.9445}, {0.85, 8.7987, 8.8537}};
        constexpr std::size_t n       = std::size_t{1} << 20;
        constexpr std::size_t d       = cn::reverb_s1;
        const char* const     names[] = {"studio", "rehearsal", "hall", "cabin"};
        std::vector<std::vector<std::complex<double>>> rooms;
        for (const char* name : names) {
            rooms.push_back(cn::reverb_spectrum(cn::fixture_4096(name), n));
        }
        for (const row& e : rows) {
            const cn::plate_response h = cn::plate_ir(cn::paper_plate<double>(e.decay));
            ASSERT_LE(h.left.size() + 4095 + d, n) << "decay " << e.decay;
            const auto          R = cn::reverb_spectrum(h.left, n);
            std::vector<double> bounds;
            std::vector<double> exacts;
            for (const auto& F : rooms) {
                const cn::loop_limits dry = cn::analytic_limits(F, nullptr, 0.0, d);
                const cn::loop_limits mix = cn::analytic_limits(F, &R, 0.30, d);
                bounds.push_back(dry.bound_db - mix.bound_db);
                exacts.push_back(dry.exact_db - mix.exact_db);
            }
            const double b = cn::median_of_four(bounds);
            const double x = cn::median_of_four(exacts);
            std::printf("[ reverb plate ] decay %.2f, w 0.30, left: bare-loop cost, bound %+.4f dB, exact %+.4f dB\n",
                        e.decay, b, x);
            EXPECT_NEAR(b, e.bound, 0.02) << "decay " << e.decay;
            EXPECT_NEAR(x, e.exact, 0.02) << "decay " << e.decay;
        }
    }


    /// Hops in `seconds`.
    constexpr std::size_t hops_of(double seconds) {
        return static_cast<std::size_t>(seconds * static_cast<double>(cn::reverb_rate)
                                        / static_cast<double>(cn::reverb_hop));
    }


    /// A hop's index in seconds.
    double seconds_of(long hop) {
        return static_cast<double>(hop) * static_cast<double>(cn::reverb_hop) / static_cast<double>(cn::reverb_rate);
    }


    /// A mode's name.
    const char* mode_name(catenae::howl_guard_mode m) {
        switch (m) {
        case catenae::howl_guard_mode::arming:
            return "arming";
        case catenae::howl_guard_mode::open:
            return "open";
        case catenae::howl_guard_mode::open_capped:
            return "open, capped";
        case catenae::howl_guard_mode::ducked:
            return "ducked";
        case catenae::howl_guard_mode::releasing:
            return "releasing";
        case catenae::howl_guard_mode::latched:
            return "latched";
        }
        return "?";
    }


    /// What a run of the guarded loop records a hop at a time.
    struct bus_trace {
        std::vector<double>                   voice;    ///< the feeds' RMS without the backing track
        std::vector<double>                   residual; ///< the residual's RMS
        std::vector<char>                     tripped;
        std::vector<catenae::howl_guard_mode> mode;
    };


    /// One hop of a loop run by hand into its trace: the feeds' RMS without the backing track,
    /// the residual's, and the guard's trip and mode; the feeds into `feeds`.
    template <typename Hand>
    void trace_hop(Hand& h, bus_trace& trace, const double* x, const double* aux, std::vector<double>& voice,
                   std::vector<double>& feeds) {
        const double r   = h.step(x, aux, voice.data(), feeds.data());
        double       acc = 0.0;
        for (const double v : voice) {
            acc += v * v;
        }
        trace.voice.push_back(std::sqrt(acc / static_cast<double>(cn::reverb_hop)));
        trace.residual.push_back(r);
        const auto reading = cn::bus_canceller<double>::reading(h.canceller()).microphones[0].guard;
        trace.tripped.push_back(reading.tripped ? 1 : 0);
        trace.mode.push_back(reading.mode);
    }


    /// A trace's first trip at or after the step, its hop, or -1; printed with its first open and
    /// the hops that howled before the step.
    long first_trip(const bus_trace& t, std::size_t hops, std::size_t step, const char* name) {
        long        open = -1;
        long        trip = -1;
        std::size_t howl = 0;
        for (std::size_t i = 0; i < hops; ++i) {
            if (open < 0 && t.mode[i] == catenae::howl_guard_mode::open) {
                open = static_cast<long>(i);
            }
            if (i < step && t.residual[i] >= 100.0) {
                ++howl;
            }
            if (i >= step && trip < 0 && t.tripped[i] != 0) {
                trip = static_cast<long>(i);
            }
        }
        std::printf("[ reverb plate ] bus gain %s: first open %.3f s; howl hops before the step %zu; first trip "
                    "%.3f s after the +12 dB step\n",
                    name, seconds_of(open), howl, trip >= 0 ? seconds_of(trip - static_cast<long>(step)) : -1.0);
        return trip;
    }


    // MuTap's HowlGuardHost.BusStageCutsTheReverbRing: a loop whose forward chain ends in the
    // plate, the input and half the plate's mid return at decay 0.5, around the cabin at S1, the
    // singer's held note and the backing track 12 dB under it, the gain K at MuTap's operating point
    // (the exact limit, MuTap's measured 11.89 dB for the cabin with this material, less 6) and the
    // cap 6 dB under the exact limit. K steps 12 dB up at 10 s, the loop howls and the guard trips;
    // the feeds less the backing track are read 0.05 to 1.5 s after the trip, with the bus gain and
    // without it. Without it is the loop's hop run by hand with the bus gain left out; with it,
    // the same by hand, whose feeds are checked against the loop's bit for bit. MuTap measured the
    // first trip 0.115 s after the step both ways and, 0.5 s after it, -66.53 dB re the trip's hop
    // with its bus stage and -47.13 without, 19.40 dB apart; 1 s after it -81.39 and -66.25. Its
    // gates are this test's: the trip within 0.5 s, and the bus gain 10 dB lower at 0.5 and at 1 s.
    // @relation(CAT-HOWL-GUARD-012, CAT-FEEDBACK-LOOP-002, CAT-FEEDBACK-LOOP-007, scope=function)
    TEST(reverb_plate, BusGainCutsTheReverbRing) {
        using sample                      = double;
        const std::vector<double> path    = cn::reverb_room("cabin");
        const double              exact   = cn::exact_msg_db(path, cn::reverb_s1);
        const double              gain_db = exact + 11.89 - 6.0;
        const double              cap_db  = (exact - 6.0) - gain_db;
        const std::size_t         hops    = hops_of(14.0);
        const std::size_t         step    = hops_of(10.0);
        const std::size_t         frames  = hops * cn::reverb_hop;
        const std::vector<double> x       = cn::voiced_near_end<double>(frames, 1, 160);
        const std::vector<double> backing = cn::white_near_end<double>(120000, 1 + 777);
        std::vector<double>       aux(frames);
        const double              g = std::pow(10.0, -12.0 / 20.0);
        for (std::size_t i = 0; i < frames; ++i) {
            aux[i] = g * backing[i % backing.size()];
        }
        const auto           design = cn::paper_plate<sample>(0.5, cn::plate_return::mid);
        cn::bus_loop<sample> loop   = cn::make_bus_loop<sample>(cn::reverb_s1, gain_db, cap_db, design, 1.0, 0.5);
        cn::loop_driver<cn::bus_loop<sample>> lone(loop, path, cn::reverb_s1, hops);
        using hand      = cn::hand_loop<cn::bus_canceller<sample>, cn::plate_forward_type<sample>>;
        hand by_hand[2] = {
            hand(loop.canceller(), loop.forward(), loop.design().delay, true, path, cn::reverb_s1, hops),
            hand(loop.canceller(), loop.forward(), loop.design().delay, false, path, cn::reverb_s1, hops)};
        bus_trace           trace[2];
        std::vector<sample> speaker(frames, sample(0));
        std::vector<sample> voice(cn::reverb_hop);
        std::vector<sample> feeds(cn::reverb_hop);
        std::size_t         differ = 0;
        for (std::size_t b = 0; b < hops; ++b) {
            if (b == step) {
                cn::set_forward_gain<sample>(lone.loop().forward(), gain_db + 12.0);
                for (hand& h : by_hand) {
                    cn::set_forward_gain<sample>(h.forward(), gain_db + 12.0);
                }
            }
            const std::size_t t0 = b * cn::reverb_hop;
            static_cast<void>(lone.step(x.data() + t0, aux.data() + t0));
            for (std::size_t k = 0; k < 2; ++k) {
                trace_hop(by_hand[k], trace[k], x.data() + t0, aux.data() + t0, voice, feeds);
                if (k == 0) {
                    std::copy(feeds.begin(), feeds.end(), speaker.begin() + static_cast<std::ptrdiff_t>(t0));
                }
            }
            for (std::size_t i = 0; i < cn::reverb_hop; ++i) {
                const std::size_t t    = t0 + i;
                const sample      want = t >= cn::reverb_hop - 1 ? speaker[t - (cn::reverb_hop - 1)] : sample(0);
                differ += std::memcmp(&lone.output()[i], &want, sizeof(sample)) != 0 ? 1u : 0u;
            }
        }
        EXPECT_EQ(differ, 0u) << "frames where the loop's feeds are not the hop run by hand";

        const double offsets[6]     = {0.05, 0.1, 0.25, 0.5, 1.0, 1.5};
        double       voice_at[2][6] = {};
        double       trip_after[2]  = {-1.0, -1.0};
        for (std::size_t k = 0; k < 2; ++k) {
            const bus_trace& t    = trace[k];
            const long       trip = first_trip(t, hops, step, k == 0 ? "on " : "off");
            ASSERT_GE(trip, 0);
            trip_after[k]   = seconds_of(trip - static_cast<long>(step));
            const double at = t.voice[static_cast<std::size_t>(trip)];
            for (std::size_t o = 0; o < 6; ++o) {
                const std::size_t i = static_cast<std::size_t>(trip) + hops_of(offsets[o]);
                ASSERT_LT(i, hops);
                voice_at[k][o] = 20.0 * std::log10(t.voice[i] / at);
                std::printf("[ reverb plate ]   +%.2f s: the feeds %.2f dB re the trip's hop, %s\n", offsets[o],
                            voice_at[k][o], mode_name(t.mode[i]));
            }
        }
        std::printf("[ reverb plate ] 0.5 s after the trip the bus gain cuts the feeds %.2f dB more (MuTap: 19.40), "
                    "1 s after it %.2f dB (MuTap: 15.14)\n",
                    voice_at[1][3] - voice_at[0][3], voice_at[1][4] - voice_at[0][4]);
        EXPECT_LT(trip_after[0], 0.5);
        EXPECT_LT(voice_at[0][3], voice_at[1][3] - 10.0);
        EXPECT_LT(voice_at[0][4], voice_at[1][4] - 10.0);
    }

#endif

#endif // the claims image runs the claim alone

#if CATENAE_TEST_CANCELLER_CLAIMS || CATENAE_TEST_PLATE_HOSTED

    /// A row of the stable gain behind the plate: the canceller alone (wet 0) or with the plate.
    struct holds_row {
        const char* name;
        double      decay;
        double      wet;
    };


    /// A probe's hops: 10 s, at which every held-note row of MuTap's sweep had converged.
    constexpr std::size_t probe_hops = 7500;

    /// The loop's driver.
    using karaoke_driver = cn::loop_driver<cn::karaoke_loop<double>>;


    /// One seed set's dry open loop and each row's stable gain, MuTap's karaoke protocol on the
    /// cabin at S1 with the held note: the canceller converges in the loop for 1500 hops of the
    /// set's seed at the exact limit less 6 dB, the plate in it; the gain is bisected over 10 s of
    /// the seed + 10 between 2 and 20 dB over the exact limit, each probe from the converged state;
    /// the open loop is bisected on the same probe between 10 dB under it and 10 over.
    void holds_set(const std::vector<double>& path, double exact, const holds_row* rows, std::size_t count,
                   unsigned seed, double& open, double* chain) {
        const std::size_t         b       = cn::reverb_hop;
        const std::vector<double> v_conv  = cn::voiced_near_end<double>(1500 * b, seed, 160);
        const std::vector<double> v_probe = cn::voiced_near_end<double>(probe_hops * b, seed + 10, 160);
        const auto                plain   = cn::paper_plate<double>(0.5);
        open                              = cn::bisected_db(
            [&](double k) {
                return cn::plate_loop_howls(cn::make_karaoke_loop<double>(cn::reverb_s1, false, k, plain, 1.0, 0.0),
                                                                         path, cn::reverb_s1, v_probe, nullptr);
            },
            exact - 10.0, exact + 10.0);
        for (std::size_t r = 0; r < count; ++r) {
            const auto     design = cn::paper_plate<double>(rows[r].decay);
            const double   wet    = rows[r].wet;
            karaoke_driver conv(cn::make_karaoke_loop<double>(cn::reverb_s1, true, exact - 6.0, design, 1.0 - wet, wet),
                                path, cn::reverb_s1, 1500);
            for (std::size_t blk = 0; blk < 1500; ++blk) {
                static_cast<void>(conv.step(v_conv.data() + blk * b));
            }
            const auto start = std::make_unique<karaoke_driver::canceller_state>(conv.canceller());
            chain[r]         = cn::bisected_db(
                [&](double k) {
                    return cn::plate_loop_howls(
                        cn::make_karaoke_loop<double>(cn::reverb_s1, true, k, design, 1.0 - wet, wet), path,
                        cn::reverb_s1, v_probe, start.get());
                },
                exact + 2.0, exact + 20.0);
        }
    }


    /// f of each of `sets` seed sets: the claim's on up to four threads, the canary's one on this
    /// thread.
    template <typename F>
    void for_each_set(unsigned sets, F f) {
#if CATENAE_TEST_CANCELLER_CLAIMS
        const unsigned           hardware = std::thread::hardware_concurrency();
        const unsigned           workers  = std::min(sets, std::min(4u, hardware > 0 ? hardware : 1u));
        std::atomic<unsigned>    next{0};
        std::vector<std::thread> pool;
        for (unsigned w = 0; w < workers; ++w) {
            pool.emplace_back([&] {
                for (unsigned set = next++; set < sets; set = next++) {
                    f(set);
                }
            });
        }
        for (std::thread& t : pool) {
            t.join();
        }
#else
        for (unsigned set = 0; set < sets; ++set) {
            f(set);
        }
#endif
    }


    /// Values and their median, a "[ reverb plate ]" line.
    void print_row(const char* row, const char* what, const std::vector<double>& values) {
        std::printf("[ reverb plate ] cabin, held, S1, %s %s:", row, what);
        for (const double v : values) {
            std::printf(" %+.2f", v);
        }
        std::printf("; median %+.2f\n", cn::median(values));
    }


    // MuTap's ReverbStage.CancellerHoldsBehindThePlates: the stable gain the canceller adds over the
    // dry open loop (its ASG) with the plate behind it, and what the plate costs it against the
    // canceller alone, the stable gain alone less that with the plate, the left return. The claim
    // is a median over the five seed sets 2, 22, 42, 62 and 82 and every row; the canary is set 2
    // alone, the canceller alone and behind the plate at decay 0.5 and wet 0.30, two rows of five
    // so that a sanitizer's leg runs it within CTest's limit. MuTap's FAUST plates measured an ASG
    // of +7.62 to +14.09 dB by seed and a median of +10.72 or more on every row, a median cost of
    // +0.56 dB at most, and a single seed's cost from -6.47 to +5.62; its gates are the claim's,
    // every median ASG over 7 dB and every median cost under 3.5. The canary's are an ASG over 4 dB
    // and a cost under 3.5: set 2 measures +7.62 dB alone, MuTap's own figure for it, and +13.81
    // behind the plate, at a cost of -6.19 (the other rows +11.00 to +15.78, at -3.37 to -8.16).
    // The claim's sets run on up to four threads.
    // @relation(CAT-FEEDBACK-LOOP-013, scope=function)
    TEST(reverb_plate, CancellerHoldsBehindThePlates) {
        const holds_row rows[] = {
            {"canceller alone", 0.5, 0.0}, {"d0.5 w0.30", 0.5, 0.30},   {"d0.5 w0.15", 0.5, 0.15},
            {"d0.7 w0.30", 0.7, 0.30},     {"d0.85 w0.30", 0.85, 0.30},
        };
        constexpr std::size_t                  count     = CATENAE_TEST_CANCELLER_CLAIMS ? 5 : 2;
        constexpr double                       asg_floor = CATENAE_TEST_CANCELLER_CLAIMS ? 7.0 : 4.0;
        const unsigned                         sets      = CATENAE_TEST_CANCELLER_CLAIMS ? cn::claim_seed_sets : 1u;
        const auto                             path      = cn::reverb_room("cabin");
        const double                           exact     = cn::exact_msg_db(path, cn::reverb_s1);
        std::vector<double>                    open(sets, 0.0);
        std::vector<std::vector<double>>       chain(count, std::vector<double>(sets, 0.0));
        std::vector<std::array<double, count>> limits(sets);
        for_each_set(sets, [&](unsigned set) {
            holds_set(path, exact, rows, count, cn::seed_in_set(2, set), open[set], limits[set].data());
        });
        for (unsigned set = 0; set < sets; ++set) {
            for (std::size_t r = 0; r < count; ++r) {
                chain[r][set] = limits[set][r];
            }
        }
        for (std::size_t r = 0; r < count; ++r) {
            std::vector<double> asg(sets);
            std::vector<double> cost(sets);
            for (unsigned set = 0; set < sets; ++set) {
                asg[set]  = chain[r][set] - open[set];
                cost[set] = chain[0][set] - chain[r][set];
            }
            print_row(rows[r].name, "ASG", asg);
            if (r > 0) {
                print_row(rows[r].name, "cost", cost);
            }
            EXPECT_GT(cn::median(asg), asg_floor) << rows[r].name;
            if (r > 0) {
                EXPECT_LT(cn::median(cost), 3.5) << rows[r].name;
            }
        }
    }


    /// One seed set's stable gains, dB: the dry open loop, the canceller alone, and the two shift
    /// topologies.
    struct shift_gains {
        double open  = 0.0;
        double alone = 0.0;
        double bus   = 0.0;
        double dry   = 0.0;
    };


    /// MuTap's two shift topologies on the cabin at S1 with the held note, the plate at decay 0.5 and
    /// wet 0.30, a shift of 2 Hz: their stable gains bisected between 8 and 26 dB over the exact
    /// limit, and where `all`, the open loop's between 10 dB under it and 10 over and the canceller's
    /// alone between 2 and 20, as `holds_set` bisects them.
    shift_gains shift_set(const std::vector<double>& path, double exact, unsigned seed, bool all) {
        const std::size_t         b       = cn::reverb_hop;
        const std::vector<double> v_conv  = cn::voiced_near_end<double>(1500 * b, seed, 160);
        const std::vector<double> v_probe = cn::voiced_near_end<double>(probe_hops * b, seed + 10, 160);
        const auto                design  = cn::paper_plate<double>(0.5);
        shift_gains               g;
        g.bus = cn::converged_gain_db(
            [&](bool closed, double k) {
                return cn::make_karaoke_loop_around<double>(cn::reverb_s1, closed,
                                                            cn::bus_shift_forward<double>(k, design, 0.7, 0.3, 2.0));
            },
            path, cn::reverb_s1, exact, v_conv, v_probe, 8.0, 26.0);
        g.dry = cn::converged_gain_db(
            [&](bool closed, double k) {
                return cn::make_karaoke_loop_around<double>(cn::reverb_s1, closed,
                                                            cn::dry_shift_forward<double>(k, design, 0.7, 0.3, 2.0));
            },
            path, cn::reverb_s1, exact, v_conv, v_probe, 8.0, 26.0);
        if (all) {
            g.open = cn::bisected_db(
                [&](double k) {
                    return cn::plate_loop_howls(
                        cn::make_karaoke_loop<double>(cn::reverb_s1, false, k, design, 1.0, 0.0), path, cn::reverb_s1,
                        v_probe, nullptr);
                },
                exact - 10.0, exact + 10.0);
            g.alone = cn::converged_gain_db(
                [&](bool closed, double k) {
                    return cn::make_karaoke_loop<double>(cn::reverb_s1, closed, k, design, 1.0, 0.0);
                },
                path, cn::reverb_s1, exact, v_conv, v_probe, 2.0, 20.0);
        }
        return g;
    }


    // MuTap's ReverbStage.WholeBusShiftHoldsMoreRunawayThanDryOnly, over the library's shifter: the
    // whole-bus shift, the shifter ahead of the plate's mix, holds more stable gain than the dry-only
    // shift, the plate fed the input unshifted, by runaway alone, the held note on the cabin at S1,
    // the plate at decay 0.5 and wet 0.30 and a shift of 2 Hz, probes of 10 s bisected to 0.5 dB.
    // MuTap's FAUST plate measured a whole-bus ASG of +20.38, +18.12, +19.81, +17.00 and +15.88 dB
    // over the seed sets 2 to 82 (median +18.12), the dry-only +16.44, +15.03, +12.22, +16.16 and
    // +13.34 (median +15.03), whole-bus less dry-only +3.94, +3.09, +7.59, +0.84 and +2.53 (median
    // +3.09). The claim gates that median over 0, as MuTap's does; the canary is set 2's two
    // topologies alone, the whole-bus above the dry-only. The claim's sets run on up to four threads.
    // Over the library's shifter and the battery's plate the claim measures a whole-bus ASG of
    // +18.97, +20.38, +19.25, +20.66 and +19.25 dB (median +19.25), the dry-only +16.44, +17.00,
    // +17.28, +14.47 and +15.88 (median +16.44), whole-bus less dry-only +2.53, +3.38, +1.97, +6.19
    // and +3.38 (median +3.38); the canary, set 2, +18.97 and +16.44 over the exact limit.
    // @relation(CAT-FEEDBACK-LOOP-014, scope=function)
    TEST(reverb_plate, WholeBusShiftHoldsMoreRunawayThanDryOnly) {
        constexpr bool           all   = CATENAE_TEST_CANCELLER_CLAIMS != 0;
        const unsigned           sets  = all ? cn::claim_seed_sets : 1u;
        const auto               path  = cn::reverb_room("cabin");
        const double             exact = cn::exact_msg_db(path, cn::reverb_s1);
        std::vector<shift_gains> g(sets);
        for_each_set(sets, [&](unsigned set) { g[set] = shift_set(path, exact, cn::seed_in_set(2, set), all); });
        std::vector<double> bus(sets);
        std::vector<double> dry(sets);
        std::vector<double> alone(sets);
        std::vector<double> diff(sets);
        for (unsigned set = 0; set < sets; ++set) {
            const double over = all ? g[set].open : exact;
            alone[set]        = g[set].alone - over;
            bus[set]          = g[set].bus - over;
            dry[set]          = g[set].dry - over;
            diff[set]         = g[set].bus - g[set].dry;
        }
        const char* what = all ? "ASG" : "over the exact limit";
        if (all) {
            print_row("canceller alone", what, alone);
        }
        print_row("whole-bus shift 2 Hz d0.5 w0.30", what, bus);
        print_row("dry-only shift 2 Hz d0.5 w0.30", what, dry);
        print_row("whole-bus less dry-only", "per set", diff);
        EXPECT_GT(cn::median(diff), 0.0);
    }

#endif

} // namespace
