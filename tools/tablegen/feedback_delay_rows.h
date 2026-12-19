/// @file feedback_delay_rows.h
/// @brief The committed rows the table generator carries into
/// catenae/detail/feedback_delay_tables.h: the feedback delay's equal-power mix.
//
// Copyright 2026 Timothy Place
//
// Written by tools/reference/make_feedback_delay_rows.py, which says how each is made; `--check`
// fails when this file is not its output. Every value is printed so that the float or double is
// exact.

#ifndef CATENAE_TOOLS_TABLEGEN_FEEDBACK_DELAY_ROWS_H
#define CATENAE_TOOLS_TABLEGEN_FEEDBACK_DELAY_ROWS_H

#include <cstdint>

namespace catenae_tablegen {

    /// r, r[0] first: cos(pi x / 2) ~ (1 - u)(1 + u r(u)), u = x^2, 3 coefficients by Lawson's
    /// reweighted least squares over 4001 points of [0, 1] at 40 digits, each rounded once to a
    /// float. c is within 5.98e-8 of the cosine before the rounding and 6.14e-8 after it, exactly.
    inline constexpr float mix_quotient_f32[3] = {
        -0.2336987f,     // r[0]: -0.23369870258446700813
        0.019953232f,    // r[1]: 0.0199532318403190919
        -0.00085819955f, // r[2]: -0.00085819953947229410399
    };

    /// r, r[0] first, 7 coefficients made the same way and each rounded once to a double. c is
    /// within 4.49e-18 of the cosine before the rounding and 6.3e-18 after it, exactly.
    inline constexpr double mix_quotient_f64[7] = {
        -0.23370055013616936,   // r[0]: -0.2337005501361693689
        0.019968957764863886,   // r[1]: 0.019968957764863888099
        -0.0008945229983267096, // r[2]: -0.00089452299832670960433
        2.4737275648650166e-05, // r[3]: 0.000024737275648650167647
        -4.647641797683735e-07, // r[4]: -4.6476417976837350333e-7
        6.318928951093174e-09,  // r[5]: 6.3189289510931739365e-9
        -6.331779067153407e-11, // r[6]: -6.3317790671534063744e-11
    };

    /// r, r[0] first, 5 coefficients made the same way and each rounded once, half up, to Q0.31
    /// for q15, q31 and Q4.27. c is within 8.94e-13 of the cosine before the rounding and
    /// 1.83e-11 after it, exactly.
    inline constexpr std::int32_t mix_quotient_q31[5] = {
        -501868110, // r[0]: -0.23370055008127100591
        42883008,   // r[1]: 0.019968956764317162899
        -1920961,   // r[2]: -0.00089451724064867415249
        53093,      // r[3]: 0.000024723125438726130065
        -965,       // r[4]: -4.4922512539550493198e-7
    };

} // namespace catenae_tablegen

#endif // CATENAE_TOOLS_TABLEGEN_FEEDBACK_DELAY_ROWS_H
