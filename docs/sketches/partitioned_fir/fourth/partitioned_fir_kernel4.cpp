// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/fourth): the arithmetic between the transforms. A term
// is the second sketch's, unchanged (../second/partitioned_fir_kernel2.cpp says why it is compiled,
// at contraction off, and scalar under GCC): (c + id)(a + ib) is (ac - bd) + i(ad + bc), each
// product rounded and then each sum. The fade is a + g (b - a) with g = (n + 1) (1 / hop), where
// that one divides at every frame, and its last frame is b itself.

#include <cstddef>

#include "partitioned_fir_sketch4.h"

#if defined(__GNUC__) && !defined(__clang__)
#define SKETCH4_SCALAR __attribute__((optimize("no-tree-vectorize")))
#else
#define SKETCH4_SCALAR
#endif

SKETCH4_BEGIN_NAMESPACE


namespace {

    template <typename T>
    SKETCH4_SCALAR void first_of(catenae::complex<T>* y, const catenae::complex<T>* h,
                                 const catenae::complex<T>* x, std::size_t bins) noexcept {
        for (std::size_t k = 0; k < bins; ++k) {
            const T a = x[k].re;
            const T b = x[k].im;
            const T c = h[k].re;
            const T d = h[k].im;
            y[k]      = catenae::complex<T>{a * c - b * d, a * d + b * c};
        }
    }

    template <typename T>
    SKETCH4_SCALAR void add_of(catenae::complex<T>* y, const catenae::complex<T>* h,
                               const catenae::complex<T>* x, std::size_t bins) noexcept {
        for (std::size_t k = 0; k < bins; ++k) {
            const T a  = x[k].re;
            const T b  = x[k].im;
            const T c  = h[k].re;
            const T d  = h[k].im;
            const T re = a * c - b * d;
            const T im = a * d + b * c;
            y[k]       = catenae::complex<T>{y[k].re + re, y[k].im + im};
        }
    }

    template <typename T>
    SKETCH4_SCALAR void fade_of(T* to, std::size_t stride, const catenae::complex<T>* fresh,
                                std::size_t hop) noexcept {
        const T step = static_cast<T>(1) / static_cast<T>(hop);
        for (std::size_t n = 0; n + 1 < hop; ++n) {
            const T g      = static_cast<T>(n + 1) * step;
            const T b      = n % 2 == 0 ? fresh[n / 2].re : fresh[n / 2].im;
            const T a      = to[n * stride];
            const T d      = b - a;
            const T m      = g * d;
            to[n * stride] = a + m;
        }
        to[(hop - 1) * stride] = fresh[(hop - 1) / 2].im; // hop is even
    }

} // namespace


void partitioned_fir_first(catenae::complex<float>* y, const catenae::complex<float>* h,
                           const catenae::complex<float>* x, std::size_t bins) noexcept {
    first_of(y, h, x, bins);
}

void partitioned_fir_first(catenae::complex<double>* y, const catenae::complex<double>* h,
                           const catenae::complex<double>* x, std::size_t bins) noexcept {
    first_of(y, h, x, bins);
}

void partitioned_fir_add(catenae::complex<float>* y, const catenae::complex<float>* h,
                         const catenae::complex<float>* x, std::size_t bins) noexcept {
    add_of(y, h, x, bins);
}

void partitioned_fir_add(catenae::complex<double>* y, const catenae::complex<double>* h,
                         const catenae::complex<double>* x, std::size_t bins) noexcept {
    add_of(y, h, x, bins);
}

void partitioned_fir_fade(float* to, std::size_t stride, const catenae::complex<float>* fresh,
                          std::size_t hop) noexcept {
    fade_of(to, stride, fresh, hop);
}

void partitioned_fir_fade(double* to, std::size_t stride, const catenae::complex<double>* fresh,
                          std::size_t hop) noexcept {
    fade_of(to, stride, fresh, hop);
}


SKETCH4_END_NAMESPACE
