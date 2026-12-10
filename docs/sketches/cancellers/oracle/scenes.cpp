//
// Copyright 2026 Timothy Place

// Throwaway evidence for docs/design/cancellers.md, section 9.3: the lines no committed line of
// MuTap's reaches, printed through MuTap's own classes over the oracle's transform (mutap/fft.h
// here), for catenae's battery to hold its canceller to. The scenes are the battery's own
// (tests/support/cancellers/fingerprint_corpus.h). Each line hashes the error, then the
// estimate, block by block, as MuTap's harness does; each design's numbers are printed exactly,
// for the battery's tables.
//
//   fd_kalman              MuTap's corpus, aec_chain_preset(256, 8, 48 kHz): its own line again
//   fd_kalman_narrowband   the narrowband scene, the same preset with the guard on in both formats
//   fd_kalman_prior        the corpus in blocks of 128, aec_chain_preset(128, 8, 16 kHz), whose
//                          hop of 8 ms turns on the novelty discount and the decay prior

#include <algorithm>
#include <cstdio>
#include <vector>

#include "cancellers/fingerprint_corpus.h"
#include "mutap/fd_kalman.h"
#include "mutap/postfilter.h"

namespace {

    namespace corpus = catenae_test::cancellers;

    template <typename Sample>
    const char* profile() {
        return std::is_same_v<Sample, float> ? "float" : "double";
    }

    template <typename Sample>
    void print_config(const char* name, const typename tap::mu::partitioned_fdkf<Sample>::config& c) {
        std::printf("CONFIG %s %s transition %a noise_smoothing %a initial %a decay %a regularization %a "
                    "transient %a novelty %a floor %a guard %a hold %zu constrained %d\n",
                    name, profile<Sample>(), double(c.transition), double(c.noise_smoothing),
                    double(c.initial_uncertainty), double(c.initial_uncertainty_decay), double(c.regularization),
                    double(c.transient_floor_ratio), double(c.novelty_smoothing), double(c.novelty_floor),
                    double(c.narrowband_guard), c.narrowband_hold_blocks, c.constrained ? 1 : 0);
    }

    /// The scene through a canceller of `cfg`, in blocks of `block` (256 or 128).
    template <typename Sample>
    void line(const char* name, corpus::scene which, std::size_t block,
              const typename tap::mu::partitioned_fdkf<Sample>::config& cfg) {
        print_config<Sample>(name, cfg);
        tap::mu::partitioned_fdkf<Sample> f(cfg);
        corpus::corpus_source<Sample>     src(which);
        corpus::fingerprint               fp;
        std::vector<Sample>               out(block);
        std::vector<Sample>               est(block);
        for (std::size_t blk = 0; blk < corpus::corpus_blocks; ++blk) {
            src.generate(blk);
            for (std::size_t at = 0; at < corpus::corpus_block; at += block) {
                f.process_block(src.x() + at, src.y() + at, out.data(), est.data());
                fp.mix(out.data(), block);
                fp.mix(est.data(), block);
            }
        }
        std::printf("FINGERPRINT %s %s %016llx\n", name, profile<Sample>(),
                    static_cast<unsigned long long>(fp.value()));
    }

    template <typename Sample>
    void lines() {
        using tap::mu::aec_chain_preset;
        const auto reference = aec_chain_preset<Sample>(256, 8, 48000.0).canceller;
        line<Sample>("fd_kalman", corpus::scene::corpus, 256, reference);
        auto guarded                   = reference;
        guarded.narrowband_guard       = Sample(0.8);
        guarded.narrowband_hold_blocks = 187;
        line<Sample>("fd_kalman_narrowband", corpus::scene::narrowband, 256, guarded);
        line<Sample>("fd_kalman_prior", corpus::scene::corpus, 128, aec_chain_preset<Sample>(128, 8, 16000.0).canceller);
    }

} // namespace

int main() {
    lines<float>();
    lines<double>();
    return 0;
}
