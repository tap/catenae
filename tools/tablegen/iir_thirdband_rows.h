/// @file iir_thirdband_rows.h
/// @brief The committed near-linear recursive third-bands the table generator carries into
/// iir_tables.h: at each profile and design divisor the design of fewest multiplies, then of
/// smallest delay, that holds the profile's A with 1 dB to spare.
//
// Copyright 2026 Timothy Place
//
// Written by tools/reference/make_iir_thirdband_rows.py, which says how each is found and
// measured; `--check` fails when this file is not its output. Every value is printed so that the
// double is exact.

#ifndef CATENAE_TOOLS_TABLEGEN_IIR_THIRDBAND_ROWS_H
#define CATENAE_TOOLS_TABLEGEN_IIR_THIRDBAND_ROWS_H

#include <cstddef>

namespace catenae_tablegen {

    /// A near-linear three-path third-band: path 0 the pure delay of `delay` path frames, and path
    /// i (1 or 2) an allpass of order `order[i - 1]` in w = z^3 behind `pad[i - 1]` more, as
    /// sections: (c1, c2) per second-order section ordered by pole radius, then c1 alone for the
    /// first-order one when the order is odd.
    struct near_linear_thirdband_row {
        int           stop_db;
        int           pass_num;
        int           pass_den;
        int           divisor;
        int           delay;
        int           order[2];
        int           pad[2];
        const double* sections[2];
        double        stopband_db;     ///< attained on 16385 points of 1/3 +- f_pass, at 50 digits
        double        delay_deviation; ///< the largest stray from 3 `delay` over the passband, high-rate frames
        double        pole_radius;     ///< the largest, in path frames
    };

    inline constexpr double near_linear_thirdband_70_1_3_1_path1[] = {
        -0.3685067218873036, // c[0]
        0.04730409521752258, // c[1]
        0.08699258293392777, // c[2]
        0.07011539447104902, // c[3]
        0.5958720406147245,  // c[4]
    };

    inline constexpr double near_linear_thirdband_70_1_3_1_path2[] = {
        0.01612035689227441, // c[0]
        0.03698406028992574, // c[1]
        0.6262883803423653,  // c[2]
        -0.1289803781868244, // c[3]
    };

    inline constexpr double near_linear_thirdband_70_1_3_2_path1[] = {
        0.26154823692389534,   // c[0]
        -0.028699481344169067, // c[1]
    };

    inline constexpr double near_linear_thirdband_70_1_3_2_path2[] = {
        0.5845928992366303,    // c[0]
        -0.034468663983511255, // c[1]
    };

    inline constexpr double near_linear_thirdband_70_1_3_4_path1[] = {
        0.23333431113713812,   // c[0]
        -0.014314783757083603, // c[1]
    };

    inline constexpr double near_linear_thirdband_70_1_3_4_path2[] = {
        0.5057892139421062, // c[0]
    };

    inline constexpr double near_linear_thirdband_70_1_3_8_path1[] = {
        0.20114742311536526, // c[0]
    };

    inline constexpr double near_linear_thirdband_70_1_3_8_path2[] = {
        0.5014330334019216, // c[0]
    };

    inline constexpr double near_linear_thirdband_70_3_8_1_path1[] = {
        -0.33469940720155855, // c[0]
        0.09614799015695795,  // c[1]
        0.2929235150599734,   // c[2]
        0.12448745103706621,  // c[3]
        0.3633299436691832,   // c[4]
        -0.2000026663332842,  // c[5]
    };

    inline constexpr double near_linear_thirdband_70_3_8_1_path2[] = {
        -0.2609269749508004,  // c[0]
        0.06907873310418382,  // c[1]
        0.3217403897454996,   // c[2]
        0.09709356996633264,  // c[3]
        0.5933607702879837,   // c[4]
        -0.21362689956970402, // c[5]
    };

    inline constexpr double near_linear_thirdband_70_3_8_2_path1[] = {
        0.2646487262544094,   // c[0]
        -0.03058764652759068, // c[1]
    };

    inline constexpr double near_linear_thirdband_70_3_8_2_path2[] = {
        0.5881163398206413,    // c[0]
        -0.036294417540194836, // c[1]
    };

    inline constexpr double near_linear_thirdband_70_3_8_4_path1[] = {
        0.2536282450172429,    // c[0]
        -0.024442483045873997, // c[1]
    };

    inline constexpr double near_linear_thirdband_70_3_8_4_path2[] = {
        0.5755716899361553,    // c[0]
        -0.030286618707346297, // c[1]
    };

    inline constexpr double near_linear_thirdband_70_3_8_8_path1[] = {
        0.20145391225460352, // c[0]
    };

    inline constexpr double near_linear_thirdband_70_3_8_8_path2[] = {
        0.5018153923321397, // c[0]
    };

    inline constexpr double near_linear_thirdband_70_19_48_1_path1[] = {
        -0.5345556108462782,   // c[0]
        0.13091228729058965,   // c[1]
        -0.057965569529206784, // c[2]
        0.1474367335297885,    // c[3]
        0.5494836341729747,    // c[4]
        0.18826959884437217,   // c[5]
        0.3687244109684179,    // c[6]
        -0.25499909863115056,  // c[7]
    };

    inline constexpr double near_linear_thirdband_70_19_48_1_path2[] = {
        -0.5547545374921399,  // c[0]
        0.09528333217518534,  // c[1]
        -0.13565547766815356, // c[2]
        0.10429957998631272,  // c[3]
        0.479714519312581,    // c[4]
        0.13963880394736874,  // c[5]
        0.8684804785001045,   // c[6]
    };

    inline constexpr double near_linear_thirdband_70_19_48_2_path1[] = {
        -0.1315406960346535,  // c[0]
        0.010841645625112944, // c[1]
        0.4104173557653865,   // c[2]
    };

    inline constexpr double near_linear_thirdband_70_19_48_2_path2[] = {
        0.5900009885394959,  // c[0]
        -0.0373178181739901, // c[1]
    };

    inline constexpr double near_linear_thirdband_70_19_48_4_path1[] = {
        0.2540442575615273,   // c[0]
        -0.02464790771321667, // c[1]
    };

    inline constexpr double near_linear_thirdband_70_19_48_4_path2[] = {
        0.5760463047705483,    // c[0]
        -0.030490777468585112, // c[1]
    };

    inline constexpr double near_linear_thirdband_70_19_48_8_path1[] = {
        0.2016209808870717, // c[0]
    };

    inline constexpr double near_linear_thirdband_70_19_48_8_path2[] = {
        0.5020237437408034, // c[0]
    };

    inline constexpr double near_linear_thirdband_120_5_12_1_path1[] = {
        -0.9710265726202661,  // c[0]
        0.24180640991693653,  // c[1]
        -0.8762310524653709,  // c[2]
        0.24353148671965605,  // c[3]
        -0.6935033969767865,  // c[4]
        0.24672415597898611,  // c[5]
        -0.4383999341126863,  // c[6]
        0.25123463582443906,  // c[7]
        -0.13485935391186296, // c[8]
        0.2574236941044977,   // c[9]
        0.1889437009928051,   // c[10]
        0.266565331885916,    // c[11]
        0.5076264404040784,   // c[12]
        0.28168287199577785,  // c[13]
        0.8084652039075262,   // c[14]
        0.3101372679047146,   // c[15]
        1.1108197158135036,   // c[16]
        0.3745648387125039,   // c[17]
        0.8287167319124162,   // c[18]
    };

    inline constexpr double near_linear_thirdband_120_5_12_1_path2[] = {
        -0.8707234699986893,  // c[0]
        0.21414539520626172,  // c[1]
        -0.7156242070692709,  // c[2]
        0.2156178171211681,   // c[3]
        -0.4771134990165762,  // c[4]
        0.2184110351898687,   // c[5]
        -0.18174575135393964, // c[6]
        0.22319445928834974,  // c[7]
        0.1400905952796216,   // c[8]
        0.23135074901623512,  // c[9]
        0.46104679339841165,  // c[10]
        0.245895252723094,    // c[11]
        0.7669952933925294,   // c[12]
        0.2743017361610677,   // c[13]
        1.0791021667582017,   // c[14]
        0.34123663921188135,  // c[15]
        0.46166707889538555,  // c[16]
        -0.4270950043441408,  // c[17]
    };

    inline constexpr double near_linear_thirdband_120_5_12_2_path1[] = {
        -0.25446549617480424, // c[0]
        0.021907951114361657, // c[1]
        0.030501966958583447, // c[2]
        0.03611340642282049,  // c[3]
        0.5263481967682262,   // c[4]
    };

    inline constexpr double near_linear_thirdband_120_5_12_2_path2[] = {
        -0.20534691319701837, // c[0]
        0.015072926240067326, // c[1]
        0.07409370153364638,  // c[2]
        0.026963934056909514, // c[3]
        0.7650226583619856,   // c[4]
    };

    inline constexpr double near_linear_thirdband_120_5_12_4_path1[] = {
        -0.12899207867220944, // c[0]
        0.010891157850568588, // c[1]
        0.40496397840603565,  // c[2]
    };

    inline constexpr double near_linear_thirdband_120_5_12_4_path2[] = {
        -0.08013133000581074, // c[0]
        0.006380913381483588, // c[1]
        0.6836984096573491,   // c[2]
    };

    inline constexpr double near_linear_thirdband_120_5_12_8_path1[] = {
        0.2511169232724057,   // c[0]
        -0.02324107578116764, // c[1]
    };

    inline constexpr double near_linear_thirdband_120_5_12_8_path2[] = {
        0.572704723415489,     // c[0]
        -0.029087262555492644, // c[1]
    };

    /// The sixteen rows, by profile and then by design divisor.
    inline constexpr near_linear_thirdband_row near_linear_thirdband_rows[] = {
        // super_economy at design divisor 1
        {70,
         1,
         3,
         1,
         5,
         {5, 4},
         {0, 1},
         {near_linear_thirdband_70_1_3_1_path1, near_linear_thirdband_70_1_3_1_path2},
         -72.97003300700588,
         0.04672337679782707,
         0.789630981199843},
        // super_economy at design divisor 2
        {70,
         1,
         3,
         2,
         2,
         {2, 2},
         {0, 0},
         {near_linear_thirdband_70_1_3_2_path1, near_linear_thirdband_70_1_3_2_path2},
         -77.70278668166524,
         0.017259742479860875,
         0.6385707317170345},
        // super_economy at design divisor 4
        {70,
         1,
         3,
         4,
         2,
         {2, 1},
         {0, 1},
         {near_linear_thirdband_70_1_3_4_path1, near_linear_thirdband_70_1_3_4_path2},
         -71.68993692183457,
         0.02386693865809205,
         0.5057892139421062},
        // super_economy at design divisor 8
        {70,
         1,
         3,
         8,
         1,
         {1, 1},
         {0, 0},
         {near_linear_thirdband_70_1_3_8_path1, near_linear_thirdband_70_1_3_8_path2},
         -87.43547929581395,
         0.00862590813232554,
         0.5014330334019216},
        // economy at design divisor 1
        {70,
         3,
         8,
         1,
         6,
         {6, 6},
         {0, 0},
         {near_linear_thirdband_70_3_8_1_path1, near_linear_thirdband_70_3_8_1_path2},
         -71.81435911229761,
         0.06541903658807927,
         0.8459036097975852},
        // economy at design divisor 2
        {70,
         3,
         8,
         2,
         2,
         {2, 2},
         {0, 0},
         {near_linear_thirdband_70_3_8_2_path1, near_linear_thirdband_70_3_8_2_path2},
         -72.29968848666199,
         0.02853490127194041,
         0.6444360014453677},
        // economy at design divisor 4
        {70,
         3,
         8,
         4,
         2,
         {2, 2},
         {0, 0},
         {near_linear_thirdband_70_3_8_4_path1, near_linear_thirdband_70_3_8_4_path2},
         -103.40353318885525,
         0.0016005903509543743,
         0.6241001492599657},
        // economy at design divisor 8
        {70,
         3,
         8,
         8,
         1,
         {1, 1},
         {0, 0},
         {near_linear_thirdband_70_3_8_8_path1, near_linear_thirdband_70_3_8_8_path2},
         -84.35634581411692,
         0.010937064068326416,
         0.5018153923321397},
        // balanced at design divisor 1
        {70,
         19,
         48,
         1,
         8,
         {8, 7},
         {0, 1},
         {near_linear_thirdband_70_19_48_1_path1, near_linear_thirdband_70_19_48_1_path2},
         -75.43718057623464,
         0.06543323368056701,
         0.8684804785001045},
        // balanced at design divisor 2
        {70,
         19,
         48,
         2,
         3,
         {3, 2},
         {0, 1},
         {near_linear_thirdband_70_19_48_2_path1, near_linear_thirdband_70_19_48_2_path2},
         -73.81656062243431,
         0.0230270880091957,
         0.6476236781266601},
        // balanced at design divisor 4
        {70,
         19,
         48,
         4,
         2,
         {2, 2},
         {0, 0},
         {near_linear_thirdband_70_19_48_4_path1, near_linear_thirdband_70_19_48_4_path2},
         -101.0186657087342,
         0.001994762406591247,
         0.6248437482201131},
        // balanced at design divisor 8
        {70,
         19,
         48,
         8,
         1,
         {1, 1},
         {0, 0},
         {near_linear_thirdband_70_19_48_8_path1, near_linear_thirdband_70_19_48_8_path2},
         -82.94204092110198,
         0.012198146173585373,
         0.5020237437408034},
        // transparent at design divisor 1
        {120,
         5,
         12,
         1,
         19,
         {19, 18},
         {0, 1},
         {near_linear_thirdband_120_5_12_1_path1, near_linear_thirdband_120_5_12_1_path2},
         -121.89253551022455,
         0.0010956379249562052,
         0.9239274200137315},
        // transparent at design divisor 2
        {120,
         5,
         12,
         2,
         5,
         {5, 5},
         {0, 0},
         {near_linear_thirdband_120_5_12_2_path1, near_linear_thirdband_120_5_12_2_path2},
         -129.48759032028593,
         0.00014526088806631344,
         0.7650226583619856},
        // transparent at design divisor 4
        {120,
         5,
         12,
         4,
         3,
         {3, 3},
         {0, 0},
         {near_linear_thirdband_120_5_12_4_path1, near_linear_thirdband_120_5_12_4_path2},
         -132.5646518992039,
         9.362708900332358e-05,
         0.6836984096573491},
        // transparent at design divisor 8
        {120,
         5,
         12,
         8,
         2,
         {2, 2},
         {0, 0},
         {near_linear_thirdband_120_5_12_8_path1, near_linear_thirdband_120_5_12_8_path2},
         -129.15111742462784,
         0.0001489828270949036,
         0.6196464324787313},
    };

} // namespace catenae_tablegen

#endif // CATENAE_TOOLS_TABLEGEN_IIR_THIRDBAND_ROWS_H
