/// @file loudspeaker_band.h
/// @brief The loudspeaker's band every closed-loop path passes through: an 80 Hz Butterworth
/// highpass of order 2 and a 16 kHz Butterworth lowpass of order 4, applied to a room as a finite
/// response.
//
// Copyright 2026 Timothy Place
//
// Carried from MuTap's tests/support/loudspeaker_band.h at c6ce7a7 (NOTICE.md), expression for
// expression: each section bilinear, prewarped at its corner at 48 kHz, run in double in the
// transposed direct form II. A room alone is full band from DC, and a loudspeaker cannot drive the
// loop at 4 to 22 Hz where a raw room can put the loop's limit, so each closed-loop claim's path is
// band-limited. The room is zero-padded to `taps`, filtered and truncated to `taps`, the filters'
// ring past the end dropped, and not normalised again: the band takes its loss.

#ifndef CATENAE_TESTS_SUPPORT_CANCELLERS_LOUDSPEAKER_BAND_H
#define CATENAE_TESTS_SUPPORT_CANCELLERS_LOUDSPEAKER_BAND_H

#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace catenae_test {

    namespace cancellers {

        /// pi, the double nearest it.
        inline constexpr double loop_pi = 3.141592653589793238462643383279502884;

        /// One section, a0 = 1: y = b0 x + b1 x1 + b2 x2 - a1 y1 - a2 y2.
        struct band_section {
            double b0;
            double b1;
            double b2;
            double a1;
            double a2;
        };

        /// The section of quality q bilinear at fs, prewarped at fc, a highpass or a lowpass.
        inline band_section bilinear_section(double fc, double q, double fs, bool highpass) {
            const double k    = std::tan(loop_pi * fc / fs);
            const double k2   = k * k;
            const double norm = 1.0 / (1.0 + k / q + k2);
            const double b0   = highpass ? norm : k2 * norm;
            return {b0, highpass ? -2.0 * b0 : 2.0 * b0, b0, 2.0 * (k2 - 1.0) * norm, (1.0 - k / q + k2) * norm};
        }


        /// The band's three sections: the highpass of q 1/sqrt 2 and the lowpass's two pole pairs, of
        /// q 1 / (2 cos(pi/8)) and 1 / (2 cos(3 pi/8)).
        inline std::array<band_section, 3> loudspeaker_band_sections(double fs = 48000.0) {
            return {bilinear_section(80.0, 1.0 / 1.414213562373095048801688724209698079, fs, true),
                    bilinear_section(16000.0, 1.0 / (2.0 * std::cos(loop_pi / 8.0)), fs, false),
                    bilinear_section(16000.0, 1.0 / (2.0 * std::cos(3.0 * loop_pi / 8.0)), fs, false)};
        }


        /// A room of n taps zero-padded to `taps`, through the band in double, its first `taps`.
        template <typename T>
        std::vector<double> loudspeaker_band(const T* rir, std::size_t n, std::size_t taps = 4096,
                                             double fs = 48000.0) {
            std::vector<double> x(taps, 0.0);
            for (std::size_t i = 0; i < n && i < taps; ++i) {
                x[i] = static_cast<double>(rir[i]);
            }
            for (const band_section& s : loudspeaker_band_sections(fs)) {
                double z1 = 0.0;
                double z2 = 0.0;
                for (double& v : x) {
                    const double in  = v;
                    const double out = s.b0 * in + z1;
                    z1               = s.b1 * in - s.a1 * out + z2;
                    z2               = s.b2 * in - s.a2 * out;
                    v                = out;
                }
            }
            return x;
        }

    } // namespace cancellers

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CANCELLERS_LOUDSPEAKER_BAND_H
