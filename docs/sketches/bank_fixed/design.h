// Copyright 2026 Timothy Place

/// @file design.h
/// @brief A band's sections from its centre and its Q, in any floating type, and their words.
///
/// Throwaway (docs/sketches/bank_fixed). The mathematics of src/filter_bank_design.cpp written again, so that
/// `float` is what a designer would run and `long double` the filter it means. Two things are the fixed form's:
/// how a pair's scale is split over its two sections, and which words are refused.

#ifndef CATENAE_SKETCH_BANK_FIXED_DESIGN_H
#define CATENAE_SKETCH_BANK_FIXED_DESIGN_H

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <vector>

#include "bank.h"
#include "catenae/filter_bank_design.h"

namespace sketch {

    namespace d = catenae::detail;

    /// How the scale d^2 of a pair stands on its two sections.
    enum class split {
        corners, ///< d r on the lower and d / r on the upper, as the library's float design has it
        even,    ///< d on each
    };

    template <typename R>
    struct section {
        R g, k, m1;
    };

    template <typename R>
    R tangent(R f) {
        const R pi = static_cast<R>(3.14159265358979323846264338327950288L);
        return f <= static_cast<R>(0.25) ? std::tan(pi * f) : R{1} / std::tan(pi * (static_cast<R>(0.5) - f));
    }

    /// A band's `count` sections, in the library's order; none where the band has no tangent.
    template <typename R>
    std::vector<section<R>> design(R centre, R q, catenae::band_fit fit, int count, split how) {
        const R pi = static_cast<R>(3.14159265358979323846264338327950288L);
        R       g{}, w{};
        if (fit == catenae::band_fit::centre) {
            if (!(centre < static_cast<R>(0.4999))) {
                return {};
            }
            g = tangent(centre);
            w = R{1} / q;
        }
        else {
            const R h     = R{1} / (q + q);
            const R reach = std::sqrt(R{1} + h * h) + h;
            const R most  = static_cast<R>(0.49L);
            if (!(centre < most)) {
                return {};
            }
            const R low = tangent(centre / reach), high = tangent(std::min(centre * reach, most));
            g = std::sqrt(low * high);
            w = (high - low) / g;
        }
        std::vector<section<R>> out;
        if (count % 2 != 0) {
            out.push_back({g, w, w});
        }
        for (int i = 0; i < count / 2; ++i) {
            // Pair i's pole in the upper half plane, the pairs in ascending Q.
            const R half = std::sin(static_cast<R>(2 * (count / 2 - 1 - i) + 1) * pi / static_cast<R>(2 * count));
            const std::complex<R> a(-w * half, w * std::sqrt(R{1} - half * half));
            const std::complex<R> s    = std::sqrt(a * a - R{4});
            const R               sign = a.real() * s.real() + a.imag() * s.imag() < R{0} ? R{-1} : R{1};
            const std::complex<R> root = (a + sign * s) / R{2};
            const R               r    = std::abs(root);
            const R               k    = R{-2} * root.real() / r;
            out.push_back({g / r, k, how == split::even ? w : w * r});
            out.push_back({g * r, k, how == split::even ? w : w / r});
        }
        return out;
    }

    /// A fixed section's words, `band_section`'s five in Q5.26 and Q1.30.
    using words = catenae::band_section<std::int32_t>;

    constexpr words derived(std::int32_t g, std::int32_t k, std::int32_t m1) noexcept {
        const d::svf_pair<std::int32_t> a = d::svf_derived(g, k);
        return {g, k, m1, a[0], a[1]};
    }

    /// Whether the fixed kernel's words hold a section: a corner from 1e-4 to 0.49, a damping from 1/100 to 16
    /// and a scale under 32.
    template <typename R>
    bool holds(const section<R>& s) {
        return s.g >= static_cast<R>(3.1415e-4) && s.g <= static_cast<R>(31.9) && s.k >= static_cast<R>(0.01)
               && s.k <= static_cast<R>(16.0) && s.m1 < static_cast<R>(32.0);
    }

    template <typename R>
    std::vector<words> words_of(const std::vector<section<R>>& from) {
        std::vector<words> out;
        for (const section<R>& s : from) {
            const auto near = [](R x) { return static_cast<std::int32_t>(std::llrint(x * R{67108864})); };
            out.push_back(derived(near(s.g), near(s.k), near(s.m1)));
        }
        return out;
    }

    /// A section's words as a difference equation, from its numbers: each worked in R from its distance to what it is
    /// near, 2 or -2 and 1, where a low or a high corner would leave it no bits.
    template <typename R>
    direct direct_of(const section<R>& s) {
        const R    a1   = R{1} / (R{1} + s.g * (s.g + s.k));
        const auto near = [](R x) { return std::llrint(x * R{1073741824}); };
        const auto held = [](long long x) {
            return static_cast<std::int32_t>(std::max(-2147483648LL, std::min(2147483647LL, x)));
        };
        const long long c1 = s.g < R{1} ? (1LL << 31) - near(R{2} * s.g * (s.k + R{2} * s.g) * a1)
                                        : near(R{2} * (R{2} + s.g * s.k) * a1) - (1LL << 31);
        return {held(near(s.m1 * s.g * a1)), held(c1), held((1LL << 30) - near(R{2} * s.g * s.k * a1)),
                static_cast<std::int32_t>(std::lrint(R{2} * (R{1} - s.g * s.g) / (R{1} + s.g * s.g)))};
    }

    /// Whether those words hold a section and an int64 its products: 2 b + |c1| + |c2| at most 4, a corner past 0.
    inline bool holds(const direct& w) {
        const auto size = [](std::int64_t x) { return x < 0 ? -x : x; };
        return w.c1 != 2147483647 && 2 * size(w.b) + size(w.c1) + size(w.c2) <= (std::int64_t{1} << 32);
    }

    template <typename R>
    bool holds(const std::vector<section<R>>& all) {
        bool ok = !all.empty();
        for (const section<R>& s : all) {
            ok = ok && holds(s);
        }
        return ok;
    }

    template <typename R>
    std::vector<section<R>> numbers_of(const std::vector<words>& from) {
        std::vector<section<R>> out;
        for (const words& w : from) {
            out.push_back({static_cast<R>(w.g) / R{67108864}, static_cast<R>(w.k) / R{67108864},
                           static_cast<R>(w.m1) / R{67108864}});
        }
        return out;
    }

} // namespace sketch

#endif // CATENAE_SKETCH_BANK_FIXED_DESIGN_H
