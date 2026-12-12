/// @file test_residual_suppressor.cpp
/// @brief The residual suppressor's contract (include/catenae/residual_suppressor.h): the stage,
/// MuTap's two lines, its latency and tail, the receive guard, its microphones, the flag and the
/// readings.
//
// Copyright 2026 Timothy Place
//
// MuTap's lines are its committed fingerprints (tests/fingerprints/linux-gcc.txt at c6ce7a7,
// NOTICE.md): its suppressor over the corpus's residual and estimate, and its chain, the canceller
// into the suppressor. Which leg holds a pin is tests/support/cancellers/battery.h's.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "canceller_fingerprints.h"
#include "cancellers/battery.h"
#include "cancellers/fingerprint_corpus.h"
#include "catenae/canceller.h"
#include "catenae/detail/xorshift.h"
#include "catenae/residual_suppressor.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/harness.h"

namespace {

    template <typename T>
    class suppressor_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(suppressor_formats, formats, ); // the empty name generator: Clang asks for the third argument

    namespace cn = catenae_test::cancellers;
    using catenae::residual_suppressor_numbers;
    using cn::memory;
    using cn::noise;
    using cn::run_in;
    using cn::same_bits;

    template <typename S>
    using spec = catenae::residual_suppressor_spec<S>;

    /// One of two values by the format.
    template <typename S>
    S pick(float f, double d) {
        return std::is_same<S, float>::value ? static_cast<S>(f) : static_cast<S>(d);
    }


    /// MuTap's suppressor at its echo preset, hop 256 and 48 kHz: the numbers the designer makes on
    /// x86-64 Linux, and those MuTap's lines ran. The guard's loss is 14 dB's, or none.
    template <typename S>
    residual_suppressor_numbers<S> echo_256(bool guarded) {
        return {pick<S>(0x1.47ae14p-7f, 0x1.47ae147ae147bp-7),
                S(1.2),
                S(0.95),
                S(0.9),
                S(0.98),
                S(0.85),
                S(4),
                13u,
                pick<S>(0x1.aecb58p-1f, 0x1.aecb5810c240dp-1),
                56u,
                S(0.9),
                128u,
                S(4),
                true,
                0x2545F491u,
                guarded ? pick<S>(0x1.98a136p-3f, 0x1.98a13577c93cp-3) : S(1),
                S(16),
                S(0.9),
                20u,
                431u};
    }


    /// The design `spec` asks for, at a stage's hop and segment.
    template <typename Stage>
    typename Stage::design_type designed(const typename Stage::spec_type& s) {
        const auto made = Stage::design_type::from_spec(s);
        EXPECT_TRUE(made.has_value());
        return *made;
    }


    /// A small suppressor's frames: references, residuals and estimates, each noise of its own,
    /// the residuals at `residual` and the estimates at `estimate` of full scale.
    template <typename Stage>
    std::vector<typename Stage::spec_type::real> frames(std::size_t n, std::uint32_t seed, double residual,
                                                        double estimate) {
        using sample                = typename Stage::spec_type::real;
        constexpr std::size_t refs  = Stage::references;
        constexpr std::size_t mics  = Stage::microphones;
        constexpr std::size_t width = refs + 2 * mics;
        std::vector<sample>   v     = noise<sample>(n * width, seed);
        for (std::size_t f = 0; f < n; ++f) {
            for (std::size_t m = 0; m < mics; ++m) {
                v[f * width + refs + m] *= static_cast<sample>(residual);
                v[f * width + refs + mics + m] *= static_cast<sample>(estimate);
            }
        }
        return v;
    }


    /// Whether every value of `out`'s hop `blk`, of `width` values a frame, is finite.
    template <typename S>
    bool finite_hop(const std::vector<S>& out, std::size_t blk, std::size_t hop, std::size_t width) {
        for (std::size_t i = blk * hop * width; i < (blk + 1) * hop * width; ++i) {
            if (!std::isfinite(static_cast<double>(out[i]))) {
                return false;
            }
        }
        return true;
    }


#if CATENAE_TEST_CANCELLER_LINES // MuTap's lines: Hexagon and the M55's legs run them under QEMU
    /// A stage at hop 256 over the corpus, its input the scene's references and microphones or its
    /// references, residuals and estimates: the pin over its send, hop by hop.
    template <typename C>
    std::uint64_t send_line(const C& c, bool residuals) {
        using sample = cn::value_of<C>;
        memory<C>                 m(c);
        cn::corpus_source<sample> src(cn::scene::corpus);
        cn::fingerprint           fp;
        const std::size_t         width = residuals ? 3 : 2;
        std::vector<sample>       in(width * cn::corpus_hop);
        std::vector<sample>       out(cn::corpus_hop);
        for (std::size_t blk = 0; blk < cn::corpus_hops; ++blk) {
            src.generate(blk);
            for (std::size_t i = 0; i < cn::corpus_hop; ++i) {
                in[width * i] = src.x()[i];
                if (residuals) {
                    in[3 * i + 1] = src.e()[i];
                    in[3 * i + 2] = src.yhat()[i];
                }
                else {
                    in[2 * i + 1] = src.y()[i];
                }
            }
            EXPECT_EQ(c.run(*m.state, *m.workspace, in, out), cn::corpus_hop);
            fp.mix(out.data(), cn::corpus_hop);
        }
        return fp.value();
    }
#endif


    // ------------------------------------------------------------------------------ the stage

    template <typename S>
    using one = catenae::residual_suppressor<S, 1, 1, 16, 4>;

    template <typename S>
    using two = catenae::residual_suppressor<S, 2, 2, 16, 4>;

    // @relation(CAT-RESIDUAL-SUPPRESSOR-001, scope=function)
    TYPED_TEST(suppressor_formats, ItIsASegmentedStage) {
        using sample = TypeParam;
        const one<sample> a{designed<one<sample>>(spec<sample>::echo(sample(48000), 16))};
        const two<sample> b{designed<two<sample>>(spec<sample>::echo(sample(48000), 16))};
        static_assert(catenae::is_stage<one<sample>>::value && catenae::is_stage<two<sample>>::value, "a stage");
        static_assert(catenae::stage_traits<two<sample>>::input_port::values_per_frame == 6
                          && catenae::stage_traits<two<sample>>::output_port::values_per_frame == 2,
                      "references, residuals and estimates in; a send a microphone out");
        static_assert(one<sample>::input_group == 16 && one<sample>::output_quantum == 16, "a hop");
        EXPECT_TRUE(catenae_test::reset_ignores_storage(a));
        EXPECT_TRUE(catenae_test::counts_are_exact(a));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(a, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(a));
        EXPECT_TRUE(catenae_test::reset_ignores_storage(b));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(b));
    }

    // A new design applies from the hop the next call completes: a run that changes it between
    // calls is the old design's output to there and, from there, what the new design writes from
    // the state the old one left.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-002, scope=function)
    TYPED_TEST(suppressor_formats, ItIsAConfigurationAndANewDesignAppliesFromTheNextHop) {
        using sample  = TypeParam;
        using stage_t = one<sample>;
        static_assert(std::is_trivially_copyable<stage_t>::value && sizeof(stage_t) <= 512,
                      "a small constant configuration");
        const auto old_design = designed<stage_t>(spec<sample>::echo(sample(48000), 16));
        const auto new_design =
            designed<stage_t>(spec<sample>::echo(sample(48000), 16).with_max_suppression_db(sample(20)));
        stage_t    s{old_design};
        const auto made = stage_t::from_spec(spec<sample>::echo(sample(48000), 16));
        ASSERT_TRUE(made.has_value());
        EXPECT_EQ(std::memcmp(&made->design().numbers(), &old_design.numbers(), sizeof old_design.numbers()), 0);
        const std::vector<sample> in = frames<stage_t>(16 * 20, 41, 0.3, 0.5);
        const std::vector<sample> head(in.begin(), in.begin() + 16 * 8 * 3);
        const std::vector<sample> rest(in.begin() + 16 * 8 * 3, in.end());
        memory<stage_t>           m(s);
        const std::vector<sample> first = run_in(s, m, head, 16);
        s.set_design(new_design);
        EXPECT_EQ(std::memcmp(&s.design().numbers(), &new_design.numbers(), sizeof new_design.numbers()), 0);
        const std::vector<sample> second = run_in(s, m, rest, 7);
        // The same, the state copied at the change and the new design run from it.
        const stage_t   a{old_design};
        const stage_t   b{new_design};
        memory<stage_t> ma(a);
        const auto      again = run_in(a, ma, head, 16);
        memory<stage_t> mb(b);
        *mb.state             = *ma.state;
        const auto from_there = run_in(b, mb, rest, 16);
        ASSERT_EQ(again.size(), first.size());
        ASSERT_EQ(from_there.size(), second.size());
        EXPECT_EQ(std::memcmp(again.data(), first.data(), first.size() * sizeof(sample)), 0);
        EXPECT_EQ(std::memcmp(from_there.data(), second.data(), second.size() * sizeof(sample)), 0);
    }

    // Reset is MuTap's start: the gains at their floor, the leakage 1, the guard 1 and its latch
    // off, the noise from the seed; a reset state runs as a fresh one, bit for bit.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-003, CAT-RESIDUAL-SUPPRESSOR-011, scope=function)
    TYPED_TEST(suppressor_formats, ResetIsMutapsStartAndItsReadingIsQuiet) {
        using sample  = TypeParam;
        using stage_t = two<sample>;
        const stage_t   s{designed<stage_t>(spec<sample>::echo(sample(48000), 16))};
        memory<stage_t> m(s);
        const auto      r = stage_t::reading(*m.state);
        EXPECT_EQ(r.hops, 0u);
        EXPECT_FALSE(r.receive_active);
        for (const auto& mic : r.microphones) {
            EXPECT_EQ(mic.explained, sample(0));
            EXPECT_EQ(mic.guard, sample(1));
            EXPECT_FALSE(mic.latched);
            EXPECT_FALSE(mic.non_finite);
        }
        for (const sample g : m.state->gain) {
            EXPECT_EQ(g, s.design().numbers().suppression_floor);
        }
        for (const sample l : m.state->leakage) {
            EXPECT_EQ(l, sample(1));
        }
        const std::vector<sample> in    = frames<stage_t>(16 * 12, 43, 0.3, 0.5);
        const std::vector<sample> first = run_in(s, m, in, 16);
        s.reset(*m.state);
        const std::vector<sample> again = run_in(s, m, in, 16);
        EXPECT_EQ(std::memcmp(again.data(), first.data(), first.size() * sizeof(sample)), 0);
    }

#if CATENAE_TEST_CANCELLER_LINES // MuTap's lines: Hexagon and the M55's legs run them under QEMU
    // MuTap's suppressor alone, its design the table its line ran: its postfilter line.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-004, scope=function)
    TYPED_TEST(suppressor_formats, ItWritesMutapsPostfilterLine) {
        using sample  = TypeParam;
        using stage_t = catenae::residual_suppressor<sample, 1, 1, 256, 8>;
        const stage_t s{stage_t::design_type::from_table(echo_256<sample>(false))};
        cn::expect_pin<sample>(cn::pin_postfilter, send_line(s, true));
    }

    // The canceller into the suppressor, a chain of two stages: MuTap's aec_chain line.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-005, scope=function)
    TYPED_TEST(suppressor_formats, CancellerIntoSuppressorWritesMutapsChainLine) {
        using sample      = TypeParam;
        using canceller_t = catenae::canceller<sample, 1, 1, 256, 8>;
        using stage_t     = catenae::residual_suppressor<sample, 1, 1, 256, 8>;
        const canceller_t c{canceller_t::design_type::from_table(cn::kalman_echo_256<sample>())};
        const stage_t     s{stage_t::design_type::from_table(echo_256<sample>(true))};
        const auto        chain = c | s;
        cn::expect_pin<sample>(cn::pin_aec_chain, send_line(chain, false));
    }
#endif

    // The table those lines ran is what the designer makes, to the last bit of a level the maths
    // library's `pow` gives.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-004, scope=function)
    TYPED_TEST(suppressor_formats, ThePinsTableIsTheEchoPresetsDesign) {
        using sample  = TypeParam;
        using stage_t = catenae::residual_suppressor<sample, 1, 1, 256, 8>;
        const auto  d = designed<stage_t>(spec<sample>::echo(sample(48000), 256));
        const auto& n = d.numbers();
        const auto  t = echo_256<sample>(true);
        EXPECT_NEAR(static_cast<double>(n.suppression_floor), static_cast<double>(t.suppression_floor),
                    std::ldexp(1.0, -30));
        EXPECT_NEAR(static_cast<double>(n.low_band_floor), static_cast<double>(t.low_band_floor), std::ldexp(1.0, -23));
        EXPECT_NEAR(static_cast<double>(n.guard_loss), static_cast<double>(t.guard_loss), std::ldexp(1.0, -25));
        EXPECT_EQ(n.over_subtraction, t.over_subtraction);
        EXPECT_EQ(n.leakage_smoothing, t.leakage_smoothing);
        EXPECT_EQ(n.gain_attack, t.gain_attack);
        EXPECT_EQ(n.gain_release, t.gain_release);
        EXPECT_EQ(n.floor_smoothing, t.floor_smoothing);
        EXPECT_EQ(n.low_band_bins, t.low_band_bins);
        EXPECT_EQ(n.low_band_certify, t.low_band_certify);
        EXPECT_EQ(n.floor_window, t.floor_window);
        EXPECT_EQ(n.floor_bias, t.floor_bias);
        EXPECT_EQ(n.converge_hold, t.converge_hold);
        EXPECT_EQ(n.tail_hops, t.tail_hops);
    }

    // ------------------------------------------------------------------------------ latency and tail

    // With no estimate every gain opens to 1, and without the comfort fill the filter is a delay of
    // a hop: the send is the residual `Hop` frames late, to the transforms' rounding.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-006, scope=function)
    TYPED_TEST(suppressor_formats, WithUnitGainsTheSendIsTheResidualAHopLate) {
        using sample  = TypeParam;
        using stage_t = one<sample>;
        const stage_t s{designed<stage_t>(spec<sample>::defaults(sample(48000)).with_comfort_noise(false))};
        EXPECT_FLOAT_EQ(s.latency().nominal, 16.0f);
        EXPECT_FLOAT_EQ(s.latency().deviation, 16.0f);
        static_assert(!stage_t::has_exact_latency, "tap 0 has no twin");
        memory<stage_t>           m(s);
        const std::vector<sample> in    = frames<stage_t>(16 * 40, 47, 0.5, 0.0);
        const std::vector<sample> out   = run_in(s, m, in, 16);
        double                    worst = 0.0;
        for (std::size_t f = 16 * 8; f < 16 * 40; ++f) {
            worst = std::max(worst, std::fabs(static_cast<double>(out[f]) - static_cast<double>(in[(f - 16) * 3 + 1])));
        }
        std::printf("[ residual suppressor ] %s: the send stands %.3g from the residual a hop late\n",
                    std::is_same<sample, float>::value ? "float" : "double", worst);
        const double bound = std::is_same<sample, float>::value ? 1e-6 : 1e-15;
        EXPECT_LT(worst, bound);
    }

    // After its tail of zeros the send stands below the residue: the comfort fill's floor falls
    // under 2^-20; without the fill, exactly 0.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-007, scope=function)
    TYPED_TEST(suppressor_formats, AfterItsTailTheSendIsWithinTheResidue) {
        using sample    = TypeParam;
        using stage_t   = one<sample>;
        const auto base = spec<sample>::defaults(sample(48000)).with_calibration_hop(sample(16) / sample(48000));
        for (const bool fill : {true, false}) {
            const stage_t     s{designed<stage_t>(base.with_comfort_noise(fill))};
            const std::size_t tail = s.tail_frames();
            EXPECT_EQ(tail, (s.design().numbers().tail_hops + 1u) * 16u - 1u);
            EXPECT_EQ(s.practical_tail_frames(), tail);
            EXPECT_EQ(s.flush_residue(), fill ? 0x1p-20f : 0.0f);
            // Twice the floor's window of noise at full scale, then the tail of zeros and two hops.
            const std::size_t   loud = 16 * 2 * 128;
            std::vector<sample> in   = frames<stage_t>(loud + tail + 32, 53, 1.0, 1.0);
            std::fill(in.begin() + static_cast<std::ptrdiff_t>(loud * 3), in.end(), sample(0));
            memory<stage_t>           m(s);
            const std::vector<sample> out  = run_in(s, m, in, 16);
            double                    past = 0.0;
            for (std::size_t f = loud + tail; f < out.size(); ++f) {
                past = std::max(past, std::fabs(static_cast<double>(out[f])));
            }
            std::printf("[ residual suppressor ] %s, fill %s: a tail of %lu frames, after it %.3g\n",
                        std::is_same<sample, float>::value ? "float" : "double", fill ? "on" : "off",
                        static_cast<unsigned long>(tail), past);
            EXPECT_LE(past, static_cast<double>(s.flush_residue()));
        }
    }

    // ------------------------------------------------------------------------------ the guard

    // While a microphone's guard acts, its send is the unguarded one times the gain its reading
    // gives, bit for bit, halfway to the loss each hop while receive is active; once the estimate
    // has explained more than the ratio for the hold, it latches and the send is the unguarded one.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-008, CAT-RESIDUAL-SUPPRESSOR-011, scope=function)
    TYPED_TEST(suppressor_formats, TheGuardScalesTheSendUntilItLatches) {
        using sample                   = TypeParam;
        using stage_t                  = one<sample>;
        const auto                echo = spec<sample>::echo(sample(48000), 16);
        const stage_t             g{designed<stage_t>(echo)};
        const stage_t             p{designed<stage_t>(echo.with_guard_attenuation_db(sample(0)))};
        const sample              loss = g.design().numbers().guard_loss;
        memory<stage_t>           mg(g);
        memory<stage_t>           mp(p);
        const std::vector<sample> in      = frames<stage_t>(16 * 40, 59, 0.1, 1.0);
        sample                    want    = sample(1);
        std::size_t               latched = 0;
        for (std::size_t blk = 0; blk < 40; ++blk) {
            const std::vector<sample> hop(in.begin() + static_cast<std::ptrdiff_t>(blk * 48),
                                          in.begin() + static_cast<std::ptrdiff_t>((blk + 1) * 48));
            const std::vector<sample> og = run_in(g, mg, hop, 16);
            const std::vector<sample> op = run_in(p, mp, hop, 16);
            const auto                r  = stage_t::reading(*mg.state);
            ASSERT_TRUE(r.receive_active) << "hop " << blk;
            if (r.microphones[0].latched) {
                latched = latched == 0 ? blk : latched;
                EXPECT_EQ(std::memcmp(og.data(), op.data(), og.size() * sizeof(sample)), 0) << "hop " << blk;
                continue;
            }
            want = want + sample(0.5) * (loss - want);
            EXPECT_EQ(r.microphones[0].guard, want) << "hop " << blk;
            for (std::size_t i = 0; i < 16; ++i) {
                EXPECT_TRUE(same_bits(og[i], static_cast<sample>(op[i] * want))) << "hop " << blk << ", frame " << i;
            }
        }
        std::printf("[ residual suppressor ] %s: the guard latched at hop %lu\n",
                    std::is_same<sample, float>::value ? "float" : "double", static_cast<unsigned long>(latched));
        EXPECT_EQ(latched, 19u) << "20 hops above the ratio from the first";
        EXPECT_TRUE(stage_t::reading(*mp.state).microphones[0].latched) << "the latch is read without a guard too";
    }

    // Silent references are not receive: the guard steps back toward 1.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-008, scope=function)
    TYPED_TEST(suppressor_formats, SilentReferencesAreNotReceive) {
        using sample  = TypeParam;
        using stage_t = one<sample>;
        const stage_t   g{designed<stage_t>(spec<sample>::echo(sample(48000), 16))};
        memory<stage_t> m(g);
        // An estimate that explains nothing, so the guard never latches.
        std::vector<sample> in = frames<stage_t>(16 * 8, 61, 0.5, 0.0);
        static_cast<void>(run_in(g, m, in, 16));
        const sample low = stage_t::reading(*m.state).microphones[0].guard;
        EXPECT_LT(low, sample(0.25));
        for (std::size_t f = 0; f < 16 * 8; ++f) {
            in[f * 3] = sample(0);
        }
        static_cast<void>(run_in(g, m, in, 16));
        const auto r = stage_t::reading(*m.state);
        EXPECT_FALSE(r.receive_active);
        EXPECT_GT(r.microphones[0].guard, sample(0.99));
    }

    // ------------------------------------------------------------------------------ microphones

    // Each microphone is its own: a stage of two writes, for each, what a stage of one writes on that
    // microphone's residual and estimate with the seed that microphone's noise starts from.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-009, scope=function)
    TYPED_TEST(suppressor_formats, EachMicrophoneIsItsOwn) {
        using sample   = TypeParam;
        using pair_t   = catenae::residual_suppressor<sample, 2, 2, 16, 4>;
        using single_t = catenae::residual_suppressor<sample, 2, 1, 16, 4>;
        // At its calibration hop, with windows of 8 hops, so that the comfort fill starts early.
        const auto s = spec<sample>::echo(sample(48000), 16)
                           .with_calibration_hop(sample(16) / sample(48000))
                           .with_floor_window(8u);
        const pair_t        p{designed<pair_t>(s)};
        memory<pair_t>      mp(p);
        std::vector<sample> in = frames<pair_t>(16 * 48, 67, 0.3, 0.6);
        // The second microphone's estimate explains its residual, so its guard latches and the
        // first's does not.
        for (std::size_t f = 0; f < 16 * 48; ++f) {
            in[f * 6 + 3] = sample(0.05) * in[f * 6 + 3];
        }
        const std::vector<sample> both = run_in(p, mp, in, 16);
        const auto                r    = pair_t::reading(*mp.state);
        EXPECT_FALSE(r.microphones[0].latched);
        EXPECT_TRUE(r.microphones[1].latched);
        for (std::size_t m = 0; m < 2; ++m) {
            const std::uint32_t seed = catenae::detail::xorshift32_start(s.seed, m);
            const single_t      one_mic{designed<single_t>(s.with_seed(seed))};
            memory<single_t>    ms(one_mic);
            std::vector<sample> mine(16 * 48 * 4);
            for (std::size_t f = 0; f < 16 * 48; ++f) {
                mine[f * 4]     = in[f * 6];
                mine[f * 4 + 1] = in[f * 6 + 1];
                mine[f * 4 + 2] = in[f * 6 + 2 + m];
                mine[f * 4 + 3] = in[f * 6 + 4 + m];
            }
            const std::vector<sample> alone = run_in(one_mic, ms, mine, 16);
            for (std::size_t f = 0; f < alone.size(); ++f) {
                ASSERT_TRUE(same_bits(both[f * 2 + m], alone[f])) << "microphone " << m << ", frame " << f;
            }
        }
        // The same signal at both microphones: the noise differs.
        for (std::size_t f = 0; f < 16 * 48; ++f) {
            in[f * 6 + 3] = in[f * 6 + 2];
            in[f * 6 + 5] = in[f * 6 + 4];
        }
        p.reset(*mp.state);
        const std::vector<sample> same  = run_in(p, mp, in, 16);
        std::size_t               apart = 0;
        for (std::size_t f = 0; f < same.size() / 2; ++f) {
            apart += same_bits(same[f * 2], same[f * 2 + 1]) ? 0u : 1u;
        }
        std::printf("[ residual suppressor ] %s: %lu of %lu frames apart on one signal at two microphones\n",
                    std::is_same<sample, float>::value ? "float" : "double", static_cast<unsigned long>(apart),
                    static_cast<unsigned long>(same.size() / 2));
        EXPECT_GT(apart, same.size() / 4) << "each microphone's comfort noise its own";
    }

    // ------------------------------------------------------------------------------ the flag

    // A non-finite residual spoils its microphone's spectra: the flag is set by its hop and stays,
    // and the other microphone is untouched; reset clears it.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-010, scope=function)
    TYPED_TEST(suppressor_formats, ANonFiniteResidualIsFlaggedOnItsMicrophone) {
        using sample  = TypeParam;
        using stage_t = two<sample>;
        const stage_t       s{designed<stage_t>(spec<sample>::echo(sample(48000), 16))};
        memory<stage_t>     m(s);
        std::vector<sample> in        = frames<stage_t>(16 * 10, 71, 0.3, 0.5);
        in[(16 * 4 + 5) * 6 + 2]      = std::numeric_limits<sample>::quiet_NaN();
        const std::vector<sample> out = run_in(s, m, in, 16);
        const auto                r   = stage_t::reading(*m.state);
        EXPECT_TRUE(r.microphones[0].non_finite);
        EXPECT_FALSE(r.microphones[1].non_finite);
        for (std::size_t f = 0; f < out.size() / 2; ++f) {
            EXPECT_TRUE(std::isfinite(static_cast<double>(out[f * 2 + 1]))) << "frame " << f;
        }
        EXPECT_TRUE(finite_hop(out, 3, 16, 2));
        EXPECT_FALSE(finite_hop(out, 5, 16, 2));
        s.reset(*m.state);
        EXPECT_FALSE(stage_t::reading(*m.state).microphones[0].non_finite);
    }

    // A non-finite reference spoils the receive floor, which the guard reads: flagged on every
    // microphone the guard holds.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-010, scope=function)
    TYPED_TEST(suppressor_formats, ANonFiniteReferenceIsFlaggedWhileTheGuardActs) {
        using sample  = TypeParam;
        using stage_t = two<sample>;
        const stage_t       s{designed<stage_t>(spec<sample>::echo(sample(48000), 16))};
        memory<stage_t>     m(s);
        std::vector<sample> in = frames<stage_t>(16 * 6, 73, 0.3, 0.5);
        in[(16 * 3 + 2) * 6]   = std::numeric_limits<sample>::infinity();
        static_cast<void>(run_in(s, m, in, 16));
        const auto r = stage_t::reading(*m.state);
        EXPECT_TRUE(r.microphones[0].non_finite && r.microphones[1].non_finite);
        const stage_t bare{
            designed<stage_t>(spec<sample>::echo(sample(48000), 16).with_guard_attenuation_db(sample(0)))};
        memory<stage_t> mb(bare);
        static_cast<void>(run_in(bare, mb, in, 16));
        EXPECT_FALSE(stage_t::reading(*mb.state).microphones[0].non_finite) << "no guard reads them";
    }

    // ------------------------------------------------------------------------------ the readings

    // The explained ratio is the estimate's windowed power over the microphone's: 1 where the
    // residual is silent, and all but 0 where the estimate is.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-011, scope=function)
    TYPED_TEST(suppressor_formats, TheExplainedRatioIsTheEstimatesPowerOverTheMicrophones) {
        using sample  = TypeParam;
        using stage_t = one<sample>;
        const stage_t s{designed<stage_t>(spec<sample>::echo(sample(48000), 16))};
        {
            memory<stage_t> m(s);
            static_cast<void>(run_in(s, m, frames<stage_t>(16 * 6, 79, 0.0, 0.5), 16));
            const auto r = stage_t::reading(*m.state);
            EXPECT_EQ(r.hops, 6u);
            EXPECT_EQ(r.microphones[0].explained, sample(1));
        }
        {
            memory<stage_t> m(s);
            static_cast<void>(run_in(s, m, frames<stage_t>(16 * 6, 79, 0.5, 0.0), 16));
            EXPECT_LT(stage_t::reading(*m.state).microphones[0].explained, sample(1e-12));
        }
    }

} // namespace
