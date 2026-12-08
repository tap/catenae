// Written by docs/sketches/control/model.py tables. Throwaway.
//
// Copyright 2026 Timothy Place
#ifndef CATENAE_SKETCH_CONTROL_TABLES_H
#define CATENAE_SKETCH_CONTROL_TABLES_H

#include <array>
#include <cstdint>

namespace sketch {

/// R, c[0] first: tan(pi c / 2) = c R(c^2) / ((1 - c) (1 + c)), degree 5.
inline constexpr std::array<double, 6> k_tan_quotient = {{
    1.5707963282705986,
    -0.27886823786926523,
    -0.01684494725596021,
    -0.0016500477971128267,
    -0.0001662540768450072,
    -2.7294876322988177e-05,
}};

/// The same in Q2.30.
inline constexpr std::array<std::int32_t, 6> k_tan_quotient_q30 = {{
    1686629715,
    -299432490,
    -18087124,
    -1771725,
    -178514,
    -29308,
}};

} // namespace sketch

#endif // CATENAE_SKETCH_CONTROL_TABLES_H
