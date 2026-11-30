// Copyright 2026 Timothy Place and the catenae contributors
//
// The fingerprints C7 checks rational's stages against (PLAN.md section 10, C7): SampleRateTap's
// own rational stage, run here on a fixed input in double, Q15 and Q31, each output hashed with
// FNV-1a-64. catenae has no submodules (D3) and SampleRateTap is C++20, so this program is not
// part of any catenae build: it is built and run out of tree, against SampleRateTap at 4496888
// with DspTap at its submodule pin, 4b30a02, and its output is committed as
// tests/support/rational_fingerprints.h. Run it on the hosted Linux leg's toolchain (GCC 13,
// glibc), whose sine the designs were made with, at contraction off, with SampleRateTap's
// rational headers and DspTap's on the include path:
//
//   git -C DspTap worktree add ../dsptap-4b30a02 4b30a02
//   g++-13 -std=c++20 -O2 -DNDEBUG -ffp-contract=off -I SampleRateTap/rational/include
//          -I dsptap-4b30a02/include tools/reference/srt_rational_fingerprints.cpp -o fingerprints
//   ./fingerprints stages > tests/support/rational_fingerprints.h
//   ./fingerprints chains > tests/support/rational_chain_fingerprints.h
//   ./fingerprints iir > tests/support/iir_fingerprints.h
//   ./fingerprints iir_chains > tests/support/iir_chain_fingerprints.h
//   ./fingerprints guard > tests/support/guard_band_fingerprints.h
//
// The input is tests/test_rational_reference.h's: two channels of 240 frames from xorshift32,
// interleaved, at half of full scale; in double each value a multiple of 2^-24, so float holds it
// exactly. Each stage runs from rest in one call of process(), at its profile's design divisor 1.
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <type_traits>
#include <vector>

#include "tap/sr/rational/chain.h"
#include "tap/sr/rational/guard_band.h"
#include "tap/sr/rational/iir_chain.h"
#include "tap/sr/rational/iir_stage.h"
#include "tap/sr/rational/stage.h"

#if defined(__x86_64__) || defined(_M_X64)
#include <xmmintrin.h>
#endif

namespace {

    namespace rt = tap::sr::rational;

    constexpr std::size_t k_frames       = 240; // a stage's input
    constexpr std::size_t k_chain_frames = 480; // a chain's
    constexpr std::size_t k_channels     = 2;

    /// FNV-1a-64 over the output, one sample word per step (tests/test_fft.cpp's fold).
    template <typename S>
    std::uint64_t fnv1a64(const S* data, std::size_t count) {
        using bits      = std::conditional_t<sizeof(S) == 8u, std::uint64_t,
                                             std::conditional_t<sizeof(S) == 4u, std::uint32_t, std::uint16_t>>;
        std::uint64_t h = 0xcbf29ce484222325u;
        for (std::size_t i = 0; i < count; ++i) {
            bits b = 0;
            std::memcpy(&b, &data[i], sizeof b);
            h ^= b;
            h *= 0x100000001b3u;
        }
        return h;
    }

    std::uint32_t next(std::uint32_t& s) {
        s ^= s << 13u;
        s ^= s >> 17u;
        s ^= s << 5u;
        return s;
    }

    template <typename S>
    std::vector<S> input(std::size_t frames) {
        std::vector<S> v(frames * k_channels);
        std::uint32_t  s = 0x2545F491u;
        for (S& x : v) {
            const std::uint32_t r = next(s);
            if constexpr (std::is_same_v<S, double>) {
                x = static_cast<double>(static_cast<std::int32_t>(r >> 8u) - (1 << 23)) / 16777216.0;
            }
            else if constexpr (std::is_same_v<S, std::int32_t>) {
                x = static_cast<std::int32_t>(r >> 1u) - (1 << 30);
            }
            else {
                x = static_cast<std::int16_t>(static_cast<std::int32_t>(r >> 17u) - (1 << 14));
            }
        }
        return v;
    }

    struct result {
        std::uint64_t hash;
        std::size_t   frames;
    };

    template <typename S, typename R>
    result run(const rt::profile& p) {
        rt::basic_stage<S, k_channels, R> stage(p);
        const std::vector<S>              in = input<S>(k_frames);
        std::vector<S>                    out(stage.outputs_for(k_frames) * k_channels);
        const std::size_t                 n = stage.process(in.data(), k_frames, out.data());
        return {fnv1a64(out.data(), n * k_channels), n};
    }

    template <typename R>
    void row(std::size_t profile_index, const rt::profile& p) {
        const result d = run<double, R>(p);
        const result a = run<std::int16_t, R>(p);
        const result b = run<std::int32_t, R>(p);
        if (a.frames != d.frames || b.frames != d.frames) {
            std::fprintf(stderr, "the formats wrote different counts\n");
        }
        std::printf("            {%u, %u, %zu, %zu, 0x%016llxu, 0x%016llxu, 0x%016llxu},\n",
                    static_cast<unsigned>(R::k_up), static_cast<unsigned>(R::k_down), profile_index, d.frames,
                    static_cast<unsigned long long>(d.hash), static_cast<unsigned long long>(a.hash),
                    static_cast<unsigned long long>(b.hash));
    }

    void profile_rows(std::size_t name, const rt::profile& p) {
        row<rt::up2>(name, p);
        row<rt::down2>(name, p);
        row<rt::up3>(name, p);
        row<rt::down3>(name, p);
        row<rt::up4>(name, p);
        row<rt::down4>(name, p);
        row<rt::up6>(name, p);
        row<rt::down6>(name, p);
        row<rt::up8>(name, p);
        row<rt::down8>(name, p);
        row<rt::ratio3over2>(name, p);
        row<rt::ratio2over3>(name, p);
        row<rt::ratio4over3>(name, p);
        row<rt::ratio3over4>(name, p);
        row<rt::ratio8over3>(name, p);
        row<rt::ratio3over8>(name, p);
    }

    /// A chain from rest over k_chain_frames of the input in one call of process(), then its flush.
    template <typename S, typename C>
    result run_chain(const rt::profile& p) {
        C                    chain(p);
        const std::vector<S> in = input<S>(k_chain_frames);
        std::vector<S>       out(chain.outputs_for(k_chain_frames) * k_channels);
        const std::size_t    n = chain.process(in.data(), k_chain_frames, out.data());
        out.resize((n + chain.flush_output_frames()) * k_channels);
        const std::size_t f = chain.flush(out.data() + n * k_channels);
        return {fnv1a64(out.data(), (n + f) * k_channels), n + f};
    }

    template <template <typename, std::size_t> class C>
    void chain_row(const char* name, std::size_t profile_index, const rt::profile& p) {
        const result d = run_chain<double, C<double, k_channels>>(p);
        const result a = run_chain<std::int16_t, C<std::int16_t, k_channels>>(p);
        const result b = run_chain<std::int32_t, C<std::int32_t, k_channels>>(p);
        if (a.frames != d.frames || b.frames != d.frames) {
            std::fprintf(stderr, "the formats wrote different counts\n");
        }
        std::printf("            {\"%s\", %zu, %zu, 0x%016llxu, 0x%016llxu, 0x%016llxu},\n", name, profile_index,
                    d.frames, static_cast<unsigned long long>(d.hash), static_cast<unsigned long long>(a.hash),
                    static_cast<unsigned long long>(b.hash));
    }

    void chain_rows(std::size_t profile_index, const rt::profile& p) {
#define CATENAE_CHAIN_ROW(name) chain_row<rt::name>(#name, profile_index, p)
        CATENAE_CHAIN_ROW(up2_ratio3over2);
        CATENAE_CHAIN_ROW(up2_up2);
        CATENAE_CHAIN_ROW(up2_up3);
        CATENAE_CHAIN_ROW(up2_up4);
        CATENAE_CHAIN_ROW(up3_up4);
        CATENAE_CHAIN_ROW(up2_up6);
        CATENAE_CHAIN_ROW(up2_up4_up2);
        CATENAE_CHAIN_ROW(up2_up8);
        CATENAE_CHAIN_ROW(up2_up3_up4);
        CATENAE_CHAIN_ROW(up2_up4_up4);
        CATENAE_CHAIN_ROW(up3_up4_up4);
        CATENAE_CHAIN_ROW(up2_up6_up4);
        CATENAE_CHAIN_ROW(up2_ratio4over3);
        CATENAE_CHAIN_ROW(ratio3over4_down2);
        CATENAE_CHAIN_ROW(down2_down2);
        CATENAE_CHAIN_ROW(down3_down2);
        CATENAE_CHAIN_ROW(down4_down2);
        CATENAE_CHAIN_ROW(down4_down3);
        CATENAE_CHAIN_ROW(down6_down2);
        CATENAE_CHAIN_ROW(down2_down4_down2);
        CATENAE_CHAIN_ROW(down8_down2);
        CATENAE_CHAIN_ROW(down4_down3_down2);
        CATENAE_CHAIN_ROW(down4_down4_down2);
        CATENAE_CHAIN_ROW(down4_down4_down3);
        CATENAE_CHAIN_ROW(down4_down6_down2);
#undef CATENAE_CHAIN_ROW
    }

    /// tests/support/rational_chain_fingerprints.h.
    void print_chains() {
        std::printf("%s", R"(/// @file rational_chain_fingerprints.h
/// @brief SampleRateTap's named chains, fingerprinted (tests/test_rational_chain_reference.h,
/// CAT-RATIONAL-CHAIN-003).
// Copyright 2026 Timothy Place and the catenae contributors
//
// Generated by tools/reference/srt_rational_fingerprints.cpp chains, out of tree, against
// SampleRateTap at 4496888 with DspTap at 4b30a02 (GCC 13, glibc 2.39, x86-64, contraction off);
// never edited by hand. Each row is one of the 25 named chains at a profile, run from rest over
// 480 frames of the input the generator and the battery share in one call of process(), then
// flushed: the frames it wrote and FNV-1a-64 of them in double, Q15 and Q31, one sample word per
// step. Its flush is the zero-padded stream's prefix (DspTap's chain.h).
#ifndef CATENAE_TESTS_SUPPORT_RATIONAL_CHAIN_FINGERPRINTS_H
#define CATENAE_TESTS_SUPPORT_RATIONAL_CHAIN_FINGERPRINTS_H

#include <cstddef>
#include <cstdint>

namespace catenae_test {
    namespace rational_chain_fingerprints {

        /// One chain's pins.
        struct row {
            const char*   name;    ///< the chain's name
            std::size_t   profile; ///< 0 super_economy, 1 economy, 2 balanced, 3 transparent
            std::size_t   frames;  ///< the frames process() and flush() wrote
            std::uint64_t f64;     ///< FNV-1a-64 of its double output
            std::uint64_t q15;     ///< of its Q15 output
            std::uint64_t q31;     ///< of its Q31 output
        };

        /// The 25 chains at each profile in turn.
        constexpr row rows[100] = {
)");
        chain_rows(0, rt::profile::super_economy());
        chain_rows(1, rt::profile::economy());
        chain_rows(2, rt::profile::balanced());
        chain_rows(3, rt::profile::transparent());
        std::printf("%s", R"(        };

    } // namespace rational_chain_fingerprints
} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_RATIONAL_CHAIN_FINGERPRINTS_H
)");
    }

    // ---- The recursive stages, their cascades and the guard band filter (C7's third part) ----
    //
    // Run under the host's flush-to-zero, as SampleRateTap's recursive battery and catenae's are
    // (MXCSR's FTZ and DAZ): each from rest over the input in one call of process(), then flushed,
    // the hash over both. Beside the hashes, SampleRateTap's own numbers for each: the window in
    // float, double, Q15 and Q31, and the nominal latency and its deviation, in double.

    void flush_to_zero() {
#if defined(__x86_64__) || defined(_M_X64)
        _mm_setcsr(_mm_getcsr() | 0x8040u);
#endif
    }

    /// Runs f with flush-to-zero off, IEEE's gradual underflow, as a target computes where no
    /// control bit governs double (the soft-float M4, double on the M4F and M33, Hexagon).
    template <typename F>
    auto gradually(F f) {
#if defined(__x86_64__) || defined(_M_X64)
        const unsigned saved = _mm_getcsr();
        _mm_setcsr(saved & ~0x8040u);
        const auto r = f();
        _mm_setcsr(saved);
        return r;
#else
        return f();
#endif
    }

    /// A stage or cascade from rest over `frames` of the input, then its flush.
    template <typename S, typename T, typename... A>
    result run_flushed(std::size_t frames, const A&... args) {
        T                    t(args...);
        const std::vector<S> in = input<S>(frames);
        std::vector<S>       out(t.outputs_for(frames) * k_channels);
        const std::size_t    n = t.process(in.data(), frames, out.data());
        out.resize((n + t.flush_output_frames()) * k_channels);
        const std::size_t f = t.flush(out.data() + n * k_channels);
        return {fnv1a64(out.data(), (n + f) * k_channels), n + f};
    }

    template <typename S, rt::rational_ratio R, rt::iir_phase P>
    using iir_at = rt::basic_iir_stage<S, k_channels, R, P>;

    template <rt::rational_ratio R, rt::iir_phase P>
    void iir_row(std::size_t profile_index, const rt::profile& named, std::size_t divisor) {
        const rt::profile p = named.relaxed({divisor, 1});
        const result      d = run_flushed<double, iir_at<double, R, P>>(k_frames, p);
        const result      g = gradually([&p] { return run_flushed<double, iir_at<double, R, P>>(k_frames, p); });
        const result      a = run_flushed<std::int16_t, iir_at<std::int16_t, R, P>>(k_frames, p);
        const result      b = run_flushed<std::int32_t, iir_at<std::int32_t, R, P>>(k_frames, p);
        const iir_at<float, R, P>        f32(p);
        const iir_at<double, R, P>       f64(p);
        const iir_at<std::int16_t, R, P> q15(p);
        const iir_at<std::int32_t, R, P> q31(p);
        std::printf("            {%d, %u, %u, %zu, %zu, %zu, %zu, %zu, %zu, %zu, %zu, %a, %a, 0x%016llxu, 0x%016llxu, "
                    "0x%016llxu, 0x%016llxu},\n",
                    P == rt::iir_phase::near_linear ? 1 : 0, static_cast<unsigned>(R::k_up),
                    static_cast<unsigned>(R::k_down), profile_index, divisor, f64.outputs_for(k_frames), d.frames,
                    f32.window_frames(), f64.window_frames(), q15.window_frames(), q31.window_frames(),
                    f64.nominal_latency_output_frames(), f64.latency_deviation_output_frames(),
                    static_cast<unsigned long long>(d.hash), static_cast<unsigned long long>(g.hash),
                    static_cast<unsigned long long>(a.hash), static_cast<unsigned long long>(b.hash));
    }

    template <rt::iir_phase P>
    void iir_rows(std::size_t profile_index, const rt::profile& named) {
        for (const std::size_t d : {1u, 2u, 4u, 8u}) {
            iir_row<rt::up2, P>(profile_index, named, d);
            iir_row<rt::down2, P>(profile_index, named, d);
        }
    }

    /// tests/support/iir_fingerprints.h.
    void print_iir() {
        std::printf("%s", R"(/// @file iir_fingerprints.h
/// @brief SampleRateTap's recursive stages by 2, fingerprinted (tests/test_iir_reference.h).
// Copyright 2026 Timothy Place and the catenae contributors
//
// Generated by tools/reference/srt_rational_fingerprints.cpp iir, out of tree, against
// SampleRateTap at 4496888 with DspTap at 4b30a02 (GCC 13, glibc 2.39, x86-64, contraction off,
// flush-to-zero on); never edited by hand. Each row is basic_iir_stage by 2 in one variant at a
// profile relaxed to a design divisor, run from rest over the input the generator and the
// battery share in one call of process(), then flushed: FNV-1a-64 of what both wrote in double,
// Q15 and Q31, one sample word per step, and SampleRateTap's own numbers for it.
#ifndef CATENAE_TESTS_SUPPORT_IIR_FINGERPRINTS_H
#define CATENAE_TESTS_SUPPORT_IIR_FINGERPRINTS_H

#include <cstddef>
#include <cstdint>

namespace catenae_test {
    namespace iir_fingerprints {

        /// One stage's pins.
        struct row {
            int           phase;     ///< 0 nonlinear, 1 near-linear
            std::uint32_t up;        ///< L
            std::uint32_t down;      ///< M
            std::size_t   profile;   ///< 0 super_economy, 1 economy, 2 balanced, 3 transparent
            std::size_t   divisor;   ///< the design divisor
            std::size_t   processed; ///< the frames process() wrote
            std::size_t   frames;    ///< with the flush's, in double
            std::size_t   window_f32; ///< window_frames() in float
            std::size_t   window_f64; ///< in double
            std::size_t   window_q15; ///< in Q15
            std::size_t   window_q31; ///< in Q31
            double        nominal;   ///< nominal_latency_output_frames()
            double        deviation; ///< latency_deviation_output_frames()
            std::uint64_t f64;       ///< FNV-1a-64 of its double output, the flush's included
            std::uint64_t f64_gradual; ///< the same with flush-to-zero off, IEEE's gradual underflow
            std::uint64_t q15;       ///< of its Q15 output
            std::uint64_t q31;       ///< of its Q31 output
        };

        /// Each variant, each profile, each divisor, up then down.
        constexpr row rows[64] = {
)");
        const rt::profile named[4] = {rt::profile::super_economy(), rt::profile::economy(), rt::profile::balanced(),
                                      rt::profile::transparent()};
        for (std::size_t i = 0; i < 4; ++i) {
            iir_rows<rt::iir_phase::nonlinear>(i, named[i]);
        }
        for (std::size_t i = 0; i < 4; ++i) {
            iir_rows<rt::iir_phase::near_linear>(i, named[i]);
        }
        std::printf("%s", R"(        };

    } // namespace iir_fingerprints
} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_IIR_FINGERPRINTS_H
)");
    }

    template <typename S, rt::iir_phase P, std::size_t D, bool Up>
    using cascade_at = rt::basic_iir_cascade<S, k_channels, P, D, Up>;

    template <rt::iir_phase P, std::size_t D, bool Up>
    void iir_chain_row(std::size_t profile_index, const rt::profile& p) {
        const result d = run_flushed<double, cascade_at<double, P, D, Up>>(k_chain_frames, p);
        const result g =
            gradually([&p] { return run_flushed<double, cascade_at<double, P, D, Up>>(k_chain_frames, p); });
        const result a = run_flushed<std::int16_t, cascade_at<std::int16_t, P, D, Up>>(k_chain_frames, p);
        const result b = run_flushed<std::int32_t, cascade_at<std::int32_t, P, D, Up>>(k_chain_frames, p);
        const cascade_at<double, P, D, Up> f64(p);
        std::printf("            {%d, %d, %zu, %zu, %zu, %zu, %zu, %zu, %a, %a, 0x%016llxu, 0x%016llxu, 0x%016llxu, "
                    "0x%016llxu},\n",
                    P == rt::iir_phase::near_linear ? 1 : 0, Up ? 1 : 0, D, profile_index, d.frames, g.frames, a.frames,
                    b.frames, f64.nominal_latency_output_frames(), f64.latency_deviation_output_frames(),
                    static_cast<unsigned long long>(d.hash), static_cast<unsigned long long>(g.hash),
                    static_cast<unsigned long long>(a.hash), static_cast<unsigned long long>(b.hash));
    }

    template <rt::iir_phase P>
    void iir_chain_rows(std::size_t profile_index, const rt::profile& p) {
        iir_chain_row<P, 4, false>(profile_index, p);
        iir_chain_row<P, 8, false>(profile_index, p);
        iir_chain_row<P, 16, false>(profile_index, p);
        iir_chain_row<P, 4, true>(profile_index, p);
        iir_chain_row<P, 8, true>(profile_index, p);
        iir_chain_row<P, 16, true>(profile_index, p);
    }

    /// tests/support/iir_chain_fingerprints.h.
    void print_iir_chains() {
        std::printf("%s", R"(/// @file iir_chain_fingerprints.h
/// @brief SampleRateTap's recursive cascades by 4, 8 and 16, fingerprinted
/// (tests/test_iir_chain_reference.h).
// Copyright 2026 Timothy Place and the catenae contributors
//
// Generated by tools/reference/srt_rational_fingerprints.cpp iir_chains, out of tree, against
// SampleRateTap at 4496888 with DspTap at 4b30a02 (GCC 13, glibc 2.39, x86-64, contraction off,
// flush-to-zero on); never edited by hand. Each row is iir_down_by or iir_up_by in one variant at
// a profile, each stage relaxed to its divisor, run from rest over 480 frames of the shared input
// in one call of process(), then flushed by DspTap's chain (each stage its window in turn):
// FNV-1a-64 of what both wrote in double, Q15 and Q31, and SampleRateTap's nominal latency.
#ifndef CATENAE_TESTS_SUPPORT_IIR_CHAIN_FINGERPRINTS_H
#define CATENAE_TESTS_SUPPORT_IIR_CHAIN_FINGERPRINTS_H

#include <cstddef>
#include <cstdint>

namespace catenae_test {
    namespace iir_chain_fingerprints {

        /// One cascade's pins.
        struct row {
            int           phase;     ///< 0 nonlinear, 1 near-linear
            int           up;        ///< 1 up by the factor, 0 down
            std::size_t   factor;    ///< 4, 8 or 16
            std::size_t   profile;   ///< 0 super_economy, 1 economy, 2 balanced, 3 transparent
            std::size_t   frames_f64; ///< process() and flush() wrote in double
            std::size_t   frames_f64_gradual; ///< with flush-to-zero off: the same frames
            std::size_t   frames_q15; ///< in Q15
            std::size_t   frames_q31; ///< in Q31
            double        nominal;   ///< nominal_latency_output_frames()
            double        deviation; ///< latency_deviation_output_frames()
            std::uint64_t f64;       ///< FNV-1a-64 of its double output, the flush's included
            std::uint64_t f64_gradual; ///< the same with flush-to-zero off, IEEE's gradual underflow
            std::uint64_t q15;       ///< of its Q15 output
            std::uint64_t q31;       ///< of its Q31 output
        };

        /// Each variant, each profile, down by 4, 8, 16 then up.
        constexpr row rows[48] = {
)");
        const rt::profile named[4] = {rt::profile::super_economy(), rt::profile::economy(), rt::profile::balanced(),
                                      rt::profile::transparent()};
        for (std::size_t i = 0; i < 4; ++i) {
            iir_chain_rows<rt::iir_phase::nonlinear>(i, named[i]);
        }
        for (std::size_t i = 0; i < 4; ++i) {
            iir_chain_rows<rt::iir_phase::near_linear>(i, named[i]);
        }
        std::printf("%s", R"(        };

    } // namespace iir_chain_fingerprints
} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_IIR_CHAIN_FINGERPRINTS_H
)");
    }

    template <typename S, rt::guard_phase P>
    using guard_at = rt::guard_band_filter<S, k_channels, P>;

    template <rt::guard_phase P>
    void guard_row(std::size_t setting, const rt::guard_band_settings& g) {
        const result             d  = run_flushed<double, guard_at<double, P>>(k_frames, g);
        const result             gr = gradually([&g] { return run_flushed<double, guard_at<double, P>>(k_frames, g); });
        const result             a  = run_flushed<std::int16_t, guard_at<std::int16_t, P>>(k_frames, g);
        const result             b  = run_flushed<std::int32_t, guard_at<std::int32_t, P>>(k_frames, g);
        const guard_at<float, P> f32(g);
        const guard_at<double, P>       f64(g);
        const guard_at<std::int16_t, P> q15(g);
        const guard_at<std::int32_t, P> q31(g);
        double                          nominal   = 0.0;
        double                          deviation = 0.0;
        if constexpr (P == rt::guard_phase::nonlinear) {
            nominal   = f64.nominal_latency_output_frames();
            deviation = f64.latency_deviation_output_frames();
        }
        std::printf(
            "            {%d, %zu, %zu, %zu, %zu, %zu, %a, %a, 0x%016llxu, 0x%016llxu, 0x%016llxu, 0x%016llxu},\n",
            P == rt::guard_phase::linear ? 1 : 0, setting, f32.window_frames(), f64.window_frames(),
            q15.window_frames(), q31.window_frames(), nominal, deviation, static_cast<unsigned long long>(d.hash),
            static_cast<unsigned long long>(gr.hash), static_cast<unsigned long long>(a.hash),
            static_cast<unsigned long long>(b.hash));
    }

    /// tests/support/guard_band_fingerprints.h.
    void print_guard() {
        std::printf("%s", R"(/// @file guard_band_fingerprints.h
/// @brief SampleRateTap's guard band filter at its six named settings, fingerprinted
/// (tests/test_guard_band_reference.cpp).
// Copyright 2026 Timothy Place and the catenae contributors
//
// Generated by tools/reference/srt_rational_fingerprints.cpp guard, out of tree, against
// SampleRateTap at 4496888 with DspTap at 4b30a02 (GCC 13, glibc 2.39, x86-64, contraction off,
// flush-to-zero on); never edited by hand. Each row is guard_band_filter in one form at one of
// the six named settings (super_economy behind the nonlinear half-band, then behind the others;
// economy; balanced; transparent behind the nonlinear half-band, then behind the others), run
// from rest over the shared input's 240 frames in one call of process(), then flushed: FNV-1a-64
// of what both wrote in double, Q15 and Q31, and SampleRateTap's own numbers for it.
#ifndef CATENAE_TESTS_SUPPORT_GUARD_BAND_FINGERPRINTS_H
#define CATENAE_TESTS_SUPPORT_GUARD_BAND_FINGERPRINTS_H

#include <cstddef>
#include <cstdint>

namespace catenae_test {
    namespace guard_band_fingerprints {

        /// One setting's pins.
        struct row {
            int           form;      ///< 0 the Chebyshev II, 1 the FIR
            std::size_t   setting;   ///< 0 to 5, as the file comment orders them
            std::size_t   window_f32; ///< window_frames() in float
            std::size_t   window_f64; ///< in double
            std::size_t   window_q15; ///< in Q15
            std::size_t   window_q31; ///< in Q31
            double        nominal;   ///< the Chebyshev's nominal latency; 0 for the FIR, whose is exact
            double        deviation; ///< its deviation; 0 for the FIR
            std::uint64_t f64;       ///< FNV-1a-64 of its double output, the flush's included
            std::uint64_t f64_gradual; ///< the same with flush-to-zero off, IEEE's gradual underflow
            std::uint64_t q15;       ///< of its Q15 output
            std::uint64_t q31;       ///< of its Q31 output
        };

        /// The Chebyshev II at the six settings, then the FIR.
        constexpr row rows[12] = {
)");
        const rt::guard_band_settings named[6] = {rt::guard_band_settings::super_economy(rt::half_band_kind::nonlinear),
                                                  rt::guard_band_settings::super_economy(rt::half_band_kind::fir),
                                                  rt::guard_band_settings::economy(rt::half_band_kind::fir),
                                                  rt::guard_band_settings::balanced(rt::half_band_kind::fir),
                                                  rt::guard_band_settings::transparent(rt::half_band_kind::nonlinear),
                                                  rt::guard_band_settings::transparent(rt::half_band_kind::fir)};
        for (std::size_t i = 0; i < 6; ++i) {
            guard_row<rt::guard_phase::nonlinear>(i, named[i]);
        }
        for (std::size_t i = 0; i < 6; ++i) {
            guard_row<rt::guard_phase::linear>(i, named[i]);
        }
        std::printf("%s", R"(        };

    } // namespace guard_band_fingerprints
} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_GUARD_BAND_FINGERPRINTS_H
)");
    }

} // namespace

int main(int argc, char** argv) {
    if (argc == 2 && std::strcmp(argv[1], "iir") == 0) {
        flush_to_zero();
        print_iir();
        return 0;
    }
    if (argc == 2 && std::strcmp(argv[1], "iir_chains") == 0) {
        flush_to_zero();
        print_iir_chains();
        return 0;
    }
    if (argc == 2 && std::strcmp(argv[1], "guard") == 0) {
        flush_to_zero();
        print_guard();
        return 0;
    }
    if (argc == 2 && std::strcmp(argv[1], "chains") == 0) {
        print_chains();
        return 0;
    }
    if (argc != 2 || std::strcmp(argv[1], "stages") != 0) {
        std::fprintf(stderr, "usage: fingerprints stages | chains | iir | iir_chains | guard\n");
        return 1;
    }
    std::printf("%s", R"(/// @file rational_fingerprints.h
/// @brief SampleRateTap's rational stages, fingerprinted (tests/test_rational_reference.h,
/// CAT-RESAMPLE-005).
// Copyright 2026 Timothy Place and the catenae contributors
//
// Generated by tools/reference/srt_rational_fingerprints.cpp, out of tree, against SampleRateTap
// at 4496888 with DspTap at 4b30a02 (GCC 13, glibc 2.39, x86-64, contraction off); never edited
// by hand. Each row is one of rational's sixteen stages at a profile's design divisor 1, run from
// rest over the input the generator and the battery share: the frames it wrote and FNV-1a-64 of
// its output in double, Q15 and Q31, one sample word per step.
#ifndef CATENAE_TESTS_SUPPORT_RATIONAL_FINGERPRINTS_H
#define CATENAE_TESTS_SUPPORT_RATIONAL_FINGERPRINTS_H

#include <cstddef>
#include <cstdint>

namespace catenae_test {
    namespace rational_fingerprints {

        /// One stage's pins.
        struct row {
            std::uint32_t up;      ///< L
            std::uint32_t down;    ///< M
            std::size_t   profile; ///< 0 super_economy, 1 economy, 2 balanced, 3 transparent
            std::size_t   frames;  ///< the frames it wrote
            std::uint64_t f64;     ///< FNV-1a-64 of its double output
            std::uint64_t q15;     ///< of its Q15 output
            std::uint64_t q31;     ///< of its Q31 output
        };

        /// The sixteen stages at each profile in turn.
        constexpr row rows[64] = {
)");
    profile_rows(0, rt::profile::super_economy());
    profile_rows(1, rt::profile::economy());
    profile_rows(2, rt::profile::balanced());
    profile_rows(3, rt::profile::transparent());
    std::printf("%s", R"(        };

    } // namespace rational_fingerprints
} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_RATIONAL_FINGERPRINTS_H
)");
    return 0;
}
