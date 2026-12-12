/// @file battery.h
/// @brief What the canceller's batteries share: which checks a leg runs, a canceller's state and
/// workspace on the heap, its output over calls of any length, and MuTap's lines and their pins.
//
// Copyright 2026 Timothy Place
//
// A long check runs on the hosts and on the M55's two legs under QEMU, and MuTap's lines, the
// pins, on Hexagon too; the M4, M4F and M33 run the contracts and the short checks (the design's
// choice Q, and for Hexagon the maintainer's choice of 2026-12-11, the design's 12.3). A double pin
// holds where double arithmetic rounds correctly, so not on the 32-bit Arm legs, whose libgcc
// misrounds a subtraction MuTap's lines take (the design's choice P); every float pin and every
// limit holds on every leg that runs it. A pin holds on the own engines. Named, not internal, so
// that a battery that leaves one of these unused builds clean under every compiler's warnings.

#ifndef CATENAE_TESTS_SUPPORT_CANCELLERS_BATTERY_H
#define CATENAE_TESTS_SUPPORT_CANCELLERS_BATTERY_H

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "canceller_fingerprints.h"
#include "cancellers/fingerprint_corpus.h"
#include "catenae/canceller.h"
#include "catenae/residual_suppressor_design.h"
#include "catenae_test/fft_engines.h"
#include "catenae_test/harness.h"

#if !defined(CATENAE_TEST_EMULATED) || defined(__ARM_FEATURE_MVE)
#define CATENAE_TEST_CANCELLER_LONG 1
#else
#define CATENAE_TEST_CANCELLER_LONG 0
#endif

#if CATENAE_TEST_CANCELLER_LONG || !defined(__arm__)
#define CATENAE_TEST_CANCELLER_LINES 1
#else
#define CATENAE_TEST_CANCELLER_LINES 0
#endif

#if defined(__arm__)
#define CATENAE_TEST_CANCELLER_DOUBLE_PINS 0
#else
#define CATENAE_TEST_CANCELLER_DOUBLE_PINS 1
#endif

namespace catenae_test {

    namespace cancellers {

        /// MuTap's partitioned_fdkf at its defaults (fd_kalman.h at c6ce7a7), no rescue.
        template <typename S>
        catenae::canceller_numbers<S> kalman_defaults() {
            return {S(0.9995), S(0.9), S(1), S(1),  S(1e-12), S(0), S(0), S(0),     S(0), 0u, true,
                    true,      S(0.9), 20u,  S(16), S(0),     24u,  375u, S(0.999), S(2), 56u};
        }


        /// MuTap's aec_chain_preset at hop 256 and 48 kHz: its canceller and its chain's latch and
        /// rescues, as the oracle printed them; the narrowband guard in float alone.
        template <typename S>
        catenae::canceller_numbers<S> kalman_echo_256() {
            const bool f = std::is_same<S, float>::value;
            return {S(0.9998), S(0.9), S(10), S(1),   S(1e-12), S(0),  S(0),   S(0), f ? S(0.8) : S(0),
                    187u,      true,   true,  S(0.9), 20u,      S(16), S(0.5), 24u,  375u,
                    S(0.999),  S(2),   56u};
        }


        /// One of two values by the format.
        template <typename S>
        S pick(float f, double d) {
            return std::is_same<S, float>::value ? static_cast<S>(f) : static_cast<S>(d);
        }


        /// MuTap's suppressor at its echo preset, hop 256 and 48 kHz: the numbers the designer makes
        /// on x86-64 Linux, and those MuTap's lines ran. The guard's loss is 14 dB's, or none.
        template <typename S>
        catenae::residual_suppressor_numbers<S> suppressor_echo_256(bool guarded) {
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


        /// MuTap's partitioned_fdaf at its defaults (fdaf.h at c6ce7a7): a step of 0.5, an absolute
        /// regularization of 1e-12 and a relative one of 1e-2, no power smoothing, the coherence
        /// smoothed by 0.95, no IPC control and no transient gate.
        template <typename S>
        catenae::canceller_numbers<S, catenae::nlms> nlms_defaults() {
            return {true, true, S(0.5), S(1e-12), S(0), S(1e-2), S(0.95), false, S(0), S(0)};
        }


        /// A canceller's state and workspace on the heap, reset.
        template <typename C>
        struct memory {
            explicit memory(const C& c)
            : state(std::make_unique<typename C::state>())
            , workspace(std::make_unique<typename C::workspace>()) {
                c.reset(*state);
            }

            std::unique_ptr<typename C::state>     state;
            std::unique_ptr<typename C::workspace> workspace;
        };


        /// What a canceller's ports hold.
        template <typename C>
        using value_of = typename catenae::stage_traits<C>::input_port::value_type;


        /// Noise in [-1, 1) for a canceller's input, `values` of it.
        template <typename S>
        std::vector<S> noise(std::size_t values, std::uint32_t seed) {
            catenae_test::signal s(seed);
            std::vector<S>       v(values);
            for (S& x : v) {
                x = s.next<S>();
            }
            return v;
        }


        /// A canceller's output over `in`, in calls of `step` frames.
        template <typename C>
        std::vector<value_of<C>> run_in(const C& c, memory<C>& m, const std::vector<value_of<C>>& in,
                                        std::size_t step) {
            constexpr std::size_t    k_in  = catenae::stage_traits<C>::input_port::values_per_frame;
            constexpr std::size_t    k_out = catenae::stage_traits<C>::output_port::values_per_frame;
            std::vector<value_of<C>> out;
            std::vector<value_of<C>> o;
            const std::size_t        frames = in.size() / k_in;
            for (std::size_t at = 0; at < frames; at += step) {
                const std::size_t n = std::min(step, frames - at);
                o.assign(C::max_outputs_for(n) * k_out, value_of<C>{});
                const std::size_t w =
                    c.run(*m.state, *m.workspace, catenae::span<const value_of<C>>(in.data() + at * k_in, n * k_in),
                          catenae::span<value_of<C>>(o.data(), o.size()));
                out.insert(out.end(), o.begin(), o.begin() + static_cast<std::ptrdiff_t>(w * k_out));
            }
            return out;
        }


        /// Whether two values are the same bits.
        template <typename T>
        bool same_bits(const T& a, const T& b) {
            return std::memcmp(&a, &b, sizeof a) == 0;
        }


        /// A scene of the corpus through a canceller of one reference and one microphone: its
        /// pin over the residual and the estimate, hop by hop.
        template <typename C>
        std::uint64_t corpus_line(scene which, const C& c) {
            using sample              = value_of<C>;
            constexpr std::size_t hop = C::input_group;
            memory<C>             m(c);
            corpus_source<sample> src(which);
            fingerprint           fp;
            std::vector<sample>   in(2 * hop);
            std::vector<sample>   out(3 * hop);
            std::vector<sample>   e(hop);
            std::vector<sample>   est(hop);
            for (std::size_t blk = 0; blk < corpus_hops; ++blk) {
                src.generate(blk);
                for (std::size_t at = 0; at < corpus_hop; at += hop) {
                    for (std::size_t i = 0; i < hop; ++i) {
                        in[2 * i]     = src.x()[at + i];
                        in[2 * i + 1] = src.y()[at + i];
                    }
                    EXPECT_EQ(c.run(*m.state, *m.workspace, in, out), hop);
                    for (std::size_t i = 0; i < hop; ++i) {
                        e[i]   = out[3 * i + 1];
                        est[i] = out[3 * i + 2];
                    }
                    fp.mix(e.data(), hop);
                    fp.mix(est.data(), hop);
                }
            }
            return fp.value();
        }


        /// The corpus through a canceller of one reference and one microphone: its pin over the
        /// residual alone, as MuTap's committed `pem_afc` line hashes it.
        template <typename C>
        std::uint64_t residual_line(const C& c) {
            using sample              = value_of<C>;
            constexpr std::size_t hop = C::input_group;
            memory<C>             m(c);
            corpus_source<sample> src(scene::corpus);
            fingerprint           fp;
            std::vector<sample>   in(2 * hop);
            std::vector<sample>   out(3 * hop);
            std::vector<sample>   e(hop);
            for (std::size_t blk = 0; blk < corpus_hops; ++blk) {
                src.generate(blk);
                for (std::size_t at = 0; at < corpus_hop; at += hop) {
                    for (std::size_t i = 0; i < hop; ++i) {
                        in[2 * i]     = src.x()[at + i];
                        in[2 * i + 1] = src.y()[at + i];
                    }
                    EXPECT_EQ(c.run(*m.state, *m.workspace, in, out), hop);
                    for (std::size_t i = 0; i < hop; ++i) {
                        e[i] = out[3 * i + 1];
                    }
                    fp.mix(e.data(), hop);
                }
            }
            return fp.value();
        }


        /// A line against its pin, printed as a "[ pin canceller ]" line, held where the pin holds.
        template <typename S>
        void expect_pin(const canceller_pin& pin, std::uint64_t got) {
            const bool          is_float = std::is_same<S, float>::value;
            const std::uint64_t want     = is_float ? pin.in_float : pin.in_double;
            std::printf("[ pin canceller ] %s %s %016llx\n", pin.scene, is_float ? "float" : "double",
                        static_cast<unsigned long long>(got));
            const bool held = is_float ? (CATENAE_TEST_OWN_FFT_F32 != 0)
                                       : (CATENAE_TEST_OWN_FFT_F64 != 0 && CATENAE_TEST_CANCELLER_DOUBLE_PINS != 0);
            if (held) {
                EXPECT_EQ(got, want) << pin.scene;
            }
        }

    } // namespace cancellers

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CANCELLERS_BATTERY_H
