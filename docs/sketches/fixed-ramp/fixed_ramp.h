// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/fixed-ramp): four ways a fixed-point biquad cascade could change its
// design, run bit-true on catenae's own ladders (detail/iir_fixed.h), each section's exact value
// computed in 128 bits beside the ladder's to see a wrap. GCC or Clang (__int128). Not library code.
#ifndef CATENAE_SKETCH_FIXED_RAMP_H
#define CATENAE_SKETCH_FIXED_RAMP_H
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <random>
#include <vector>

#include "catenae/biquad_design.h"
#include "catenae/detail/iir_fixed.h"

namespace fr {
namespace d = catenae::detail;

template <typename S> struct fmt;
template <> struct fmt<catenae::q15> {
    using storage = std::int16_t;
    using joint   = std::int32_t;
    static constexpr int    frac = 29;
    static constexpr double word = 4.0; // full scales a joint holds
    static constexpr double fs   = 32768.0;
};
template <> struct fmt<catenae::q31> {
    using storage = std::int32_t;
    using joint   = std::int64_t;
    static constexpr int    frac = 60;
    static constexpr double word = 8.0;
    static constexpr double fs   = 2147483648.0;
};

using row = d::biquad_row<std::int32_t>;

/// What a run saw: a joint left its word (the ladder wraps it), the largest joint in full
/// scales, inner and last.
struct seen {
    bool   wrapped    = false;
    double inner_peak = 0.0;
    double last_peak  = 0.0;
};

/// A cascade's state: joints 0..K then their previous values, as the library keeps them.
template <typename S, std::size_t K> struct cascade {
    using F     = fmt<S>;
    using joint = typename F::joint;
    using lad   = d::iir_ladder<typename F::storage>;
    std::array<joint, 2 * (K + 1)> j{};

    /// One frame through rows `r`, output times 2^k; the exact section in 128 bits beside the
    /// ladder's, to see a wrap.
    typename F::storage frame(const std::array<row, K>& r, int k, typename F::storage x, seen& s) {
        joint* s1 = j.data();
        joint* s2 = j.data() + K + 1;
        joint  v  = lad::input(x);
        for (std::size_t i = 0; i < K; ++i) {
            const row& c = r[i];
            const joint y = lad::section(v, s1[i], s2[i], s1[i + 1], s2[i + 1], c[0], c[1], c[2], -c[3], -c[4]);
            __int128 acc = (__int128)c[0] * v + (__int128)c[1] * s1[i] + (__int128)c[2] * s2[i]
                         - (__int128)c[3] * s1[i + 1] - (__int128)c[4] * s2[i + 1];
            const __int128 q = acc >= 0 ? acc >> 30 : -((-acc) >> 30);
            const double   fsv = std::fabs((double)q) / std::ldexp(1.0, F::frac);
            if (q != (__int128)y) s.wrapped = true;
            if (i + 1 < K) s.inner_peak = std::max(s.inner_peak, fsv);
            else s.last_peak = std::max(s.last_peak, fsv);
            s2[i] = s1[i];
            s1[i] = v;
            v     = y;
        }
        s2[K] = s1[K];
        s1[K] = v;
        return lad::output(v, k);
    }

    /// The last joint's history times 2^shift (left when positive); whether it stayed in its word.
    bool rescale_last(int shift) {
        bool ok = true;
        for (joint* p : {&j[K], &j[2 * K + 1]}) {
            if (shift >= 0) {
                const __int128 w = (__int128)*p * ((__int128)1 << shift);
                ok = ok && w == (__int128)(joint)w;
                *p = (joint)w;
            } else {
                *p = d::shift_right(*p, -shift); // floor, as the ladders' own shifts
            }
        }
        return ok;
    }
};

/// A design's rows with its last numerator times 2^-(to - k), rounded half up: the same filter
/// at a larger gain shift.
template <std::size_t K> std::array<row, K> at_shift(std::array<row, K> r, int k, int to) {
    const int by = to - k;
    for (int j = 0; j < 3 && by > 0; ++j) {
        r[K - 1][j] = (std::int32_t)((((std::int64_t)r[K - 1][j]) + ((std::int64_t)1 << (by - 1))) >> by);
    }
    return r;
}

enum class how { jump, ramp, fade_copied, fade_cold };

/// One change of design at frame `at`, over `n` frames, by `h`; the output.
template <typename S, std::size_t K>
std::vector<typename fmt<S>::storage> run(const catenae::biquad_design<S, K>& a, const catenae::biquad_design<S, K>& b,
                                          const std::vector<typename fmt<S>::storage>& in, std::size_t at,
                                          std::uint32_t n, how h, seen& s) {
    using st = typename fmt<S>::storage;
    std::vector<st> out(in.size());
    cascade<S, K> one{}, two{};
    const auto& ra = a.table();
    const auto& rb = b.table();
    const int   ka = a.gain_shift(), kb = b.gain_shift(), km = std::max(ka, kb);
    seen ignore;
    for (std::size_t f = 0; f < at; ++f) out[f] = one.frame(ra, ka, in[f], ignore);
    if (h == how::jump || n == 0) {
        for (std::size_t f = at; f < in.size(); ++f) out[f] = one.frame(rb, kb, in[f], s);
        return out;
    }
    if (h == how::ramp) {
        const auto sa = at_shift<K>(ra, ka, km);
        const auto eb = at_shift<K>(rb, kb, km);
        if (!one.rescale_last(ka - km)) s.wrapped = true;
        for (std::uint32_t m = 1; m <= n && at + m - 1 < in.size(); ++m) {
            std::array<row, K> r{};
            for (std::size_t i = 0; i < K; ++i)
                for (int j = 0; j < 5; ++j) {
                    const std::int64_t diff = (std::int64_t)eb[i][j] - sa[i][j];
                    r[i][j] = (std::int32_t)(eb[i][j] - diff * (std::int64_t)(n - m) / (std::int64_t)n);
                }
            out[at + m - 1] = one.frame(r, km, in[at + m - 1], s);
        }
        if (!one.rescale_last(km - kb)) s.wrapped = true;
        for (std::size_t f = at + n; f < in.size(); ++f) out[f] = one.frame(rb, kb, in[f], s);
        return out;
    }
    if (h == how::fade_copied) {
        two = one;
        if (!two.rescale_last(ka - kb)) s.wrapped = true;
    }
    for (std::uint32_t m = 1; m <= n && at + m - 1 < in.size(); ++m) {
        const std::size_t f  = at + m - 1;
        const st          ya = one.frame(ra, ka, in[f], ignore);
        const st          yb = two.frame(rb, kb, in[f], s);
        const std::int64_t mix = (std::int64_t)ya * (std::int64_t)(n - m) + (std::int64_t)yb * (std::int64_t)m;
        out[f] = (st)((mix + (mix >= 0 ? (std::int64_t)n / 2 : -(std::int64_t)n / 2)) / (std::int64_t)n);
    }
    for (std::size_t f = at + n; f < in.size(); ++f) out[f] = two.frame(rb, kb, in[f], s);
    return out;
}

/// B alone from the start: what the output settles to.
template <typename S, std::size_t K>
std::vector<typename fmt<S>::storage> settled(const catenae::biquad_design<S, K>& b,
                                              const std::vector<typename fmt<S>::storage>& in) {
    std::vector<typename fmt<S>::storage> out(in.size());
    cascade<S, K> c{};
    seen ignore;
    for (std::size_t f = 0; f < in.size(); ++f) out[f] = c.frame(b.table(), b.gain_shift(), in[f], ignore);
    return out;
}

template <typename S> std::vector<typename fmt<S>::storage> noise(std::size_t n, unsigned seed, double level = 0.999) {
    std::mt19937 g(seed);
    std::uniform_real_distribution<double> u(-level, level);
    std::vector<typename fmt<S>::storage> v(n);
    for (auto& x : v) x = (typename fmt<S>::storage)std::lround(u(g) * fmt<S>::fs);
    return v;
}

template <typename S> std::vector<typename fmt<S>::storage> sine(std::size_t n, double f, double level = 0.999) {
    std::vector<typename fmt<S>::storage> v(n);
    for (std::size_t i = 0; i < n; ++i) v[i] = (typename fmt<S>::storage)std::lround(level * std::sin(2 * M_PI * f * i) * fmt<S>::fs);
    return v;
}

template <typename S> std::vector<typename fmt<S>::storage> constant(std::size_t n, double level) {
    return std::vector<typename fmt<S>::storage>(n, (typename fmt<S>::storage)std::lround(level * fmt<S>::fs));
}

/// A cookbook section in S, or the program stops and says which was refused.
template <typename S> catenae::biquad_design<S> cb(catenae::biquad_response r, double f, double q, double g = 0.0) {
    auto d = catenae::biquad_design<S>::make({r, f, q, g});
    if (!d) { std::printf("refused %d %g %g %g\n", (int)r, f, q, g); std::exit(1); }
    return *d;
}

/// A Butterworth of order O in S.
template <typename S, std::size_t O> catenae::biquad_design<S, O / 2> bw(double fc) {
    auto d = catenae::butterworth_design<S, O>::make(fc);
    if (!d) { std::printf("refused Butterworth %zu at %g\n", O, fc); std::exit(1); }
    return *d;
}

/// The float card's eight unlike sections (CAT-RAMPED-BIQUAD-013), the low-pass at 0.05 and the
/// high-pass at 0.3 at Q 3 where float's are at Q 8: fixed point refuses those, past +12.04 dB.
template <typename S> std::array<catenae::biquad_design<S>, 8> unlike_sections() {
    using catenae::biquad_response;
    return {cb<S>(biquad_response::lowpass, 0.002, 0.7),       cb<S>(biquad_response::lowpass, 0.05, 3.0),
            cb<S>(biquad_response::highpass, 0.3, 3.0),        cb<S>(biquad_response::peaking, 0.01, 4.0, 11.0),
            cb<S>(biquad_response::peaking, 0.2, 4.0, -12.0),  cb<S>(biquad_response::notch, 0.25, 10.0),
            cb<S>(biquad_response::high_shelf, 0.1, 0.7, 9.0), cb<S>(biquad_response::bandpass_peak, 0.45, 20.0)};
}

/// A pair's inputs: full-scale noise and thirteen full-scale sines.
template <typename S> std::vector<std::vector<typename fmt<S>::storage>> inputs(std::size_t total, unsigned seed) {
    std::vector<std::vector<typename fmt<S>::storage>> ins;
    ins.push_back(noise<S>(total, seed));
    for (double f : {0.0015, 0.004, 0.01, 0.02, 0.04, 0.07, 0.1, 0.15, 0.2, 0.25, 0.3, 0.4, 0.45}) ins.push_back(sine<S>(total, f));
    return ins;
}

} // namespace fr

#endif // CATENAE_SKETCH_FIXED_RAMP_H
