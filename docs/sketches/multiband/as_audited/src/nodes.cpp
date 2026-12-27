// Copyright 2026 Timothy Place

/// @file nodes.cpp
/// @brief The seam's compiled designer: `g` of a corner, in `float` and in `double`.
///
/// Throwaway (docs/sketches/multiband). The library's designer keeps its tangent private
/// (src/svf_design.cpp, `g_of` in an unnamed namespace). This is that function, statement for
/// statement and with its constant, so that a section designed here holds the `g` an `svf_design`
/// of the same corner holds; seam/test_nodes.cpp compares the two bit for bit. Each is in its own
/// type throughout: the `float` one calls `tanf` and no operation in `double`. Built with
/// contraction off, as the library's core is.

#include "sketch/nodes.h"

#include <cmath>

namespace sketch {


    namespace {

        template <typename R>
        constexpr R k_pi = static_cast<R>(3.141592653589793238462643383279502884);

        /// g = tan(pi f), by its reciprocal above a quarter of the rate, so the argument of `tan` is
        /// never near its pole.
        template <typename R>
        R tangent(R f) noexcept {
            if (f <= static_cast<R>(0.25)) {
                return std::tan(k_pi<R> * f);
            }
            return R{1} / std::tan(k_pi<R> * (static_cast<R>(0.5) - f));
        }

    } // namespace


    float g_of(float frequency) noexcept {
        return tangent(frequency);
    }


    double g_of(double frequency) noexcept {
        return tangent(frequency);
    }


} // namespace sketch
