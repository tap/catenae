/// @file howl_materials.h
/// @brief The howl guard's loop materials: a held note, a chord and speech, each at unit RMS, and
/// their names.
//
// Copyright 2026 Timothy Place
//
// Carried from MuTap's tests/support/howl_materials.h at c6ce7a7 (NOTICE.md), as much of it as the
// guard's loop rows play: `voiced`, a held 300 Hz note (`voiced_near_end` at 160 frames); `music`,
// an A major chord (`music_near_end`); and `speech` (`ar_near_end`), each closed_loop.h's, so that a
// material here is MuTap's of the same name and seed. MuTap's nine others are its detector's
// false-trip battery's, which the library's own detector brings. A long scene reads its material as a
// stream, a block at a time, the same values frame for frame, so that it holds a block and not its
// whole near end: the M55's heap is 2 MB, and 20 s in `double` are 7.7 MB.

#ifndef CATENAE_TESTS_SUPPORT_CANCELLERS_HOWL_MATERIALS_H
#define CATENAE_TESTS_SUPPORT_CANCELLERS_HOWL_MATERIALS_H

#include <cmath>
#include <cstddef>
#include <random>
#include <vector>

#include "cancellers/closed_loop.h"
#include "cancellers/portable_random.h"

namespace catenae_test {

    namespace cancellers {

        /// What a singer sings.
        enum class howl_material {
            voiced, ///< a held note at 300 Hz
            music,  ///< a low chord of A major
            speech, ///< white noise through the speech-like envelope
        };


        /// Its name, as MuTap's rows print it.
        inline const char* howl_material_name(howl_material m) {
            switch (m) {
            case howl_material::voiced:
                return "voiced";
            case howl_material::music:
                return "music";
            case howl_material::speech:
                return "speech";
            }
            return "?";
        }


        /// n frames of material m at `seed`.
        inline std::vector<double> howl_material_signal(howl_material m, std::size_t n, unsigned seed) {
            switch (m) {
            case howl_material::voiced:
                return voiced_near_end<double>(n, seed, 160);
            case howl_material::music:
                return music_near_end<double>(n, seed);
            case howl_material::speech:
                return ar_near_end<double>(n, seed);
            }
            return std::vector<double>(n, 0.0);
        }


        /// Material m as a stream: `howl_material_signal(m, n, seed)` a block at a time, the same
        /// values, its scale to unit RMS found by a first pass over the n frames; zeros past them.
        /// A held note's period is `pitch_period`.
        class howl_material_stream {
          public:
            howl_material_stream(howl_material m, std::size_t n, unsigned seed, std::size_t pitch_period = 160)
            : m_mat(m)
            , m_n(n)
            , m_seed(seed)
            , m_period(pitch_period) {
                restart();
                double energy = 0.0;
                for (std::size_t i = 0; i < n; ++i) {
                    const double w = raw();
                    energy += w * w;
                }
                m_scale = std::sqrt(static_cast<double>(n) / energy);
                restart();
            }

            /// The next `frames` frames into out.
            void next(double* out, std::size_t frames) {
                for (std::size_t f = 0; f < frames; ++f) {
                    out[f] = m_i < m_n ? raw() * m_scale : 0.0;
                }
            }

          private:
            void restart() {
                m_gen.seed(m_seed);
                m_dist  = normal<double>(0.0, 1.0);
                m_s1[0] = 0.0;
                m_s1[1] = 0.0;
                m_s2[0] = 0.0;
                m_s2[1] = 0.0;
                m_i     = 0;
            }

            /// The next frame before the scale, as closed_loop.h's generator makes it.
            double raw() {
                const std::size_t i = m_i++;
                if (m_mat == howl_material::music) {
                    const double f0[]        = {55.0 / 48000.0, 69.296 / 48000.0, 82.407 / 48000.0};
                    const double phase[3][4] = {{0.1, 1.9, 4.2, 0.7}, {2.3, 5.1, 1.4, 3.8}, {0.9, 3.3, 5.7, 2.2}};
                    const double t           = static_cast<double>(i);
                    double       s           = 0.0;
                    for (int voice = 0; voice < 3; ++voice) {
                        for (int h = 1; h <= 4; ++h) {
                            s += (1.0 / h) * std::sin(2.0 * loop_pi * f0[voice] * h * t + phase[voice][h - 1]);
                        }
                    }
                    s += 0.01 * m_dist(m_gen);
                    return s;
                }
                const double a1[] = {-2.0 * 0.97 * std::cos(0.03 * 2.0 * loop_pi), 0.97 * 0.97};
                const double a2[] = {-2.0 * 0.95 * std::cos(0.11 * 2.0 * loop_pi), 0.95 * 0.95};
                double       w    = 0.0;
                if (m_mat == howl_material::voiced) {
                    w = (i % m_period == 0) ? std::sqrt(static_cast<double>(m_period)) : 0.0;
                    w += 0.01 * m_dist(m_gen);
                }
                else {
                    w = m_dist(m_gen);
                }
                w        = w - a1[0] * m_s1[0] - a1[1] * m_s1[1];
                m_s1[1]  = m_s1[0];
                m_s1[0]  = w;
                w        = w - a2[0] * m_s2[0] - a2[1] * m_s2[1];
                m_s2[1]  = m_s2[0];
                m_s2[0]  = w;
                return w;
            }

            howl_material  m_mat;
            std::size_t    m_n;
            unsigned       m_seed;
            std::size_t    m_period;
            std::mt19937   m_gen;
            normal<double> m_dist;
            double         m_s1[2] = {0.0, 0.0};
            double         m_s2[2] = {0.0, 0.0};
            std::size_t    m_i     = 0;
            double         m_scale = 1.0;
        };


        /// White noise of unit variance from `seed`, `period` frames repeated: closed_loop.h's
        /// `white_near_end(period, seed)` read cyclically, a frame at a time.
        class cyclic_white_stream {
          public:
            cyclic_white_stream(std::size_t period, unsigned seed)
            : m_period(period)
            , m_seed(seed) {
                m_gen.seed(m_seed);
            }

            /// The next frame.
            double next() {
                if (m_i == m_period) {
                    m_gen.seed(m_seed);
                    m_dist = normal<double>(0.0, 1.0);
                    m_i    = 0;
                }
                ++m_i;
                return m_dist(m_gen);
            }

          private:
            std::size_t    m_period;
            unsigned       m_seed;
            std::mt19937   m_gen;
            normal<double> m_dist = normal<double>(0.0, 1.0);
            std::size_t    m_i    = 0;
        };

    } // namespace cancellers

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CANCELLERS_HOWL_MATERIALS_H
