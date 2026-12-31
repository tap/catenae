// Copyright 2026 Timothy Place
// What the sketch's programs share: the two specs written the same way, a stage run over a signal with a design
// changed part way, noise, and the thread's flush-to-zero. Throwaway; over the patched copy (cuts.patch).
#ifndef CUTS_SUPPORT_H
#define CUTS_SUPPORT_H
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <type_traits>
#include <vector>
#if defined(__SSE2__)
#include <xmmintrin.h>
#endif
#include "catenae/ramped_biquad.h"
#include "catenae/svf.h"

namespace cuts {
using namespace catenae;

inline void flush_to_zero() {
#if defined(__SSE2__)
    _mm_setcsr(_mm_getcsr() | 0x8040); // FTZ and DAZ, as an audio thread has them (CATENAE_FLUSH_TO_ZERO)
#endif
}

constexpr double pi = 3.14159265358979323846;

/// A cut asked of the biquad family: `hp` 0 a low-pass, 1 a high-pass; `order` 0 the type's own.
inline butterworth_spec bq(double f, int hp, unsigned order) {
    return butterworth_spec{}.with_cutoff(f).with_response(butterworth_response(hp)).with_order(order);
}

/// The same cut asked of the svf family.
template <typename S>
svf_spec<S> sv(double f, int hp, unsigned order, double resonance = 0.0, std::uint32_t ramp = 0) {
    using R = typename svf_spec<S>::real;
    return svf_spec<S>{}
        .with_response(svf_response(hp))
        .with_frequency(R(f))
        .with_order(order)
        .with_resonance(R(resonance))
        .with_ramp_frames(ramp);
}

/// 1.0 in S's storage, as a double.
template <typename S>
double one_of() {
    return std::is_floating_point<storage_t<S>>::value ? 1.0 : std::ldexp(1.0, format_traits<S>::fraction_bits);
}

/// A value of S from a double in full scales, rounded and held to the word.
template <typename S>
storage_t<S> to(double x) {
    using V = storage_t<S>;
    if (std::is_floating_point<V>::value) {
        return V(x);
    }
    const double v = std::nearbyint(x * one_of<S>());
    const double hi = double(std::numeric_limits<V>::max()), lo = double(std::numeric_limits<V>::min());
    return V(v > hi ? hi : (v < lo ? lo : v));
}

/// White noise in [-amp, amp), the same sequence in every format (an LCG's top bits).
struct lcg {
    std::uint32_t r = 1;
    double next() {
        r = r * 1664525u + 1013904223u;
        return double(std::int32_t(r)) / 2147483648.0;
    }
};

template <typename S>
std::vector<storage_t<S>> noise(std::size_t n, double amp, std::uint32_t seed = 1) {
    lcg g{seed};
    std::vector<storage_t<S>> x(n);
    for (auto& v : x) {
        v = to<S>(amp * g.next());
    }
    return x;
}

template <typename S>
std::vector<storage_t<S>> tone(std::size_t n, double amp, double cycles_per_sample) {
    std::vector<storage_t<S>> x(n);
    for (std::size_t i = 0; i < n; ++i) {
        x[i] = to<S>(amp * std::sin(2 * pi * cycles_per_sample * double(i)));
    }
    return x;
}

template <typename S>
std::vector<storage_t<S>> constant(std::size_t n, double amp) {
    return std::vector<storage_t<S>>(n, to<S>(amp));
}

/// A mono stage T over `x` in buffers of 64 frames, its design `a` up to frame `at` and `b` from there.
template <typename T, typename D, typename V>
std::vector<V> two(const D& a, const D& b, const std::vector<V>& x, std::size_t at) {
    T stage{a};
    auto st = std::make_unique<typename T::state>();
    typename T::workspace w{};
    stage_traits<T>::reset(stage, *st);
    std::vector<V> y(x.size());
    std::size_t i = 0;
    while (i < x.size()) {
        if (i == at) {
            stage.set_design(b);
        }
        const std::size_t end = i < at ? at : x.size();
        const std::size_t n = std::min<std::size_t>(64, end - i);
        stage.run(*st, w, span<const V>(x.data() + i, n), span<V>(y.data() + i, n));
        i += n;
    }
    return y;
}

/// The same with one design throughout.
template <typename T, typename D, typename V>
std::vector<V> through(const D& a, const std::vector<V>& x) {
    return two<T, D, V>(a, a, x, x.size());
}

template <typename V>
double largest(const std::vector<V>& y, std::size_t from, std::size_t to_end, double one) {
    double m = 0;
    for (std::size_t i = from; i < to_end; ++i) {
        m = std::max(m, std::fabs(double(y[i])) / one);
    }
    return m;
}

inline double db(double x) {
    return x > 0 ? 20 * std::log10(x) : -999.0;
}

} // namespace cuts
#endif
