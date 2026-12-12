/// @file test_canceller.cpp
/// @brief The canceller's contract (include/catenae/canceller.h): the stage, MuTap's lines, its
/// bare core's identification and tracking, the latch and the rescues, the readings and the flag.
//
// Copyright 2026 Timothy Place
//
// Where a test is MuTap's (tests/test_fd_kalman.cpp and tests/test_g168.cpp at c6ce7a7, NOTICE.md)
// its name and its scene are, and its comment gives MuTap's measured number beside catenae's.
// Which leg runs a check, and where a pin holds, is tests/support/cancellers/battery.h's.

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
#include "cancellers/echo_scenario.h"
#include "cancellers/fingerprint_corpus.h"
#include "cancellers/itu_chain.h"
#include "cancellers/rooms.h"
#include "catenae/canceller.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/harness.h"

namespace {

    template <typename T>
    class canceller_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(canceller_formats, formats, ); // the empty name generator: Clang asks for the third argument

    namespace cn = catenae_test::cancellers;
    using catenae::canceller_numbers;
    using cn::memory;
    using cn::noise;
    using cn::run_in;
    using cn::same_bits;

    /// MuTap's aec_chain_preset at block 256 and 48 kHz: its canceller and its chain's latch and
    /// rescues, as the oracle printed them; the narrowband guard in float alone.
    template <typename S>
    canceller_numbers<S> preset_256() {
        const bool f = std::is_same<S, float>::value;
        return {S(0.9998), S(0.9), S(10), S(1),   S(1e-12), S(0),  S(0),   S(0), f ? S(0.8) : S(0),
                187u,      true,   true,  S(0.9), 20u,      S(16), S(0.5), 24u,  375u,
                S(0.999),  S(2),   56u};
    }


#if CATENAE_TEST_CANCELLER_LINES // MuTap's lines' and the long checks'
    /// The same at block 128 and 16 kHz, a hop of 8 ms: the novelty discount and the decay prior on.
    template <typename S>
    canceller_numbers<S> preset_128() {
        const bool f   = std::is_same<S, float>::value;
        const S    rho = f ? S(0x1.b5273cp-1f) : S(0x1.b5273c4ae62a1p-1);
        return {S(0.9998),       rho,  S(10), S(0.5), S(1e-12), S(0),  S(0.8), S(0.1), f ? S(0.8) : S(0),
                f ? 124u : 187u, true, true,  S(0.9), 20u,      S(16), S(0.5), 16u,    250u,
                S(0.999),        S(2), 37u};
    }
#endif


#if CATENAE_TEST_CANCELLER_LINES // MuTap's lines' and the long checks'
    /// A scene of the corpus through a Kalman canceller in blocks of B, its numbers a table.
    template <typename S, std::size_t B, std::size_t P>
    std::uint64_t corpus_line(cn::scene which, const canceller_numbers<S>& numbers) {
        using stage_t = catenae::canceller<S, 1, 1, B, P>;
        return cn::corpus_line(which, stage_t{stage_t::design_type::from_table(numbers)});
    }
#endif


    // ------------------------------------------------------------------------------ the stage

    // @relation(CAT-CANCELLER-001, scope=function)
    TYPED_TEST(canceller_formats, ItIsAStageOfBlocks) {
        using sample        = TypeParam;
        using one           = catenae::canceller<sample, 1, 1, 16, 3>;
        using two           = catenae::canceller<sample, 2, 2, 16, 2>;
        auto n2             = preset_256<sample>();
        n2.narrowband_guard = sample(0);
        const one a{one::design_type::from_table(preset_256<sample>())};
        const two b{two::design_type::from_table(n2)};
        static_assert(catenae::is_stage<one>::value && catenae::is_stage<two>::value, "a stage");
        static_assert(catenae::stage_traits<two>::input_port::values_per_frame == 4
                          && catenae::stage_traits<two>::output_port::values_per_frame == 6,
                      "references and microphones in; references, residuals and estimates out");
        EXPECT_TRUE(catenae_test::reset_ignores_storage(a));
        EXPECT_TRUE(catenae_test::counts_are_exact(a));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(a, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(a));
        EXPECT_TRUE(catenae_test::reset_ignores_storage(b));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(b));
    }

    // @relation(CAT-CANCELLER-004, scope=function)
    TYPED_TEST(canceller_formats, ItsLatencyIsThePathsAndItsTailTheRings) {
        using sample  = TypeParam;
        using stage_t = catenae::canceller<sample, 1, 1, 16, 3>;
        const stage_t c{stage_t::design_type::from_table(cn::kalman_defaults<sample>())};
        EXPECT_FLOAT_EQ(c.latency().nominal, 0.0f);
        EXPECT_FLOAT_EQ(c.latency().deviation, 47.0f);
        static_assert(!stage_t::has_exact_latency, "a path of any phase");
        EXPECT_EQ(c.tail_frames(), 63u);
        EXPECT_EQ(c.practical_tail_frames(), 63u);
        EXPECT_FLOAT_EQ(c.flush_residue(), 0.0f);
        // Noise through the first frame of block 4, then zeros: block 4 + 3 is the last whose
        // estimate may be other than zero, and every frame after it is exactly zero.
        memory<stage_t>     m(c);
        std::vector<sample> in = noise<sample>(16 * 12 * 2, 3);
        std::fill(in.begin() + (16 * 4 + 1) * 2, in.end(), sample(0));
        const std::vector<sample> out = run_in(c, m, in, 7);
        ASSERT_EQ(out.size(), 16u * 12u * 3u);
        for (std::size_t f = 16 * 8; f < 16 * 12; ++f) {
            ASSERT_TRUE(same_bits(out[f * 3 + 2], sample(0)) && same_bits(out[f * 3 + 1], sample(0))) << "frame " << f;
        }
    }

    // @relation(CAT-CANCELLER-002, scope=function)
    TYPED_TEST(canceller_formats, TheReferencesPassAndTheResidualIsTheMicrophoneLessTheEstimate) {
        using sample       = TypeParam;
        using stage_t      = catenae::canceller<sample, 2, 1, 16, 2>;
        auto n             = preset_256<sample>();
        n.narrowband_guard = sample(0);
        const stage_t             c{stage_t::design_type::from_table(n)};
        memory<stage_t>           m(c);
        const std::vector<sample> in  = noise<sample>(16 * 20 * 3, 5);
        const std::vector<sample> out = run_in(c, m, in, 16);
        ASSERT_EQ(out.size(), 16u * 20u * 4u);
        for (std::size_t f = 0; f < 16 * 20; ++f) {
            EXPECT_TRUE(same_bits(out[f * 4], in[f * 3]) && same_bits(out[f * 4 + 1], in[f * 3 + 1])) << f;
            EXPECT_TRUE(same_bits(out[f * 4 + 2], sample(in[f * 3 + 2] - out[f * 4 + 3]))) << f;
        }
    }

    // Each microphone has its own filter: two microphones are each what one alone writes.
    // @relation(CAT-CANCELLER-002, scope=function)
    TYPED_TEST(canceller_formats, EachMicrophoneIsItsOwn) {
        using sample = TypeParam;
        using one    = catenae::canceller<sample, 1, 1, 32, 3>;
        using two    = catenae::canceller<sample, 1, 2, 32, 3>;
        const one                 a{one::design_type::from_table(preset_256<sample>())};
        const two                 b{two::design_type::from_table(preset_256<sample>())};
        const std::vector<sample> in = noise<sample>(32 * 40 * 3, 7);
        std::vector<sample>       in0(32 * 40 * 2);
        std::vector<sample>       in1(32 * 40 * 2);
        for (std::size_t f = 0; f < 32 * 40; ++f) {
            in0[f * 2] = in1[f * 2] = in[f * 3];
            in0[f * 2 + 1]          = in[f * 3 + 1];
            in1[f * 2 + 1]          = sample(0.5) * in[f * 3] + sample(0.25) * in[f * 3 + 2];
        }
        std::vector<sample> both_in(in.size());
        for (std::size_t f = 0; f < 32 * 40; ++f) {
            both_in[f * 3]     = in0[f * 2];
            both_in[f * 3 + 1] = in0[f * 2 + 1];
            both_in[f * 3 + 2] = in1[f * 2 + 1];
        }
        memory<one>               m0(a);
        memory<one>               m1(a);
        memory<two>               mb(b);
        const std::vector<sample> o0 = run_in(a, m0, in0, 32);
        const std::vector<sample> o1 = run_in(a, m1, in1, 32);
        const std::vector<sample> ob = run_in(b, mb, both_in, 32);
        for (std::size_t f = 0; f < 32 * 40; ++f) {
            ASSERT_TRUE(same_bits(ob[f * 5 + 1], o0[f * 3 + 1]) && same_bits(ob[f * 5 + 3], o0[f * 3 + 2])) << f;
            ASSERT_TRUE(same_bits(ob[f * 5 + 2], o1[f * 3 + 1]) && same_bits(ob[f * 5 + 4], o1[f * 3 + 2])) << f;
        }
        const auto rb = two::reading(*mb.state);
        EXPECT_TRUE(same_bits(rb.microphones[0].uncertainty, one::reading(*m0.state).microphones[0].uncertainty));
        EXPECT_TRUE(same_bits(rb.microphones[1].uncertainty, one::reading(*m1.state).microphones[0].uncertainty));
    }

    // A silent second reference adds nothing: two references, one silent, are one.
    // @relation(CAT-CANCELLER-002, scope=function)
    TYPED_TEST(canceller_formats, ASilentReferenceAddsNothing) {
        using sample       = TypeParam;
        using one          = catenae::canceller<sample, 1, 1, 32, 3>;
        using two          = catenae::canceller<sample, 2, 1, 32, 3>;
        auto n             = preset_256<sample>();
        n.narrowband_guard = sample(0);
        const one                 a{one::design_type::from_table(n)};
        const two                 b{two::design_type::from_table(n)};
        const std::vector<sample> in = noise<sample>(32 * 40 * 2, 9);
        std::vector<sample>       wide(32 * 40 * 3, sample(0));
        for (std::size_t f = 0; f < 32 * 40; ++f) {
            wide[f * 3]     = in[f * 2];
            wide[f * 3 + 2] = sample(0.5) * in[f * 2] + sample(0.1) * in[f * 2 + 1];
        }
        std::vector<sample> narrow(32 * 40 * 2);
        for (std::size_t f = 0; f < 32 * 40; ++f) {
            narrow[f * 2]     = wide[f * 3];
            narrow[f * 2 + 1] = wide[f * 3 + 2];
        }
        memory<one>               ma(a);
        memory<two>               mb(b);
        const std::vector<sample> oa = run_in(a, ma, narrow, 32);
        const std::vector<sample> ob = run_in(b, mb, wide, 32);
        for (std::size_t f = 0; f < 32 * 40; ++f) {
            ASSERT_TRUE(same_bits(ob[f * 4 + 2], oa[f * 3 + 1]) && same_bits(ob[f * 4 + 3], oa[f * 3 + 2])) << f;
        }
    }

    // @relation(CAT-CANCELLER-005, scope=function)
    TYPED_TEST(canceller_formats, ANewDesignAppliesFromTheBlockItCompletes) {
        using sample  = TypeParam;
        using stage_t = catenae::canceller<sample, 1, 1, 32, 2>;
        auto held     = preset_256<sample>();
        held.adapt    = false;
        stage_t                   c{stage_t::design_type::from_table(preset_256<sample>())};
        const stage_t             frozen{stage_t::design_type::from_table(held)};
        memory<stage_t>           m(c);
        const std::vector<sample> in = noise<sample>(32 * 30 * 2, 11);
        const std::vector<sample> first =
            run_in(c, m, std::vector<sample>(in.begin(), in.begin() + 32 * 20 * 2 + 10), 32);
        std::vector<sample> taps(64);
        stage_t::path(*m.state, *m.workspace, 0, 0, taps);
        auto copy = std::make_unique<typename stage_t::state>(*m.state);
        c.set_design(frozen.design());
        const std::vector<sample> rest(in.begin() + 32 * 20 * 2 + 10, in.end());
        const std::vector<sample> after = run_in(c, m, rest, 32);
        memory<stage_t>           other(frozen);
        *other.state                    = *copy;
        const std::vector<sample> again = run_in(frozen, other, rest, 32);
        ASSERT_EQ(after.size(), again.size());
        EXPECT_EQ(std::memcmp(after.data(), again.data(), after.size() * sizeof(sample)), 0)
            << "the block the call completes runs the new design";
        std::vector<sample> later(64);
        stage_t::path(*m.state, *m.workspace, 0, 0, later);
        EXPECT_EQ(std::memcmp(taps.data(), later.data(), sizeof(sample) * 64), 0)
            << "a design that holds keeps the path";
    }

    // ------------------------------------------------------------------------------ MuTap's lines

#if CATENAE_TEST_CANCELLER_LINES // MuTap's lines: Hexagon and the M55's legs run them under QEMU
    // @relation(CAT-CANCELLER-003, scope=function)
    TYPED_TEST(canceller_formats, ItWritesMutapsLines) {
        using sample = TypeParam;
        cn::expect_pin<sample>(cn::pin_fd_kalman, corpus_line<sample, 256, 8>(cn::scene::corpus, preset_256<sample>()));
        auto guarded             = preset_256<sample>();
        guarded.narrowband_guard = sample(0.8);
        cn::expect_pin<sample>(cn::pin_narrowband, corpus_line<sample, 256, 8>(cn::scene::narrowband, guarded));
        cn::expect_pin<sample>(cn::pin_prior, corpus_line<sample, 128, 8>(cn::scene::corpus, preset_128<sample>()));
    }
#endif

    // ------------------------------------------------------------------------------ the bare core

    /// MuTap's test_fd_kalman.cpp geometry: blocks of 64, 256 taps.
    constexpr std::size_t k_block = 64;
    constexpr std::size_t k_taps  = 256;

    template <typename S>
    using bare = catenae::canceller<S, 1, 1, k_block, k_taps / k_block>;

#if CATENAE_TEST_CANCELLER_LONG // the long checks' alone
    /// The path a canceller holds after `blocks` blocks of far end `x` and microphone `d`, or the
    /// misalignment against `truth` at each block in `at`.
    template <typename S>
    std::vector<double> misalignments(const bare<S>& c, const std::vector<S>& x, const std::vector<S>& d,
                                      const std::vector<S>& truth, const std::vector<std::size_t>& at) {
        cn::canceller_dut<bare<S>> dut(c);
        std::vector<double>        xd(k_block);
        std::vector<double>        yd(k_block);
        std::vector<double>        e(k_block);
        std::vector<double>        out;
        std::size_t                next = 0;
        for (std::size_t blk = 0; next < at.size(); ++blk) {
            for (std::size_t i = 0; i < k_block; ++i) {
                xd[i] = static_cast<double>(x[blk * k_block + i]);
                yd[i] = static_cast<double>(d[blk * k_block + i]);
            }
            dut.process_block(xd.data(), yd.data(), e.data());
            if (blk == at[next]) {
                out.push_back(cn::misalignment_db(truth, dut.path()));
                ++next;
            }
        }
        return out;
    }
#endif

#if CATENAE_TEST_CANCELLER_LONG // a long check: the M55's legs run it under QEMU
    // MuTap: -46 dB at block 50 in both formats, -129 (double) and -126 (float) at block 600.
    // @relation(CAT-CANCELLER-011, CAT-CANCELLER-012, scope=function)
    TYPED_TEST(canceller_formats, ConvergesOnWhiteNoiseIdentification) {
        using sample                    = TypeParam;
        const std::vector<sample> truth = cn::random_decaying_rir<sample>(k_taps, 5);
        const std::vector<sample> input = cn::white_noise<sample>(600 * k_block, 2);
        const std::vector<sample> d     = cn::convolve(input, truth);
        const bare<sample>        c{bare<sample>::design_type::from_table(cn::kalman_defaults<sample>())};
        const auto                m = misalignments(c, input, d, truth, {50, 599});
        std::printf("[ canceller ] identification %s: %.1f dB at block 50, %.1f at 600\n",
                    std::is_same<sample, float>::value ? "float" : "double", m[0], m[1]);
        EXPECT_LT(m[0], -35.0) << "MuTap measured -46 dB at block 50";
        EXPECT_LT(m[1], -90.0) << "MuTap measured -126 to -129 dB at block 600";
    }
#endif

    /// MuTap's TracksAbruptPathChange scene: room 5, then room 9 from block 600, at 20 dB SNR.
    template <typename S>
    struct path_change {
        std::vector<S> truth_a = cn::random_decaying_rir<S>(k_taps, 5);
        std::vector<S> truth_b = cn::random_decaying_rir<S>(k_taps, 9);
        std::vector<S> input   = cn::white_noise<S>(900 * k_block, 2);
        std::vector<S> d       = microphone();

        // The near end, then each sample's echo through the room it is in, added to it: two rooms'
        // whole convolutions held at once, in double, pass the M55's 2 MB of heap.
        std::vector<S> microphone() const {
            std::vector<S> y = cn::white_noise<S>(900 * k_block, 77);
            for (std::size_t i = 0; i < y.size(); ++i) {
                const S echo = cn::convolved(input, i < 600 * k_block ? truth_a : truth_b, i);
                y[i]         = static_cast<S>(static_cast<double>(echo) + 0.1 * static_cast<double>(y[i]));
            }
            return y;
        }
    };

#if CATENAE_TEST_CANCELLER_LONG // a long check: the M55's legs run it under QEMU
    // MuTap measured -27 dB in double, 300 blocks after the swap; its test runs double alone.
    // @relation(CAT-CANCELLER-013, scope=function)
    TYPED_TEST(canceller_formats, TracksAbruptPathChange) {
        using sample = TypeParam;
        const path_change<sample> scene;
        const bare<sample>        c{bare<sample>::design_type::from_table(cn::kalman_defaults<sample>())};
        const auto                m = misalignments(c, scene.input, scene.d, scene.truth_b, {599, 649, 699, 899});
        std::printf("[ canceller ] path change %s: %.1f dB at the swap, %.1f 50 blocks after, %.1f at 100, %.1f at "
                    "300\n",
                    std::is_same<sample, float>::value ? "float" : "double", m[0], m[1], m[2], m[3]);
        EXPECT_LT(m[3], -15.0) << "MuTap measured -27 dB, 300 blocks after the swap";
    }
#endif

#if CATENAE_TEST_CANCELLER_LONG // a long check: the M55's legs run it under QEMU
    // The rescue on the same scene: MuTap's core with the latch and both rescues at this block's
    // counts (a hop of 1.33 ms, a quarter of the calibration's). Neither fires: the two rooms
    // carry like power, so the explained ratio stays near 1 (1.076 at most, measured, against the
    // drop rescue's 2), and the shadow, two partitions of four, is ahead by 2 in 67 of the 300
    // blocks, short of its hold of 224. The core re-converges by itself, as without the rescue.
    // @relation(CAT-CANCELLER-008, CAT-CANCELLER-013, scope=function)
    TYPED_TEST(canceller_formats, TheRescueOnTheBareCoresPathChange) {
        using sample = TypeParam;
        const path_change<sample> scene;
        auto                      n = cn::kalman_defaults<sample>();
        n.rescue_drop_ratio         = sample(0.5);
        n.rescue_hold               = 96;
        n.rescue_cooldown           = 1500;
        n.shadow_hold               = 224;
        const bare<sample>              c{bare<sample>::design_type::from_table(n)};
        cn::canceller_dut<bare<sample>> dut(c);
        std::vector<double>             xd(k_block);
        std::vector<double>             yd(k_block);
        std::vector<double>             e(k_block);
        std::uint32_t                   before = 0;
        double                          peak   = 0.0;
        std::size_t                     beaten = 0;
        for (std::size_t blk = 0; blk < 900; ++blk) {
            for (std::size_t i = 0; i < k_block; ++i) {
                xd[i] = static_cast<double>(scene.input[blk * k_block + i]);
                yd[i] = static_cast<double>(scene.d[blk * k_block + i]);
            }
            dut.process_block(xd.data(), yd.data(), e.data());
            const auto now = dut.reading().microphones[0];
            if (blk == 599) {
                before = now.rescues;
            }
            if (blk >= 600) {
                peak = std::max(peak, static_cast<double>(now.explained));
                beaten += static_cast<double>(now.main_power) > 2.0 * static_cast<double>(now.shadow_power) ? 1 : 0;
            }
        }
        const auto   r = dut.reading().microphones[0];
        const double m = cn::misalignment_db(scene.truth_b, dut.path());
        std::printf("[ canceller ] path change with the rescue %s: latched %d, rescues %u before the swap and %u "
                    "after; after it the explained ratio at most %.3f, the shadow ahead by 2 in %lu of 300 blocks; "
                    "%.1f dB at 300 blocks\n",
                    std::is_same<sample, float>::value ? "float" : "double", r.latched ? 1 : 0,
                    static_cast<unsigned>(before), static_cast<unsigned>(r.rescues - before), peak,
                    static_cast<unsigned long>(beaten), m);
        EXPECT_TRUE(r.latched);
        EXPECT_EQ(before, 0u);
        EXPECT_LT(m, -15.0);
    }
#endif

    // ------------------------------------------------------------------------------ G.168, adapted

#if !defined(CATENAE_TEST_EMULATED) // the hosts' checks: the CSS and 35 s of audio pass an emulated leg's time
    /// The CSS at LRin,act -16 dBm0 over `periods` periods at a rate, made once.
    const std::vector<double>& css(const cn::itu::rate_setup& rs, std::size_t periods) {
        static std::vector<double> held[2][2];
        std::vector<double>&       x = held[rs.native ? 0 : 1][periods == 20 ? 0 : 1];
        if (x.empty()) {
            x = cn::itu::css_at_act(-16.0, periods, rs);
        }
        return x;
    }


    /// G.168's re-convergence row without the suppressor: the cabin at an ERL of 6 dB for 20
    /// periods, then the studio at 16 dB for 30; the meter's trace over the second.
    struct swap_row {
        double        loss_0_1;
        double        loss_1_2;
        double        loss_1_10;
        double        deep;
        std::uint32_t rescues;
        bool          latched;
    };


    template <typename S, std::size_t P>
    swap_row swap_at(const cn::itu::rate_setup& rs, bool rescue) {
        using stage_t = catenae::canceller<S, 1, 1, 256, P>;
        auto spec     = catenae::canceller_spec<S, 1, 1>::echo(static_cast<S>(rs.fs));
        if (!rescue) {
            spec = spec.with_rescue_drop_ratio(S(0));
        }
        const auto c = stage_t::make(spec);
        EXPECT_TRUE(c.has_value());
        cn::canceller_dut<stage_t> dut(*c);
        cn::echo_sim               sim(cn::itu::erl_path(cn::itu::room::cabin, rs, 6.0), rs.block);
        static_cast<void>(cn::itu::run_on(sim, dut, css(rs, 20)));
        const bool latched = dut.reading().microphones[0].latched;
        sim.set_path(cn::itu::erl_path(cn::itu::room::studio, rs, 16.0));
        const std::vector<double> tr = cn::itu::g168_meter(cn::itu::run_on(sim, dut, css(rs, 30)), rs.fs);
        const double              l  = -16.0;
        return {l - cn::itu::max_in(tr, rs.fs, 0.0, 1.0),  l - cn::itu::max_in(tr, rs.fs, 1.0, 2.0),
                l - cn::itu::max_in(tr, rs.fs, 1.0, 10.0), cn::itu::max_in(tr, rs.fs, 8.0, 10.5),
                dut.reading().microphones[0].rescues,      latched};
    }

    // The bare canceller's own explained ratio fires the rescue on G.168's path change, as
    // MuTap's chain's suppressor's ratio fired it there (with the suppressor, MuTap measured 46.1
    // and 49.2 dB in [1, 2] s). Without the suppressor G.168 asks 20 dB of combined loss from 1 s
    // (Figure 12a) and the residual under Figure 11's bound, -43.3 dBm0 at -16. Measured: in
    // [1, 2] s, 41.3 dB at 48 kHz and 35.9 at 16 kHz with the rescue, 23.0 and 20.4 without; in
    // [8, 10.5] s, -88.5 and -103.9 dBm0 with it, -81.7 and -46.3 without; both formats alike.
    // @relation(CAT-CANCELLER-008, CAT-CANCELLER-014, scope=function)
    TYPED_TEST(canceller_formats, G168PathChangeWithoutTheSuppressor) {
        using sample = TypeParam;
        for (const cn::itu::rate_setup& rs : {cn::itu::setup_48k, cn::itu::setup_16k}) {
            const swap_row with    = rs.native ? swap_at<sample, 8>(rs, true) : swap_at<sample, 4>(rs, true);
            const swap_row without = rs.native ? swap_at<sample, 8>(rs, false) : swap_at<sample, 4>(rs, false);
            std::printf("[ canceller g168 ] %s %.0f Hz: with the rescue %u, loss %.1f %.1f %.1f dB, deep %.1f dBm0; "
                        "without, loss %.1f %.1f %.1f dB, deep %.1f dBm0\n",
                        std::is_same<sample, float>::value ? "float" : "double", rs.fs,
                        static_cast<unsigned>(with.rescues), with.loss_0_1, with.loss_1_2, with.loss_1_10, with.deep,
                        without.loss_0_1, without.loss_1_2, without.loss_1_10, without.deep);
            EXPECT_TRUE(with.latched && without.latched) << rs.fs;
            EXPECT_EQ(with.rescues, 1u) << rs.fs;
            EXPECT_EQ(without.rescues, 0u) << rs.fs;
            EXPECT_GE(with.loss_1_10, 20.0) << "Figure 12a, " << rs.fs;
            EXPECT_LE(with.deep, cn::itu::fig11(-16.0) - 6.0) << "Figure 11, " << rs.fs;
            EXPECT_GE(with.loss_1_2, rs.native ? 38.0 : 33.0) << "measured 41.3 and 35.9 dB, " << rs.fs;
            EXPECT_LE(with.deep, rs.native ? -85.0 : -100.0) << "measured -88.5 and -103.9 dBm0, " << rs.fs;
            EXPECT_GE(with.loss_1_2, without.loss_1_2 + 10.0) << rs.fs;
        }
    }

    // The CSS converted a period at a time is the stream converted whole within its stated bound.
    // @relation(CAT-CANCELLER-014, scope=function)
    TEST(canceller_support, CssByPeriodIsTheStreamConvertedWhole) {
        for (const double fs : {48000.0, 16000.0}) {
            cn::itu::css_config c;
            c.periods                   = 3;
            c.shaped                    = true;
            const std::vector<double> a = cn::itu::make_css_at(c, fs);
            const std::vector<double> b = cn::itu::make_css_at_whole(c, fs);
            ASSERT_EQ(a.size(), b.size());
            double worst = 0.0;
            for (std::size_t i = 0; i < a.size(); ++i) {
                worst = std::max(worst, std::abs(a[i] - b[i]));
            }
            std::printf("[ canceller css ] %.0f Hz: %.3g at most\n", fs, worst);
            EXPECT_LE(worst, fs > 20000.0 ? 4.6e-6 : 4e-12) << fs;
        }
    }
#endif

    // ------------------------------------------------------------------------------ the readings

    // @relation(CAT-CANCELLER-006, scope=function)
    TYPED_TEST(canceller_formats, AtResetTheReadingIsThePrior) {
        using sample  = TypeParam;
        using stage_t = catenae::canceller<sample, 1, 2, 16, 3>;
        const stage_t   c{stage_t::design_type::from_table(cn::kalman_defaults<sample>())};
        memory<stage_t> m(c);
        const auto      r = stage_t::reading(*m.state);
        EXPECT_EQ(r.blocks, 0u);
        for (const auto& mic : r.microphones) {
            EXPECT_EQ(mic.uncertainty, sample(1));
            EXPECT_EQ(mic.explained, sample(0));
            EXPECT_EQ(mic.rescues, 0u);
            EXPECT_FALSE(mic.latched);
            EXPECT_FALSE(mic.non_finite);
        }
        std::vector<sample> taps(48);
        stage_t::path(*m.state, *m.workspace, 1, 0, taps);
        for (const sample t : taps) {
            EXPECT_TRUE(same_bits(t, sample(0)));
        }
        static_cast<void>(run_in(c, m, noise<sample>(16 * 10 * 3, 23), 16));
        for (const auto& mic : stage_t::reading(*m.state).microphones) {
            EXPECT_TRUE(same_bits(mic.ipc, sample(0)) && !mic.transient) << "NLMS's readings are 0 here";
        }
    }

    // @relation(CAT-CANCELLER-006, scope=function)
    TYPED_TEST(canceller_formats, TheExplainedRatioIsTheEstimatesPowerOverTheMicrophones) {
        using sample  = TypeParam;
        using stage_t = catenae::canceller<sample, 1, 1, 32, 2>;
        const stage_t       c{stage_t::design_type::from_table(cn::kalman_defaults<sample>())};
        memory<stage_t>     m(c);
        std::vector<sample> in = noise<sample>(32 * 12 * 2, 13);
        for (std::size_t f = 0; f < 32 * 12; ++f) {
            in[f * 2 + 1] = sample(0.5) * in[f * 2] + sample(0.01) * in[f * 2 + 1];
        }
        const std::vector<sample> out = run_in(c, m, in, 32);
        double                    est = 0.0;
        double                    mic = 0.0;
        for (std::size_t f = 32 * 11; f < 32 * 12; ++f) {
            est += static_cast<double>(out[f * 3 + 2]) * static_cast<double>(out[f * 3 + 2]);
            mic += static_cast<double>(in[f * 2 + 1]) * static_cast<double>(in[f * 2 + 1]);
        }
        const auto r = stage_t::reading(*m.state);
        EXPECT_EQ(r.blocks, 12u);
        EXPECT_NEAR(static_cast<double>(r.microphones[0].explained), est / mic, 1e-5 * est / mic);
        EXPECT_LT(r.microphones[0].uncertainty, sample(1)) << "the variance falls as the filter learns";
    }

#if CATENAE_TEST_CANCELLER_LONG // a long check: the M55's legs run it under QEMU
    // The latch on MuTap's corpus, with the echo design: block 99, where MuTap's chain, reading its
    // suppressor's ratio, latched at 104.
    // @relation(CAT-CANCELLER-007, scope=function)
    TYPED_TEST(canceller_formats, ItLatchesAtBlock99OnTheCorpus) {
        using sample  = TypeParam;
        using stage_t = catenae::canceller<sample, 1, 1, 256, 8>;
        const auto c  = stage_t::make(catenae::canceller_spec<sample, 1, 1>::echo(sample(48000)));
        ASSERT_TRUE(c.has_value());
        memory<stage_t>           m(*c);
        cn::corpus_source<sample> src(cn::scene::corpus);
        std::vector<sample>       in(512);
        std::vector<sample>       out(768);
        std::size_t               latched = 0;
        for (std::size_t blk = 0; blk < 120 && latched == 0; ++blk) {
            src.generate(blk);
            for (std::size_t i = 0; i < 256; ++i) {
                in[2 * i]     = src.x()[i];
                in[2 * i + 1] = src.y()[i];
            }
            static_cast<void>(c->run(*m.state, *m.workspace, in, out));
            if (stage_t::reading(*m.state).microphones[0].latched) {
                latched = blk;
            }
        }
        EXPECT_EQ(latched, 99u);
    }
#endif

    // A path of a microphone or a reference the canceller does not have, or into an output of
    // another length, is refused where the caller's numbers enter.
    // @relation(CAT-CANCELLER-011, scope=function)
    TYPED_TEST(canceller_formats, APathOutsideItsChannelsIsRefused) {
        using sample          = TypeParam;
        using stage_t         = catenae::canceller<sample, 2, 2, 16, 2>;
        auto                n = cn::kalman_defaults<sample>();
        const stage_t       c{stage_t::design_type::from_table(n)};
        memory<stage_t>     m(c);
        std::vector<sample> taps(32);
        stage_t::path(*m.state, *m.workspace, 1, 1, taps);
        CATENAE_EXPECT_CHECK(catenae::check::path_out_of_range, stage_t::path(*m.state, *m.workspace, 2, 0, taps));
        CATENAE_EXPECT_CHECK(catenae::check::path_out_of_range, stage_t::path(*m.state, *m.workspace, 0, 2, taps));
        std::vector<sample> short_of(31);
        CATENAE_EXPECT_CHECK(catenae::check::path_out_of_range, stage_t::path(*m.state, *m.workspace, 0, 0, short_of));
        std::vector<sample> past(33);
        CATENAE_EXPECT_CHECK(catenae::check::path_out_of_range, stage_t::path(*m.state, *m.workspace, 0, 0, past));
    }

    // ------------------------------------------------------------------------------ holding

    // @relation(CAT-CANCELLER-010, scope=function)
    TYPED_TEST(canceller_formats, ACancellerThatDoesNotAdaptHoldsItsFilter) {
        using sample  = TypeParam;
        using stage_t = catenae::canceller<sample, 1, 1, 16, 2>;
        auto held     = cn::kalman_defaults<sample>();
        held.adapt    = false;
        const stage_t             c{stage_t::design_type::from_table(held)};
        memory<stage_t>           m(c);
        const std::vector<sample> in  = noise<sample>(16 * 10 * 2, 15);
        const std::vector<sample> out = run_in(c, m, in, 16);
        for (std::size_t f = 0; f < 16 * 10; ++f) {
            ASSERT_TRUE(same_bits(out[f * 3 + 1], in[f * 2 + 1]) && same_bits(out[f * 3 + 2], sample(0))) << f;
        }
        EXPECT_EQ(stage_t::reading(*m.state).microphones[0].uncertainty, sample(1));
    }

    // A sine of 16 frames' period fills one bin of the reference's segment: after the hold's
    // blocks of it the filter holds, and a block of noise lets it go.
    // @relation(CAT-CANCELLER-010, scope=function)
    TYPED_TEST(canceller_formats, TheNarrowbandGuardHoldsAfterItsHold) {
        using sample       = TypeParam;
        using stage_t      = catenae::canceller<sample, 1, 1, 64, 2>;
        auto n             = cn::kalman_defaults<sample>();
        n.narrowband_guard = sample(0.8);
        n.narrowband_hold  = 10;
        const stage_t       c{stage_t::design_type::from_table(n)};
        memory<stage_t>     m(c);
        std::vector<sample> in = noise<sample>(64 * 40 * 2, 17);
        for (std::size_t f = 64 * 10; f < 64 * 30; ++f) { // blocks 10 to 29: the sine
            in[f * 2] =
                static_cast<sample>(std::sin(2.0 * 3.14159265358979323846 * static_cast<double>(f % 16) / 16.0));
        }
        for (std::size_t f = 0; f < 64 * 40; ++f) {
            in[f * 2 + 1] = sample(0.5) * in[f * 2] + sample(0.01) * in[f * 2 + 1];
        }
        std::vector<std::vector<sample>> paths;
        for (std::size_t blk = 0; blk < 40; ++blk) {
            static_cast<void>(run_in(c, m,
                                     std::vector<sample>(in.begin() + static_cast<std::ptrdiff_t>(blk * 128),
                                                         in.begin() + static_cast<std::ptrdiff_t>(blk * 128 + 128)),
                                     64));
            std::vector<sample> taps(128);
            stage_t::path(*m.state, *m.workspace, 0, 0, taps);
            paths.push_back(taps);
        }
        const auto same = [&](std::size_t a, std::size_t b) {
            return std::memcmp(paths[a].data(), paths[b].data(), 128 * sizeof(sample)) == 0;
        };
        EXPECT_FALSE(same(5, 6)) << "noise: it adapts";
        EXPECT_FALSE(same(12, 13)) << "the sine's first blocks: it adapts while the guard counts";
        for (std::size_t blk = 21; blk < 30; ++blk) {
            EXPECT_TRUE(same(20, blk)) << "held from the sine's eleventh block, " << blk;
        }
        EXPECT_FALSE(same(29, 31)) << "noise again: it adapts";
    }

    // ------------------------------------------------------------------------------ the flag

    template <typename S>
    bool finite_block(const std::vector<S>& out, std::size_t block, std::size_t b, std::size_t channel) {
        for (std::size_t f = block * b; f < (block + 1) * b; ++f) {
            if (!std::isfinite(out[f * 3 + channel])) {
                return false;
            }
        }
        return true;
    }

    // A non-finite microphone sample spoils the filter: the flag is set by its block and stays,
    // and the residual is non-finite from it until reset (MuTap's watchdog measured half a
    // residual at least).
    // @relation(CAT-CANCELLER-009, CAT-CANCELLER-016, scope=function)
    TYPED_TEST(canceller_formats, ANonFiniteSampleIsFlaggedAndItsFilterStaysSo) {
        using sample  = TypeParam;
        using stage_t = catenae::canceller<sample, 1, 1, 16, 2>;
        const stage_t       c{stage_t::design_type::from_table(cn::kalman_defaults<sample>())};
        memory<stage_t>     m(c);
        std::vector<sample> in          = noise<sample>(16 * 12 * 2, 19);
        in[(16 * 4 + 5) * 2 + 1]        = std::numeric_limits<sample>::quiet_NaN();
        const std::vector<sample> first = run_in(c, m, std::vector<sample>(in.begin(), in.begin() + 16 * 4 * 2), 16);
        EXPECT_FALSE(stage_t::reading(*m.state).microphones[0].non_finite);
        const std::vector<sample> rest = run_in(c, m, std::vector<sample>(in.begin() + 16 * 4 * 2, in.end()), 16);
        EXPECT_TRUE(stage_t::reading(*m.state).microphones[0].non_finite);
        for (std::size_t blk = 0; blk < 8; ++blk) {
            EXPECT_FALSE(finite_block(rest, blk, 16, 1)) << "block " << blk + 4;
        }
        c.reset(*m.state);
        EXPECT_FALSE(stage_t::reading(*m.state).microphones[0].non_finite);
        const std::vector<sample> again = run_in(c, m, std::vector<sample>(in.begin(), in.begin() + 16 * 4 * 2), 16);
        EXPECT_EQ(std::memcmp(again.data(), first.data(), first.size() * sizeof(sample)), 0);
    }

    // Held, the filter does not take the sample: the flag reads the residual's sum, and the next
    // block is finite again.
    // @relation(CAT-CANCELLER-009, scope=function)
    TYPED_TEST(canceller_formats, AHeldCancellerFlagsTheBlockAlone) {
        using sample  = TypeParam;
        using stage_t = catenae::canceller<sample, 1, 1, 16, 2>;
        auto held     = cn::kalman_defaults<sample>();
        held.adapt    = false;
        const stage_t       c{stage_t::design_type::from_table(held)};
        memory<stage_t>     m(c);
        std::vector<sample> in        = noise<sample>(16 * 6 * 2, 21);
        in[(16 * 2 + 3) * 2 + 1]      = std::numeric_limits<sample>::infinity();
        const std::vector<sample> out = run_in(c, m, in, 16);
        EXPECT_TRUE(stage_t::reading(*m.state).microphones[0].non_finite);
        EXPECT_FALSE(finite_block(out, 2, 16, 1));
        EXPECT_TRUE(finite_block(out, 3, 16, 1) && finite_block(out, 5, 16, 1));
    }

    // A non-finite reference reaches the estimate, the residual and the flag.
    // @relation(CAT-CANCELLER-009, scope=function)
    TYPED_TEST(canceller_formats, ANonFiniteReferenceIsFlagged) {
        using sample  = TypeParam;
        using stage_t = catenae::canceller<sample, 1, 1, 16, 2>;
        const stage_t       c{stage_t::design_type::from_table(cn::kalman_defaults<sample>())};
        memory<stage_t>     m(c);
        std::vector<sample> in        = noise<sample>(16 * 6 * 2, 23);
        in[(16 * 3 + 7) * 2]          = std::numeric_limits<sample>::quiet_NaN();
        const std::vector<sample> out = run_in(c, m, in, 16);
        EXPECT_TRUE(stage_t::reading(*m.state).microphones[0].non_finite);
        EXPECT_TRUE(finite_block(out, 2, 16, 2));
        EXPECT_FALSE(finite_block(out, 3, 16, 2));
    }

    // A flush is zeros: a silent microphone while the ring still holds the references, which a path
    // with an echo tail does not give, so the filter adapts to it and the taps it learned move.
    // @relation(CAT-CANCELLER-015, scope=function)
    TYPED_TEST(canceller_formats, AFlushAdaptsTheFilter) {
        using sample  = TypeParam;
        using stage_t = catenae::canceller<sample, 1, 1, 16, 2>;
        const stage_t             c{stage_t::design_type::from_table(cn::kalman_defaults<sample>())};
        memory<stage_t>           m(c);
        const std::vector<sample> x    = cn::white_noise<sample>(16 * 40, 25);
        const std::vector<sample> echo = cn::convolve(x, cn::random_decaying_rir<sample>(32, 3));
        std::vector<sample>       in(16 * 40 * 2);
        for (std::size_t f = 0; f < 16 * 40; ++f) {
            in[f * 2]     = x[f];
            in[f * 2 + 1] = echo[f];
        }
        static_cast<void>(run_in(c, m, in, 16));
        std::vector<sample> taps(32);
        stage_t::path(*m.state, *m.workspace, 0, 0, taps);
        const std::vector<sample> zeros(static_cast<std::size_t>(c.tail_frames() + 1) * 2, sample(0));
        static_cast<void>(run_in(c, m, zeros, 16));
        std::vector<sample> after(32);
        stage_t::path(*m.state, *m.workspace, 0, 0, after);
        double moved = 0.0;
        double held  = 0.0;
        for (std::size_t i = 0; i < 32; ++i) {
            const double d = static_cast<double>(after[i]) - static_cast<double>(taps[i]);
            moved += d * d;
            held += static_cast<double>(taps[i]) * static_cast<double>(taps[i]);
        }
        const double db = 10.0 * std::log10(moved / held);
        std::printf("[ canceller ] a flush of %lu frames moves the %s path by %.1f dB of its power\n",
                    static_cast<unsigned long>(c.tail_frames() + 1),
                    std::is_same<sample, float>::value ? "float" : "double", db);
        EXPECT_GT(db, -30.0) << "measured -17.6 dB in either format";
    }

} // namespace
