/// @file test_canceller_nlms.cpp
/// @brief The canceller's NLMS core (include/catenae/canceller.h): the stage, MuTap's lines, its
/// identification, its IPC and its gates, its regularization, and the Kalman core against it.
//
// Copyright 2026 Timothy Place
//
// Where a test is MuTap's (tests/test_fdaf.cpp, tests/test_adaptation_control.cpp and
// tests/test_fd_kalman.cpp at c6ce7a7, NOTICE.md) its name and its scene are, and its comment gives
// MuTap's measured number beside catenae's. Which leg runs a check, and where a pin holds, is
// tests/support/cancellers/battery.h's.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <random>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "canceller_fingerprints.h"
#include "cancellers/battery.h"
#include "cancellers/echo_scenario.h"
#include "cancellers/portable_random.h"
#include "cancellers/rooms.h"
#include "catenae/canceller.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/harness.h"

namespace {

    template <typename T>
    class canceller_nlms_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(canceller_nlms_formats, formats, ); // the empty name generator: Clang asks for the third argument

    namespace cn = catenae_test::cancellers;
    using catenae::canceller_numbers;
    using catenae::nlms;
    using cn::memory;
    using cn::noise;
    using cn::run_in;
    using cn::same_bits;

    /// MuTap's fingerprint harness's NLMS core: its defaults with the IPC scaling the step, a
    /// freeze threshold of 0.1 and a transient gate of 8.
    template <typename S>
    canceller_numbers<S, nlms> controlled() {
        return {true, true, S(0.5), S(1e-12), S(0), S(1e-2), S(0.95), true, S(0.1), S(8)};
    }


    /// MuTap's test geometry: blocks of 64.
    constexpr std::size_t k_block = 64;

    /// A canceller of one reference and one microphone by the NLMS core, `P` partitions of 64.
    template <typename S, std::size_t P>
    using nlms_stage = catenae::canceller<S, 1, 1, k_block, P, nlms>;

    /// The same by the Kalman core.
    template <typename S, std::size_t P>
    using kalman_stage = catenae::canceller<S, 1, 1, k_block, P>;

    /// An NLMS canceller of `P` partitions of 64 behind blocks of double, its numbers a table.
    template <typename S, std::size_t P>
    cn::canceller_dut<nlms_stage<S, P>> dut_of(const canceller_numbers<S, nlms>& numbers) {
        return cn::canceller_dut<nlms_stage<S, P>>(
            nlms_stage<S, P>{nlms_stage<S, P>::design_type::from_table(numbers)});
    }


    /// One block of `x` and `d` from frame `at` through a canceller behind blocks of double.
    template <typename Dut, typename S>
    void step(Dut& dut, const std::vector<S>& x, const std::vector<S>& d, std::size_t at, std::vector<double>& e) {
        std::vector<double> xd(k_block);
        std::vector<double> yd(k_block);
        for (std::size_t i = 0; i < k_block; ++i) {
            xd[i] = static_cast<double>(x[at + i]);
            yd[i] = static_cast<double>(d[at + i]);
        }
        dut.process_block(xd.data(), yd.data(), e.data());
    }


    /// The energy of a path's taps.
    template <typename S>
    double energy(const std::vector<S>& taps) {
        double sum = 0.0;
        for (const S t : taps) {
            sum += static_cast<double>(t) * static_cast<double>(t);
        }
        return sum;
    }


    /// `n` values of `v` from `at`.
    template <typename S>
    std::vector<S> slice(const std::vector<S>& v, std::size_t at, std::size_t n) {
        std::vector<S> out(n);
        for (std::size_t i = 0; i < n; ++i) {
            out[i] = v[at + i];
        }
        return out;
    }


    const char* name_of(bool is_float) {
        return is_float ? "float" : "double";
    }

    // ------------------------------------------------------------------------------ the stage

    // @relation(CAT-CANCELLER-001, scope=function)
    TYPED_TEST(canceller_nlms_formats, ItIsAStageOfBlocks) {
        using sample = TypeParam;
        using one    = catenae::canceller<sample, 1, 1, 16, 3, nlms>;
        using two    = catenae::canceller<sample, 2, 2, 16, 2, nlms>;
        const one a{one::design_type::from_table(controlled<sample>())};
        const two b{two::design_type::from_table(controlled<sample>())};
        static_assert(catenae::is_stage<one>::value && catenae::is_stage<two>::value, "a stage");
        EXPECT_TRUE(catenae_test::reset_ignores_storage(a));
        EXPECT_TRUE(catenae_test::counts_are_exact(a));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(a, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(a));
        EXPECT_TRUE(catenae_test::reset_ignores_storage(b));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(b));
        const auto made = one::make(catenae::canceller_spec<sample, 1, 1, nlms>::defaults(sample(48000)));
        EXPECT_TRUE(made.has_value()) << "the stage's own make()";
    }

    // The core does not move the latency or the tail: the ring's are.
    // @relation(CAT-CANCELLER-004, scope=function)
    TYPED_TEST(canceller_nlms_formats, ItsLatencyIsThePathsAndItsTailTheRings) {
        using sample  = TypeParam;
        using stage_t = catenae::canceller<sample, 1, 1, 16, 3, nlms>;
        const stage_t c{stage_t::design_type::from_table(controlled<sample>())};
        EXPECT_FLOAT_EQ(c.latency().nominal, 0.0f);
        EXPECT_FLOAT_EQ(c.latency().deviation, 47.0f);
        static_assert(!stage_t::has_exact_latency, "a path of any phase");
        EXPECT_EQ(c.tail_frames(), 63u);
        EXPECT_EQ(c.practical_tail_frames(), 63u);
        EXPECT_FLOAT_EQ(c.flush_residue(), 0.0f);
        memory<stage_t>     m(c);
        std::vector<sample> in = noise<sample>(16 * 12 * 2, 3);
        for (std::size_t i = (16 * 4 + 1) * 2; i < in.size(); ++i) {
            in[i] = sample(0);
        }
        const std::vector<sample> out = run_in(c, m, in, 7);
        ASSERT_EQ(out.size(), 16u * 12u * 3u);
        for (std::size_t f = 16 * 8; f < 16 * 12; ++f) {
            ASSERT_TRUE(same_bits(out[f * 3 + 2], sample(0)) && same_bits(out[f * 3 + 1], sample(0))) << "frame " << f;
        }
    }

    // @relation(CAT-CANCELLER-002, scope=function)
    TYPED_TEST(canceller_nlms_formats, TheReferencesPassAndTheResidualIsTheMicrophoneLessTheEstimate) {
        using sample  = TypeParam;
        using stage_t = catenae::canceller<sample, 2, 1, 16, 2, nlms>;
        const stage_t             c{stage_t::design_type::from_table(controlled<sample>())};
        memory<stage_t>           m(c);
        const std::vector<sample> in  = noise<sample>(16 * 20 * 3, 5);
        const std::vector<sample> out = run_in(c, m, in, 16);
        ASSERT_EQ(out.size(), 16u * 20u * 4u);
        for (std::size_t f = 0; f < 16 * 20; ++f) {
            EXPECT_TRUE(same_bits(out[f * 4], in[f * 3]) && same_bits(out[f * 4 + 1], in[f * 3 + 1])) << f;
            EXPECT_TRUE(same_bits(out[f * 4 + 2], sample(in[f * 3 + 2] - out[f * 4 + 3]))) << f;
        }
    }

    // A design set between calls runs from the block the next call completes, the filter, its
    // powers and its IPC's spectra kept.
    // @relation(CAT-CANCELLER-005, scope=function)
    TYPED_TEST(canceller_nlms_formats, ANewDesignAppliesFromTheBlockItCompletes) {
        using sample   = TypeParam;
        using stage_t  = catenae::canceller<sample, 1, 1, 32, 2, nlms>;
        auto slow      = controlled<sample>();
        slow.step_size = sample(0.1);
        stage_t                   c{stage_t::design_type::from_table(controlled<sample>())};
        const stage_t             other_design{stage_t::design_type::from_table(slow)};
        memory<stage_t>           m(c);
        const std::vector<sample> in    = noise<sample>(32 * 30 * 2, 11);
        const std::vector<sample> first = run_in(c, m, slice(in, 0, 32 * 20 * 2 + 10), 32);
        auto                      copy  = std::make_unique<typename stage_t::state>(*m.state);
        c.set_design(other_design.design());
        const std::vector<sample> rest  = slice(in, 32 * 20 * 2 + 10, in.size() - (32 * 20 * 2 + 10));
        const std::vector<sample> after = run_in(c, m, rest, 32);
        memory<stage_t>           other(other_design);
        *other.state                    = *copy;
        const std::vector<sample> again = run_in(other_design, other, rest, 32);
        ASSERT_EQ(after.size(), again.size());
        EXPECT_EQ(std::memcmp(after.data(), again.data(), after.size() * sizeof(sample)), 0);
        EXPECT_FALSE(first.empty());
    }

    // Each microphone has its own filter, IPC and gate: two microphones are each what one alone
    // writes.
    // @relation(CAT-CANCELLER-002, scope=function)
    TYPED_TEST(canceller_nlms_formats, EachMicrophoneIsItsOwn) {
        using sample = TypeParam;
        using one    = catenae::canceller<sample, 1, 1, 32, 3, nlms>;
        using two    = catenae::canceller<sample, 1, 2, 32, 3, nlms>;
        const one                 a{one::design_type::from_table(controlled<sample>())};
        const two                 b{two::design_type::from_table(controlled<sample>())};
        const std::vector<sample> in = noise<sample>(32 * 60 * 3, 7);
        std::vector<sample>       in0(32 * 60 * 2);
        std::vector<sample>       in1(32 * 60 * 2);
        std::vector<sample>       both_in(in.size());
        for (std::size_t f = 0; f < 32 * 60; ++f) {
            in0[f * 2] = in1[f * 2] = both_in[f * 3] = in[f * 3];
            in0[f * 2 + 1] = both_in[f * 3 + 1] = in[f * 3 + 1];
            in1[f * 2 + 1] = both_in[f * 3 + 2] = sample(0.5) * in[f * 3] + sample(0.25) * in[f * 3 + 2];
        }
        memory<one>               m0(a);
        memory<one>               m1(a);
        memory<two>               mb(b);
        const std::vector<sample> o0 = run_in(a, m0, in0, 32);
        const std::vector<sample> o1 = run_in(a, m1, in1, 32);
        const std::vector<sample> ob = run_in(b, mb, both_in, 32);
        for (std::size_t f = 0; f < 32 * 60; ++f) {
            ASSERT_TRUE(same_bits(ob[f * 5 + 1], o0[f * 3 + 1]) && same_bits(ob[f * 5 + 3], o0[f * 3 + 2])) << f;
            ASSERT_TRUE(same_bits(ob[f * 5 + 2], o1[f * 3 + 1]) && same_bits(ob[f * 5 + 4], o1[f * 3 + 2])) << f;
        }
        const auto rb = two::reading(*mb.state);
        EXPECT_TRUE(same_bits(rb.microphones[0].ipc, one::reading(*m0.state).microphones[0].ipc));
        EXPECT_TRUE(same_bits(rb.microphones[1].ipc, one::reading(*m1.state).microphones[0].ipc));
        EXPECT_GT(rb.microphones[0].ipc, sample(0)) << "the IPC ran";
    }

    // A silent second reference adds nothing to the filter: at MuTap's defaults, where the IPC
    // neither scales the step nor holds it, two references, one silent, write what one writes. The
    // IPC's chance level counts the silent reference's partitions too, so its IPC reads lower.
    // @relation(CAT-CANCELLER-002, CAT-CANCELLER-021, scope=function)
    TYPED_TEST(canceller_nlms_formats, ASilentReferenceAddsNothingButToTheChanceLevel) {
        using sample = TypeParam;
        using one    = catenae::canceller<sample, 1, 1, 32, 3, nlms>;
        using two    = catenae::canceller<sample, 2, 1, 32, 3, nlms>;
        const one                 a{one::design_type::from_table(cn::nlms_defaults<sample>())};
        const two                 b{two::design_type::from_table(cn::nlms_defaults<sample>())};
        const std::vector<sample> in = noise<sample>(32 * 60 * 2, 9);
        std::vector<sample>       wide(32 * 60 * 3, sample(0));
        std::vector<sample>       narrow(32 * 60 * 2);
        for (std::size_t f = 0; f < 32 * 60; ++f) {
            narrow[f * 2] = wide[f * 3] = in[f * 2];
            narrow[f * 2 + 1] = wide[f * 3 + 2] = sample(0.5) * in[f * 2] + sample(0.1) * in[f * 2 + 1];
        }
        memory<one> ma(a);
        memory<two> mb(b);
        double      sum_one = 0.0;
        double      sum_two = 0.0;
        for (std::size_t blk = 0; blk < 60; ++blk) {
            const std::vector<sample> oa = run_in(a, ma, slice(narrow, blk * 64, 64), 32);
            const std::vector<sample> ob = run_in(b, mb, slice(wide, blk * 96, 96), 32);
            for (std::size_t f = 0; f < 32; ++f) {
                ASSERT_TRUE(same_bits(ob[f * 4 + 2], oa[f * 3 + 1]) && same_bits(ob[f * 4 + 3], oa[f * 3 + 2])) << blk;
            }
            sum_one += static_cast<double>(one::reading(*ma.state).microphones[0].ipc);
            sum_two += static_cast<double>(two::reading(*mb.state).microphones[0].ipc);
        }
        std::printf("[ canceller nlms ] the mean IPC over 60 blocks, %s: %.4f with one reference, %.4f with a silent "
                    "second\n",
                    name_of(std::is_same<sample, float>::value), sum_one / 60.0, sum_two / 60.0);
        EXPECT_LT(sum_two, sum_one);
        EXPECT_GT(sum_two, 0.0);
    }

    // MuTap's ResetRestoresInitialState, with the reading.
    // @relation(CAT-CANCELLER-006, scope=function)
    TYPED_TEST(canceller_nlms_formats, AtResetTheReadingAndThePathAreZero) {
        using sample                    = TypeParam;
        auto                      dut   = dut_of<sample, 2>(controlled<sample>());
        const std::vector<sample> truth = cn::random_decaying_fir<sample>(128, 13);
        const std::vector<sample> input = cn::white_noise<sample>(40 * k_block, 14);
        const std::vector<sample> d     = cn::convolve(input, truth);
        std::vector<double>       e(k_block);
        for (std::size_t blk = 0; blk < 40; ++blk) {
            step(dut, input, d, blk * k_block, e);
        }
        EXPECT_GT(dut.reading().microphones[0].ipc, sample(0));
        EXPECT_TRUE(same_bits(dut.reading().microphones[0].uncertainty, sample(0))
                    && !dut.reading().microphones[0].latched)
            << "the Kalman core's readings are 0 here";
        EXPECT_GT(energy(dut.path()), 0.1);
        memory<nlms_stage<sample, 2>> fresh(dut.configuration());
        const auto                    r = nlms_stage<sample, 2>::reading(*fresh.state);
        EXPECT_EQ(r.blocks, 0u);
        const auto& mic = r.microphones[0];
        EXPECT_TRUE(same_bits(mic.explained, sample(0)) && same_bits(mic.ipc, sample(0))
                    && same_bits(mic.uncertainty, sample(0)));
        EXPECT_TRUE(!mic.transient && !mic.latched && !mic.non_finite && mic.rescues == 0u);
        std::vector<sample> taps(128, sample(1));
        nlms_stage<sample, 2>::path(*fresh.state, *fresh.workspace, 0, 0, taps);
        for (const sample t : taps) {
            EXPECT_TRUE(same_bits(t, sample(0)));
        }
    }

    // MuTap's FrozenFilterDoesNotAdapt: a design that does not adapt, set between calls, holds the
    // filter and its IPC.
    // @relation(CAT-CANCELLER-010, scope=function)
    TYPED_TEST(canceller_nlms_formats, FrozenFilterDoesNotAdapt) {
        using sample                    = TypeParam;
        auto                      dut   = dut_of<sample, 2>(cn::nlms_defaults<sample>());
        const std::vector<sample> truth = cn::random_decaying_fir<sample>(128, 88);
        const std::vector<sample> input = cn::white_noise<sample>(60 * k_block, 99);
        const std::vector<sample> d     = cn::convolve(input, truth);
        std::vector<double>       e(k_block);
        for (std::size_t blk = 0; blk < 60; ++blk) {
            step(dut, input, d, blk * k_block, e);
        }
        const std::vector<sample> before = dut.path();
        const sample              ipc    = dut.reading().microphones[0].ipc;
        auto                      held   = cn::nlms_defaults<sample>();
        held.adapt                       = false;
        dut.configuration().set_design(nlms_stage<sample, 2>::design_type::from_table(held));
        const std::vector<sample> more  = cn::white_noise<sample>(20 * k_block, 111);
        const std::vector<sample> again = cn::convolve(more, truth);
        for (std::size_t blk = 0; blk < 20; ++blk) {
            step(dut, more, again, blk * k_block, e);
        }
        const std::vector<sample> after = dut.path();
        for (std::size_t i = 0; i < before.size(); ++i) {
            ASSERT_TRUE(same_bits(before[i], after[i])) << "tap " << i << " moved while frozen";
        }
        EXPECT_TRUE(same_bits(ipc, dut.reading().microphones[0].ipc));
    }

    // MuTap's TransientGateHoldsSpikedBlocks: the gate holds the filter for exactly the block whose
    // error power is past four times its smoothed power, and releases after it.
    // @relation(CAT-CANCELLER-020, scope=function)
    TEST(canceller_nlms, TransientGateHoldsSpikedBlocks) {
        const std::vector<double> path = cn::random_decaying_rir<double>(256, 5);
        auto                      n    = cn::nlms_defaults<double>();
        n.transient_freeze_ratio       = 4.0;
        auto                      dut  = dut_of<double, 4>(n);
        const std::vector<double> u    = cn::white_noise<double>(102 * k_block, 1);
        const std::vector<double> d    = cn::convolve(u, path);
        std::vector<double>       e(k_block);
        for (std::size_t blk = 0; blk < 100; ++blk) {
            step(dut, u, d, blk * k_block, e);
            ASSERT_FALSE(dut.reading().microphones[0].transient) << blk;
        }
        const std::vector<double> before = dut.path();
        std::vector<double>       noisy(d.begin() + 100 * k_block, d.begin() + 101 * k_block);
        std::mt19937              gen(77);
        cn::normal<double>        dist(0.0, 1.0);
        for (double& x : noisy) {
            x += 30.0 * dist(gen);
        }
        std::vector<double> x(u.begin() + 100 * k_block, u.begin() + 101 * k_block);
        dut.process_block(x.data(), noisy.data(), e.data());
        EXPECT_TRUE(dut.reading().microphones[0].transient);
        const std::vector<double> after = dut.path();
        for (std::size_t i = 0; i < before.size(); ++i) {
            ASSERT_TRUE(same_bits(before[i], after[i])) << "tap " << i << " moved on a held block";
        }
        step(dut, u, d, 101 * k_block, e);
        EXPECT_FALSE(dut.reading().microphones[0].transient);
        EXPECT_FALSE(same_bits(after[0], dut.path()[0])) << "a clean block adapts again";
    }

    // MuTap's FreezeThresholdHoldsFilter: with a microphone of noise independent of the reference,
    // the IPC stays low and a threshold of 0.5 holds the filter, where with none the filter drifts.
    // MuTap held 1e-4 and 1e-8 and measured nothing; catenae's are 0.228 and 0.
    // @relation(CAT-CANCELLER-020, CAT-CANCELLER-027, scope=function)
    TEST(canceller_nlms, FreezeThresholdHoldsFilter) {
        const std::vector<double> u     = cn::white_noise<double>(100 * k_block, 1);
        const std::vector<double> d     = cn::white_noise<double>(100 * k_block, 2);
        const auto                drift = [&](double threshold) {
            auto n                  = cn::nlms_defaults<double>();
            n.ipc_freeze_threshold  = threshold;
            auto                dut = dut_of<double, 4>(n);
            std::vector<double> e(k_block);
            for (std::size_t blk = 0; blk < 100; ++blk) {
                step(dut, u, d, blk * k_block, e);
            }
            return energy(dut.path());
        };
        const double open = drift(0.0);
        const double held = drift(0.5);
        std::printf("[ canceller nlms ] taps' energy after 100 blocks of independent noise: %.3g open, %.3g held "
                    "at 0.5\n",
                    open, held);
        EXPECT_GT(open, 1e-4) << "ungated filter should drift on uninformative data";
        EXPECT_LT(held, 1e-8) << "IPC-gated filter should hold near zero";
    }

    /// Whether every residual of a block is finite.
    template <typename S>
    bool finite_block(const std::vector<S>& out, std::size_t block, std::size_t b) {
        for (std::size_t f = block * b; f < (block + 1) * b; ++f) {
            if (!std::isfinite(out[f * 3 + 1])) {
                return false;
            }
        }
        return true;
    }


    /// Twelve blocks of 16 frames of noise through an NLMS canceller of two partitions, a NaN in
    /// the fifth block's microphone, the residuals and the flag; then again from reset without it.
    template <typename S>
    struct spoiled {
        std::vector<S> out;
        bool           flagged  = false;
        bool           recovers = false;
        S              ipc      = S(0);
    };


    template <typename S>
    spoiled<S> spoil(const canceller_numbers<S, nlms>& numbers) {
        using stage_t = catenae::canceller<S, 1, 1, 16, 2, nlms>;
        const stage_t        c{stage_t::design_type::from_table(numbers)};
        memory<stage_t>      m(c);
        std::vector<S>       in = noise<S>(16 * 12 * 2, 19);
        const std::vector<S> clean(in.begin(), in.begin() + 16 * 4 * 2);
        in[(16 * 4 + 5) * 2 + 1] = std::numeric_limits<S>::quiet_NaN();
        spoiled<S> result;
        result.out     = run_in(c, m, in, 16);
        result.flagged = stage_t::reading(*m.state).microphones[0].non_finite;
        result.ipc     = stage_t::reading(*m.state).microphones[0].ipc;
        c.reset(*m.state);
        const std::vector<S> again = run_in(c, m, clean, 16);
        memory<stage_t>      fresh(c);
        const std::vector<S> first = run_in(c, fresh, clean, 16);
        result.recovers            = std::memcmp(again.data(), first.data(), first.size() * sizeof(S)) == 0
                          && !stage_t::reading(*m.state).microphones[0].non_finite;
        return result;
    }


    // A non-finite microphone sample, where the IPC controls nothing, reaches the filter: the flag
    // is set and the residual is non-finite from its block until reset.
    // @relation(CAT-CANCELLER-009, CAT-CANCELLER-016, scope=function)
    TYPED_TEST(canceller_nlms_formats, ANonFiniteSampleSpoilsTheFilterUntilReset) {
        using sample            = TypeParam;
        const spoiled<sample> r = spoil(cn::nlms_defaults<sample>());
        EXPECT_TRUE(r.flagged);
        EXPECT_TRUE(finite_block(r.out, 3, 16));
        for (std::size_t blk = 4; blk < 12; ++blk) {
            EXPECT_FALSE(finite_block(r.out, blk, 16)) << "block " << blk;
        }
        EXPECT_TRUE(r.recovers);
    }

    // Where a freeze threshold above 0 holds the filter, the sample spoils the IPC's spectra
    // instead: the IPC reads 0 until reset, which holds the filter, and the residual is finite
    // again from the next block. Scaling the step by the IPC alone does not: a step of 0 times a
    // non-finite error is not finite.
    // @relation(CAT-CANCELLER-009, CAT-CANCELLER-016, scope=function)
    TYPED_TEST(canceller_nlms_formats, ANonFiniteSampleHoldsAControlledFilterUntilReset) {
        using sample            = TypeParam;
        const spoiled<sample> r = spoil(controlled<sample>());
        EXPECT_TRUE(r.flagged);
        EXPECT_FALSE(finite_block(r.out, 4, 16));
        for (std::size_t blk = 5; blk < 12; ++blk) {
            EXPECT_TRUE(finite_block(r.out, blk, 16)) << "block " << blk;
        }
        EXPECT_TRUE(same_bits(r.ipc, sample(0)));
        EXPECT_TRUE(r.recovers);
    }

    // ------------------------------------------------------------------------------ MuTap's lines

#if CATENAE_TEST_CANCELLER_LINES // MuTap's lines: Hexagon and the M55's legs run them under QEMU
    // @relation(CAT-CANCELLER-019, scope=function)
    TYPED_TEST(canceller_nlms_formats, ItWritesMutapsLines) {
        using sample = TypeParam;
        using wide   = catenae::canceller<sample, 1, 1, 256, 8, nlms>;
        using narrow = catenae::canceller<sample, 1, 1, 128, 8, nlms>;
        cn::expect_pin<sample>(
            cn::pin_fdaf,
            cn::corpus_line(cn::scene::corpus, wide{wide::design_type::from_table(controlled<sample>())}));
        const canceller_numbers<sample, nlms> smoothed{true,         false,        sample(0.3), sample(1e-12),
                                                       sample(0.9),  sample(1e-2), sample(0.9), true,
                                                       sample(0.05), sample(4)};
        cn::expect_pin<sample>(cn::pin_fdaf_smoothed,
                               cn::corpus_line(cn::scene::corpus, narrow{narrow::design_type::from_table(smoothed)}));
    }
#endif

    // ------------------------------------------------------------------------------ identification

#if CATENAE_TEST_CANCELLER_LONG // the long checks' alone
    /// What MuTap's run_identification measures: the path's misalignment after block 4 and at the
    /// end, and the ERLE over the last quarter of the blocks.
    struct identified {
        double early = 0.0;
        double last  = 0.0;
        double erle  = 0.0;
    };


    /// MuTap's run_identification: the microphone the truth times the input, block by block.
    template <typename S, std::size_t P>
    identified identify(const canceller_numbers<S, nlms>& numbers, const std::vector<S>& input,
                        const std::vector<S>& truth) {
        auto                 dut     = dut_of<S, P>(numbers);
        const std::size_t    blocks  = input.size() / k_block;
        const std::vector<S> desired = cn::convolve(input, truth);
        std::vector<double>  e(k_block);
        identified           result;
        double               err_energy = 0.0;
        double               des_energy = 0.0;
        for (std::size_t blk = 0; blk < blocks; ++blk) {
            step(dut, input, desired, blk * k_block, e);
            if (blk == 4) {
                result.early = cn::misalignment_db(truth, dut.path());
            }
            if (blk >= (3 * blocks) / 4) {
                for (std::size_t i = 0; i < k_block; ++i) {
                    const double des = static_cast<double>(desired[blk * k_block + i]);
                    err_energy += e[i] * e[i];
                    des_energy += des * des;
                }
            }
        }
        result.last = cn::misalignment_db(truth, dut.path());
        result.erle = 10.0 * std::log10(des_energy / err_energy);
        return result;
    }
#endif

#if CATENAE_TEST_CANCELLER_LONG // a long check: the M55's legs run it under QEMU
    // MuTap's claims 3 and 4: below -100 dB in double and -55 in float, nothing measured; catenae
    // measures -210.8 and -121.0 dB, ERLE 168.4 and 121.2 dB.
    // @relation(CAT-CANCELLER-022, scope=function)
    TYPED_TEST(canceller_nlms_formats, WhiteNoiseIdentificationConverges) {
        using sample     = TypeParam;
        const bool is_f  = std::is_same<sample, float>::value;
        const auto truth = cn::random_decaying_fir<sample>(256, 11);
        const auto input = cn::white_noise<sample>(400 * k_block, 22);
        const auto r     = identify<sample, 4>(cn::nlms_defaults<sample>(), input, truth);
        std::printf("[ canceller nlms ] white noise, %s: %.1f dB after block 4, %.1f at 400, ERLE %.1f dB\n",
                    name_of(is_f), r.early, r.last, r.erle);
        EXPECT_LT(r.last, is_f ? -55.0 : -100.0);
        EXPECT_LT(r.last, r.early - 20.0) << "no convergence trend";
        EXPECT_GT(r.erle, is_f ? 55.0 : 100.0);
    }
#endif

#if CATENAE_TEST_CANCELLER_LONG // a long check: the M55's legs run it under QEMU
    // MuTap's ColoredNoiseIdentificationConverges: a deep one-pole low-pass on the input; catenae
    // measures -294.3 dB in double and -120.1 in float.
    // @relation(CAT-CANCELLER-022, scope=function)
    TYPED_TEST(canceller_nlms_formats, ColoredNoiseIdentificationConverges) {
        using sample     = TypeParam;
        const bool is_f  = std::is_same<sample, float>::value;
        auto       input = cn::white_noise<sample>(1200 * k_block, 33);
        for (std::size_t i = 1; i < input.size(); ++i) {
            input[i] = static_cast<sample>(0.9 * static_cast<double>(input[i - 1]) + static_cast<double>(input[i]));
        }
        const auto truth = cn::random_decaying_fir<sample>(256, 44);
        const auto r     = identify<sample, 4>(cn::nlms_defaults<sample>(), input, truth);
        std::printf("[ canceller nlms ] coloured noise, %s: %.1f dB at 1200\n", name_of(is_f), r.last);
        EXPECT_LT(r.last, is_f ? -40.0 : -60.0);
    }
#endif

#if CATENAE_TEST_CANCELLER_LONG // a long check: the M55's legs run it under QEMU
    // MuTap's DelayedImpulsePathIsRecovered: a tap of 0.8 at 100 and nothing else; catenae's rest
    // is at -158.4 dB in double and -126.1 in float.
    // @relation(CAT-CANCELLER-022, scope=function)
    TYPED_TEST(canceller_nlms_formats, DelayedImpulsePathIsRecovered) {
        using sample = TypeParam;
        std::vector<sample> truth(256, sample(0));
        truth[100]       = sample(0.8);
        const auto input = cn::white_noise<sample>(300 * k_block, 55);
        const auto dut   = [&] {
            auto                      d = dut_of<sample, 4>(cn::nlms_defaults<sample>());
            const std::vector<sample> y = cn::convolve(input, truth);
            std::vector<double>       e(k_block);
            for (std::size_t blk = 0; blk < 300; ++blk) {
                step(d, input, y, blk * k_block, e);
            }
            return d.path();
        }();
        double residual = 0.0;
        for (std::size_t i = 0; i < dut.size(); ++i) {
            residual += i == 100 ? 0.0 : static_cast<double>(dut[i]) * static_cast<double>(dut[i]);
        }
        const double rest = 10.0 * std::log10(residual / 0.64);
        std::printf("[ canceller nlms ] the delayed impulse, %s: tap 100 at %.9f, the rest at %.1f dB\n",
                    name_of(std::is_same<sample, float>::value), static_cast<double>(dut[100]), rest);
        EXPECT_NEAR(static_cast<double>(dut[100]), 0.8, 1e-3);
        EXPECT_LT(rest, -60.0);
    }
#endif

#if CATENAE_TEST_CANCELLER_LONG // a long check: the M55's legs run it under QEMU
    // MuTap's UnconstrainedVariantConverges: about -22 dB after 400 blocks, where the constrained
    // filter is below -100; catenae measures -22.5 dB in either format.
    // @relation(CAT-CANCELLER-022, scope=function)
    TYPED_TEST(canceller_nlms_formats, UnconstrainedVariantConverges) {
        using sample     = TypeParam;
        auto n           = cn::nlms_defaults<sample>();
        n.constrained    = false;
        const auto truth = cn::random_decaying_fir<sample>(256, 66);
        const auto input = cn::white_noise<sample>(400 * k_block, 77);
        const auto r     = identify<sample, 4>(n, input, truth);
        std::printf("[ canceller nlms ] unconstrained, %s: %.1f dB after block 4, %.1f at 400\n",
                    name_of(std::is_same<sample, float>::value), r.early, r.last);
        EXPECT_LT(r.last, -15.0);
        EXPECT_LT(r.last, r.early - 10.0) << "no convergence trend";
    }
#endif

#if CATENAE_TEST_CANCELLER_LONG // a long check: the M55's legs run it under QEMU
    // MuTap's claim 5, FloatTracksDouble: both converge, and their paths agree to below -55 dB;
    // catenae's are -163.5 and -120.6 dB at 300, the paths -120.6 dB apart.
    // @relation(CAT-CANCELLER-023, scope=function)
    TEST(canceller_nlms, FloatTracksDouble) {
        // Each value by a cast: MSVC warns of a narrowing inside the library's own copy.
        const auto narrowed = [](const std::vector<double>& x) {
            std::vector<float> out(x.size());
            for (std::size_t i = 0; i < x.size(); ++i) {
                out[i] = static_cast<float>(x[i]);
            }
            return out;
        };
        const auto          truth64 = cn::random_decaying_fir<double>(256, 17);
        const auto          input64 = cn::white_noise<double>(300 * k_block, 18);
        const auto          truth32 = narrowed(truth64);
        const auto          input32 = narrowed(input64);
        const auto          r64     = identify<double, 4>(cn::nlms_defaults<double>(), input64, truth64);
        const auto          r32     = identify<float, 4>(cn::nlms_defaults<float>(), input32, truth32);
        auto                d64     = dut_of<double, 4>(cn::nlms_defaults<double>());
        auto                d32     = dut_of<float, 4>(cn::nlms_defaults<float>());
        const auto          y64     = cn::convolve(input64, truth64);
        const auto          y32     = cn::convolve(input32, truth32);
        std::vector<double> e(k_block);
        for (std::size_t blk = 0; blk < 300; ++blk) {
            step(d64, input64, y64, blk * k_block, e);
            step(d32, input32, y32, blk * k_block, e);
        }
        const double apart = cn::misalignment_db(d64.path(), d32.path());
        std::printf("[ canceller nlms ] float against double: %.1f and %.1f dB at 300, the paths %.1f dB apart\n",
                    r32.last, r64.last, apart);
        EXPECT_LT(r64.last, -100.0);
        EXPECT_LT(r32.last, -55.0);
        EXPECT_LT(apart, -55.0);
    }
#endif

    // ------------------------------------------------------------------------------ adaptation control

#if CATENAE_TEST_CANCELLER_LONG // a long check: the M55's legs run it under QEMU
    // MuTap's claims 18 to 20, IpcTracksEchoVsDoubleTalk: 0.64 while the error is all echo, 0.00
    // once converged, 0.02 under double talk; catenae's are 0.635, 0.000 and 0.015.
    // @relation(CAT-CANCELLER-024, scope=function)
    TEST(canceller_nlms, IpcTracksEchoVsDoubleTalk) {
        const auto path = cn::random_decaying_rir<double>(256, 5);
        auto       dut  = dut_of<double, 4>(cn::nlms_defaults<double>());
        const auto u    = cn::white_noise<double>(480 * k_block, 1);
        auto       d    = cn::convolve(u, path);
        const auto v    = cn::white_noise<double>(u.size(), 9);
        for (std::size_t i = 400 * k_block; i < d.size(); ++i) { // double talk: a strong independent near end
            d[i] += 3.0 * v[i];
        }
        std::vector<double> e(k_block);
        double              early = 0.0;
        double              conv  = 0.0;
        double              dt    = 0.0;
        for (std::size_t blk = 0; blk < 480; ++blk) {
            step(dut, u, d, blk * k_block, e);
            const double ipc = dut.reading().microphones[0].ipc;
            early += blk >= 15 && blk < 40 ? ipc : 0.0; // past the coherence's warm-up, about 14 blocks
            conv += blk >= 300 && blk < 400 ? ipc : 0.0;
            dt += blk >= 420 ? ipc : 0.0;
        }
        std::printf("[ canceller nlms ] the IPC: %.3f unconverged, %.3f converged, %.3f under double talk\n",
                    early / 25.0, conv / 100.0, dt / 60.0);
        EXPECT_GT(early / 25.0, 0.5) << "MuTap measured 0.64";
        EXPECT_LT(conv / 100.0, 0.1) << "MuTap measured 0.00";
        EXPECT_LT(dt / 60.0, 0.1) << "MuTap measured 0.02";
    }
#endif

#if CATENAE_TEST_CANCELLER_LONG // a long check: the M55's legs run it under QEMU
    // MuTap's claims 28 and 29, RelativeRegularizationIsScaleInvariant: -163 dB at 1e-5, 1 and 1e3
    // times the input's scale; a fixed epsilon of 1e-6 instead is -8 dB at 1e-5. catenae's are
    // -163.3 dB at each scale, and -165.6 and -7.9 dB.
    // @relation(CAT-CANCELLER-025, scope=function)
    TEST(canceller_nlms, RelativeRegularizationIsScaleInvariant) {
        const auto path     = cn::random_decaying_rir<double>(256, 5);
        const auto identify = [&](double scale, double relative, double absolute) {
            auto n                    = cn::nlms_defaults<double>();
            n.relative_regularization = relative;
            n.regularization          = absolute;
            auto u                    = cn::white_noise<double>(300 * k_block, 1);
            for (double& x : u) {
                x *= scale;
            }
            auto                dut = dut_of<double, 4>(n);
            const auto          d   = cn::convolve(u, path);
            std::vector<double> e(k_block);
            for (std::size_t blk = 0; blk < 300; ++blk) {
                step(dut, u, d, blk * k_block, e);
            }
            return cn::misalignment_db(path, dut.path());
        };
        const double small = identify(1e-5, 1e-2, 1e-12);
        const double unit  = identify(1.0, 1e-2, 1e-12);
        const double large = identify(1e3, 1e-2, 1e-12);
        const double fixed = identify(1.0, 0.0, 1e-6);
        const double quiet = identify(1e-5, 0.0, 1e-6);
        std::printf("[ canceller nlms ] relative regularization at 1e-5, 1 and 1e3: %.1f, %.1f and %.1f dB; a fixed "
                    "epsilon at 1 and 1e-5: %.1f and %.1f dB\n",
                    small, unit, large, fixed, quiet);
        EXPECT_LT(small, -60.0);
        EXPECT_LT(unit, -60.0);
        EXPECT_LT(large, -60.0);
        EXPECT_LT(fixed, -60.0);
        EXPECT_GT(quiet, -20.0) << "a fixed epsilon degrades at 1e-5";
    }
#endif

    // ------------------------------------------------------------------------------ the Kalman core against NLMS

#if CATENAE_TEST_CANCELLER_LONG // a long check: the M55's legs run it under QEMU
    // MuTap's claims 44 to 46, BeatsNlmsSpeedDepthTradeoffInNoise: at 0 dB SNR, -15.5 dB by block
    // 300 where NLMS at a step of 0.5 is -5.6 dB, as catenae's are; its header's -13.7 for a step
    // of 0.1, slow to start, which no test of MuTap's measured and catenae's does: -3.5 dB at block
    // 30 where the Kalman core is -6.3, and -13.6 at 300.
    // @relation(CAT-CANCELLER-026, scope=function)
    TEST(canceller_nlms, BeatsNlmsSpeedDepthTradeoffInNoise) {
        const auto truth = cn::random_decaying_rir<double>(256, 5);
        const auto input = cn::white_noise<double>(300 * k_block, 2);
        auto       d     = cn::convolve(input, truth);
        const auto noise = cn::white_noise<double>(300 * k_block, 77);
        for (std::size_t i = 0; i < d.size(); ++i) {
            d[i] += noise[i]; // 0 dB SNR against the unit-energy path
        }
        auto slow                                         = cn::nlms_defaults<double>();
        slow.step_size                                    = 0.1;
        auto                                       fast_d = dut_of<double, 4>(cn::nlms_defaults<double>());
        auto                                       slow_d = dut_of<double, 4>(slow);
        cn::canceller_dut<kalman_stage<double, 4>> kal_d(
            kalman_stage<double, 4>{kalman_stage<double, 4>::design_type::from_table(cn::kalman_defaults<double>())});
        std::vector<double> e(k_block);
        double              fast_30 = 0.0;
        double              slow_30 = 0.0;
        double              kal_30  = 0.0;
        for (std::size_t blk = 0; blk < 300; ++blk) {
            step(fast_d, input, d, blk * k_block, e);
            step(slow_d, input, d, blk * k_block, e);
            step(kal_d, input, d, blk * k_block, e);
            if (blk == 29) {
                fast_30 = cn::misalignment_db(truth, fast_d.path());
                slow_30 = cn::misalignment_db(truth, slow_d.path());
                kal_30  = cn::misalignment_db(truth, kal_d.path());
            }
        }
        const double fast    = cn::misalignment_db(truth, fast_d.path());
        const double slow_at = cn::misalignment_db(truth, slow_d.path());
        const double kal     = cn::misalignment_db(truth, kal_d.path());
        std::printf("[ canceller nlms ] at 0 dB SNR, blocks 30 and 300: Kalman %.1f and %.1f dB, NLMS at 0.5 %.1f "
                    "and %.1f, at 0.1 %.1f and %.1f\n",
                    kal_30, kal, fast_30, fast, slow_30, slow_at);
        EXPECT_LT(kal, -12.0) << "MuTap measured -15.5 dB";
        EXPECT_LT(kal, fast - 5.0) << "MuTap measured a gap of 9.9 dB";
        EXPECT_LT(kal_30, slow_30 - 2.0) << "the small step is slow to start: 2.8 dB behind at block 30";
        EXPECT_LT(slow_at, -12.0) << "and deep by 300: -13.6 dB, MuTap's header -13.7";
        EXPECT_LT(kal, slow_at);
    }
#endif

} // namespace
