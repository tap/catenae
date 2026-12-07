/// @file design_main.cpp
/// @brief What one recursive make() costs, in instructions (PLAN.md 3.3: on each design's
/// card): the worst single call over a few frequencies.
//
// Copyright 2026 Timothy Place
//
// One scenario per binary, chosen at compile time (bare-metal targets have no argv), each a
// callmax_ scenario: every make() is bracketed by tools/probe/call_marker.h's markers and the
// count is the worst single call (QEMU keys only, scripts/icount.py):
//
//   catenae_icount_callmax_design_cookbook        CATENAE_DESIGN_SECTIONS=0: each of the
//                                                 cookbook's nine at 0.05 and at 0.2
//   catenae_icount_callmax_design_butterworth_<N> CATENAE_DESIGN_SECTIONS=N/2: the order-N
//                                                 Butterworth at 0.45 / 2, 4, 8 and 16
//
// In float, or in the format CATENAE_DESIGN_T names: catenae_icount_callmax_design_q31_cookbook
// and catenae_icount_callmax_design_q31_butterworth_<N> make the same designs in q31, their
// L-infinity scaling, Q2.30 rounding and gain shift included. Each design's rows go through an
// FNV-1a-64 fold (a fixed-point design's shift too), so the checksum is a bit-exact fingerprint
// of what make() returned on the target.
//
//   catenae_icount_callmax_design_svf             CATENAE_DESIGN_SVF=1: svf_design<float>'s
//                                                 make() of a low-pass at one section, a peak at
//                                                 two and a low-pass at four, at 0.001, 0.05 and
//                                                 0.2, and a bell and a morph at one
//   catenae_icount_callmax_design_svf_double      the same in double
//   catenae_icount_callmax_design_svf_q31         the same in q31: the float design rounded to the
//                                                 words, its sums counted (svf_design.h)
//   catenae_icount_callmax_design_svf_count_<D>   CATENAE_DESIGN_SVF=2, CATENAE_DESIGN_COUNT=0, 1
//                                                 or 2: one q31 make() whose count is the card's
//                                                 example, a low-pass at 0.01 of Q 0.7071
//                                                 (short), at 0.01 of Q 20 (sharp) and at 1e-4 of
//                                                 Q 100 (lowest)
//
// A float design's last bits are its target's maths library's, so these judge a design by a
// tolerance (ok=1 when each low-pass's g is tan(pi f) within 1e-5 of it) and their checksum is
// compared only between builds of one target.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/biquad_design.h"
#include "catenae/svf_design.h"

#ifndef CATENAE_DESIGN_SVF
#define CATENAE_DESIGN_SVF 0
#endif
#if !CATENAE_DESIGN_SVF && !defined(CATENAE_DESIGN_SECTIONS) // an svf scenario reads no sections
#define CATENAE_DESIGN_SECTIONS 0
#endif
#ifndef CATENAE_DESIGN_T
#define CATENAE_DESIGN_T float
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;

    using design_format = CATENAE_DESIGN_T;

    // Each scenario compiles only the helpers it calls: Clang refuses a template no one uses.
#if !CATENAE_DESIGN_SVF
    template <std::size_t K>
    std::uint64_t fold(std::uint64_t hash, const catenae::biquad_design<design_format, K>& d) noexcept {
        for (const auto& row : d.table()) {
            for (const auto c : row) {
                static_assert(sizeof c == 4, "a coefficient of 32 bits");
                std::uint32_t bits = 0;
                std::memcpy(&bits, &c, sizeof bits);
                hash ^= bits;
                hash *= k_fnv_prime;
            }
        }
        hash = (hash ^ d.tail_frames()) * k_fnv_prime;
        if constexpr (catenae::format_traits<design_format>::is_fixed_point) {
            hash = (hash ^ static_cast<std::uint64_t>(d.gain_shift())) * k_fnv_prime;
        }
        return hash;
    }
#else
    /// An svf design's rows and tails, folded.
    template <std::size_t K>
    std::uint64_t fold(std::uint64_t hash, const catenae::svf_design<design_format, K>& d) noexcept {
        for (const auto& row : d.rows()) {
            for (const auto c : row) {
                std::array<unsigned char, sizeof c> bytes{};
                std::memcpy(bytes.data(), &c, sizeof c);
                for (const unsigned char b : bytes) {
                    hash = (hash ^ b) * k_fnv_prime;
                }
            }
        }
        hash = (hash ^ d.tail_frames()) * k_fnv_prime;
        return (hash ^ d.practical_tail_frames()) * k_fnv_prime;
    }

    /// `x` in the type a designer works in: a template, so double's is no useless cast.
    template <typename R>
    constexpr R real_of(double x) noexcept {
        return static_cast<R>(x);
    }

    /// Whether a low-pass design's g is tan(pi f), within 1e-5 of it, or in fixed point within
    /// the last bit of its word where that is more.
    template <std::size_t K>
    bool near(const catenae::svf_design<design_format, K>& d, double g) noexcept {
        const bool   fixed = catenae::format_traits<design_format>::is_fixed_point;
        const double unit  = fixed ? 1.0 / 67108864.0 : 1.0;
        const double made  = static_cast<double>(d.rows()[0][0]) * unit;
        const double near  = fixed && unit > g * 1e-5 ? unit : g * 1e-5; // a word's last bit at least
        return made > g - near && made < g + near;
    }
#endif

} // namespace


namespace {

    bool s_ok = true; // every design made, and within its tolerance

} // namespace


// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::uint64_t hash = k_fnv_basis;
#if CATENAE_DESIGN_SVF == 2
    using spec = catenae::svf_spec<design_format>;
    using real = typename spec::real;
#if CATENAE_DESIGN_COUNT == 0
    constexpr double f = 0.01;
    constexpr double q = 0.7071;
    constexpr double g = 0.031426266043351152;
#elif CATENAE_DESIGN_COUNT == 1
    constexpr double f = 0.01;
    constexpr double q = 20.0;
    constexpr double g = 0.031426266043351152;
#else
    constexpr double f = 1e-4;
    constexpr double q = 100.0;
    constexpr double g = 3.1415927569440232e-4;
#endif
    catenae_call_begin();
    const auto made = catenae::svf_design<design_format, 1>::make(
        spec{}.with_response(catenae::svf_response::lowpass).with_frequency(real_of<real>(f)).with_q(real_of<real>(q)));
    catenae_call_end();
    s_ok = made && near(*made, g);
    hash = made ? fold(hash, *made) : hash;
#elif CATENAE_DESIGN_SVF
    using spec                         = catenae::svf_spec<design_format>;
    using real                         = typename spec::real;
    constexpr std::array<double, 3> fs = {0.001, 0.05, 0.2};
    constexpr std::array<double, 3> gs = {0.0031416029890561563, 0.15838444032453627, 0.7265425280053609};
    for (std::size_t i = 0; i < fs.size(); ++i) {
        const spec low = spec{}.with_response(catenae::svf_response::lowpass).with_frequency(real_of<real>(fs[i]));
        catenae_call_begin();
        const auto one = catenae::svf_design<design_format, 1>::make(low.with_q(real_of<real>(0.7071)));
        catenae_call_end();
        catenae_call_begin();
        const auto two = catenae::svf_design<design_format, 2>::make(
            low.with_response(catenae::svf_response::peak).with_resonance(real_of<real>(0.5)));
        catenae_call_end();
        catenae_call_begin();
        const auto four = catenae::svf_design<design_format, 4>::make(low.with_resonance(real_of<real>(0.9)));
        catenae_call_end();
        catenae_call_begin();
        const auto bell = catenae::svf_design<design_format, 1>::make(
            low.with_response(catenae::svf_response::bell).with_q(real_of<real>(2.0)).with_gain_db(real_of<real>(6.0)));
        catenae_call_end();
        catenae_call_begin();
        const auto morph = catenae::svf_design<design_format, 1>::make(low.with_response(catenae::svf_response::morph)
                                                                           .with_q(real_of<real>(2.0))
                                                                           .with_position(real_of<real>(0.3)));
        catenae_call_end();
        s_ok = s_ok && one && two && four && bell && morph;
        if (one && two && four && bell && morph) {
            s_ok = s_ok && near(*one, gs[i]) && near(*four, gs[i]);
            hash = fold(fold(fold(fold(fold(hash, *one), *two), *four), *bell), *morph);
        }
    }
#elif CATENAE_DESIGN_SECTIONS == 0
    constexpr std::array<catenae::biquad_response, 9> responses = {
        catenae::biquad_response::lowpass,        catenae::biquad_response::highpass,
        catenae::biquad_response::bandpass_skirt, catenae::biquad_response::bandpass_peak,
        catenae::biquad_response::notch,          catenae::biquad_response::allpass,
        catenae::biquad_response::peaking,        catenae::biquad_response::low_shelf,
        catenae::biquad_response::high_shelf};
    for (const catenae::biquad_response r : responses) {
        for (const double f0 : {0.05, 0.2}) {
            catenae_call_begin();
            const auto d = catenae::biquad_design<design_format>::make({r, f0, 2.0, 6.0});
            catenae_call_end();
            hash = d ? fold(hash, *d) : hash;
        }
    }
#else
    for (const double divisor : {2.0, 4.0, 8.0, 16.0}) {
        catenae_call_begin();
        const auto d = catenae::butterworth_design<design_format, 2 * CATENAE_DESIGN_SECTIONS>::make(0.45 / divisor);
        catenae_call_end();
        hash = d ? fold(hash, *d) : hash;
    }
#endif
    return hash;
}


int main() {
    const std::uint64_t hash = catenae_host_counted();
    const auto          high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto          low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=%d checksum=%08" PRIx32 "%08" PRIx32 "\n", s_ok ? 1 : 0, high, low);
    return s_ok ? 0 : 1;
}
