// The revised design's constant tables (docs/design/fft_lengths.md, section 4 as revised; choice E):
// the new lengths to 16384 in float and double, in the fixed-point tables' form. Each length's
// angles are an inline constexpr array computed once for both formats (k_angles), each format's
// table an inline constexpr variable built from them (k_values), and the constant-initialized
// member a copy of it, so the compiler evaluates the table or refuses it on every compiler.
// -DSKETCH_LIBRARY_FORM defines the member as src/fft_plan.h defines fft_tables<S, N>::values today,
// each format computing its own angles, behind an extern template, for the comparison. measure.sh
// form times both and compares their bytes.
//
//     docs/sketches/fft_lengths/measure.sh form
//
// Copyright 2026 Timothy Place
//
// Throwaway evidence, as docs/sketches/config-state/ is.

#include <array>
#include <cstddef>

#include "catenae/compiler.h"
#include "inplace.h"

namespace sketch {

/// The first octant of a length's grid, once: b = 0 .. n/8.
template <std::size_t N>
constexpr std::array<ft::octant_values, N / 8u + 1u> make_angles() noexcept {
    std::array<ft::octant_values, N / 8u + 1u> a{};
    const split_length                         sl = split(N);
    for (std::size_t b = 0u; b <= N / 8u; ++b) {
        a[b] = first_octant(b, sl.l, sl.f);
    }
    return a;
}

/// The table of fill_inplace, its trigonometry read from the angles.
template <typename T>
constexpr void fill_from_angles(T* t, std::size_t n, const ft::octant_values* angle) noexcept {
    const split_length sl      = split(n);
    const std::size_t  m       = n / 2u;
    const std::size_t  l       = m / sl.f;
    const std::size_t  quarter = n / 4u;
    t[0]                       = T(0.5);
    t[1]                       = T(0.5);
    for (std::size_t b = 1u; b <= n / 8u; ++b) {
        const ft::octant_values& v = angle[b];
        t[2u * b]                  = ft::to_sample<T>(ft::halved(v.one_minus_sin));
        t[2u * b + 1u]             = ft::to_sample<T>(ft::halved(v.cos));
        const std::size_t k        = quarter - b;
        if (k != b && k > 0u) {
            t[2u * k]      = ft::to_sample<T>(ft::halved(v.one_minus_cos));
            t[2u * k + 1u] = ft::to_sample<T>(ft::halved(v.sin));
        }
    }
    T* const k = t + m;
    k[0]       = sl.f % 3u == 0u ? ft::to_sample<T>(angle[n / 12u].cos) : T(0);
    k[1]       = T(0);
    k[2]       = T(0);
    k[3]       = T(0);
    if (sl.f % 5u == 0u) {
        const ft::octant_values& v36 = angle[n / 10u];
        const ft::octant_values& v18 = angle[n / 20u];
        const std::uint64_t      c36 = q64(v36.cos);
        const std::uint64_t      s18 = q64(v18.sin);
        k[1]                         = ft::to_sample<T>(ft::normalized((c36 >> 1u) + (s18 >> 1u) + (c36 & s18 & 1u), -64));
        k[2]                         = ft::to_sample<T>(v18.cos);
        k[3]                         = ft::to_sample<T>(v36.sin);
    }
    T* const small_tables = k + module_constants(false);
    if (l >= 32u) {
        srdif<T>::fill_kernel(small_tables, 32u, t, n);
    }
    if (l >= 64u) {
        srdif<T>::fill_kernel(small_tables + 12, 64u, t, n);
    }
    if (l >= 128u) {
        srdif<T>::fill_kernel(small_tables + 48, l, t, n);
    }
    T* const    count   = t + leaders_offset(n);
    std::size_t steps   = 0u;
    std::size_t c       = 0u;
    for (std::size_t i = 1u; i + 1u < m; ++i) {
        if (leads(i, sl.f, log2_l(n), steps)) {
            count[1u + c++] = static_cast<T>(i);
        }
    }
    *count = static_cast<T>(c);
}

/// The table's size, evaluated once a length: Clang does not remember a constexpr call's value,
/// and the size counts the transpose's cycles.
template <std::size_t N>
inline constexpr std::size_t k_size = inplace_table_size(N);

template <typename T, std::size_t N>
struct mixed_tables {
    static const std::array<T, k_size<N>> values;
};

// As src/fft.cpp sees them: declared extern by the header before the member is defined.
#define SKETCH_LENGTHS_TO_16384(X)                                                                                   \
    X(24) X(40) X(48) X(80) X(96) X(120) X(160) X(192) X(240) X(320) X(384) X(480) X(640) X(768) X(960) X(1280)      \
    X(1536) X(1920) X(2560) X(3072) X(3840) X(5120) X(6144) X(7680) X(10240) X(12288) X(15360)
#define SKETCH_DECLARE(n) extern template struct mixed_tables<float, n>; extern template struct mixed_tables<double, n>;
SKETCH_LENGTHS_TO_16384(SKETCH_DECLARE)

#if defined(SKETCH_LIBRARY_FORM)

template <typename T, std::size_t N>
constexpr std::array<T, k_size<N>> make_table() noexcept {
    std::array<T, k_size<N>> t{};
    fill_inplace(t.data(), N);
    return t;
}

template <typename T, std::size_t N>
CATENAE_CONSTINIT const std::array<T, k_size<N>> mixed_tables<T, N>::values = make_table<T, N>();

#else

template <std::size_t N>
inline constexpr std::array<ft::octant_values, N / 8u + 1u> k_angles = make_angles<N>();

template <typename T, std::size_t N>
constexpr std::array<T, k_size<N>> make_table() noexcept {
    std::array<T, k_size<N>> t{};
    fill_from_angles(t.data(), N, k_angles<N>.data());
    return t;
}

template <typename T, std::size_t N>
inline constexpr std::array<T, k_size<N>> k_values = make_table<T, N>();

template <typename T, std::size_t N>
CATENAE_CONSTINIT const std::array<T, k_size<N>> mixed_tables<T, N>::values = k_values<T, N>;

#endif

#define SKETCH_DEFINE(n) template struct mixed_tables<float, n>; template struct mixed_tables<double, n>;
SKETCH_LENGTHS_TO_16384(SKETCH_DEFINE)

} // namespace sketch
