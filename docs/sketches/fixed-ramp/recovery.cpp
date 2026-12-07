// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/fixed-ramp, R1, R2, R4, R6): which runs wrap and which are still wrong
// 18,000 frames after the change; the jump's wraps on a +1 dB adjustment by whether the gain shift
// changes, and with the last joint rescaled to the new shift. Not library code.
#include "fixed_ramp.h"
using namespace fr;
using catenae::biquad_response;


/// A jump that rescales the last joint's history to the new gain shift.
template <typename S, std::size_t K>
std::vector<typename fmt<S>::storage> jump_rescaled(const catenae::biquad_design<S, K>& a, const catenae::biquad_design<S, K>& b,
                                                    const std::vector<typename fmt<S>::storage>& in, std::size_t at, seen& s) {
    std::vector<typename fmt<S>::storage> out(in.size());
    cascade<S, K> one{};
    seen ignore;
    for (std::size_t f = 0; f < at; ++f) out[f] = one.frame(a.table(), a.gain_shift(), in[f], ignore);
    if (!one.rescale_last(a.gain_shift() - b.gain_shift())) s.wrapped = true;
    for (std::size_t f = at; f < in.size(); ++f) out[f] = one.frame(b.table(), b.gain_shift(), in[f], s);
    return out;
}

struct count {
    int runs = 0, wrapped = 0, stuck = 0;
};

/// Each method over one pair: wrapped, and still more than 1/100 of full scale from B alone in the
/// last 2,000 of 20,000 frames after the change.
template <typename S, std::size_t K>
void pair(const catenae::biquad_design<S, K>& a, const catenae::biquad_design<S, K>& b, std::array<count, 5>& c, unsigned& seed) {
    constexpr std::size_t at = 4000, total = at + 20000;
    const auto ins = inputs<S>(total, ++seed);
    for (int h = 0; h < 5; ++h)
        for (std::uint32_t n : {48u, 480u, 4800u}) {
            if ((h == 0 || h == 4) && n != 48) continue;
            bool w = false, st = false;
            for (const auto& in : ins) {
                seen s;
                const auto out = h == 4 ? jump_rescaled<S, K>(a, b, in, at, s) : run<S, K>(a, b, in, at, h == 0 ? 0 : n, (how)h, s);
                if (!s.wrapped) continue;
                w = true;
                const auto ref = settled<S, K>(b, in);
                double r = 0;
                for (std::size_t f = total - 2000; f < total; ++f) r = std::max(r, std::fabs((double)out[f] - (double)ref[f]));
                if (r > fmt<S>::fs / 100) st = true;
            }
            c[h].runs++;
            c[h].wrapped += w;
            c[h].stuck += st;
        }
}

const char* names[] = {"jump", "ramp", "fade_copied", "fade_cold", "jump_rescaled"};
void report(const char* t, const std::array<count, 5>& c) {
    std::printf("  %s\n", t);
    for (int h = 0; h < 5; ++h)
        std::printf("    %-14s %3d of %3d runs wrap; %3d still off by over 1/100 FS 18,000 frames on\n", names[h], c[h].wrapped,
                    c[h].runs, c[h].stuck);
}

template <typename S> void all(const char* name) {
    std::printf("== %s\n", name);
    unsigned seed = 100;
    {
        const auto sec = unlike_sections<S>();
        std::array<count, 5> c{};
        for (std::size_t i = 0; i < 8; ++i)
            for (std::size_t j = 0; j < 8; ++j)
                if (i != j) pair<S, 1>(sec[i], sec[j], c, seed);
        report("unlike single sections", c);
    }
    {
        std::array<count, 5> c{};
        pair<S, 4>(bw<S, 8>(0.01), bw<S, 8>(0.4), c, seed);
        pair<S, 4>(bw<S, 8>(0.4), bw<S, 8>(0.01), c, seed);
        report("Butterworth order 8, 0.01 <-> 0.4", c);
    }
    {
        std::array<count, 5> same{}, other{};
        int changes = 0, pairs = 0;
        for (double f : {0.005, 0.02, 0.1, 0.3})
            for (double q : {0.7, 2.0, 8.0})
                for (int g = -12; g < 11; g += 2) {
                    const auto a = cb<S>(biquad_response::peaking, f, q, g), b = cb<S>(biquad_response::peaking, f, q, g + 1);
                    ++pairs;
                    changes += a.gain_shift() != b.gain_shift();
                    pair<S, 1>(a, b, a.gain_shift() == b.gain_shift() ? same : other, seed);
                }
        for (double f : {0.005, 0.02, 0.1})
            for (int g = -12; g < 9; g += 3)
                for (auto r : {biquad_response::low_shelf, biquad_response::high_shelf}) {
                    const auto a = cb<S>(r, f, 0.7, g), b = cb<S>(r, f, 0.7, g + 1);
                    ++pairs;
                    changes += a.gain_shift() != b.gain_shift();
                    pair<S, 1>(a, b, a.gain_shift() == b.gain_shift() ? same : other, seed);
                }
        std::printf("  +1 dB adjustments: %d pairs, %d of them change the gain shift\n", pairs, changes);
        report("  the same gain shift", same);
        report("  another gain shift", other);
    }
}

int main() {
    all<catenae::q15>("q15");
    all<catenae::q31>("q31");
}
