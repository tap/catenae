// Copyright 2026 Timothy Place

// Throwaway evidence for docs/design/cancellers.md, sections 9.3 and 11.5: MuTap's `pem_afc`
// `double` line differs on the Cortex-M33 from x86-64's. This runs MuTap's fingerprint harness's
// corpus through `pem_afc<double>` alone and prints, for each block, a hash of each stage's output,
// so the first block and stage at which two targets part is the first line where their output differs.
// It is MuTap's harness compiled with its `main` renamed, its classes opened for reading; nothing of
// it is catenae's. Built and compared by run.sh beside it.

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

template <typename T>
std::uint64_t hash_of(const T* v, std::size_t n) {
    fingerprint fp;
    fp.mix(v, n);
    return fp.value();
}

} // namespace

int main() {
    using namespace tap::mu;
    using Sample = double;
    typename pem_afc<Sample>::config cfg;
    cfg.fdaf.block_size = k_block;
    cfg.fdaf.partitions = k_partitions;
    pem_afc<Sample> f(cfg);
    corpus_source<Sample> src;
    std::vector<Sample> out(k_block);
    fingerprint total;
    for (std::size_t blk = 0; blk < k_blocks; ++blk) {
        src.generate(blk);
        f.process_block(src.x(), src.y(), out.data());
        total.mix(out.data(), k_block);
        const auto& p = f.m_predictor;
        const auto& s = p.m_short;
        const double beta = p.m_beta;
        std::printf("B %lu e=%016llx r=%016llx a=%016llx res=%016llx lag=%lu beta=%016llx u_pw=%016llx "
                    "y_pw=%016llx e_pw=%016llx\n",
                    static_cast<unsigned long>(blk), static_cast<unsigned long long>(hash_of(out.data(), k_block)),
                    static_cast<unsigned long long>(hash_of(s.m_r.data(), s.m_r.size())),
                    static_cast<unsigned long long>(hash_of(s.m_a.data(), s.m_a.size())),
                    static_cast<unsigned long long>(hash_of(p.m_residual.data(), p.m_residual.size())),
                    static_cast<unsigned long>(p.m_lag), static_cast<unsigned long long>(hash_of(&beta, 1)),
                    static_cast<unsigned long long>(hash_of(f.m_u_pw.data(), k_block)),
                    static_cast<unsigned long long>(hash_of(f.m_y_pw.data(), k_block)),
                    static_cast<unsigned long long>(hash_of(f.m_e_pw.data(), k_block)));
    }
    std::printf("FINGERPRINT pem_afc double %016llx\n", static_cast<unsigned long long>(total.value()));
    std::printf("TRACE_COMPLETE\n");
    return 0;
}
