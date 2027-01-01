// Copyright 2026 Timothy Place
//
// reading_edges.cpp: three edges of the float reading, each against the held words in long double.
//   1 a notch at 0.25 whose b2 is k float steps under b0, so its zero is beside the circle and not on it: the
//     float reading's delay at 0.25 and at the next float frequency, the words' own delay there, and what the
//     rows designer states;
//   2 a row whose numerator is scaled by g: the float reading's gain over g (the response's two parts, their
//     magnitude taken in double), and its delay;
//   3 a first-order high-pass row read toward DC. Its zero is on the circle at DC, so its numerator's delay is
//     half a frame at every other frequency and the whole delay is flat there; long double loses 1 - cos under
//     about 1e-10, so the reference is the words' delay at 1e-6.
#include "rows_support.h"

int main() {
    for (int k : {0, 1, 8, 32, 64, 256}) {
        float b2 = 0.9f;
        for (int i = 0; i < k; ++i) b2 = std::nextafterf(b2, 0.0f);
        const row5 r{0.9, 0.0, static_cast<double>(b2), 0.0, 0.81};
        const auto d = biquad_design<float, 1>::from_spec(biquad_rows<1>{{{r}}, 0.0, latency_band::everywhere});
        if (!d) {
            std::printf("1 notch, b2 %d float steps under b0: %s\n", k, said(d));
            continue;
        }
        const auto  held = held_rows(*d);
        const float next = std::nextafterf(0.25f, 1.0f);
        std::printf("1 notch at 0.25, b2 %3d float steps under b0: the float reading's delay at 0.25 %-10.6g the words' %-13.6g at the next float "
                    "frequency %-10.6g the words' %-13.6g the designer states %g +- %g\n",
                    k, static_cast<double>(group_delay_at(*d, 0.25f)), delay_at(held, 0.25), static_cast<double>(group_delay_at(*d, next)),
                    delay_at(held, static_cast<double>(next)), static_cast<double>(d->latency().nominal), static_cast<double>(d->latency().deviation));
    }
    const row5 base = lowpass(0.05, 0.7071);
    for (double g : {1e-36, 1e-25, 1e-18, 1.0, 1e18, 1e25, 1e36}) {
        const row5 r{base[0] * g, base[1] * g, base[2] * g, base[3], base[4]};
        const auto d = biquad_design<float, 1>::from_table({{{static_cast<float>(r[0]), static_cast<float>(r[1]), static_cast<float>(r[2]),
                                                             static_cast<float>(r[3]), static_cast<float>(r[4])}}},
                                                           biquad_numbers{});
        const auto h = response_at(d, 0.01f);
        std::printf("2 a low-pass's numerator times %-6g the float reading's gain at 0.01 over g %-10.6g the words' %-10.6g its delay %-9.6g the words' %g\n",
                    g, static_cast<double>(std::hypot(h.re, h.im)) / g, gain_at(held_rows(d), 0.01) / g, static_cast<double>(group_delay_at(d, 0.01f)),
                    delay_at(held_rows(d), 0.01));
    }
    const double a1 = -0.9391, gain = 0.96955;
    const auto   hp = biquad_design<float, 1>::from_table({{{static_cast<float>(gain), static_cast<float>(-gain), 0.0f, static_cast<float>(a1), 0.0f}}},
                                                          biquad_numbers{});
    for (float f : {0.0f, 1e-30f, 1e-21f, 1e-12f, 1e-6f})
        std::printf("3 a first-order high-pass row read at %-6g the float reading's delay %-9.6g the words' at 1e-6, in long double, %g\n",
                    static_cast<double>(f), static_cast<double>(group_delay_at(hp, f)), delay_at(held_rows(hp), 1e-6));
}
