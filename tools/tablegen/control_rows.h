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

    /// R, c[0] first: tan(pi c / 2) = c R(c^2) / ((1 - c)(1 + c)), degree 5, the Chebyshev
    /// interpolant at 60 digits, each coefficient rounded once to a float. R is within
    /// 1.3e-9 of itself before the rounding and 4.23e-8 after it, on 4001 points.
    inline constexpr float tan_quotient_f32[6] = {
        1.5707964f,      // R[0]: 1.5707963282706001062
        -0.27886823f,    // R[1]: -0.27886823786928897674
        -0.016844947f,   // R[2]: -0.016844947255868632722
        -0.0016500478f,  // R[3]: -0.0016500477972181363015
        -0.00016625407f, // R[4]: -0.00016625407683193034888
        -2.7294876e-05f, // R[5]: -0.000027294876298592454579
    };

    /// The same polynomial in Q2.30, each coefficient rounded once to the nearest word. R is within
    /// 2.08e-9 of itself after the rounding.
    inline constexpr int tan_quotient_q30[6] = {
        1686629715, // R[0]: 1.5707963282706001062
        -299432490, // R[1]: -0.27886823786928897674
        -18087124,  // R[2]: -0.016844947255868632722
        -1771725,   // R[3]: -0.0016500477972181363015
        -178514,    // R[4]: -0.00016625407683193034888
        -29308,     // R[5]: -0.000027294876298592454579
    };

    /// R, c[0] first, degree 10, made the same way and each coefficient rounded once to a
    /// double. R is within 2.88e-17 of itself before the rounding and 4.08e-17 after it.
    inline constexpr double tan_quotient_f64[11] = {
        1.5707963267948966,      // R[0]: 1.5707963267948965867
        -0.2788681317823962,     // R[1]: -0.27886813178239623643
        -0.016846175074134075,   // R[2]: -0.01684617507413407453
        -0.001644895127107918,   // R[3]: -0.0016448951271079178932
        -0.0001758823729857074,  // R[4]: -0.00017588237298570740016
        -1.9296421091805877e-05, // R[5]: -0.000019296421091805876225
        -2.1352377407442993e-06, // R[6]: -2.1352377407442991109e-6
        -2.3588642902851896e-07, // R[7]: -2.358864290285189567e-7
        -2.7392218318030056e-08, // R[8]: -2.7392218318030055718e-8
        -2.151102713983928e-09,  // R[9]: -2.1511027139839282098e-9
        -6.145273169294798e-10,  // R[10]: -6.1452731692947981792e-10
    };

} // namespace catenae_tablegen

#endif // CATENAE_TOOLS_TABLEGEN_CONTROL_ROWS_H
