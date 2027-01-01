// Copyright 2026 Timothy Place
//
// cost.cpp: what one design from rows costs on a Cortex-M. CASE chooses the entry; the program brackets
// eight designs (cost_rows.h's, read through a pointer the compiler cannot see through) and QEMU's
// counting plugin prints the worst bracket (cost.sh). With QUIET it prints nothing, so that what the image
// links is the entry's own.
//
//   0  the bracket alone                      6  the float-path prototype, the latency stated
//   1  biquad float from_spec(biquad_spec)    7  svf float from_spec(svf_rows<float, 1>)
//   2  biquad float from_spec(biquad_rows<1>) 8  svf float from_spec(svf_spec<float>)
//   3  the same, the latency stated           9  biquad float from_spec(biquad_rows<4>), a Butterworth of order 8
//   4  biquad q31 from_spec(biquad_rows<1>)  10  the float-path prototype, the same four rows
//   5  the float-path prototype (float_path.h): float words, every step in float
//  11  svf q31 from_spec(svf_rows<q31, 1>), float rows
//  12  biquad float from_table(), rows and numbers the caller has
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/biquad_design.h"
#include "catenae/svf_design.h"
#if CASE == 5 || CASE == 6 || CASE == 10
#include "float_path.h"
#endif
#include "cost_rows.h"

using namespace catenae;

namespace {
    struct outcome {
        float       nominal, deviation, residue;
        std::size_t tail, practical;
    };
    template <typename D>
    outcome of(const D& d) {
        if (!d) return {};
        const auto n = d->numbers();
        return {n.nominal_latency, n.latency_deviation, n.flush_residue, n.tail_frames, n.practical_tail_frames};
    }
    const stage_latency k_stated = {1.5f, 0.25f};

    __attribute__((noinline)) outcome work(const void* spec, const void* rows, const void* words, const void* svf_rows_, const void* svf_spec_, const void* four,
                                           const void* four_words, double reference, bool everywhere) {
        const latency_band band = everywhere ? latency_band::everywhere : latency_band::passband;
        static_cast<void>(spec), static_cast<void>(rows), static_cast<void>(words), static_cast<void>(svf_rows_), static_cast<void>(svf_spec_), static_cast<void>(four);
        static_cast<void>(four_words), static_cast<void>(reference), static_cast<void>(band);
#if CASE == 0
        return {};
#elif CASE == 1
        return of(biquad_design<float>::from_spec(*static_cast<const biquad_spec*>(spec)));
#elif CASE == 2 || CASE == 3 || CASE == 4
        biquad_rows<1> r{biquad_rows<1>::unity(), reference, band};
        std::memcpy(r.rows[0].data(), rows, sizeof(double) * 5);
#if CASE == 2
        return of(biquad_design<float>::from_spec(r));
#elif CASE == 3
        return of(biquad_design<float>::from_spec(r, k_stated));
#else
        return of(biquad_design<q31>::from_spec(r));
#endif
#elif CASE == 5 || CASE == 6
        std::array<std::array<float, 5>, 1> r{};
        std::memcpy(r[0].data(), words, sizeof(float) * 5);
        return of(floated::from_rows<1>(r, static_cast<float>(reference), everywhere, CASE == 6 ? &k_stated : nullptr));
#elif CASE == 7 || CASE == 11
#if CASE == 7
        using S = float;
#else
        using S = q31;
#endif
        svf_rows<S, 1> r{svf_rows<S, 1>::unity(), static_cast<float>(reference), band, 0};
        std::memcpy(r.rows[0].data(), svf_rows_, sizeof(float) * 5);
        return of(svf_design<S, 1>::from_spec(r));
#elif CASE == 8
        const float* s = static_cast<const float*>(svf_spec_);
        return of(svf_design<float, 1>::from_spec(
            svf_spec<float>{}.with_response(static_cast<svf_response>(static_cast<int>(s[0]))).with_frequency(s[1]).with_q(s[2]).with_gain_db(s[3])));
#elif CASE == 9
        biquad_rows<4> r{biquad_rows<4>::unity(), 0.0, latency_band::passband};
        std::memcpy(r.rows.data(), four, sizeof(double) * 20);
        return of(biquad_design<float, 4>::from_spec(r));
#elif CASE == 10
        std::array<std::array<float, 5>, 4> r{};
        std::memcpy(r.data(), four_words, sizeof(float) * 20);
        return of(floated::from_rows<4>(r, 0.0f, false));
#elif CASE == 12
        std::array<std::array<float, 5>, 1> r{};
        std::memcpy(r[0].data(), words, sizeof(float) * 5);
        const auto d = biquad_design<float>::from_table(r, biquad_numbers{1.5f, 0.25f, 1000, 100, 1e-30f});
        return {d.numbers().nominal_latency, d.numbers().latency_deviation, d.numbers().flush_residue, d.numbers().tail_frames, r[0][0] > 0.0f ? 1u : 0u};
#endif
    }
} // namespace

int main() {
    std::uint64_t sum  = 0;
    int           made = 0;
    const void*   p[7] = {k_specs, k_rows, k_words, k_svf_rows, k_svf_specs, k_butterworth, k_butterworth_words};
    __asm__ volatile("" : : "r"(p) : "memory");
    for (int i = 0; i < k_count; ++i) {
        const auto at = [&](int which, std::size_t size) { return static_cast<const void*>(static_cast<const char*>(p[which]) + size * static_cast<std::size_t>(i)); };
        catenae_call_begin();
        const outcome o = work(at(0, sizeof(biquad_spec)), at(1, sizeof(double) * 5), at(2, sizeof(float) * 5), at(3, sizeof(float) * 5), at(4, sizeof(float) * 4), p[5], p[6],
                               k_reference[i], k_everywhere[i]);
        catenae_call_end();
        std::uint32_t bits[3] = {};
        std::memcpy(bits, &o, sizeof bits);
        sum = sum * 31 + bits[0] + bits[1] + bits[2] + o.tail + o.practical;
        made += o.tail != 0 || o.practical != 0 || bits[0] != 0;
    }
#ifdef QUIET
    static volatile std::uint32_t kept = 0;
    kept                               = std::uint32_t(sum) + std::uint32_t(made);
#else
    std::printf("done %08lx made %d\n", static_cast<unsigned long>(sum), made);
#endif
}
