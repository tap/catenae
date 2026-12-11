/// @file test_iir_chain_reference.h
/// @brief The recursive cascades against their pins (CAT-IIR-HALFBAND-005, CAT-IIR-CASCADE-002):
/// down and up by 4, 8 and 16 and by 6, 12 and 24, both variants, run from rest over the
/// fingerprints' 480 frames and then flushed; the checks every profile's battery makes
/// (tests/test_iir_chain_reference_*.cpp, tests/test_iir_cascade_reference_*.cpp).
//
// Copyright 2026 Timothy Place
//
// The pins were recorded with a flush a stage at a time: each stage its window of zeros in turn,
// run through the stages after it. catenae's chain flushes by zeros at its input. The pins are
// checked against that rule run over catenae's own stages (stagewise, below); catenae's flush is
// then the zero-padded stream, which is the same frames wherever a stage's state is exactly zero after its
// window, and differs by its residue where one cycles: the near-linear stage at transparent and
// divisor 1 in floating point (its card), first in the cascades going up.
//
// A double flush runs to double's smallest normal: up by 16 at transparent writes 228,058 frames.
// So every run here is a stream, a buffer at a time, hashed and compared as it goes, which keeps a
// bare-metal leg's heap to a few buffers.
//
// A cascade with a stage by 3 prints its row as the pins' file writes one (the "[ pin by3 ]"
// lines), with the double fingerprint this build computes: the flushed one where the build
// flushes double's subnormals, else the gradual one. A pin that means to move is copied from there.

#ifndef CATENAE_TESTS_TEST_IIR_CHAIN_REFERENCE_H
#define CATENAE_TESTS_TEST_IIR_CHAIN_REFERENCE_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <limits>
#include <memory>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/iir_cascade.h"
#include "catenae/iir_halfband.h"
#include "iir_cascade_fingerprints.h"
#include "iir_chain_fingerprints.h"
#include "test_rational_chain_reference.h"

namespace catenae_test {

    namespace iir_chain_reference {

        namespace fp = catenae_test::iir_chain_fingerprints;
        namespace rr = catenae_test::rational_reference;
        namespace rc = catenae_test::rational_chain_reference;
        using catenae::iir_phase;

        /// Whether this build flushes double's subnormals (the host's flush-to-zero, where a control bit
        /// governs double): the double pins recorded under it, else those with it off, IEEE's gradual
        /// underflow, as the soft-float M4, double on the M4F and M33, and Hexagon compute.
        constexpr bool k_double_flushes = CATENAE_FLUSH_TO_ZERO != 0 && catenae::detail::k_subnormal_control<double>;

        /// The frames a stream takes from its input, or of zeros, at a time.
        constexpr std::size_t block = 64;

        inline bool is(const fp::row& r, iir_phase phase, bool up, std::size_t factor, std::size_t profile) {
            return r.phase == (phase == iir_phase::near_linear ? 1 : 0) && r.up == (up ? 1 : 0) && r.factor == factor
                   && r.profile == profile;
        }

        /// A cascade's row: the half-bands' by 4, 8 and 16, or one with a stage by 3.
        inline const fp::row* find(iir_phase phase, bool up, std::size_t factor, std::size_t profile) {
            for (const fp::row& r : fp::rows) {
                if (is(r, phase, up, factor, profile)) {
                    return &r;
                }
            }
            for (const fp::row& r : catenae_test::iir_cascade_fingerprints::rows) {
                if (is(r, phase, up, factor, profile)) {
                    return &r;
                }
            }
            return nullptr;
        }

        template <typename S, iir_phase Phase, std::size_t Factor, bool Up, typename Profile>
        using cascade = std::conditional_t<Up, catenae::iir_up_by<S, rr::channels, Factor, Profile, Phase>,
                                           catenae::iir_down_by<S, rr::channels, Factor, Profile, Phase>>;

        /// One stage from its state over x, its output.
        template <typename Stage, typename V>
        std::vector<V> stage_run(typename Stage::state& st, const std::vector<V>& x) {
            const Stage           s{};
            catenae::no_workspace ws{};
            std::vector<V>        y(Stage::outputs_for(st, x.size() / rr::channels) * rr::channels);
            const std::size_t     made =
                s.run(st, ws, catenae::span<const V>(x.data(), x.size()), catenae::span<V>(y.data(), y.size()));
            y.resize(made * rr::channels);
            return y;
        }

        /// The pins' flush over catenae's stages, a buffer at a time: the input through every stage, then
        /// each stage's tail of zeros in turn through the stages after it.
        template <typename V, typename... St>
        class stagewise {
          public:
            /// Appends the next buffer's frames to out; false once the flush is done.
            bool next(std::vector<V>& out) {
                if (m_phase > sizeof...(St)) {
                    return false;
                }
                if (m_phase == 0) {
                    const std::size_t    n = std::min(block, rc::frames - m_fed);
                    const std::vector<V> x(m_input.begin() + static_cast<std::ptrdiff_t>(m_fed * rr::channels),
                                           m_input.begin() + static_cast<std::ptrdiff_t>((m_fed + n) * rr::channels));
                    append(out, through<0>(x));
                    m_fed += n;
                    if (m_fed == rc::frames) {
                        start_flush(1);
                    }
                    return true;
                }
                const std::size_t n = std::min(block, m_left);
                append(out, zeros_through<0>(m_phase - 1, std::vector<V>(n * rr::channels, V{0})));
                m_left -= n;
                if (m_left == 0) {
                    start_flush(m_phase + 1);
                }
                return true;
            }

          private:
            using stages = std::tuple<St...>;
            std::tuple<std::unique_ptr<typename St::state>...> m_states{std::make_unique<typename St::state>()...};
            std::vector<V>                                     m_input = rr::input<V>(rc::frames);
            std::size_t                                        m_phase = 0; ///< 0 the input, i + 1 stage i's tail
            std::size_t                                        m_fed   = 0;
            std::size_t                                        m_left  = 0; ///< zeros left in this stage's tail

            static void append(std::vector<V>& out, const std::vector<V>& y) {
                out.insert(out.end(), y.begin(), y.end());
            }

            void start_flush(std::size_t phase) {
                m_phase = phase;
                while (m_phase <= sizeof...(St) && (m_left = tail_of<0>(m_phase - 1)) == 0) {
                    ++m_phase;
                }
            }

            template <std::size_t I>
            static std::size_t tail_of(std::size_t i) {
                if constexpr (I == sizeof...(St)) {
                    return 0;
                }
                else {
                    return i == I ? std::tuple_element_t<I, stages>::tail_frames() : tail_of<I + 1>(i);
                }
            }

            template <std::size_t I>
            std::vector<V> zeros_through(std::size_t i, std::vector<V> x) {
                if constexpr (I == sizeof...(St)) {
                    return x;
                }
                else {
                    return i == I ? through<I>(std::move(x)) : zeros_through<I + 1>(i, std::move(x));
                }
            }

            template <std::size_t I>
            std::vector<V> through(std::vector<V> x) {
                if constexpr (I == sizeof...(St)) {
                    return x;
                }
                else {
                    return through<I + 1>(stage_run<std::tuple_element_t<I, stages>>(*std::get<I>(m_states), x));
                }
            }
        };

        /// A chain's stages, flushed a stage at a time.
        template <typename V, typename Chain>
        struct stagewise_of;

        template <typename V, typename... St>
        struct stagewise_of<V, catenae::chain<St...>> {
            using type = stagewise<V, St...>;
        };

        /// A cascade's stages, as catenae's chain holds them (tests/test_iir_cascade.cpp pins which they
        /// are), flushed a stage at a time.
        template <typename S, iir_phase Phase, std::size_t Factor, bool Up, typename Profile>
        using by_stage = typename stagewise_of<catenae::storage_t<S>, cascade<S, Phase, Factor, Up, Profile>>::type;

        /// catenae's chain from rest over the input, then zeros: the zero-padded stream, `want` frames.
        template <typename Chain, typename V>
        class padded {
          public:
            explicit padded(std::size_t want)
            : m_want(want) {
                m_chain.reset(m_memory->state);
            }

            bool next(std::vector<V>& out) {
                if (m_made >= m_want) {
                    return false;
                }
                std::vector<V> x(block * rr::channels, V{0});
                for (std::size_t i = 0; m_fed + i < rc::frames && i < block; ++i) {
                    for (std::size_t c = 0; c < rr::channels; ++c) {
                        x[i * rr::channels + c] = m_input[(m_fed + i) * rr::channels + c];
                    }
                }
                std::vector<V>    y(m_chain.outputs_for(m_memory->state, block) * rr::channels);
                const std::size_t made = m_chain.process(*m_memory, catenae::span<const V>(x.data(), x.size()),
                                                         catenae::span<V>(y.data(), y.size()));
                const std::size_t take = std::min(made, m_want - m_made);
                out.insert(out.end(), y.begin(), y.begin() + static_cast<std::ptrdiff_t>(take * rr::channels));
                m_made += take;
                m_fed += block;
                return true;
            }

          private:
            const Chain                                m_chain{};
            std::unique_ptr<catenae::memory_of<Chain>> m_memory = std::make_unique<catenae::memory_of<Chain>>();
            std::vector<V>                             m_input  = rr::input<V>(rc::frames);
            std::size_t                                m_want;
            std::size_t                                m_made = 0;
            std::size_t                                m_fed  = 0;
        };

        /// A stream's FNV-1a-64, one sample word per step, and its frames.
        template <typename V, typename Stream>
        std::pair<std::uint64_t, std::size_t> hash_of(Stream& s) {
            using bits       = std::conditional_t<sizeof(V) == 8u, std::uint64_t,
                                                  std::conditional_t<sizeof(V) == 4u, std::uint32_t, std::uint16_t>>;
            std::uint64_t  h = 0xcbf29ce484222325u;
            std::size_t    n = 0;
            std::vector<V> out;
            while (s.next(out)) {
                for (const V x : out) {
                    bits b = 0;
                    std::memcpy(&b, &x, sizeof b);
                    h ^= b;
                    h *= 0x100000001b3u;
                }
                n += out.size();
                out.clear();
            }
            return {h, n / rr::channels};
        }

        /// Two streams side by side over their common length: the largest |a - b| and the largest |b|.
        template <typename A, typename B, typename SA, typename SB>
        std::pair<double, double> compare(SA& a, SB& b) {
            std::deque<A>  qa;
            std::deque<B>  qb;
            std::vector<A> va;
            std::vector<B> vb;
            double         gap    = 0.0;
            double         peak   = 0.0;
            bool           more_a = true;
            bool           more_b = true;
            while (true) {
                if (qa.empty() && more_a) {
                    more_a = a.next(va);
                    qa.insert(qa.end(), va.begin(), va.end());
                    va.clear();
                }
                if (qb.empty() && more_b) {
                    more_b = b.next(vb);
                    qb.insert(qb.end(), vb.begin(), vb.end());
                    vb.clear();
                }
                if ((qa.empty() && !more_a) || (qb.empty() && !more_b)) {
                    return {gap, peak};
                }
                while (!qa.empty() && !qb.empty()) {
                    const auto x = static_cast<double>(qa.front());
                    const auto y = static_cast<double>(qb.front());
                    gap          = std::max(gap, std::fabs(x - y));
                    peak         = std::max(peak, std::fabs(y));
                    qa.pop_front();
                    qb.pop_front();
                }
            }
        }

        /// A value printf takes as %u or %x on every leg.
        template <typename T>
        unsigned printable(T x) {
            return static_cast<unsigned>(x);
        }

        /// One cascade's checks: flushed a stage at a time, double, Q15 and Q31 are the pinned run and flush
        /// bit for bit and Q4.27 Q31's words; catenae's own flush, the zero-padded stream, is those
        /// frames bit for bit, but within the stated residue where a stage cycles; float is within
        /// `float_bound` of the peak from double; its nominal latency is the pinned one, and its
        /// deviation, the stages' summed, bounds the pinned one.
        template <iir_phase Phase, std::size_t Factor, bool Up, typename Profile>
        void check(std::size_t profile, double float_bound, double& worst) {
            using hashed             = std::pair<std::uint64_t, std::size_t>;
            using q15_chain          = cascade<catenae::q15, Phase, Factor, Up, Profile>;
            using d_chain            = cascade<double, Phase, Factor, Up, Profile>;
            const std::size_t factor = Factor; // a variable: a cast of the constant is useless where size_t is unsigned
            const char*       what   = Phase == iir_phase::near_linear ? "near-linear" : "nonlinear";
            const char*       way    = Up ? "up" : "down";
            const bool        cycles = Phase == iir_phase::near_linear && Profile::attenuation_db == 120;
            hashed            a;
            hashed            b;
            hashed            c;
            hashed            h;
            {
                by_stage<catenae::q15, Phase, Factor, Up, Profile> s;
                a = hash_of<std::int16_t>(s);
            }
            {
                by_stage<catenae::q31, Phase, Factor, Up, Profile> s;
                b = hash_of<std::int32_t>(s);
            }
            {
                by_stage<catenae::q4_27, Phase, Factor, Up, Profile> s;
                c = hash_of<std::int32_t>(s);
            }
            {
                by_stage<double, Phase, Factor, Up, Profile> s;
                h = hash_of<double>(s);
            }
            const catenae::stage_latency l = d_chain{}.latency();
#if !defined(CATENAE_TEST_EMULATED)
            // A hosted leg alone prints the row: newlib's printf on the bare-metal legs parses no %a.
            if (factor % 3 == 0) {
                std::printf(
                    "[ pin by3 ] {%d, %d, %u, %u, %u, %u, %u, %a, %a, %s = 0x%08x%08xu, q15 = 0x%08x%08xu, "
                    "q31 = 0x%08x%08xu},\n",
                    Phase == iir_phase::near_linear ? 1 : 0, Up ? 1 : 0, printable(factor), printable(profile),
                    printable(h.second), printable(a.second), printable(b.second), static_cast<double>(l.nominal),
                    static_cast<double>(l.deviation), k_double_flushes ? "f64" : "f64_gradual",
                    printable(h.first >> 32), printable(h.first & 0xffffffffu), printable(a.first >> 32),
                    printable(a.first & 0xffffffffu), printable(b.first >> 32), printable(b.first & 0xffffffffu));
            }
#endif
            const fp::row* pin = find(Phase, Up, Factor, profile);
            ASSERT_NE(pin, nullptr) << what << " " << way << " by " << Factor;
            {
                const std::vector<std::int16_t> q   = rc::padded<q15_chain, std::int16_t>(pin->frames_q15);
                const std::vector<std::int16_t> own = rc::flushed<q15_chain, std::int16_t>();
                const std::size_t               n   = std::min(own.size(), q.size());
                EXPECT_EQ(a.second, pin->frames_q15) << what << " " << way << " by " << Factor;
                EXPECT_EQ(a.first, pin->q15) << what << " " << way << " by " << Factor << " in Q15";
                EXPECT_EQ(rr::fingerprint(q), pin->q15)
                    << what << " " << way << " by " << Factor << ": Q15's padded stream";
                EXPECT_EQ(std::memcmp(own.data(), q.data(), n * sizeof(std::int16_t)), 0)
                    << what << " " << way << " by " << Factor << "'s flush";
            }
            {
                padded<cascade<catenae::q31, Phase, Factor, Up, Profile>, std::int32_t> p(pin->frames_q31);
                EXPECT_EQ(b.second, pin->frames_q31) << what << " " << way << " by " << Factor;
                EXPECT_EQ(b.first, pin->q31) << what << " " << way << " by " << Factor << " in Q31";
                EXPECT_EQ(c.first, pin->q31) << what << " " << way << " by " << Factor << " in Q4.27";
                EXPECT_EQ(hash_of<std::int32_t>(p).first, pin->q31)
                    << what << " " << way << " by " << Factor << ": Q31's padded stream";
            }
            EXPECT_EQ(h.second, pin->frames_f64) << what << " " << way << " by " << Factor;
            EXPECT_EQ(h.first, k_double_flushes ? pin->f64 : pin->f64_gradual)
                << what << " " << way << " by " << Factor << " in double";
            if (cycles || !k_double_flushes) {
                // A stage's residue after its window, a cycle under flush-to-zero or subnormals without
                // it, runs on through the later stages under zero padding and not under a flush a stage at a time.
                by_stage<double, Phase, Factor, Up, Profile> s;
                padded<d_chain, double>                      p(pin->frames_f64);
                const double                                 gap = compare<double, double>(p, s).first;
                EXPECT_LE(gap, 8.0 * std::numeric_limits<double>::min())
                    << what << " " << way << " by " << Factor << ": the residue";
                if (gap > 0.0) {
                    std::printf("[ residue ] %s %s by %u at profile %u: padded and stagewise within %.3g\n", what, way,
                                static_cast<unsigned>(factor), static_cast<unsigned>(profile), gap);
                }
            }
            else {
                padded<d_chain, double> p(pin->frames_f64);
                EXPECT_EQ(hash_of<double>(p).first, pin->f64)
                    << what << " " << way << " by " << Factor << ": double's padded stream";
            }
            padded<cascade<float, Phase, Factor, Up, Profile>, float> f(pin->frames_f64);
            padded<d_chain, double>                                   d(pin->frames_f64);
            const std::pair<double, double>                           fd = compare<float, double>(f, d);
            const double                                              e  = fd.first / fd.second;
            EXPECT_LE(e, float_bound) << what << " " << way << " by " << Factor << " in float";
            worst = e > worst ? e : worst;
            EXPECT_NEAR(l.nominal, pin->nominal, 1e-6 * pin->nominal) << what << " " << way << " by " << Factor;
            EXPECT_GE(l.deviation, pin->deviation * (1.0 - 1e-6)) << what << " " << way << " by " << Factor;
            std::printf("[ floor ] %s %s by %u at profile %u: float within %.3g of the peak from double\n", what, way,
                        static_cast<unsigned>(factor), static_cast<unsigned>(profile), e);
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

        /// The cascades with a stage by 3 at a profile, in one variant.
        template <iir_phase Phase, typename Profile>
        void check_profile_by3(std::size_t profile, double float_bound) {
            double worst = 0.0;
            check<Phase, 6, false, Profile>(profile, float_bound, worst);
            check<Phase, 12, false, Profile>(profile, float_bound, worst);
            check<Phase, 24, false, Profile>(profile, float_bound, worst);
            check<Phase, 6, true, Profile>(profile, float_bound, worst);
            check<Phase, 12, true, Profile>(profile, float_bound, worst);
            check<Phase, 24, true, Profile>(profile, float_bound, worst);
            std::printf("[ floor ] profile %u, by 6, 12 and 24: float's largest %.3g\n", static_cast<unsigned>(profile),
                        worst);
        }

    } // namespace iir_chain_reference

} // namespace catenae_test

#endif // CATENAE_TESTS_TEST_IIR_CHAIN_REFERENCE_H
