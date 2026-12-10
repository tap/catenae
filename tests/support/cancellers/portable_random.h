/// @file portable_random.h
/// @brief Random variates the same on every standard library: the cancellers' rooms and signals
/// from one seed on every host.
//
// Copyright 2026 Timothy Place
//
// Carried from MuTap's tests/support/portable_random.h at c6ce7a7 (NOTICE.md). std::mt19937 is
// specified to the bit, its distributions are not: libstdc++, libc++ and the MSVC STL turn one
// seed into three rooms. These are written over the generator's raw words instead:
//
// - canonical<Real>(gen): the standard's generate_canonical for mt19937, k = ceil(digits / 32)
//   words, S = sum_i word_i 2^(32 i), S / 2^(32 k) accumulated in Real, a result that rounds up to
//   1 clamped to the largest Real below it (LWG 2524);
// - normal<Real>: the polar method (Marsaglia and Bray 1964; Knuth, TAOCP vol. 2, 3.4.1,
//   Algorithm P), V = 2 U - 1 twice, S = V1^2 + V2^2 rejected unless 0 < S <= 1, both scaled by
//   sqrt(-2 ln S / S), V2's returned and V1's kept for the next call;
// - bernoulli(gen, p): canonical<double>(gen) < p.
//
// That order is libstdc++'s, so a sequence here is its std:: distribution's bit for bit; what
// stays per host is a variate's last bits through std::log, never the sequence of draws.

#ifndef CATENAE_TESTS_SUPPORT_CANCELLERS_PORTABLE_RANDOM_H
#define CATENAE_TESTS_SUPPORT_CANCELLERS_PORTABLE_RANDOM_H

#include <cmath>
#include <cstdint>
#include <limits>
#include <random>

namespace catenae_test {

    namespace cancellers {

        /// The standard's generate_canonical for std::mt19937, spelled out.
        template <typename Real>
        Real canonical(std::mt19937& gen) {
            static_assert(std::numeric_limits<Real>::radix == 2, "binary floating point");
            constexpr int  k   = (std::numeric_limits<Real>::digits + 31) / 32;
            constexpr Real r   = Real(4294967296.0); // 2^32, the range of one word
            Real           sum = Real(0);
            Real           tmp = Real(1);
            for (int i = 0; i < k; ++i) {
                sum += static_cast<Real>(static_cast<std::uint32_t>(gen())) * tmp;
                tmp *= r;
            }
            Real u = sum / tmp;
            if (!(u < Real(1))) {
                u = std::nextafter(Real(1), Real(0));
            }
            return u;
        }


        /// Gaussian variates by the polar method (the file comment says the order).
        template <typename Real>
        class normal {
          public:
            explicit normal(Real mean = Real(0), Real stddev = Real(1))
            : m_mean(mean)
            , m_stddev(stddev) {}

            Real operator()(std::mt19937& gen) {
                Real z;
                if (m_saved_available) {
                    m_saved_available = false;
                    z                 = m_saved;
                }
                else {
                    Real v1;
                    Real v2;
                    Real s;
                    do {
                        v1 = Real(2) * canonical<Real>(gen) - Real(1);
                        v2 = Real(2) * canonical<Real>(gen) - Real(1);
                        s  = v1 * v1 + v2 * v2;
                    } while (s > Real(1) || !(s > Real(0)));
                    const Real scale  = std::sqrt(Real(-2) * std::log(s) / s);
                    m_saved           = v1 * scale;
                    m_saved_available = true;
                    z                 = v2 * scale;
                }
                return z * m_stddev + m_mean;
            }

          private:
            Real m_mean;
            Real m_stddev;
            Real m_saved           = Real(0);
            bool m_saved_available = false;
        };


        /// True with probability p.
        inline bool bernoulli(std::mt19937& gen, double p) {
            return canonical<double>(gen) < p;
        }

    } // namespace cancellers

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CANCELLERS_PORTABLE_RANDOM_H
