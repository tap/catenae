// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/second): the revised partitioned FIR's arithmetic between
// its transforms. One term of a hop's sum, a partition's spectrum times an input spectrum, bin by
// bin, written into the sum's frame or added to it, as the first sketch's kernel has it; and the
// fade of one hop, the old design's samples to the new design's. Compiled, and at contraction off
// (CMakeLists.txt), as src/fft_fir.cpp's product is: each product is rounded and then each sum, so
// that with the transforms, which are compiled too, the output's bits are a function of the input
// and the designs alone. The fade is here for that reason: in a header it would be compiled under
// the caller's flags, where a core with a fused multiply-add moves its last bit (the first sketch's
// finding 23).

#include <cstddef>

#include "partitioned_fir_sketch2.h"

// Under GCC the loops are kept scalar, for the reason src/fft_fir.cpp gives: at -O2 and above
// GCC 13 vectorizes a complex product for the Cortex-M55 into MVE's VCMUL and VCMLA, whose
// accumulation is fused though contraction is off. Clang is left to its own choices, as there.
#if defined(__GNUC__) && !defined(__clang__)
#define SKETCH2_PARTITIONED_FIR_SCALAR __attribute__((optimize("no-tree-vectorize")))
#else
#define SKETCH2_PARTITIONED_FIR_SCALAR
#endif

SKETCH2_BEGIN_NAMESPACE


namespace {

    /// y = h x, bin by bin.
    template <typename T>
    SKETCH2_PARTITIONED_FIR_SCALAR void first_of(catenae::complex<T>* y, const catenae::complex<T>* h,
                                                 const catenae::complex<T>* x, std::size_t bins) noexcept {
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
    SKETCH2_PARTITIONED_FIR_SCALAR void add_of(catenae::complex<T>* y, const catenae::complex<T>* h,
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

    /// to[n stride] = old + (new - old) w[n], w[n] = (n + 1) / hop: the difference, its product
    /// and the sum each rounded. `fresh` holds the new samples as the inverse leaves them, 2n in
    /// fresh[n].re and 2n + 1 in fresh[n].im.
    template <typename T>
    SKETCH2_PARTITIONED_FIR_SCALAR void fade_of(T* to, std::size_t stride, const catenae::complex<T>* fresh,
                                                std::size_t hop) noexcept {
        const T length = static_cast<T>(hop);
        for (std::size_t n = 0; n < hop; ++n) {
            const T w   = static_cast<T>(n + 1) / length;
            const T now = n % 2 == 0 ? fresh[n / 2].re : fresh[n / 2].im;
            const T was = to[n * stride];
            const T d   = now - was;
            const T m   = d * w;
            to[n * stride] = was + m;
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

void partitioned_fir_fade(float* to, std::size_t stride, const catenae::complex<float>* fresh,
                          std::size_t hop) noexcept {
    fade_of(to, stride, fresh, hop);
}

void partitioned_fir_fade(double* to, std::size_t stride, const catenae::complex<double>* fresh,
                          std::size_t hop) noexcept {
    fade_of(to, stride, fresh, hop);
}


SKETCH2_END_NAMESPACE
