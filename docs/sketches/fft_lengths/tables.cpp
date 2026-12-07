// The cost of the design's constant tables when the core compiles (docs/design/fft_lengths.md,
// section 4): the tables of every new length to 65536 in float and double, constant-initialized as
// src/fft.cpp makes the power-of-two ones. measure.sh times this file's compile beside src/fft.cpp.
//
//     docs/sketches/fft_lengths/measure.sh compile
//
// Copyright 2026 Timothy Place
//
// Throwaway evidence, as docs/sketches/config-state/ is.

#include <array>
#include <cstddef>

#include "tables_any.h"

namespace sketch {

template <typename T, std::size_t N>
constexpr std::array<T, mixed_table_size(N)> make_mixed() noexcept {
    std::array<T, mixed_table_size(N)> t{};
    fill_mixed(t.data(), N);
    return t;
}

template <typename T, std::size_t N>
struct mixed_tables {
    static const std::array<T, mixed_table_size(N)> values;
};

template <typename T, std::size_t N>
constexpr std::array<T, mixed_table_size(N)> mixed_tables<T, N>::values = make_mixed<T, N>();

#define SKETCH_LENGTHS_TO_16384(X)                                                                                   \
    X(24) X(40) X(48) X(80) X(96) X(120) X(160) X(192) X(240) X(320) X(384) X(480) X(640) X(768) X(960) X(1280)      \
    X(1536) X(1920) X(2560) X(3072) X(3840) X(5120) X(6144) X(7680) X(10240) X(12288) X(15360)
#define SKETCH_LENGTHS_ABOVE_16384(X) X(20480) X(24576) X(30720) X(40960) X(49152) X(61440)
#define SKETCH_DEFINE(n) template struct mixed_tables<float, n>; template struct mixed_tables<double, n>;
SKETCH_LENGTHS_TO_16384(SKETCH_DEFINE)
#if !defined(SKETCH_TO_16384)
SKETCH_LENGTHS_ABOVE_16384(SKETCH_DEFINE)
#endif

} // namespace sketch
