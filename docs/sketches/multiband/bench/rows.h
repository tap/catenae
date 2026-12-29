// Copyright 2026 Timothy Place

/// @file rows.h
/// @brief What a row of sketch_main.cpp runs, by number, and what it is where CMakeLists.txt does not say.
///
/// Throwaway (docs/sketches/multiband). Macros, since the rows are chosen at compile time.

#ifndef SKETCH_BENCH_ROWS_H
#define SKETCH_BENCH_ROWS_H

#define SK_HARNESS 0               // the input copied to nothing: a row's own overhead
#define SK_CROSSOVER 1             // the crossover's run() alone
#define SK_CROSSOVER_CHAIN 2       // catenae::chain(crossover)
#define SK_SPLIT_SUM 3             // crossover | band_sum
#define SK_MULTIBAND_GAINS 4       // the multiband, a gain of 0.5 in each band
#define SK_MULTIBAND_COMPRESSORS 5 // the multiband, catedyn's bus compressor in each band
#define SK_COMPRESSOR 6            // that compressor alone
#define SK_TODAY 7                 // two bands of gains from mix, parallel and cookbook sections
#define SK_EACH_BAND 8             // each_band of gains, its input the bands
#define SK_NESTED 9                // the same gains in nested parallels
#define SK_BANK 10                 // catenae::chain(the filter bank)
#define SK_METER 11                // tap{band_meter}
#define SK_TODAY_TWO 12            // SK_TODAY with each band's two sections in one biquad
#define SK_BALANCED 13             // the same gains in parallels nested in halves
#define SK_SVF4 14                 // catenae's svf of four sections
#define SK_BANK_BARE 15            // the filter bank's run() alone

#ifndef SK_FRAMES
#define SK_FRAMES 64
#endif
#ifndef SK_CH
#define SK_CH 2
#endif
#ifndef SK_BANDS
#define SK_BANDS 4
#endif
#ifndef SK_ORDER
#define SK_ORDER 4
#endif
// The frames a ramp takes: a call's, so that the ramp set before a call ends in it.
#ifndef SK_RAMP
#define SK_RAMP 64
#endif
// The design of a row's compressor, where the row has one.
#ifndef SK_BUS
#define SK_BUS example::bus_design
#endif
#ifndef SK_SECTIONS
#define SK_SECTIONS 1
#endif

// Of the crossover, a multiband's, or the bank: 0 the static form, 1 the moving form at rest, 2 the moving
// form with a new design before every call, 3 the static form as a constant.
#ifndef SK_FORM
#define SK_FORM 0
#endif

#endif
