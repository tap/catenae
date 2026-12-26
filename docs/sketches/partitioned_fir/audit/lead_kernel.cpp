// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/audit): the lead's kernel, in the place of the second
// sketch's partitioned_fir_kernel2.cpp, written from the design's sections 3.2 and 7.2 and not
// from that file: one term is (ac - bd) + i(ad + bc) a bin, each product rounded and then each
// sum, written or added; a faded hop is old + (new - old) w, w = (n + 1) / Hop rounded. It
// counts each call, which is what the sections `align` and `states` read. Compiled at
// contraction off.

#include <cstddef>
#include <cstdint>

#include "lead.h"

namespace {

    std::uint64_t g_terms = 0;
    std::uint64_t g_fades = 0;

    template <typename T>
    void product(catenae::complex<T>* y, const catenae::complex<T>* h, const catenae::complex<T>* x, std::size_t bins,
                 bool add) noexcept {
        for (std::size_t k = 0; k < bins; ++k) {
            const T ac = x[k].re * h[k].re;
            const T bd = x[k].im * h[k].im;
            const T ad = x[k].re * h[k].im;
            const T bc = x[k].im * h[k].re;
            const T re = ac - bd;
            const T im = ad + bc;
            y[k]       = add ? catenae::complex<T>{y[k].re + re, y[k].im + im} : catenae::complex<T>{re, im};
        }
        ++g_terms;
    }

    template <typename T>
    void faded(T* to, std::size_t stride, const catenae::complex<T>* fresh, std::size_t hop) noexcept {
        for (std::size_t n = 0; n < hop; ++n) {
            const T w      = static_cast<T>(n + 1) / static_cast<T>(hop);
            const T now    = n % 2 == 0 ? fresh[n / 2].re : fresh[n / 2].im;
            const T was    = to[n * stride];
            const T d      = now - was;
            const T m      = d * w;
            to[n * stride] = was + m;
        }
        ++g_fades;
    }

} // namespace

namespace lead {

    std::uint64_t terms() noexcept {
        return g_terms;
    }

    std::uint64_t fades() noexcept {
        return g_fades;
    }

} // namespace lead

SKETCH2_BEGIN_NAMESPACE


void partitioned_fir_first(catenae::complex<float>* y, const catenae::complex<float>* h,
                           const catenae::complex<float>* x, std::size_t bins) noexcept {
    product(y, h, x, bins, false);
}

void partitioned_fir_first(catenae::complex<double>* y, const catenae::complex<double>* h,
                           const catenae::complex<double>* x, std::size_t bins) noexcept {
    product(y, h, x, bins, false);
}

void partitioned_fir_add(catenae::complex<float>* y, const catenae::complex<float>* h, const catenae::complex<float>* x,
                         std::size_t bins) noexcept {
    product(y, h, x, bins, true);
}

void partitioned_fir_add(catenae::complex<double>* y, const catenae::complex<double>* h,
                         const catenae::complex<double>* x, std::size_t bins) noexcept {
    product(y, h, x, bins, true);
}

void partitioned_fir_fade(float* to, std::size_t stride, const catenae::complex<float>* fresh,
                          std::size_t hop) noexcept {
    faded(to, stride, fresh, hop);
}

void partitioned_fir_fade(double* to, std::size_t stride, const catenae::complex<double>* fresh,
                          std::size_t hop) noexcept {
    faded(to, stride, fresh, hop);
}


SKETCH2_END_NAMESPACE
