/// @file frequency_shifter.cpp
/// @brief The frequency shifter's designer, in float and in double: the oscillator's step of a spec.
//
// Copyright 2026 Timothy Place
//
// MuTap's frequency_shifter.h at c6ce7a7 (NOTICE.md): the spec's checks and the step's expression,
// 2 pi shift / rate evaluated left to right in the stage's own type and its cos and sin taken there, so
// a float design calls `cosf` and `sinf` and links no software double.

#include "catenae/frequency_shifter.h"

#include <cmath>

CATENAE_BEGIN_NAMESPACE


namespace detail {

    namespace {

        template <typename R>
        constexpr R k_two_pi = static_cast<R>(6.283185307179586476925286766559005768);

        template <typename R>
        status step(R rate, R shift, R& c, R& s) noexcept {
            if (!std::isfinite(rate) || !(rate > R(0))) {
                return status::invalid_argument;
            }
            if (!std::isfinite(shift) || !(std::fabs(shift) < rate / R(2))) {
                return status::out_of_range;
            }
            const R w = k_two_pi<R> * shift / rate;
            c         = std::cos(w);
            s         = std::sin(w);
            return status{};
        }

    } // namespace

    status frequency_shifter_step(float rate, float shift, float& c, float& s) noexcept {
        return step(rate, shift, c, s);
    }

    status frequency_shifter_step(double rate, double shift, double& c, double& s) noexcept {
        return step(rate, shift, c, s);
    }

} // namespace detail


CATENAE_END_NAMESPACE
