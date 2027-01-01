// Copyright 2026 Timothy Place
//
// honest.cpp: what a reading is and is not. A float biquad and a float state-variable filter of the same
// spec, at 20 Hz of 192 kHz and of 48 kHz, each read four ways at five frequencies about the corner:
//   stage    the stage's own output: the transform of its response to an impulse of 1 (and of 1e-3), 2^21 frames
//   float    response_at and group_delay_at of the held words, read in float
//   double   the same held words read in double: the held words in exact arithmetic, to double's rounding
//   spec     the double design of the same spec: the spec's curve
// Gains in dB, delays in frames. (After the first review's x4.cpp and x5.cpp.)
#include <cmath>
#include <complex>
#include <cstdio>
#include <memory>
#include <vector>
#include <xmmintrin.h>

#include "catenae/biquad.h"
#include "catenae/response.h"
#include "catenae/svf.h"
using namespace catenae;
using cd = std::complex<double>;

double db(double re, double im) {
    return 10 * std::log10(re * re + im * im);
}

template <typename Stage, typename Design, typename Spec>
void go(const char* name, const Design& held, const Spec& spec, double fc) {
    constexpr int N = 1 << 21;
    for (float amp : {1.0f, 1e-3f}) {
        const auto c  = chain(Stage(held));
        auto       st = std::make_unique<typename decltype(chain(Stage(held)))::state>();
        auto       wk = std::make_unique<typename decltype(chain(Stage(held)))::workspace>();
        c.reset(*st);
        std::vector<float> x(N, 0.0f), y(N);
        x[0] = amp;
        c.process(*st, *wk, span<const float>(x), span<float>(y));
        for (double k : {0.1, 0.5, 1.0, 2.0, 10.0}) {
            const float f = static_cast<float>(fc * k);
            cd          h = 0, hn = 0, z = 1;
            const cd    r = std::polar(1.0, -2 * 3.14159265358979323846 * static_cast<double>(f));
            for (int i = 0; i < N; ++i) {
                h += static_cast<double>(y[static_cast<std::size_t>(i)]) * z;
                hn += static_cast<double>(i) * static_cast<double>(y[static_cast<std::size_t>(i)]) * z;
                z *= r;
                if ((i & 1023) == 0) {
                    z /= std::abs(z);
                }
            }
            const double stage_delay = (hn / h).real();
            h /= static_cast<double>(amp);
            const auto   a = response_at(held, f);
            const auto   b = response_at(held, static_cast<double>(f));
            const auto   s = response_at(spec, static_cast<double>(f));
            std::printf("%-22s impulse %-5g at %4.1f fc: gain stage %9.4f float %9.4f double %9.4f spec %9.4f dB | delay stage "
                        "%10.2f float %10.2f double %10.2f spec %10.2f\n",
                        name, static_cast<double>(amp), k, db(h.real(), h.imag()), db(static_cast<double>(a.re), static_cast<double>(a.im)),
                        db(b.re, b.im), db(s.re, s.im), stage_delay, static_cast<double>(group_delay_at(held, f)),
                        group_delay_at(held, static_cast<double>(f)), group_delay_at(spec, static_cast<double>(f)));
        }
    }
}

int main() {
    _mm_setcsr(_mm_getcsr() | 0x8040);
    struct one {
        const char*     name;
        biquad_response b;
        svf_response    s;
        double          q;
    };
    const one cases[] = {{"peaking Q 10 +12 dB", biquad_response::peaking, svf_response::bell, 10},
                         {"peaking Q 1 +12 dB", biquad_response::peaking, svf_response::bell, 1},
                         {"high-pass Q 0.7071", biquad_response::highpass, svf_response::highpass, 0.70710678118654752},
                         {"low-pass Q 0.7071", biquad_response::lowpass, svf_response::lowpass, 0.70710678118654752}};
    for (double fc : {20.0 / 192000, 20.0 / 48000}) {
        std::printf("== the corner %.6g of the rate\n", fc);
        for (const one& c : cases) {
            const auto sp = biquad_spec{}.with_response(c.b).with_frequency(fc).with_q(c.q).with_gain_db(12);
            const auto b  = biquad_design<float, 1>::from_spec(sp);
            const auto w  = biquad_design<double, 1>::from_spec(sp);
            const auto s  = svf_design<float, 1>::from_spec(svf_spec<float>{}
                                                               .with_response(c.s)
                                                               .with_frequency(static_cast<float>(fc))
                                                               .with_q(static_cast<float>(c.q))
                                                               .with_gain_db(12));
            char name[64];
            if (b && w) {
                std::snprintf(name, sizeof name, "biquad %s", c.name);
                go<biquad<float, 1, 1>>(name, *b, *w, fc);
            }
            if (s && w) {
                std::snprintf(name, sizeof name, "svf %s", c.name);
                go<svf<float, 1, 1>>(name, *s, *w, fc);
            }
        }
    }
}
