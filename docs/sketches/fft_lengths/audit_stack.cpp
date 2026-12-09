// The lead's check for the audit of docs/design/fft_lengths.md, finding 8: the frame of the length-15
// pass written as section 5.3 says the library's would be, over the 15 values in place by Good and
// Thomas's maps, its twiddles read from the post table by quarter turns. It measures the frame and
// nothing else (the transform's arithmetic is checked elsewhere): audit_checks.sh stack compiles it
// with the core's flags and -Wstack-usage=512, the bound tools/warnings/gcc-library.txt sets on the
// GCC legs, and prints -fstack-usage's figures.
//
// Copyright 2026 Timothy Place

#include <cstddef>

namespace audit {

template <typename T>
struct cx {
    T re;
    T im;
};


template <typename T>
inline void radix3(cx<T>& x0, cx<T>& x1, cx<T>& x2, T s3) noexcept {
    const cx<T> t1{x1.re + x2.re, x1.im + x2.im};
    const cx<T> t2{x1.re - x2.re, x1.im - x2.im};
    const cx<T> m{x0.re - t1.re * T(0.5), x0.im - t1.im * T(0.5)};
    const cx<T> r{-s3 * t2.im, s3 * t2.re};
    x0 = cx<T>{x0.re + t1.re, x0.im + t1.im};
    x1 = cx<T>{m.re + r.re, m.im + r.im};
    x2 = cx<T>{m.re - r.re, m.im - r.im};
}


template <typename T>
inline void radix5(cx<T>& x0, cx<T>& x1, cx<T>& x2, cx<T>& x3, cx<T>& x4, const T* k) noexcept {
    const T     c1 = k[1], s1 = k[2], c2 = k[3], s2 = k[4];
    const cx<T> t1{x1.re + x4.re, x1.im + x4.im};
    const cx<T> t2{x2.re + x3.re, x2.im + x3.im};
    const cx<T> t3{x1.re - x4.re, x1.im - x4.im};
    const cx<T> t4{x2.re - x3.re, x2.im - x3.im};
    const cx<T> a1{x0.re + (c1 * t1.re + c2 * t2.re), x0.im + (c1 * t1.im + c2 * t2.im)};
    const cx<T> a2{x0.re + (c2 * t1.re + c1 * t2.re), x0.im + (c2 * t1.im + c1 * t2.im)};
    const cx<T> b1{-(s1 * t3.im + s2 * t4.im), s1 * t3.re + s2 * t4.re};
    const cx<T> b2{-(s2 * t3.im - s1 * t4.im), s2 * t3.re - s1 * t4.re};
    x0 = cx<T>{x0.re + t1.re + t2.re, x0.im + t1.im + t2.im};
    x1 = cx<T>{a1.re + b1.re, a1.im + b1.im};
    x4 = cx<T>{a1.re - b1.re, a1.im - b1.im};
    x2 = cx<T>{a2.re + b2.re, a2.im + b2.im};
    x3 = cx<T>{a2.re - b2.re, a2.im - b2.im};
}


/// The radix-15 pass of a forward at N = 30 l: a into s, the post table's imaginary parts read as
/// cos / 2 by quarter turns, k the module constants.
template <typename T>
void pass15(const cx<T>* a, cx<T>* s, std::size_t l, std::size_t n, const cx<T>* post, const T* k) noexcept {
    const std::size_t quarter = n / 4;
    for (std::size_t c = 0; c < l; ++c) {
        cx<T> x[15];
        for (std::size_t p = 0; p < 15; ++p) {
            x[p] = a[l * p + c];
        }
        for (std::size_t n2 = 0; n2 < 5; ++n2) {
            radix3(x[(3 * n2) % 15], x[(5 + 3 * n2) % 15], x[(10 + 3 * n2) % 15], k[0]);
        }
        for (std::size_t k1 = 0; k1 < 3; ++k1) {
            radix5(x[(5 * k1) % 15], x[(5 * k1 + 3) % 15], x[(5 * k1 + 6) % 15], x[(5 * k1 + 9) % 15],
                   x[(5 * k1 + 12) % 15], k);
        }
        std::size_t r = 0;
        std::size_t q = 0;
        for (std::size_t kk = 0; kk < 15; ++kk) {
            const cx<T> z = x[(5 * (kk % 3) + 3 * (kk % 5)) % 15];
            const T     co = T(2) * post[r].im;
            const T     si = r == 0 ? T(0) : T(2) * post[quarter - r].im;
            cx<T>       w{co, si};
            for (std::size_t t = 0; t < (q & 3u); ++t) {
                w = cx<T>{-w.im, w.re};
            }
            s[l * kk + c] = cx<T>{z.re * w.re - z.im * w.im, z.re * w.im + z.im * w.re};
            r += 2 * c;
            while (r >= quarter) {
                r -= quarter;
                ++q;
            }
        }
    }
}


template void pass15<float>(const cx<float>*, cx<float>*, std::size_t, std::size_t, const cx<float>*,
                            const float*) noexcept;
template void pass15<double>(const cx<double>*, cx<double>*, std::size_t, std::size_t, const cx<double>*,
                             const double*) noexcept;

} // namespace audit
