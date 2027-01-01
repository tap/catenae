// Copyright 2026 Timothy Place
// The cuts counted: 100 calls of 64 stereo frames through one stage, each call bracketed (scripts/icount.py's
// harness: the QEMU plugin's total over the brackets, callgrind's count inside catenae_host_counted() on the host).
// A high-pass at 1 kHz of 48 kHz. Built once for each of:
//   CUT_FORM   0  the family's stage at rest: `biquad` (CUT_FAMILY 0) or `svf` (CUT_FAMILY 1)
//              1  the family's stage ramping every frame: `ramped_biquad`, or `svf` with a ramp of 64 frames, a new
//                 cutoff before every call
//              2  `ramped_biquad` at rest
//              10 to 13  candidates.h's plain, bridge, direct and ahead, ramping every frame (float, biquad)
//              14 candidates.h's direct at rest (the two frames a call whose joints it keeps)
//              15 counted_block at rest: the sections the order needs, of four
//              16 two `biquad`s and the host's linear fade between their outputs
//   CUT_S      the format;  CUT_ORDER  1 to 8
//   CUT_WHERE  0  the order in the type: the stage of (CUT_ORDER + 1) / 2 sections
//              1  the order in the spec of the type of four sections
#include <array>
#include <cinttypes>
#include <cstdio>
#include <cstring>
#include "call_marker.h"
#include "candidates.h"
#include "catenae/catenae.h"
using namespace catenae;
using S = CUT_S;
using V = storage_t<S>;
constexpr std::size_t N = CUT_ORDER;
constexpr std::size_t K = CUT_WHERE == 1 ? 4 : (N + 1) / 2;
constexpr std::uint32_t asked = CUT_WHERE == 1 ? N : (N == 2 * K ? 0 : N);
extern "C" void catenae_host_counted() noexcept;

namespace {
std::array<V, 128> x, y, y2;

biquad_design<S, K> biquad_at(double f) {
    return *butterworth_design<S, CUT_WHERE == 1 ? 8 : N>::from_spec(
        butterworth_spec{}.with_cutoff(f).with_response(butterworth_response::highpass).with_order(CUT_WHERE == 1 ? N : 0));
}

#if CUT_FAMILY == 1
using R = typename svf_spec<S>::real;
using stage_t = svf<S, 2, K>;
stage_t made(double f) {
    return stage_t{*svf_design<S, K>::from_spec(svf_spec<S>{}
                                                    .with_frequency(R(f))
                                                    .with_response(svf_response::highpass)
                                                    .with_order(asked)
                                                    .with_ramp_frames(CUT_FORM == 1 ? 64 : 0))};
}
#elif CUT_FORM == 0 || CUT_FORM == 16
using stage_t = biquad<S, 2, K>;
stage_t made(double f) {
    return stage_t{biquad_at(f)};
}
#elif CUT_FORM == 1 || CUT_FORM == 2
using stage_t = ramped_biquad<S, 2, K>;
stage_t made(double f) {
    return stage_t{biquad_at(f), 64};
}
#endif

#if CUT_FORM >= 10 && CUT_FORM <= 14
constexpr cuts::form k_form = CUT_FORM == 10   ? cuts::form::plain
                              : CUT_FORM == 11 ? cuts::form::bridge
                              : CUT_FORM == 13 ? cuts::form::ahead
                                               : cuts::form::direct;
using candidate_t = cuts::order_ramp<V, K, 2, k_form>;
candidate_t& candidate() {
    static candidate_t c{biquad_at(1.0 / 48).table(), 64};
    return c;
}
typename candidate_t::state cst;
#elif CUT_FORM == 15
std::array<detail::biquad_row<V>, 4> rows;
std::array<V, 16> z;
#else
stage_t& the(int j) {
    static stage_t s[3] = {made(1.0 / 48), made(1.0 / 48), made(1.2 / 48)};
    return s[j];
}
typename stage_t::state st, st2;
typename stage_t::workspace w;
#endif
} // namespace

extern "C" CATENAE_NOINLINE void catenae_host_counted() noexcept {
#if CUT_FORM >= 10 && CUT_FORM <= 14
    candidate().run(cst, x.data(), y.data(), 64);
#elif CUT_FORM == 15
    cuts::counted_block<V, 4, 2>(rows, (N + 1) / 2, z.data(), x.data(), 64, y.data());
#elif CUT_FORM == 16
    the(0).run(st, w, span<const V>(x), span<V>(y));
    the(2).run(st2, w, span<const V>(x), span<V>(y2));
    V weight = 0;
    for (std::size_t f = 0; f < 64; ++f) {
        weight += V(1) / V(64);
        y[2 * f] += weight * (y2[2 * f] - y[2 * f]);
        y[2 * f + 1] += weight * (y2[2 * f + 1] - y[2 * f + 1]);
    }
#else
    the(0).run(st, w, span<const V>(x), span<V>(y));
#endif
}

int main() {
    detail::flush_to_zero_as_stated<float>();
    for (std::size_t i = 0; i < 128; ++i) {
        if constexpr (format_traits<S>::is_fixed_point) {
            x[i] = V((std::int64_t((i * 7919) % 20011) - 10005) * (std::int64_t(1) << (format_traits<S>::fraction_bits - 15)));
        }
        else {
            x[i] = V((i * 7919) % 20011) / V(20011) - V(0.5);
        }
    }
#if CUT_FORM >= 10 && CUT_FORM <= 14
    candidate().reset(cst);
#elif CUT_FORM == 15
    rows = biquad_at(1.0 / 48).table();
    z = {};
#else
    stage_traits<stage_t>::reset(the(0), st);
    stage_traits<stage_t>::reset(the(2), st2);
#endif
    std::uint64_t h = 14695981039346656037ull;
    for (int i = 0; i < 100; ++i) {
#if CUT_FORM == 1
        the(0).set_design(the(1 + (i + 1) % 2).design());
#elif CUT_FORM >= 10 && CUT_FORM <= 13
        candidate().set_design(biquad_at((i % 2 ? 1.0 : 1.2) / 48).table(), 64);
#endif
        catenae_call_begin();
        catenae_host_counted();
        catenae_call_end();
        for (const V v : y) {
            std::uint64_t b = 0;
            std::memcpy(&b, &v, sizeof v);
            h = (h ^ b) * 1099511628211ull;
        }
    }
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08" PRIx32 "%08" PRIx32 "\n", std::uint32_t(h >> 32), std::uint32_t(h));
    return 0;
}
