// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/fixed-ramp, R9 to R11): a biquad whose every section saturates to its
// joint's word on every frame, beside the library's, which wraps: biquad's three limits that
// state a wrap (CAT-BIQUAD-010, 013 and 017), the jump and the ramp between unlike filters, and
// whether the two give the same bits wherever nothing overflows. With --list it prints each
// saturating run that is still wrong. Not library code.
#include <string>

#include "fixed_ramp.h"
using namespace fr;
using catenae::biquad_response;

/// One frame, each section's exact value clamped to the joint's word: the saturating section.
template <typename S, std::size_t K>
typename fmt<S>::storage sat_frame(cascade<S, K>& c, const std::array<row, K>& r, int k, typename fmt<S>::storage x,
                                   bool& clipped) {
    using joint = typename fmt<S>::joint;
    joint* s1 = c.j.data();
    joint* s2 = c.j.data() + K + 1;
    joint  v  = d::iir_ladder<typename fmt<S>::storage>::input(x);
    for (std::size_t i = 0; i < K; ++i) {
        const auto& q   = r[i];
        __int128    acc = (__int128)q[0] * v + (__int128)q[1] * s1[i] + (__int128)q[2] * s2[i] - (__int128)q[3] * s1[i + 1] -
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

enum class arith { wraps, saturates };

/// With --list, each saturating run still wrong 18,000 frames on is printed.
bool g_list = false;

/// One frame by either arithmetic.
template <typename S, std::size_t K>
typename fmt<S>::storage step(arith a, cascade<S, K>& c, const std::array<row, K>& r, int k, typename fmt<S>::storage x,
                              bool& overflowed) {
    if (a == arith::saturates) return sat_frame<S, K>(c, r, k, x, overflowed);
    seen s;
    const auto y = c.frame(r, k, x, s);
    overflowed   = overflowed || s.wrapped;
    return y;
}

/// The exact design in long double: one section, its rows as Q2.30 says, output times 2^k.
struct exact1 {
    long double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    long double step(const row& r, int k, long double x) {
        const long double c0 = r[0] / 1073741824.0L, c1 = r[1] / 1073741824.0L, c2 = r[2] / 1073741824.0L,
                          c3 = r[3] / 1073741824.0L, c4 = r[4] / 1073741824.0L;
        const long double y = c0 * x + c1 * x1 + c2 * x2 - c3 * y1 - c4 * y2;
        x2 = x1; x1 = x; y2 = y1; y1 = y;
        return std::ldexp(y, k);
    }
};

/// A limit's case through one section: frames of the wrong sign where the exact output is past
/// `beyond`, and the largest error where the exact output is within full scale, in full scales,
/// over the frames from `from`.
template <typename S>
void limit_case(const char* name, const catenae::biquad_design<S>& d, const std::vector<typename fmt<S>::storage>& in,
                std::size_t from, double beyond) {
    for (arith a : {arith::wraps, arith::saturates}) {
        cascade<S, 1> c{};
        exact1        e;
        std::size_t   opposite = 0;
        double        inside   = 0;
        bool          over     = false;
        for (std::size_t i = 0; i < in.size(); ++i) {
            const auto   y    = step<S, 1>(a, c, d.table(), d.gain_shift(), in[i], over);
            const double want = (double)e.step(d.table()[0], d.gain_shift(), in[i] / (long double)fmt<S>::fs);
            if (i < from) continue;
            if (std::fabs(want) > beyond && (want < 0) != (y < 0)) ++opposite;
            if (std::fabs(want) < 1.0) inside = std::max(inside, std::fabs(y / fmt<S>::fs - want));
        }
        std::printf("    %-28s %-9s %4zu frames of the wrong sign; error where the design is inside full scale %.6f\n",
                    name, a == arith::wraps ? "wraps" : "saturates", opposite, inside);
    }
}

template <typename S> void limits() {
    const double top = fmt<S>::fs - 1;
    {   // CAT-BIQUAD-010: a full-scale square at the resonance of a low-pass of Q 3.9 at 0.05
        std::vector<typename fmt<S>::storage> in(4000);
        for (std::size_t i = 0; i < in.size(); ++i) in[i] = (typename fmt<S>::storage)(i % 20 < 10 ? top : -top);
        limit_case<S>("square at a resonance (010)", cb<S>(biquad_response::lowpass, 0.05, 3.9), in, 0, 1.0);
    }
    {   // CAT-BIQUAD-017: a full-scale sine switched on at 16 degrees, a +12 dB peak of Q 0.2 at 0.05
        std::vector<typename fmt<S>::storage> in(20000);
        for (std::size_t i = 0; i < in.size(); ++i)
            in[i] = (typename fmt<S>::storage)std::lround(top * std::sin(2 * M_PI * 0.05 * i + 16 * M_PI / 180));
        limit_case<S>("sine switched on (017)", cb<S>(biquad_response::peaking, 0.05, 0.2, 12.0), in, 16000, 0.5);
    }
    {   // CAT-BIQUAD-013: the input matched to a +11 dB peak of Q 40 at 0.03, then that input again
        const auto d = cb<S>(biquad_response::peaking, 0.03, 40.0, 11.0);
        exact1     e;
        const std::size_t n = 3000;
        std::vector<long double> h(n);
        for (std::size_t i = 0; i < n; ++i) h[i] = e.step(d.table()[0], 0, i == 0 ? 1.0L : 0.0L);
        std::vector<typename fmt<S>::storage> in(4 * n);
        for (std::size_t i = 0; i < in.size(); ++i)
            in[i] = (typename fmt<S>::storage)(h[n - 1 - i % n] < 0 ? -top : top);
        limit_case<S>("matched input (013)", d, in, 0, 1.0);
    }
}

struct count {
    int runs = 0, overflowed = 0, wrong = 0;
};

/// The jump or the ramp between a pair, by either arithmetic throughout: runs that overflow (wrap
/// or saturate) and runs still more than 1/100 FS from the new design alone 18,000 frames on.
template <typename S, std::size_t K>
void pair(const catenae::biquad_design<S, K>& a, const catenae::biquad_design<S, K>& b, std::array<count, 4>& c,
          unsigned& seed) {
    constexpr std::size_t at = 4000, total = at + 20000;
    const auto ins = inputs<S>(total, ++seed);
    const int  ka = a.gain_shift(), kb = b.gain_shift(), km = std::max(ka, kb);
    for (int m = 0; m < 4; ++m) {
        const arith ar = m % 2 == 0 ? arith::wraps : arith::saturates;
        const bool  ramp = m >= 2;
        for (std::uint32_t n : {48u, 480u, 4800u}) {
            if (!ramp && n != 48) continue;
            bool over = false, wrong = false;
            for (const auto& in : ins) {
                cascade<S, K> one{}, ref{};
                bool          o = false, ignore = false;
                std::vector<typename fmt<S>::storage> out(total), want(total);
                for (std::size_t f = 0; f < total; ++f) want[f] = step<S, K>(ar, ref, b.table(), kb, in[f], ignore);
                for (std::size_t f = 0; f < at; ++f) out[f] = step<S, K>(ar, one, a.table(), ka, in[f], ignore);
                std::size_t f = at;
                if (ramp) {
                    const auto sa = at_shift<K>(a.table(), ka, km);
                    const auto eb = at_shift<K>(b.table(), kb, km);
                    one.rescale_last(ka - km);
                    for (std::uint32_t q = 1; q <= n; ++q, ++f) {
                        std::array<row, K> r{};
                        for (std::size_t i = 0; i < K; ++i)
                            for (int j = 0; j < 5; ++j) {
                                const std::int64_t diff = (std::int64_t)eb[i][j] - sa[i][j];
                                r[i][j] = (std::int32_t)(eb[i][j] - diff * (std::int64_t)(n - q) / (std::int64_t)n);
                            }
                        out[f] = step<S, K>(ar, one, r, km, in[f], o);
                    }
                    for (auto* p : {&one.j[K], &one.j[2 * K + 1]}) { // back to the new shift, saturating
                        const __int128 w = (__int128)*p * ((__int128)1 << (km - kb));
                        const __int128 hi = std::numeric_limits<typename fmt<S>::joint>::max();
                        if (w > hi || w < -hi - 1) o = true;
                        *p = (typename fmt<S>::joint)std::clamp<__int128>(w, -hi - 1, hi);
                    }
                }
                for (; f < total; ++f) out[f] = step<S, K>(ar, one, b.table(), kb, in[f], o);
                double r = 0;
                for (std::size_t g = total - 2000; g < total; ++g) r = std::max(r, std::fabs((double)out[g] - (double)want[g]));
                over  = over || o;
                wrong = wrong || r > fmt<S>::fs / 100;
                if (g_list && ar == arith::saturates && r > fmt<S>::fs / 100) {
                    double peak = 0;
                    for (std::size_t g = total - 2000; g < total; ++g) peak = std::max(peak, std::fabs((double)want[g]));
                    std::printf("      %s, input %zu (0 the noise, then the sines from 0.0015): off by %.3f FS; the new "
                                "design alone peaks at %.4f FS\n",
                                ramp ? "ramp" : "jump", (std::size_t)(&in - &ins[0]), r / fmt<S>::fs, peak / fmt<S>::fs);
                }
            }
            c[m].runs++;
            c[m].overflowed += over;
            c[m].wrong += wrong;
        }
    }
}

void report(const char* t, const std::array<count, 4>& c) {
    std::printf("  %s\n", t);
    const char* names[] = {"jump, wraps", "jump, saturates", "ramp, wraps", "ramp, saturates"};
    for (int m = 0; m < 4; ++m)
        std::printf("    %-16s %3d of %3d runs overflow, %3d still off by over 1/100 FS 18,000 frames on\n", names[m],
                    c[m].overflowed, c[m].runs, c[m].wrong);
}

/// Wherever nothing overflows, the two arithmetics give the same bits: full-scale noise through
/// adjustments and the Butterworths, every frame compared.
template <typename S> void same_bits() {
    std::size_t frames = 0, differ = 0, runs_with_overflow = 0;
    unsigned    seed   = 7;
    auto one = [&](const auto& d) {
        using D = std::decay_t<decltype(d)>;
        constexpr std::size_t K = D::sections;
        const auto in = noise<S>(20000, ++seed, 0.5);
        cascade<S, K> w{}, s{};
        bool ow = false, os = false;
        std::size_t diff = 0;
        for (const auto x : in) {
            diff += step<S, K>(arith::wraps, w, d.table(), d.gain_shift(), x, ow) !=
                    step<S, K>(arith::saturates, s, d.table(), d.gain_shift(), x, os);
        }
        frames += in.size();
        if (ow || os) ++runs_with_overflow;
        else differ += diff;
    };
    for (double f : {0.005, 0.02, 0.1, 0.3})
        for (double q : {0.7, 2.0, 8.0})
            for (int g = -12; g < 12; g += 3) one(cb<S>(biquad_response::peaking, f, q, g));
    for (double f : {0.003, 0.01, 0.05, 0.2, 0.4}) {
        one(bw<S, 4>(f));
        one(bw<S, 8>(f));
    }
    std::printf("  half-scale noise through 106 designs, %zu frames: %zu runs overflow; %zu frames differ in the rest\n",
                frames, runs_with_overflow, differ);
}

template <typename S> void all(const char* name) {
    std::printf("== %s\n", name);
    std::printf("  biquad's limits that state a wrap, one section\n");
    limits<S>();
    unsigned seed = 100;
    {
        const auto           sec = unlike_sections<S>();
        std::array<count, 4> c{};
        for (std::size_t i = 0; i < 8; ++i)
            for (std::size_t j = 0; j < 8; ++j)
                if (i != j) pair<S, 1>(sec[i], sec[j], c, seed);
        report("unlike single sections", c);
    }
    {
        std::array<count, 4> c{};
        pair<S, 4>(bw<S, 8>(0.01), bw<S, 8>(0.4), c, seed);
        pair<S, 4>(bw<S, 8>(0.4), bw<S, 8>(0.01), c, seed);
        report("Butterworth order 8, 0.01 <-> 0.4", c);
    }
    same_bits<S>();
}

int main(int argc, char** argv) {
    g_list = argc > 1 && std::string(argv[1]) == "--list";
    all<catenae::q15>("q15");
    all<catenae::q31>("q31");
}
