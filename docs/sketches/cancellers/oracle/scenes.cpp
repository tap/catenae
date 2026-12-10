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
//   fdaf_smoothed          the corpus in blocks of 128 through partitioned_fdaf with what MuTap's
//                          own fdaf line leaves at its defaults moved: the power smoothed, the
//                          gradient unconstrained, another step and other gates

#include <algorithm>
#include <cstdio>
#include <type_traits>
#include <vector>

#include "cancellers/fingerprint_corpus.h"
#include "mutap/fd_kalman.h"
#include "mutap/fdaf.h"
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

    template <typename Sample>
    void print_config(const char* name, const typename tap::mu::partitioned_fdaf<Sample>::config& c) {
        std::printf("CONFIG %s %s step %a regularization %a power_smoothing %a constrained %d relative %a "
                    "ipc_smoothing %a scaling %d freeze %a transient %a\n",
                    name, profile<Sample>(), double(c.step_size), double(c.regularization),
                    double(c.power_smoothing), c.constrained ? 1 : 0, double(c.relative_regularization),
                    double(c.ipc_smoothing), c.ipc_step_scaling ? 1 : 0, double(c.ipc_freeze_threshold),
                    double(c.transient_freeze_ratio));
    }

    /// The scene through a canceller of `cfg`, in blocks of `block` (256 or 128): MuTap's Kalman
    /// core or its NLMS core, by the configuration's type.
    template <typename Sample, typename Config>
    void line(const char* name, corpus::scene which, std::size_t block, const Config& cfg) {
        using core = std::conditional_t<std::is_same_v<Config, typename tap::mu::partitioned_fdkf<Sample>::config>,
                                        tap::mu::partitioned_fdkf<Sample>, tap::mu::partitioned_fdaf<Sample>>;
        print_config<Sample>(name, cfg);
        core f(cfg);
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
        typename tap::mu::partitioned_fdaf<Sample>::config smoothed;
        smoothed.block_size             = 128;
        smoothed.partitions             = 8;
        smoothed.step_size              = Sample(0.3);
        smoothed.power_smoothing        = Sample(0.9);
        smoothed.constrained            = false;
        smoothed.ipc_smoothing          = Sample(0.9);
        smoothed.ipc_step_scaling       = true;
        smoothed.ipc_freeze_threshold   = Sample(0.05);
        smoothed.transient_freeze_ratio = Sample(4);
        line<Sample>("fdaf_smoothed", corpus::scene::corpus, 128, smoothed);
    }

} // namespace

int main() {
    lines<float>();
    lines<double>();
    return 0;
}
