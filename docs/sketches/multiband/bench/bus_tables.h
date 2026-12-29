// Copyright 2026 Timothy Place

/// @file bus_tables.h
/// @brief The compressor the mb_comp40_ rows run, written by bus_main.cpp (tables.sh); not edited by hand.
///
/// Throwaway (docs/sketches/multiband).

#ifndef SKETCH_BENCH_BUS_TABLES_H
#define SKETCH_BENCH_BUS_TABLES_H

#include "catedyn/dynamics_design.h"

namespace shapes {

    /// -40 dB, ratio 4, a 6 dB knee, attack 240, release 4800, make-up 6 dB.
    inline constexpr auto low_bus = catedyn::compressor_design<float>::from_table(
        {-0x1.26bb1cp+2f, 0x1.61ad54p-2f, 0x1.8p-1f, 0x1.15f2cep-1f, 0x1.61ad54p-1f, 0x1.fddfp-1f, 0x1.107fa2p-8f,
         0x1.ffe4b2p-1f, 0x1.b4dc74p-13f});

} // namespace shapes

#endif // SKETCH_BENCH_BUS_TABLES_H
