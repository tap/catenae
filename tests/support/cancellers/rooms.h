/// @file rooms.h
/// @brief The cancellers' synthetic rooms, a random path under a decaying envelope, and the seed
/// sets a claim is measured over.
//
// Copyright 2026 Timothy Place
//
// Carried from MuTap's tests/support/rooms.h at c6ce7a7 (NOTICE.md), the same rooms from the same
// seeds through portable_random.h, so a room here is MuTap's on every standard library. A claim
// over closed loops asserts a median over seed sets, never one trajectory; the open-loop rows
// that need one seed say so. A closed-loop claim's room passes through the loudspeaker's band
// (loudspeaker_band.h), so that the loop's limit is decided where a loudspeaker plays.

#ifndef CATENAE_TESTS_SUPPORT_CANCELLERS_ROOMS_H
#define CATENAE_TESTS_SUPPORT_CANCELLERS_ROOMS_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <random>
#include <vector>

#include "cancellers/loudspeaker_band.h"
#include "cancellers/portable_random.h"

namespace catenae_test {

    namespace cancellers {

        /// A random FIR of unit energy under an exponential envelope of time constant taps / 4:
        /// the synthetic room, the path a canceller is to find.
        template <typename Sample>
        std::vector<Sample> random_decaying_rir(std::size_t taps, unsigned seed) {
            std::mt19937        gen(seed);
            normal<double>      dist(0.0, 1.0);
            std::vector<Sample> f(taps);
            double              energy = 0.0;
            for (std::size_t i = 0; i < taps; ++i) {
                const double v = dist(gen) * std::exp(-static_cast<double>(i) / (static_cast<double>(taps) / 4.0));
                f[i]           = static_cast<Sample>(v);
                energy += v * v;
            }
            for (Sample& v : f) {
                v = static_cast<Sample>(static_cast<double>(v) / std::sqrt(energy));
            }
            return f;
        }


        /// The same room scaled by the inverse of its norm rather than divided by it, MuTap's
        /// test_fdaf.cpp's `random_decaying_fir`, so that the NLMS core's scenes are MuTap's own.
        template <typename Sample>
        std::vector<Sample> random_decaying_fir(std::size_t taps, unsigned seed) {
            std::mt19937        gen(seed);
            normal<double>      dist(0.0, 1.0);
            std::vector<Sample> f(taps);
            double              energy = 0.0;
            for (std::size_t i = 0; i < taps; ++i) {
                const double v = dist(gen) * std::exp(-static_cast<double>(i) / (static_cast<double>(taps) / 4.0));
                f[i]           = static_cast<Sample>(v);
                energy += v * v;
            }
            const double scale = 1.0 / std::sqrt(energy);
            for (Sample& v : f) {
                v = static_cast<Sample>(static_cast<double>(v) * scale);
            }
            return f;
        }


        /// Gaussian noise of unit variance from mt19937 at `seed`, MuTap's white_noise.
        template <typename Sample>
        std::vector<Sample> white_noise(std::size_t n, unsigned seed) {
            std::mt19937        gen(seed);
            normal<double>      dist(0.0, 1.0);
            std::vector<Sample> x(n);
            for (Sample& v : x) {
                v = static_cast<Sample>(dist(gen));
            }
            return x;
        }


        /// Sample n of x through the FIR f, summed in double from the start of x.
        template <typename Sample>
        Sample convolved(const std::vector<Sample>& x, const std::vector<Sample>& f, std::size_t n) {
            double            acc  = 0.0;
            const std::size_t kmax = (n + 1 < f.size()) ? n + 1 : f.size();
            for (std::size_t k = 0; k < kmax; ++k) {
                acc += static_cast<double>(f[k]) * static_cast<double>(x[n - k]);
            }
            return static_cast<Sample>(acc);
        }


        /// x through the FIR f, summed in double from the start of x.
        template <typename Sample>
        std::vector<Sample> convolve(const std::vector<Sample>& x, const std::vector<Sample>& f) {
            std::vector<Sample> y(x.size(), Sample(0));
            for (std::size_t n = 0; n < x.size(); ++n) {
                y[n] = convolved(x, f, n);
            }
            return y;
        }

        /// A room through the loudspeaker's band at 48 kHz, in double and truncated to its own
        /// length, so that a canceller of the room's length still spans it; not normalised again.
        template <typename Sample>
        std::vector<Sample> band_limited(const std::vector<Sample>& path) {
            const std::vector<double> banded = loudspeaker_band(path.data(), path.size(), path.size());
            std::vector<Sample>       out(banded.size());
            for (std::size_t i = 0; i < banded.size(); ++i) {
                out[i] = static_cast<Sample>(banded[i]);
            }
            return out;
        }


        /// The leakage path from the other singer to microphone `mic` of two, MuTap's
        /// two_mic_loop.h's: a direct arrival at 96 frames (microphone 0) or 144 (microphone 1)
        /// and a 256-tap decaying tail 6 dB below it, of its own seed, at unit energy.
        inline std::vector<double> leakage_path(std::size_t mic) {
            const std::size_t   delay      = (mic == 0) ? 96 : 144;
            const auto          tail       = random_decaying_rir<double>(256, 500U + static_cast<unsigned>(mic));
            const double        tail_scale = std::pow(10.0, -6.0 / 20.0);
            std::vector<double> h(delay, 0.0);
            h.push_back(1.0);
            for (const double v : tail) {
                h.push_back(tail_scale * v);
            }
            double energy = 0.0;
            for (const double v : h) {
                energy += v * v;
            }
            for (double& v : h) {
                v /= std::sqrt(energy);
            }
            return h;
        }


        /// Microphone `mic`'s near end, MuTap's `near_end_at`: its own singer and the other through
        /// `leakage_path(mic)`, the leak's RMS `leak_db` under the singer's own over the signal;
        /// at or below -200 dB, the singer alone.
        inline std::vector<double> near_end_at(std::size_t mic, const std::vector<double>& own,
                                               const std::vector<double>& other, double leak_db) {
            std::vector<double> x = own;
            if (leak_db <= -200.0) {
                return x;
            }
            const std::vector<double> h = leakage_path(mic);
            std::vector<double>       l(own.size(), 0.0);
            for (std::size_t n = 0; n < own.size(); ++n) {
                double acc = 0.0;
                for (std::size_t k = 0; k < h.size() && k <= n; ++k) {
                    acc += h[k] * other[n - k];
                }
                l[n] = acc;
            }
            double e_own  = 0.0;
            double e_leak = 0.0;
            for (std::size_t n = 0; n < own.size(); ++n) {
                e_own += own[n] * own[n];
                e_leak += l[n] * l[n];
            }
            const double g = std::pow(10.0, leak_db / 20.0) * std::sqrt(e_own / e_leak);
            for (std::size_t n = 0; n < own.size(); ++n) {
                x[n] += g * l[n];
            }
            return x;
        }


        /// The seed sets of a claim: set k moves each near-end seed of a test by 20 k, set 0
        /// being the test's own seed.
        inline constexpr unsigned claim_seed_sets = 5;

        /// The step between seed sets.
        inline constexpr unsigned seed_stride = 20;

        /// Seed `base` in set `set`.
        constexpr unsigned seed_in_set(unsigned base, unsigned set) {
            return base + seed_stride * set;
        }


        /// The median of a sample, the upper one of an even count.
        inline double median(std::vector<double> v) {
            std::sort(v.begin(), v.end());
            return v.empty() ? 0.0 : v[v.size() / 2];
        }

    } // namespace cancellers

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CANCELLERS_ROOMS_H
