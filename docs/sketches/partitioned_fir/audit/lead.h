// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/audit): what the lead's programs share. The audit of
// docs/design/partitioned_fir.md (docs/audits/2026-12-23-partitioned-fir-design.md) quotes their
// output; README.md says what each section prints. Nothing in the library builds on it.
//
// The stage, the design and the exchange under test are the third sketch's, read from where they
// are. Everything else here is the lead's own: the taps, the designs' storage, the direct sum the
// outputs are compared with, and a kernel that counts (lead_kernel.cpp).

#ifndef CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_AUDIT_LEAD_H
#define CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_AUDIT_LEAD_H

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "catenae/catenae.h"
#include "exchange_sketch3.h"
#include "partitioned_fir_sketch3.h"

namespace lead {

    /// What lead_kernel.cpp counted since the program began: terms (a partition's spectrum times an
    /// input's, written or added) and faded hops of one output.
    std::uint64_t terms() noexcept;
    std::uint64_t fades() noexcept;

    /// A generator of the lead's own (xorshift64*), in [-1, 1).
    struct noise {
        std::uint64_t s;
        explicit noise(std::uint64_t seed) noexcept
        : s(seed * 0x9E3779B97F4A7C15ull + 0x2545F4914F6CDD1Dull) {
        }
        double next() noexcept {
            s ^= s >> 12;
            s ^= s << 25;
            s ^= s >> 27;
            const std::uint64_t r = s * 0x2545F4914F6CDD1Dull;
            return static_cast<double>(static_cast<std::int64_t>(r >> 11) - (std::int64_t{1} << 52))
                   / static_cast<double>(std::int64_t{1} << 52);
        }
    };

    /// `n` taps that fall 60 dB over their length, of seed `seed`.
    template <typename T>
    std::vector<T> taps_of(std::size_t n, std::uint64_t seed, double level = 0.05) {
        std::vector<T> taps(n);
        noise          g(seed);
        for (std::size_t k = 0; k < n; ++k) {
            const double fall = std::pow(10.0, -3.0 * static_cast<double>(k) / static_cast<double>(n == 0 ? 1 : n));
            taps[k]           = static_cast<T>(g.next() * level * fall);
        }
        return taps;
    }

    template <typename T>
    std::vector<T> noise_of(std::size_t n, std::uint64_t seed) {
        std::vector<T> x(n);
        noise          g(seed);
        for (T& v : x) {
            v = static_cast<T>(g.next() * 0.5);
        }
        return x;
    }

    /// The design of `spec` in `table`, by the sketch's own-type designer; the program stops if it
    /// is refused.
    template <typename Design>
    Design design_in(const typename Design::spec_type& spec, std::vector<typename Design::bin_type>& table) {
        const catenae::span<typename Design::scratch_type, Design::scratch_size> none{};
        const auto made = Design::from_spec(spec, catenae::span<typename Design::bin_type>(table), none);
        if (!made) {
            std::printf("the designer refused: status %d\n", static_cast<int>(made.error()));
            std::exit(3);
        }
        return *made;
    }

    /// The direct sum in long double: y[n] = sum over k of h[k] x[n - k], mono.
    template <typename T>
    std::vector<long double> direct(const std::vector<T>& x, const std::vector<T>& h) {
        std::vector<long double> y(x.size(), 0.0L);
        for (std::size_t n = 0; n < x.size(); ++n) {
            long double       sum = 0.0L;
            const std::size_t top = h.size() < n + 1 ? h.size() : n + 1;
            for (std::size_t k = 0; k < top; ++k) {
                sum += static_cast<long double>(h[k]) * static_cast<long double>(x[n - k]);
            }
            y[n] = sum;
        }
        return y;
    }

    template <typename T>
    bool same_bits(const T& a, const T& b) noexcept {
        return std::memcmp(&a, &b, sizeof(T)) == 0;
    }

} // namespace lead

#endif // CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_AUDIT_LEAD_H
