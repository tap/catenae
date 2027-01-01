/// @file rows_design_main.cpp
/// @brief What one from_rows() costs, in instructions (PLAN.md 3.3: on each design's card): a
/// caller's own sections, read over every frequency they pass.
//
// Copyright 2026 Timothy Place
//
// One scenario per binary, chosen at compile time (bare-metal targets have no argv), each a
// callmax_ scenario: every from_rows() is bracketed by tools/probe/call_marker.h's markers and the
// count is the worst single call (QEMU keys only, scripts/icount.py):
//
//   catenae_icount_callmax_design_biquad_rows_<K>      CATENAE_ROWS_SECTIONS=K, 1, 4 and 8: K bells
//                                                      in a biquad_design<float, K>, an octave apart
//                                                      up from 0.001 and up from 0.002, their Qs 1
//                                                      to 8, cuts and boosts in turn
//   catenae_icount_callmax_design_biquad_rows_4_q31    four in q31, each a cut, their L-infinity
//                                                      scaling among it
//   catenae_icount_callmax_design_svf_rows_<K>         CATENAE_ROWS_SVF=1: the same bells in the
//                                                      state-variable form in an svf_design<float, K>,
//                                                      at 1 and 4 sections
//   catenae_icount_callmax_design_svf_rows_1_q31       one in q31, its sums counted
//
// The rows are worked out in a constant expression or outside the markers. Each design's words and
// its tail go through an FNV-1a-64 fold. An svf's words are the caller's own, so its checksum is the
// same on every target; a biquad's rows come of the target's maths library, and ok=1 says every design was
// made.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/biquad_design.h"
#include "catenae/svf_design.h"

#ifndef CATENAE_ROWS_SVF
#define CATENAE_ROWS_SVF 0
#endif
#ifndef CATENAE_ROWS_T
#define CATENAE_ROWS_T float
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;

    using design_format                  = CATENAE_ROWS_T;
    constexpr std::size_t k_row_sections = CATENAE_ROWS_SECTIONS;

    bool s_ok = true; // every design made

    /// A design's words and its tails, folded.
    template <typename Rows, typename Design>
    std::uint64_t fold(std::uint64_t hash, const Rows& rows, const Design& design) noexcept {
        for (const auto& row : rows) {
            for (const auto c : row) {
                static_assert(sizeof c == 4, "a word of 32 bits");
                std::uint32_t bits = 0;
                std::memcpy(&bits, &c, sizeof bits);
                hash = (hash ^ bits) * k_fnv_prime;
            }
        }
        hash = (hash ^ design.tail_frames()) * k_fnv_prime;
        return (hash ^ design.practical_tail_frames()) * k_fnv_prime;
    }

} // namespace


// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::uint64_t hash = k_fnv_basis;
#if CATENAE_ROWS_SVF
    // A bell of gain A^2 about the corner whose prewarped tangent is g: k the damping over A, and the
    // band node's mix k (A^2 - 1), over the input.
    for (const float start : {0.0031416f, 0.0062833f}) {
        catenae::svf_rows<design_format, k_row_sections> rows{};
        float                                            g = start;
        float                                            q = 1.0f;
        for (std::size_t i = 0; i < k_row_sections; ++i) {
            const float a = i % 2 == 0 ? 1.4125375f : 0.7079458f;
            const float k = 1.0f / (q * a);
            rows.rows[i]  = {g, k, 1.0f, k * (a * a - 1.0f), 0.0f};
            g             = g + g;
            q             = i % 2 == 0 ? q : q + q;
        }
        catenae_call_begin();
        const auto made = catenae::svf_design<design_format, k_row_sections>::from_rows(rows);
        catenae_call_end();
        s_ok = s_ok && made;
        hash = made ? fold(hash, made->rows(), *made) : hash;
    }
#else
    constexpr bool fixed = catenae::format_traits<design_format>::is_fixed_point;
    for (const double start : {0.001, 0.002}) {
        catenae::biquad_rows<k_row_sections> rows{};
        double                               f = start;
        double                               q = 1.0;
        for (std::size_t i = 0; i < k_row_sections; ++i) {
            const auto bell = catenae::biquad_design<double>::from_spec(
                {catenae::biquad_response::peaking, f, q, i % 2 == 0 && !fixed ? 6.0 : -6.0});
            s_ok         = s_ok && bell;
            rows.rows[i] = bell ? bell->table()[0] : rows.rows[i];
            f            = f + f;
            q            = i % 2 == 0 ? q : q + q;
        }
        catenae_call_begin();
        const auto made = catenae::biquad_design<design_format, k_row_sections>::from_rows(rows);
        catenae_call_end();
        s_ok = s_ok && made;
        hash = made ? fold(hash, made->table(), *made) : hash;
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
