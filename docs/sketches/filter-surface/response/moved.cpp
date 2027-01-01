// Copyright 2026 Timothy Place
//
// moved.cpp: every number a design states, over a grid of specs, one line a design, so that the output
// of the unpatched tree and of the patched one are compared line by line (moved.py). Built over either tree.
// Each line: a key, then nominal latency, deviation, exact tail, practical tail, residue, and a hash of the
// design's held words (its rows, and a state-variable design's derived pairs), which no mend may move.
#include <cstdio>

#include "catenae/biquad_design.h"
#include "catenae/loudness_design.h"
#include "catenae/svf_controlled_design.h"
#include "catenae/svf_design.h"
using namespace catenae;

template <typename S>
const char* name() {
    return std::is_same<S, float>::value    ? "float"
           : std::is_same<S, double>::value ? "double"
           : std::is_same<S, q15>::value    ? "q15"
           : std::is_same<S, q31>::value    ? "q31"
                                            : "q4_27";
}

template <typename T>
unsigned long long hashed(const T& words, unsigned long long h = 1469598103934665603ull) {
    const auto* bytes = reinterpret_cast<const unsigned char*>(&words);
    for (std::size_t i = 0; i < sizeof words; ++i) {
        h = (h ^ bytes[i]) * 1099511628211ull;
    }
    return h;
}
template <typename S, std::size_t K>
unsigned long long words_of(const biquad_design<S, K>& d) {
    return hashed(d.table(), hashed(d.gain_shift()));
}
template <typename S, std::size_t K>
unsigned long long words_of(const svf_design<S, K>& d) {
    return hashed(d.rows(), hashed(d.derived()));
}

template <typename D>
void line(const char* family, const char* format, int response, double fc, double q, double gain, const D& d) {
    std::printf("%s %s r%d fc%.6g q%.4g g%g | %.9g %.9g %zu %zu %.9g %llu\n", family, format, response, fc, q, gain,
                static_cast<double>(d.latency().nominal), static_cast<double>(d.latency().deviation), d.tail_frames(),
                d.practical_tail_frames(), static_cast<double>(d.flush_residue()), words_of(d));
}

const double k_corners[] = {1.01e-5, 1e-4 * 1.01, 20.0 / 192000, 20.0 / 48000, 1e-3, 3e-3, 0.01, 0.03, 0.1, 0.2, 0.3, 0.4, 0.49};
const double k_qs[]      = {0.0625, 0.25, 0.5, 0.70710678118654752, 1, 2, 4, 8, 30, 90};

template <typename S>
void biquads() {
    for (int r = 0; r < 9; ++r) {
        for (double fc : k_corners) {
            for (double q : k_qs) {
                for (double g : {-12.0, 6.0}) {
                    if (r < 6 && g < 0) {
                        continue; // the gain is read by the last three alone
                    }
                    const auto d = biquad_design<S, 1>::from_spec(
                        biquad_spec{}.with_response(static_cast<biquad_response>(r)).with_frequency(fc).with_q(q).with_gain_db(g));
                    if (d) {
                        line("biquad", name<S>(), r, fc, q, g, *d);
                    }
                }
            }
        }
    }
    for (double fc : k_corners) {
        const auto b2 = butterworth_design<S, 2>::from_spec(butterworth_spec{fc});
        const auto b4 = butterworth_design<S, 4>::from_spec(butterworth_spec{fc});
        const auto b8 = butterworth_design<S, 8>::from_spec(butterworth_spec{fc});
        if (b2) {
            line("butterworth2", name<S>(), 0, fc, 0, 0, *b2);
        }
        if (b4) {
            line("butterworth4", name<S>(), 0, fc, 0, 0, *b4);
        }
        if (b8) {
            line("butterworth8", name<S>(), 0, fc, 0, 0, *b8);
        }
    }
    for (double rate : {8000.0, 16000.0, 32000.0, 44100.0, 48000.0, 96000.0, 192000.0}) {
        const auto k = k_weighting_design<S>::from_spec(loudness_spec{rate});
        if (k) {
            line("k_weighting", name<S>(), 0, rate, 0, 0, *k);
        }
    }
}

template <typename S, std::size_t Sections>
void svfs() {
    using real = typename svf_spec<S>::real;
    char family[32];
    std::snprintf(family, sizeof family, "svf%zu", Sections);
    for (int r = 0; r < 10; ++r) {
        for (double fc : k_corners) {
            for (double q : k_qs) {
                for (double g : {-12.0, 6.0}) {
                    if (r < 6 && g < 0) {
                        continue;
                    }
                    if (Sections > 1 && (q < 0.7 || q > 0.8)) {
                        continue; // a cascade reads its resonance, here 0
                    }
                    const auto d = svf_design<S, Sections>::from_spec(svf_spec<S>{}
                                                                         .with_response(static_cast<svf_response>(r))
                                                                         .with_frequency(static_cast<real>(fc))
                                                                         .with_q(static_cast<real>(q))
                                                                         .with_gain_db(static_cast<real>(g))
                                                                         .with_position(static_cast<real>(0.3)));
                    if (d) {
                        line(family, name<S>(), r, fc, q, g, *d);
                    }
                }
            }
        }
    }
}

template <typename S>
void controlled() {
    using real = typename svf_spec<S>::real;
    for (int r : {0, 1, 2, 3}) {
        for (double low : {0.001, 0.01}) {
            const auto d = svf_controlled_design<S, 1>::from_spec(
                svf_spec<S>{}.with_response(static_cast<svf_response>(r)).with_frequency(static_cast<real>(0.02)),
                svf_control_range<S>{static_cast<real>(low), static_cast<real>(0.4)});
            if (d) {
                line("svf_controlled", name<S>(), r, low, 0, 0, d->design());
            }
        }
    }
}

int main() {
    biquads<float>();
    biquads<double>();
    biquads<q15>();
    biquads<q31>();
    biquads<q4_27>();
    svfs<float, 1>();
    svfs<double, 1>();
    svfs<q15, 1>();
    svfs<q31, 1>();
    svfs<q4_27, 1>();
    svfs<float, 2>();
    svfs<float, 4>();
    svfs<double, 4>();
    svfs<q31, 4>();
    controlled<float>();
    controlled<q31>();
}
