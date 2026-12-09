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

/// R at degree 10, for double: interpolated in mpmath at 50 digits, each coefficient rounded once.
inline constexpr std::array<double, 11> k_tan_quotient_f64 = {{
    1.5707963267948966,
    -0.2788681317823962,
    -0.016846175074134075,
    -0.001644895127107918,
    -0.0001758823729857074,
    -1.9296421091805877e-05,
    -2.1352377407442993e-06,
    -2.3588642902851896e-07,
    -2.7392218318030056e-08,
    -2.151102713983928e-09,
    -6.145273169294798e-10,
}};

/// R at degree 11, for double: interpolated in mpmath at 50 digits, each coefficient rounded once.
inline constexpr std::array<double, 12> k_tan_quotient_f64_11 = {{
    1.5707963267948966,
    -0.2788681317824044,
    -0.01684617507380666,
    -0.0016448951322337012,
    -0.00017588233185444842,
    -1.929661354629012e-05,
    -2.134676571734239e-06,
    -2.3693692169449936e-07,
    -2.6129319332882063e-08,
    -3.0936302190305405e-09,
    -2.1708671972118886e-10,
    -7.235874631176911e-11,
}};

/// r, c[0] first: 2^f = 1 + f r(f) on [0, 1), degree 10, for double, made the same way.
inline constexpr std::array<double, 11> k_exp2_quotient_f64 = {{
    0.6931471805599453,
    0.24022650695909673,
    0.05550410866498067,
    0.009618129105151757,
    0.001333355834393728,
    0.00015403521219107733,
    1.5252998899728418e-05,
    1.3210583477765189e-06,
    1.0236023803275179e-07,
    6.634445866251414e-09,
    6.123092916826387e-10,
}};

/// R at degree 3, for exhaust's table of the float fit by degree: interpolated in mpmath, rounded once.
inline constexpr std::array<double, 4> k_tan_quotient_3 = {{
    1.5707980550874443,
    -0.27892324718657663,
    -0.016575705874207997,
    -0.002057615389432468,
}};

/// R at degree 4, for exhaust's table of the float fit by degree: interpolated in mpmath, rounded once.
inline constexpr std::array<double, 5> k_tan_quotient_4 = {{
    1.5707962764793846,
    -0.2788656215772694,
    -0.01686602337360949,
    -0.0015907391047633012,
    -0.00023429110721946594,
}};

/// R at degree 6, for exhaust's table of the float fit by degree: interpolated in mpmath, rounded once.
inline constexpr std::array<double, 7> k_tan_quotient_6 = {{
    1.5707963267515104,
    -0.27886812753536094,
    -0.016846242631914015,
    -0.0016444944565383855,
    -0.0001770040586017643,
    -1.7710719382079342e-05,
    -3.202565743126972e-06,
}};

/// R at degree 7, for exhaust's table of the float fit by degree: interpolated in mpmath, rounded once.
inline constexpr std::array<double, 8> k_tan_quotient_7 = {{
    1.5707963267961733,
    -0.2788681319456705,
    -0.016846171660385195,
    -0.001644922205355576,
    -0.00017577749248061687,
    -1.9515031750869636e-05,
    -1.887078925728873e-06,
    -3.7664500588482233e-07,
}};

} // namespace sketch

#endif // CATENAE_SKETCH_CONTROL_TABLES_H
