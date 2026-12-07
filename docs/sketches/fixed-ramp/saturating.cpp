// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/fixed-ramp, R5): the coefficient ramp with its joints saturated while
// the rows move, wrapping as biquad does once they rest, against the ramp that wraps throughout.
// Not library code.
#include "fixed_ramp.h"
using namespace fr;
using catenae::biquad_response;


/// One frame with each section's exact value saturated to the joint's word; whether any was.
template <typename S, std::size_t K>
typename fmt<S>::storage saturating_frame(cascade<S, K>& c, const std::array<row, K>& r, int k, typename fmt<S>::storage x,
                                          bool& clipped) {
    using joint = typename fmt<S>::joint;
    joint* s1 = c.j.data();
    joint* s2 = c.j.data() + K + 1;
    joint  v  = d::iir_ladder<typename fmt<S>::storage>::input(x);
    for (std::size_t i = 0; i < K; ++i) {
        const auto& q = r[i];
        __int128 acc = (__int128)q[0] * v + (__int128)q[1] * s1[i] + (__int128)q[2] * s2[i] - (__int128)q[3] * s1[i + 1] -
                       (__int128)q[4] * s2[i + 1];
        __int128 y = acc >= 0 ? acc >> 30 : -((-acc) >> 30);
        const __int128 hi = std::numeric_limits<joint>::max(), lo = std::numeric_limits<joint>::min();
        if (y > hi) { y = hi; clipped = true; }
        if (y < lo) { y = lo; clipped = true; }
        s2[i] = s1[i];
        s1[i] = v;
        v     = (joint)y;
    }
    s2[K] = s1[K];
    s1[K] = v;
    return d::iir_ladder<typename fmt<S>::storage>::output(v, k);
}

template <typename S, std::size_t K>
std::vector<typename fmt<S>::storage> ramp_saturating(const catenae::biquad_design<S, K>& a, const catenae::biquad_design<S, K>& b,
                                                      const std::vector<typename fmt<S>::storage>& in, std::size_t at,
                                                      std::uint32_t n, bool& clipped, seen& after) {
    std::vector<typename fmt<S>::storage> out(in.size());
    cascade<S, K> one{};
    seen ignore;
    const int ka = a.gain_shift(), kb = b.gain_shift(), km = std::max(ka, kb);
    for (std::size_t f = 0; f < at; ++f) out[f] = one.frame(a.table(), ka, in[f], ignore);
    const auto sa = at_shift<K>(a.table(), ka, km);
    const auto eb = at_shift<K>(b.table(), kb, km);
    one.rescale_last(ka - km);
    for (std::uint32_t m = 1; m <= n; ++m) {
        std::array<row, K> r{};
        for (std::size_t i = 0; i < K; ++i)
            for (int j = 0; j < 5; ++j) {
                const std::int64_t diff = (std::int64_t)eb[i][j] - sa[i][j];
                r[i][j] = (std::int32_t)(eb[i][j] - diff * (std::int64_t)(n - m) / (std::int64_t)n);
            }
        out[at + m - 1] = saturating_frame<S, K>(one, r, km, in[at + m - 1], clipped);
    }
    // back to the new shift, saturating too
    for (auto* p : {&one.j[K], &one.j[2 * K + 1]}) {
        const int s = km - kb;
        const __int128 w = (__int128)*p * ((__int128)1 << s);
        const __int128 hi = std::numeric_limits<typename fmt<S>::joint>::max(), lo = std::numeric_limits<typename fmt<S>::joint>::min();
        *p = (typename fmt<S>::joint)std::clamp(w, lo, hi);
    }
    for (std::size_t f = at + n; f < in.size(); ++f) out[f] = one.frame(b.table(), kb, in[f], after);
    return out;
}

struct count {
    int runs = 0, wrapped = 0, stuck = 0, clipped = 0;
};

template <typename S, std::size_t K>
void pair(const catenae::biquad_design<S, K>& a, const catenae::biquad_design<S, K>& b, std::array<count, 2>& c, unsigned& seed) {
    constexpr std::size_t at = 4000, total = at + 20000;
    const auto ins = inputs<S>(total, ++seed);
    for (std::uint32_t n : {48u, 480u, 4800u})
        for (int h = 0; h < 2; ++h) {
            bool w = false, st = false, cl = false;
            for (const auto& in : ins) {
                seen s;
                bool clipped = false;
                const auto out = h == 0 ? run<S, K>(a, b, in, at, n, how::ramp, s) : ramp_saturating<S, K>(a, b, in, at, n, clipped, s);
                cl = cl || clipped;
                const auto ref = settled<S, K>(b, in);
                double r = 0;
                for (std::size_t f = total - 2000; f < total; ++f) r = std::max(r, std::fabs((double)out[f] - (double)ref[f]));
                w = w || s.wrapped;
                st = st || r > fmt<S>::fs / 100;
            }
            c[h].runs++;
            c[h].wrapped += w;
            c[h].stuck += st;
            c[h].clipped += cl;
        }
}

void report(const char* t, const std::array<count, 2>& c) {
    std::printf("  %s\n", t);
    const char* names[] = {"ramp, wrapping", "ramp, saturating"};
    for (int h = 0; h < 2; ++h)
        std::printf("    %-17s %3d of %3d runs saturate in the ramp, %3d wrap, %3d still off by over 1/100 FS 18,000 frames on\n",
                    names[h], c[h].clipped, c[h].runs, c[h].wrapped, c[h].stuck);
}

template <typename S> void all(const char* name) {
    std::printf("== %s\n", name);
    unsigned seed = 100;
    {
        const auto sec = unlike_sections<S>();
        std::array<count, 2> c{};
        for (std::size_t i = 0; i < 8; ++i)
            for (std::size_t j = 0; j < 8; ++j)
                if (i != j) pair<S, 1>(sec[i], sec[j], c, seed);
        report("unlike single sections", c);
    }
    {
        std::array<count, 2> c{};
        pair<S, 4>(bw<S, 8>(0.01), bw<S, 8>(0.4), c, seed);
        pair<S, 4>(bw<S, 8>(0.4), bw<S, 8>(0.01), c, seed);
        report("Butterworth order 8, 0.01 <-> 0.4", c);
    }
}

int main() {
    all<catenae::q15>("q15");
    all<catenae::q31>("q31");
}
