// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir): the partitioned FIR's one piece of arithmetic between
// its transforms, one term of a hop's sum: a partition's spectrum times an input spectrum, bin by
// bin, written into the sum's frame or added to it. Compiled, and at contraction off
// (CMakeLists.txt), as src/fft_fir.cpp's product is: each of the four products is rounded, then
// their difference and their sum, then each is added to the frame, so that with the transforms,
// which are compiled too, the output's bits are a function of the input and the design alone.

#include <cstddef>

#include "partitioned_fir_sketch.h"

// Under GCC the loops are kept scalar, for the reason src/fft_fir.cpp gives: at -O2 and above
// GCC 13 vectorizes a complex product for the Cortex-M55 into MVE's VCMUL and VCMLA, whose
// accumulation is fused though contraction is off. The accumulating loop here is VCMLA's own
// pattern. Clang is left to its own choices, as there. SKETCH_PARTITIONED_FIR_VECTORIZED leaves GCC
// to its own too: the counted workloads named _vector are built so (pfir_main.cpp), to count what
// staying scalar costs and to see whether the bits move. SKETCH_PARTITIONED_FIR_VECTORIZED=2 (the
// workloads named _twopass) besides makes each term over a ring of bins in two loops, 32 bins at a
// time: the products' real and imaginary parts into two locals, then the locals written or added,
// so that no loop is a complex product or a complex multiply-accumulate.
#if defined(__GNUC__) && !defined(__clang__) && !defined(SKETCH_PARTITIONED_FIR_VECTORIZED)
#define SKETCH_PARTITIONED_FIR_SCALAR __attribute__((optimize("no-tree-vectorize")))
#else
#define SKETCH_PARTITIONED_FIR_SCALAR
#endif

SKETCH_BEGIN_NAMESPACE


namespace {

    /// y = h x, bin by bin.
    template <typename T>
    SKETCH_PARTITIONED_FIR_SCALAR void first_of(catenae::complex<T>* y, const catenae::complex<T>* h,
                                                const catenae::complex<T>* x, std::size_t bins) noexcept {
#if defined(SKETCH_PARTITIONED_FIR_VECTORIZED) && SKETCH_PARTITIONED_FIR_VECTORIZED == 2
        constexpr std::size_t run = 32;
        T                     re[run];
        T                     im[run];
        for (std::size_t at = 0; at < bins; at += run) {
            const std::size_t n = bins - at < run ? bins - at : run;
            for (std::size_t k = 0; k < n; ++k) {
                const T a = x[at + k].re;
                const T b = x[at + k].im;
                const T c = h[at + k].re;
                const T d = h[at + k].im;
                re[k]     = a * c - b * d;
                im[k]     = a * d + b * c;
            }
            for (std::size_t k = 0; k < n; ++k) {
                y[at + k] = catenae::complex<T>{re[k], im[k]};
            }
        }
        return;
#endif
        for (std::size_t k = 0; k < bins; ++k) {
            const T a = x[k].re;
            const T b = x[k].im;
            const T c = h[k].re;
            const T d = h[k].im;
            y[k]      = catenae::complex<T>{a * c - b * d, a * d + b * c};
        }
    }

    /// y = y + h x, bin by bin.
    template <typename T>
    SKETCH_PARTITIONED_FIR_SCALAR void add_of(catenae::complex<T>* y, const catenae::complex<T>* h,
                                              const catenae::complex<T>* x, std::size_t bins) noexcept {
#if defined(SKETCH_PARTITIONED_FIR_VECTORIZED) && SKETCH_PARTITIONED_FIR_VECTORIZED == 2
        constexpr std::size_t run = 32;
        T                     re[run];
        T                     im[run];
        for (std::size_t at = 0; at < bins; at += run) {
            const std::size_t n = bins - at < run ? bins - at : run;
            for (std::size_t k = 0; k < n; ++k) {
                const T a = x[at + k].re;
                const T b = x[at + k].im;
                const T c = h[at + k].re;
                const T d = h[at + k].im;
                re[k]     = a * c - b * d;
                im[k]     = a * d + b * c;
            }
            for (std::size_t k = 0; k < n; ++k) {
                y[at + k] = catenae::complex<T>{y[at + k].re + re[k], y[at + k].im + im[k]};
            }
        }
        return;
#endif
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

    /// y = h x, x held as scalars, re then im.
    template <typename T>
    SKETCH_PARTITIONED_FIR_SCALAR void first_of(catenae::complex<T>* y, const catenae::complex<T>* h, const T* x,
                                                std::size_t bins) noexcept {
        for (std::size_t k = 0; k < bins; ++k) {
            const T a = x[2 * k];
            const T b = x[2 * k + 1];
            const T c = h[k].re;
            const T d = h[k].im;
            y[k]      = catenae::complex<T>{a * c - b * d, a * d + b * c};
        }
    }

    /// y = y + h x, x held as scalars.
    template <typename T>
    SKETCH_PARTITIONED_FIR_SCALAR void add_of(catenae::complex<T>* y, const catenae::complex<T>* h, const T* x,
                                              std::size_t bins) noexcept {
        for (std::size_t k = 0; k < bins; ++k) {
            const T a  = x[2 * k];
            const T b  = x[2 * k + 1];
            const T c  = h[k].re;
            const T d  = h[k].im;
            const T re = a * c - b * d;
            const T im = a * d + b * c;
            y[k]       = catenae::complex<T>{y[k].re + re, y[k].im + im};
        }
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

void partitioned_fir_add(catenae::complex<float>* y, const catenae::complex<float>* h, const catenae::complex<float>* x,
                         std::size_t bins) noexcept {
    add_of(y, h, x, bins);
}

void partitioned_fir_add(catenae::complex<double>* y, const catenae::complex<double>* h,
                         const catenae::complex<double>* x, std::size_t bins) noexcept {
    add_of(y, h, x, bins);
}

void partitioned_fir_first(catenae::complex<float>* y, const catenae::complex<float>* h, const float* x,
                           std::size_t bins) noexcept {
    first_of(y, h, x, bins);
}

void partitioned_fir_first(catenae::complex<double>* y, const catenae::complex<double>* h, const double* x,
                           std::size_t bins) noexcept {
    first_of(y, h, x, bins);
}

void partitioned_fir_add(catenae::complex<float>* y, const catenae::complex<float>* h, const float* x,
                         std::size_t bins) noexcept {
    add_of(y, h, x, bins);
}

void partitioned_fir_add(catenae::complex<double>* y, const catenae::complex<double>* h, const double* x,
                         std::size_t bins) noexcept {
    add_of(y, h, x, bins);
}


SKETCH_END_NAMESPACE
