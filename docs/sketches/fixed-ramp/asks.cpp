// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/fixed-ramp, R1, R3, R4, R6, R7): what each way of changing a fixed-point
// design asks of the joints with no word to wrap (a model in double over the same Q2.30 rows), what
// is left 2,000 frames after the change against the new design run alone, and the transient under
// a constant input. Not library code.
#include "fixed_ramp.h"
using namespace fr;
using catenae::biquad_response;


/// The cascade in double: joints in full scales, no word, the same rows.
template <std::size_t K> struct wide {
    std::array<double, K + 1> s1{}, s2{};
    double inner = 0, last = 0;
    double frame(const std::array<row, K>& r, int k, double x) {
        double v = x;
        for (std::size_t i = 0; i < K; ++i) {
            const double c0 = r[i][0] / 1073741824.0, c1 = r[i][1] / 1073741824.0, c2 = r[i][2] / 1073741824.0,
                         c3 = r[i][3] / 1073741824.0, c4 = r[i][4] / 1073741824.0;
            const double y = c0 * v + c1 * s1[i] + c2 * s2[i] - c3 * s1[i + 1] - c4 * s2[i + 1];
            s2[i] = s1[i];
            s1[i] = v;
            v     = y;
            if (i + 1 < K) inner = std::max(inner, std::fabs(y));
            else last = std::max(last, std::fabs(y));
        }
        s2[K] = s1[K];
        s1[K] = v;
        return std::clamp(std::ldexp(v, k), -1.0, 1.0);
    }
    void rescale_last(int shift) {
        s1[K] = std::ldexp(s1[K], shift);
        s2[K] = std::ldexp(s2[K], shift);
    }
};

/// One change at `at` over `n` frames by `h` in the model; peaks of the joints after `at`.
template <typename S, std::size_t K>
std::pair<double, double> wide_run(const catenae::biquad_design<S, K>& a, const catenae::biquad_design<S, K>& b,
                                   const std::vector<double>& in, std::size_t at, std::uint32_t n, how h) {
    const auto& ra = a.table();
    const auto& rb = b.table();
    const int   ka = a.gain_shift(), kb = b.gain_shift(), km = std::max(ka, kb);
    wide<K> one{}, two{};
    for (std::size_t f = 0; f < at; ++f) one.frame(ra, ka, in[f]);
    one.inner = one.last = 0;
    if (h == how::jump || n == 0) {
        for (std::size_t f = at; f < in.size(); ++f) one.frame(rb, kb, in[f]);
        return {one.inner, one.last};
    }
    if (h == how::ramp) {
        const auto sa = at_shift<K>(ra, ka, km);
        const auto eb = at_shift<K>(rb, kb, km);
        one.rescale_last(ka - km);
        for (std::uint32_t m = 1; m <= n && at + m - 1 < in.size(); ++m) {
            std::array<row, K> r{};
            for (std::size_t i = 0; i < K; ++i)
                for (int j = 0; j < 5; ++j) {
                    const std::int64_t diff = (std::int64_t)eb[i][j] - sa[i][j];
                    r[i][j] = (std::int32_t)(eb[i][j] - diff * (std::int64_t)(n - m) / (std::int64_t)n);
                }
            one.frame(r, km, in[at + m - 1]);
        }
        one.rescale_last(km - kb);
        for (std::size_t f = at + n; f < in.size(); ++f) one.frame(rb, kb, in[f]);
        return {one.inner, one.last};
    }
    if (h == how::fade_copied) {
        two = one;
        two.rescale_last(ka - kb);
        two.inner = two.last = 0;
    }
    for (std::size_t f = at; f < in.size(); ++f) two.frame(rb, kb, in[f]);
    return {two.inner, two.last};
}

const char* names[] = {"jump", "ramp", "fade_copied", "fade_cold"};

struct tally {
    double inner = 0, last = 0;
    int    runs = 0, past_word = 0;
    double residual = 0; // the largest difference from B alone after the change, in output LSBs
};

template <typename S, std::size_t K>
void pair(const catenae::biquad_design<S, K>& a, const catenae::biquad_design<S, K>& b, std::array<tally, 4>& t,
          unsigned& seed) {
    constexpr std::size_t at = 4000;
    for (std::uint32_t n : {48u, 480u, 4800u}) {
        const std::size_t total = at + n + 4000;
        const auto ins = inputs<S>(total, ++seed);
        for (int h = 0; h < 4; ++h) {
            double inner = 0, last = 0, resid = 0;
            for (const auto& in : ins) {
                std::vector<double> x(in.size());
                for (std::size_t i = 0; i < in.size(); ++i) x[i] = in[i] / fmt<S>::fs;
                const auto p = wide_run<S, K>(a, b, x, at, h == 0 ? 0 : n, (how)h);
                inner = std::max(inner, p.first);
                last  = std::max(last, p.second);
                seen s;
                const auto out = run<S, K>(a, b, in, at, h == 0 ? 0 : n, (how)h, s);
                if (!s.wrapped) { // what is left 2,000 frames after the change ends, against B alone
                    const auto ref = settled<S, K>(b, in);
                    for (std::size_t f = at + n + 2000; f < total; ++f)
                        resid = std::max(resid, std::fabs((double)out[f] - (double)ref[f]));
                }
            }
            t[h].runs++;
            t[h].inner = std::max(t[h].inner, inner);
            t[h].last  = std::max(t[h].last, last);
            t[h].past_word += std::max(inner, last) >= fmt<S>::word;
            t[h].residual = std::max(t[h].residual, resid);
        }
    }
}

void report(const char* title, const std::array<tally, 4>& t) {
    std::printf("  %s\n", title);
    for (int h = 0; h < 4; ++h)
        std::printf("    %-12s asks up to %6.2f FS inner, %6.2f FS last; past the word in %3d of %3d; "
                    "left after 2,000 frames %.0f LSB\n",
                    names[h], t[h].inner, t[h].last, t[h].past_word, t[h].runs, t[h].residual);
}

/// The float card's constant input: a low-pass at 0.01 settled, then one at 0.1, both Q 0.7071.
template <typename S> void constant_case() {
    const auto a = cb<S>(biquad_response::lowpass, 0.01, 0.7071);
    const auto b = cb<S>(biquad_response::lowpass, 0.1, 0.7071);
    constexpr std::size_t at = 20000;
    const double level = 0.5;
    const auto in = constant<S>(at + 4800 + 4000, level);
    const double lsb = 1.0 / fmt<S>::fs;
    std::printf("  constant input of %.1f, low-pass 0.01 -> 0.1 (Q 0.7071), k %d -> %d\n", level, a.gain_shift(),
                b.gain_shift());
    for (int h = 0; h < 4; ++h)
        for (std::uint32_t n : {48u, 480u, 4800u}) {
            if (h == 0 && n != 48) continue;
            seen s;
            const auto out = run<S, 1>(a, b, in, at, h == 0 ? 0 : n, (how)h, s);
            double dev = 0, step = 0;
            for (std::size_t f = at; f < out.size(); ++f) {
                dev  = std::max(dev, std::fabs(out[f] * lsb - out[at - 1] * lsb));
                step = std::max(step, std::fabs((double)out[f] - (double)out[f - 1]) * lsb);
            }
            std::printf("    %-12s %5u frames: leaves its level by %.6f, largest step %.6f%s\n", names[h], h ? n : 0, dev,
                        step, s.wrapped ? " (wrapped)" : "");
        }
}

template <typename S> void all(const char* fmtname) {
    std::printf("== %s (a joint holds %.0f full scales)\n", fmtname, fmt<S>::word);
    unsigned seed = 100;
    {
        const auto sec = unlike_sections<S>();
        std::array<tally, 4> t{}, same_k{}, other_k{};
        for (std::size_t i = 0; i < sec.size(); ++i)
            for (std::size_t j = 0; j < sec.size(); ++j)
                if (i != j) {
                    std::array<tally, 4> one{};
                    pair<S, 1>(sec[i], sec[j], one, seed);
                    auto& into = sec[i].gain_shift() == sec[j].gain_shift() ? same_k : other_k;
                    for (int h = 0; h < 4; ++h)
                        for (auto* d : {&t[h], &into[h]}) {
                            d->inner = std::max(d->inner, one[h].inner);
                            d->last  = std::max(d->last, one[h].last);
                            d->runs += one[h].runs;
                            d->past_word += one[h].past_word;
                            d->residual = std::max(d->residual, one[h].residual);
                        }
                }
        report("unlike single sections", t);
        report("  of them, the same gain shift", same_k);
        report("  of them, another gain shift", other_k);
    }
    {
        std::array<tally, 4> t{};
        pair<S, 4>(bw<S, 8>(0.01), bw<S, 8>(0.4), t, seed);
        pair<S, 4>(bw<S, 8>(0.4), bw<S, 8>(0.01), t, seed);
        report("Butterworth order 8, 0.01 <-> 0.4", t);
    }
    {
        std::array<tally, 4> t{};
        for (double f : {0.005, 0.02, 0.1, 0.3})
            for (double q : {0.7, 2.0, 8.0})
                for (int g = -12; g < 11; g += 2)
                    pair<S, 1>(cb<S>(biquad_response::peaking, f, q, g), cb<S>(biquad_response::peaking, f, q, g + 1), t, seed);
        for (double f : {0.005, 0.02, 0.1})
            for (int g = -12; g < 9; g += 3) {
                pair<S, 1>(cb<S>(biquad_response::low_shelf, f, 0.7, g), cb<S>(biquad_response::low_shelf, f, 0.7, g + 1), t, seed);
                pair<S, 1>(cb<S>(biquad_response::high_shelf, f, 0.7, g), cb<S>(biquad_response::high_shelf, f, 0.7, g + 1), t, seed);
            }
        report("adjustments: +1 dB on a peak or shelf", t);
    }
    {
        std::array<tally, 4> t{};
        for (double f : {0.003, 0.01, 0.05, 0.2})
            for (double ratio : {1.0595, 2.0})
                for (double q : {0.7071, 2.0}) {
                    pair<S, 1>(cb<S>(biquad_response::lowpass, f, q), cb<S>(biquad_response::lowpass, f * ratio, q), t, seed);
                    pair<S, 1>(cb<S>(biquad_response::highpass, f, q), cb<S>(biquad_response::highpass, f * ratio, q), t, seed);
                }
        for (double f : {0.003, 0.01, 0.05, 0.2})
            for (double ratio : {1.0595, 2.0}) {
                pair<S, 2>(bw<S, 4>(f), bw<S, 4>(f * ratio), t, seed);
                pair<S, 4>(bw<S, 8>(f), bw<S, 8>(f * ratio), t, seed);
                pair<S, 4>(bw<S, 8>(f * ratio), bw<S, 8>(f), t, seed);
            }
        report("adjustments: a cutoff by a semitone or an octave", t);
    }
    constant_case<S>();
}

int main() {
    all<catenae::q15>("q15");
    all<catenae::q31>("q31");
}
