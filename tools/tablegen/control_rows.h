/// @file control_rows.h
/// @brief The committed rows the table generator carries into catenae/detail/control_tables.h:
/// the tables of the stages that take or make a control.
//
// Copyright 2026 Timothy Place
//
// Written by tools/reference/make_control_tables.py, which says how each is made; `--check` fails
// when this file is not its output. Every value is printed so that the double is exact.

#ifndef CATENAE_TOOLS_TABLEGEN_CONTROL_ROWS_H
#define CATENAE_TOOLS_TABLEGEN_CONTROL_ROWS_H

namespace catenae_tablegen {

    /// r, c[0] first: 2^f = 1 + f r(f) on [0, 1), degree 10, the Chebyshev interpolant at
    /// 60 digits, each coefficient rounded once to a double. 1 + f r(f) is within
    /// 0.0782 of 2^-53 of 2^f before the rounding and 0.27 after it, on 4001 points.
    inline constexpr double exp2_quotient_f64[11] = {
        0.6931471805599453,     // r[0]: 0.69314718055994532587
        0.24022650695909673,    // r[1]: 0.24022650695909673078
        0.05550410866498067,    // r[2]: 0.055504108664980668688
        0.009618129105151757,   // r[3]: 0.0096181291051517564725
        0.001333355834393728,   // r[4]: 0.0013333558343937278751
        0.00015403521219107733, // r[5]: 0.00015403521219107733092
        1.5252998899728418e-05, // r[6]: 0.000015252998899728418466
        1.3210583477765189e-06, // r[7]: 1.3210583477765188102e-6
        1.0236023803275179e-07, // r[8]: 1.0236023803275179299e-7
        6.634445866251414e-09,  // r[9]: 6.6344458662514140183e-9
        6.123092916826387e-10,  // r[10]: 6.1230929168263871403e-10
    };

} // namespace catenae_tablegen

#endif // CATENAE_TOOLS_TABLEGEN_CONTROL_ROWS_H
