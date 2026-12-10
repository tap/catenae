// Copyright 2026 Timothy Place

// Throwaway evidence for docs/design/cancellers.md, sections 9.3 and 11.5. pem_afc_trace.cpp finds
// the first block at which the M33 and x86-64 part (166): its autocorrelation is the same bits on both,
// its Levinson-Durbin coefficients are not. This runs the corpus to that block, then repeats MuTap's
// `levinson` (lpc.h) on the block's autocorrelation with every intermediate printed as its bits, so
// the first operation whose result differs between the two targets is the first line that differs.

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#define private public
#define main mutap_fingerprint_main
#include "fingerprint_harness.cpp"
#undef main
#undef private

namespace {

unsigned long long bits(double x) {
    unsigned long long u = 0;
    std::memcpy(&u, &x, sizeof u);
    return u;
}

// MuTap's levinson (lpc.h:65-100), its operations in the same order, each result printed.
std::size_t levinson_traced(const double* r, std::size_t order, double* a, double* scratch, double ridge) {
    a[0] = 1.0;
    for (std::size_t j = 1; j <= order; ++j) {
        a[j] = 0.0;
    }
    const double r0 = r[0] * (1.0 + ridge);
    std::printf("r0 %016llx\n", bits(r0));
    if (!(r0 > 0.0) || !std::isfinite(r0)) {
        return 0;
    }
    double err = r0;
    for (std::size_t i = 1; i <= order; ++i) {
        double acc = r[i];
        for (std::size_t j = 1; j < i; ++j) {
            const double prod = a[j] * r[i - j];
            acc += prod;
            std::printf("i %lu j %lu prod %016llx acc %016llx\n", static_cast<unsigned long>(i),
                        static_cast<unsigned long>(j), bits(prod), bits(acc));
        }
        const double neg = -acc;
        const double k = neg / err;
        std::printf("i %lu k %016llx = %016llx / %016llx\n", static_cast<unsigned long>(i), bits(k), bits(neg),
                    bits(err));
        if (!std::isfinite(k) || std::abs(k) >= 1.0) {
            return i - 1;
        }
        for (std::size_t j = 1; j < i; ++j) {
            const double prod = k * a[i - j];
            scratch[j] = a[j] + prod;
            std::printf("i %lu j %lu kprod %016llx s %016llx\n", static_cast<unsigned long>(i),
                        static_cast<unsigned long>(j), bits(prod), bits(scratch[j]));
        }
        for (std::size_t j = 1; j < i; ++j) {
            a[j] = scratch[j];
        }
        a[i] = k;
        const double kk = k * k;
        const double one_minus = 1.0 - kk;
        err *= one_minus;
        std::printf("i %lu kk %016llx 1-kk %016llx err %016llx\n", static_cast<unsigned long>(i), bits(kk),
                    bits(one_minus), bits(err));
        if (!(err > 0.0)) {
            return i;
        }
    }
    return order;
}

} // namespace

int main() {
    using namespace tap::mu;
    using Sample = double;
    constexpr std::size_t k_target = 166;
    typename pem_afc<Sample>::config cfg;
    cfg.fdaf.block_size = k_block;
    cfg.fdaf.partitions = k_partitions;
    pem_afc<Sample> f(cfg);
    corpus_source<Sample> src;
    std::vector<Sample> out(k_block);
    for (std::size_t blk = 0; blk <= k_target; ++blk) {
        src.generate(blk);
        f.process_block(src.x(), src.y(), out.data());
    }
    const auto& s = f.m_predictor.m_short;
    for (std::size_t k = 0; k < s.m_r.size(); ++k) {
        std::printf("r[%lu] %016llx\n", static_cast<unsigned long>(k), bits(s.m_r[k]));
    }
    std::vector<double> a(s.m_a.size()), scratch(s.m_scratch.size());
    const std::size_t achieved = levinson_traced(s.m_r.data(), s.m_cfg.order, a.data(), scratch.data(), s.m_cfg.ridge);
    for (std::size_t j = achieved + 1; j < a.size(); ++j) {
        a[j] = 0.0;
    }
    std::printf("achieved %lu, the stage's own coefficients %s\n", static_cast<unsigned long>(achieved),
                std::memcmp(a.data(), s.m_a.data(), a.size() * sizeof(double)) == 0 ? "equal" : "DIFFER");
    std::printf("TRACE_COMPLETE\n");
    return 0;
}
