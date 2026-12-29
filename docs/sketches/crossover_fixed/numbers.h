// Copyright 2026 Timothy Place

/// @file numbers.h
/// @brief The tails and the residue of a crossover's fixed words, in closed form: src/crossover_design.cpp's
/// bounds with the kernel's roundings where a float frame has its flushes.
///
/// Throwaway (docs/sketches/crossover_fixed). In R, float as the designer would run them. What differs from
/// the float designer:
///
///   - the exact tail is the frames from the states' limit, 180 full scales, to a 1,024th of the sample's
///     last bit: ln 180 + 41 ln 2 = 33.61 nepers, as svf's fixed designer has it, where float's range is 176.06;
///   - what a section can be held at with no input is what its roundings keep feeding it: v1 and g v1 each off
///     by half a state's last bit, so ic1 by at most 1 and ic2 by g + 1 a frame, and the node by its own half;
///   - the residue is the integer the output can then be: 0 where the bound is under half the sample's last bit.

#ifndef CATENAE_SKETCH_CROSSOVER_FIXED_NUMBERS_H
#define CATENAE_SKETCH_CROSSOVER_FIXED_NUMBERS_H

#include "walk.h"

namespace sketch {

    template <typename R>
    struct fixed_section {
        R decay, rho, away, kappa, skew, b, c, d, most, slope, held;
    };

    struct fixed_numbers {
        double exact     = 0.0; ///< frames
        double practical = 0.0;
        double rounding  = 0.0; ///< what the roundings can hold a band at, of the sample's last bit
        double left      = 0.0; ///< what the memory can still give it after the exact tail, the same
    };

    template <typename R>
    fixed_section<R> section_of(const four<word>& w, part kind, bool high) {
        const R g = static_cast<R>(w.g) / R{67108864}, k = static_cast<R>(w.k) / R{67108864};
        const R a1 = static_cast<R>(w.a1) / R{1073741824}, a2 = static_cast<R>(w.a2) / R{1073741824};
        // The damping from the integers, exactly in 56 fraction bits.
        const std::int64_t half = (std::int64_t{d::k_svf_pair_one} - w.a1) * std::int64_t{d::k_svf_row_one}
                                  - static_cast<std::int64_t>(w.g) * w.a2;
        const R    h    = static_cast<R>(half) / R{72057594037927936};
        const bool pass = kind == part::pass;
        const R    m1   = pass ? R{-2} * k : (high ? -k : R{0});
        const R    m2   = pass ? R{0} : (high ? R{-1} : R{1});
        const R    m0   = pass || high ? R{1} : R{0};
        const R    ga2  = g * a2;
        const R    disc = h * h - R{4} * a1 * ga2;
        const R    cap  = static_cast<R>(0.9999990463256836);
        R          away{}, decay{}, skew{};
        if (disc < R{0}) {
            const R taken = std::min(R{2} * h, cap);
            decay         = -std::log1p(-taken) / R{2};
            away          = taken / (R{1} + std::sqrt(R{1} - taken));
            skew          = R{2} * h;
        }
        else {
            const R r = std::sqrt(disc);
            away =
                std::min(R{2} * std::min(ga2 * (R{1} + R{2} * a1 / (h + r)), a1 * (R{1} + R{2} * ga2 / (h + r))), cap);
            decay = -std::log1p(-away);
            skew  = R{4} * a2;
        }
        const R gap   = std::fabs(R{2} - k);
        const R c1    = m1 * a1 + m2 * g * a1;
        const R c2    = -m1 * a2 + m2 * (R{1} - ga2);
        const R peak  = k * k < R{2} ? R{1} / (k * std::sqrt(R{1} - k * k / R{4})) : R{1};
        const R turn  = R{4} / k * (R{1} / g + g);
        const R kappa = gap > static_cast<R>(1e-6) ? std::sqrt((R{2} + k) / gap) : static_cast<R>(1e6);
        const R c     = std::sqrt(c1 * c1 + c2 * c2);
        // What the roundings feed the states a frame, summed over the transition's powers, and the node's own.
        const R total = std::min(kappa / away, (R{1} + skew / away) / away);
        const R level = total * std::sqrt(R{1} + (g + R{1}) * (g + R{1}));
        const R held  = c * level + (std::fabs(m1) + std::fabs(m2) * (g + R{1}) + R{1}) / R{2};
        return {decay,
                std::exp(-decay),
                away,
                kappa,
                skew,
                R{2} * a2 * std::sqrt(R{1} + g * g),
                c,
                std::fabs(m0 + m1 * a2 + m2 * ga2),
                pass ? R{1} : peak,
                pass ? turn : turn / k,
                held};
    }

    template <typename R>
    R growth_of(const std::vector<fixed_section<R>>& path, R n) {
        R drive{0}, radius{0}, worst{0}, unit{1}, lifted{0};
        for (const fixed_section<R>& s : path) {
            const R kap  = std::min(s.kappa, R{1} + s.skew * n / s.rho);
            const R top  = std::max(s.rho, radius);
            const R gap  = std::fabs(s.rho - radius);
            const R conv = (gap * n <= top ? n : top / gap) / top;
            const R mine = kap * (unit + s.b * drive * conv);
            drive        = s.c * mine + s.d * drive;
            radius       = top;
            worst        = std::max(worst, mine);
            while (std::max(worst, drive) > static_cast<R>(1099511627776.0)) {
                drive /= static_cast<R>(1099511627776.0);
                worst /= static_cast<R>(1099511627776.0);
                unit /= static_cast<R>(1099511627776.0);
                lifted += static_cast<R>(27.725887222397812);
            }
        }
        return std::log(worst) + lifted;
    }

    template <typename R>
    double tail_of(const std::vector<fixed_section<R>>& path, R nepers) {
        R slowest = path[0].decay;
        for (const fixed_section<R>& s : path) {
            slowest = std::min(slowest, s.decay);
        }
        const R need = nepers + static_cast<R>(0.34657359027997264);
        R       n    = need / slowest;
        for (int pass = 0; pass < 64; ++pass) {
            const R    after   = (need + growth_of(path, n)) / slowest;
            const bool settled = after - n < static_cast<R>(0.5);
            n                  = after;
            if (settled) {
                break;
            }
        }
        return std::ceil(static_cast<double>(n) * 1.0009765625) + 2.0 * static_cast<double>(path.size());
    }

    /// One band's path: the ops its value came through, the input's side first.
    inline std::vector<std::pair<std::size_t, bool>> path_to(const walk& t, std::size_t band) {
        std::vector<std::pair<std::size_t, bool>> out;
        for (std::size_t v = t.outs[band]; v != 0;) {
            for (std::size_t o = 0; o < t.ops.size(); ++o) {
                const op& p = t.ops[o];
                if (p.to == v || (p.kind == part::split && p.to_high == v)) {
                    out.insert(out.begin(), {o, p.kind == part::high || (p.kind == part::split && p.to_high == v)});
                    v = p.from;
                    break;
                }
            }
        }
        return out;
    }

    template <typename R>
    fixed_numbers numbers_for(const walk& t, const std::vector<four<word>>& words) {
        fixed_numbers out;
        const R       pi = static_cast<R>(3.14159265358979323846);
        for (std::size_t b = 0; b < t.bands; ++b) {
            std::vector<fixed_section<R>> path;
            for (const auto& [o, high] : path_to(t, b)) {
                const op& p = t.ops[o];
                path.push_back(section_of<R>(words[p.split * t.pairs + p.pair], p.kind, high));
            }
            out.exact = std::max(out.exact, tail_of<R>(path, static_cast<R>(5.19295685 + 41.0 * 0.6931471805599453)));
            out.practical = std::max(out.practical, tail_of<R>(path, static_cast<R>(13.815510557964274)));
            R most{1}, slope{0}, held{0}, left{0};
            for (std::size_t i = path.size(); i-- > 0;) {
                const fixed_section<R>& s = path[i];
                held += s.held * (most + std::sqrt(pi * most * slope));
                slope = slope * s.most + s.slope * most;
                most *= s.most;
            }
            for (const fixed_section<R>& s : path) {
                left = s.c * static_cast<R>(1.4142135623730951 * 16384.0) + s.d * left;
            }
            out.rounding = std::max(out.rounding, static_cast<double>(held) / 16777216.0);
            out.left     = std::max(out.left, static_cast<double>(left) / 16777216.0);
        }
        return out;
    }

} // namespace sketch

#endif // CATENAE_SKETCH_CROSSOVER_FIXED_NUMBERS_H
