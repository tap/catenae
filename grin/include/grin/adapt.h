// Copyright 2026 Timothy Place
#ifndef GRIN_ADAPT_H
#define GRIN_ADAPT_H
#include <cmath>

#include "grin/control.h"
namespace grin {
#if GRIN_AUDIT
    inline namespace audit {
#else
    inline namespace boundary {
#endif
        // Optional control-owner conversions. No implicit narrowing at dispatch.
        inline bool exact_float(std::int32_t x, float& out) noexcept {
            const auto value = static_cast<float>(x);
            if (static_cast<std::int64_t>(value) != x) {
                return false;
            }
            out = value;
            return true;
        }
        inline bool exact_integer(float x, std::int32_t& out) noexcept {
            if (!finite(x) || x < -2147483648.F || x >= 2147483648.F) {
                return false;
            }
            const auto value = static_cast<std::int32_t>(x);
            if (differs(static_cast<float>(value), x)) {
                return false;
            }
            out = value;
            return true;
        }
        enum class cycle : byte { wrap, fold };
        inline bool periodic(float value, float lower, float upper, cycle mode, float& out) noexcept {
            if (!finite(value) || !finite(lower) || !finite(upper) || lower >= upper || mode > cycle::fold) {
                return false;
            }
            // Subtracting a distant endpoint can erase an in-range value, even in double.
            if (value >= lower && value <= upper) {
                out = mode == cycle::wrap && value >= upper ? lower : value;
                return true;
            }
            const auto lo     = static_cast<double>(lower);
            const auto hi     = static_cast<double>(upper);
            const auto width  = hi - lo;
            const auto period = mode == cycle::fold ? width * 2.0 : width;
            // Measure from the crossed edge. Reduce large excursions before subtracting
            // the edge so a large value cannot absorb the interval's origin.
            const bool above    = value > upper;
            const auto sample   = static_cast<double>(value);
            const auto distance = above ? sample - hi : lo - sample;
            auto       pos      = distance;
            if (distance >= period) {
                const auto reduced = std::fmod(sample, period);
                pos                = std::fmod(above ? reduced - hi : lo - reduced, period);
            }
            if (pos < 0.0) {
                pos += period;
            }
            if (mode == cycle::fold && pos > width) {
                pos = period - pos;
            }
            const bool from_high = mode == cycle::fold ? above : !above;
            const auto adjusted  = from_high ? hi - pos : lo + pos;
            // The width of an asymmetric interval may round. Restore its declared bounds.
            const auto bounded = adjusted <= lo ? lower : adjusted >= hi ? upper : static_cast<float>(adjusted);
            out                = mode == cycle::wrap && bounded >= upper ? lower : bounded;
            return true;
        }
        template <class Policy>
        [[nodiscard]] bool transform(float input, const parameter& target, Policy policy, float& out) noexcept {
            static_assert(std::is_nothrow_invocable_r_v<bool, Policy&, float, float&>);
            float candidate{};
            if (!finite(input) || !valid(target) || !policy(input, candidate)) {
                return false;
            }
            if (!finite(candidate) || candidate < target.minimum || candidate > target.maximum) {
                return false;
            }
            out = candidate;
            return true;
        }
        // Catenae floating frequency controls use a fraction of Nyquist.
        inline bool normalized_frequency(float hz, float rate, float& out) noexcept {
            if (!finite(hz) || !finite(rate) || rate <= 0.F || hz < 0.F
                || static_cast<double>(hz) * 2.0 > static_cast<double>(rate)) {
                return false;
            }
            out = (hz / rate) * 2.F;
            return true;
        }
    }
} // namespace grin
#endif
