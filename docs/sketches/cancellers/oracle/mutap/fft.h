//
// Copyright 2026 Timothy Place

// Throwaway evidence for docs/design/cancellers.md, section 9.3: MuTap's real FFT re-presented
// over catenae's, so that MuTap's own fingerprint harness, compiled against it, prints what it
// prints over DspTap's. catenae's transform is exp(-i) with the Nyquist bin at N/2 and returns
// N x from its inverse; MuTap's (DspTap's) packs the Nyquist value into slot 1, has the other
// sign, and scales its out-of-place inverse by 2 / N. So this conjugates at the edges, moves the
// Nyquist value and scales by the same power of two. It is host code for a sketch: it allocates
// and throws, as MuTap does, and is not library code.

#ifndef CATENAE_SKETCH_CANCELLERS_ORACLE_MUTAP_FFT_H
#define CATENAE_SKETCH_CANCELLERS_ORACLE_MUTAP_FFT_H

#include <cstddef>
#include <stdexcept>
#include <vector>

#include "catenae/fft.h"

#define MUTAP_FFT_SIZE_RANGES " unsupported"
#define TAP_DSP_FFT_ABI fft_catenae

namespace tap::dsp {

inline constexpr const char* k_real_fft_abi_tag = "fft_catenae";

} // namespace tap::dsp

namespace tap::mu {

template <typename Sample>
class basic_real_fft {
  public:
    explicit basic_real_fft(std::size_t n)
        : m_n(n)
        , m_ws(catenae::fft_workspace_size<Sample>(n))
        , m_frame(n / 2 + 1)
        , m_plan(make_plan()) {
    }

    basic_real_fft(const basic_real_fft& other)
        : m_n(other.m_n)
        , m_ws(other.m_ws)
        , m_frame(other.m_frame)
        , m_plan(make_plan()) {
    }

    basic_real_fft& operator=(const basic_real_fft&) = delete;

    static bool supports_size(std::size_t n) {
        return n >= 4 && (n & (n - 1)) == 0;
    }

    std::size_t size() const noexcept {
        return m_n;
    }

    void forward_inplace(Sample* a) noexcept {
        const std::size_t h = m_n / 2;
        for (std::size_t i = 0; i < h; ++i) {
            m_frame[i] = {a[2 * i], a[2 * i + 1]};
        }
        m_frame[h] = {Sample(0), Sample(0)};
        m_plan.forward(catenae::span<catenae::complex<Sample>>(m_frame.data(), m_frame.size()));
        a[0] = m_frame[0].re;
        a[1] = m_frame[h].re;
        for (std::size_t k = 1; k < h; ++k) {
            a[2 * k]     = m_frame[k].re;
            a[2 * k + 1] = -m_frame[k].im;
        }
    }

    void forward(const Sample* in, Sample* out) noexcept {
        if (in != out) {
            for (std::size_t i = 0; i < m_n; ++i) {
                out[i] = in[i];
            }
        }
        forward_inplace(out);
    }

    void inverse_inplace(Sample* a) noexcept {
        const std::size_t h = m_n / 2;
        m_frame[0]          = {a[0], Sample(0)};
        m_frame[h]          = {a[1], Sample(0)};
        for (std::size_t k = 1; k < h; ++k) {
            m_frame[k] = {a[2 * k], -a[2 * k + 1]};
        }
        const int e = m_plan.inverse(catenae::span<catenae::complex<Sample>>(m_frame.data(), m_frame.size()));
        if (e != 1) {
            __builtin_trap();
        }
        for (std::size_t i = 0; i < h; ++i) {
            a[2 * i]     = m_frame[i].re;
            a[2 * i + 1] = m_frame[i].im;
        }
    }

    void inverse(const Sample* in, Sample* out) noexcept {
        if (in != out) {
            for (std::size_t i = 0; i < m_n; ++i) {
                out[i] = in[i];
            }
        }
        inverse_inplace(out);
        const Sample scale = Sample(2) / static_cast<Sample>(m_n);
        for (std::size_t i = 0; i < m_n; ++i) {
            out[i] *= scale;
        }
    }

  private:
    catenae::fft_plan<Sample> make_plan() {
        return *catenae::fft_plan<Sample>::from_spec(catenae::fft_spec{m_n}, catenae::span<Sample>(m_ws.data(), m_ws.size()));
    }

    std::size_t                           m_n;
    std::vector<Sample>                   m_ws;
    std::vector<catenae::complex<Sample>> m_frame;
    catenae::fft_plan<Sample>             m_plan;
};

using real_fft   = basic_real_fft<double>;
using real_fft32 = basic_real_fft<float>;

namespace fft_detail {

template <typename Sample>
std::size_t checked_fft_size(std::size_t n, const char* message) {
    if (!basic_real_fft<Sample>::supports_size(n)) {
        throw std::invalid_argument(message);
    }
    return n;
}

} // namespace fft_detail

} // namespace tap::mu

#endif // CATENAE_SKETCH_CANCELLERS_ORACLE_MUTAP_FFT_H
