// Copyright 2026 Timothy Place

// Throwaway evidence for docs/design/cancellers.md, section 12.7: when MuTap's chain at c6ce7a7 fires
// its re-convergence rescue in the scenes of five of catenae's rows, G.168's tests 3B and 3C and
// P.340's transfer function in double talk, and when it first fires after G.168's path change and in
// each phase of its acoustic scene, each built as MuTap's tests build it. A fire is a hop
// after which the chain's cooldown stands at its full length, read through its private members. Test
// 3B runs MuTap's bare canceller, which has no rescue, so the program runs it through the chain at
// the same configuration too. Built and run by rescue_fires.sh.

#include <algorithm>
#include <array>
#include <atomic>
#include <cassert>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <limits>
#include <memory>
#include <mutex>
#include <new>
#include <numbers>
#include <numeric>
#include <optional>
#include <random>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#define private public
#include "support/itu_chain.h"
#undef private

namespace {

    using namespace mutap_test;
    using namespace mutap_test::itu;

    /// MuTap's compliance chain behind a counter of its rescue's fires, and the hops they followed.
    template <typename Sample>
    struct counted {
        compliance_dut<Sample>   dut;
        std::size_t              fires = 0;
        std::size_t              hops  = 0;
        std::vector<std::size_t> at;
        counted(const typename tap::mu::aec_chain<Sample>::config& cfg, std::size_t block)
        : dut(cfg, block) {}
        void process_block(const double* x, const double* y, double* e) noexcept {
            dut.process_block(x, y, e);
            ++hops;
            if (dut.chain.m_rescue_cooldown == dut.chain.m_cfg.rescue_cooldown_blocks) {
                ++fires;
                at.push_back(hops);
            }
        }
        /// The time from the end of hop `from` to the end of the first hop after it the chain fired
        /// on, in seconds: -1 where it fired on none.
        double first_after(std::size_t from, std::size_t block, double fs) const {
            for (const std::size_t h : at) {
                if (h > from) {
                    return static_cast<double>((h - from) * block) / fs;
                }
            }
            return -1.0;
        }
    };

    std::vector<double> erl_path(room r, const rate_setup& rs, double erl_db) {
        std::vector<double> p = compliance_path(r, rs);
        for (double& v : p) {
            v *= std::pow(10.0, -erl_db / 20.0);
        }
        return p;
    }

    std::vector<double> css_at_act(double l_act, std::size_t periods, const rate_setup& rs) {
        css_config cc;
        cc.periods = periods;
        cc.shaped  = true;
        auto x     = make_css_at(cc, rs.fs);
        set_level_dbm0(x, l_act - 1.49);
        return x;
    }

    std::vector<double> near_css(std::size_t periods, std::size_t n, double dbm0, const rate_setup& rs) {
        css_config cd;
        cd.periods = periods;
        cd.kind    = css_kind::double_talk;
        cd.shaped  = true;
        auto v     = make_css_at(cd, rs.fs);
        v.resize(n, 0.0);
        set_level_dbm0(v, dbm0);
        return v;
    }

    const char* name(const rate_setup& rs) {
        return rs.fs > 30000.0 ? "48000" : "16000";
    }

    template <typename Sample>
    const char* format() {
        return std::is_same_v<Sample, double> ? "double" : "float";
    }

    /// Test 3B's scene through the chain: converged, 12 periods of double talk at the far end's
    /// level, 9 of single talk.
    template <typename Sample>
    void divergence(const rate_setup& rs, bool nlp_on) {
        const double l               = -16.0;
        auto         cfg             = chain_config<Sample>(rs);
        cfg.postfilter.comfort_noise = !nlp_on && cfg.postfilter.comfort_noise;
        counted<Sample>                   c(cfg, rs.block);
        typename echo_sim<double>::config sc;
        sc.echo_path  = erl_path(room::cabin, rs, 6.0);
        sc.block_size = rs.block;
        echo_sim<double> sim(sc);
        run_chain_on(sim, c, rs.block, css_at_act(l, 20, rs));
        const std::size_t r0 = c.fires;
        const auto        x2 = css_at_act(l, 12, rs);
        const auto        v  = near_css(12, x2.size(), l - 1.66, rs);
        run_chain_on(sim, c, rs.block, x2, &v);
        const std::size_t r1 = c.fires;
        run_chain_on(sim, c, rs.block, css_at_act(l, 9, rs));
        std::printf("[ rescue ] 3B through the chain, %s at %s Hz: converging %zu, in the double talk %zu, after %zu\n",
                    format<Sample>(), name(rs), r0, r1 - r0, c.fires - r1);
    }

    /// Test 3C: converged, three cycles of six periods of double talk and six of single talk.
    template <typename Sample>
    void alternation(const rate_setup& rs) {
        const double l               = -16.0;
        auto         cfg             = chain_config<Sample>(rs);
        cfg.postfilter.comfort_noise = false;
        counted<Sample>                   c(cfg, rs.block);
        typename echo_sim<double>::config sc;
        sc.echo_path  = erl_path(room::cabin, rs, 6.0);
        sc.block_size = rs.block;
        echo_sim<double> sim(sc);
        run_chain_on(sim, c, rs.block, css_at_act(l, 20, rs));
        for (int cycle = 0; cycle < 3; ++cycle) {
            const std::size_t r0 = c.fires;
            const auto        xd = css_at_act(l, 6, rs);
            const auto        v  = near_css(6, xd.size(), l - 1.66, rs);
            run_chain_on(sim, c, rs.block, xd, &v);
            const std::size_t r1 = c.fires;
            run_chain_on(sim, c, rs.block, css_at_act(l, 6, rs));
            std::printf("[ rescue ] 3C, cycle %d, %s at %s Hz: before %zu, in %zu, after %zu\n", cycle,
                        format<Sample>(), name(rs), r0, r1 - r0, c.fires - r1);
        }
    }

    /// P.340's transfer function: converged on seed 777, then 4 s of double talk and 4 of the near
    /// end alone.
    template <typename Sample>
    void transfer(const rate_setup& rs) {
        counted<Sample>                   c(chain_config<Sample>(rs), rs.block);
        typename echo_sim<double>::config sc;
        sc.echo_path  = compliance_path(room::cabin, rs);
        sc.block_size = rs.block;
        echo_sim<double> sim(sc);
        css_config       cc;
        cc.periods = 30;
        cc.shaped  = true;
        cc.seed    = 777;
        auto xc    = make_css_at(cc, rs.fs);
        set_level_dbm0(xc, -16.0);
        run_chain_on(sim, c, rs.block, xc);
        const std::size_t r0     = c.fires;
        const auto        n_half = static_cast<std::size_t>(4 * rs.fs);
        css_config        cd;
        cd.periods = 30;
        cd.kind    = css_kind::double_talk;
        cd.shaped  = true;
        auto v     = make_css_at(cd, rs.fs);
        v.resize(2 * n_half, 0.0);
        const double vg = dbpa_to_rms(-1.7) / rms_of(v.data(), v.size() / 2);
        for (double& s : v) {
            s *= vg;
        }
        auto x = make_css_at(cc, rs.fs);
        x.resize(2 * n_half);
        std::fill(x.begin() + static_cast<std::ptrdiff_t>(n_half), x.end(), 0.0);
        set_level_dbm0(x, -16.0);
        run_chain_on(sim, c, rs.block, x, &v);
        std::printf("[ rescue ] transfer, %s at %s Hz: converging %zu, in the double talk %zu\n", format<Sample>(),
                    name(rs), r0, c.fires - r0);
    }

    /// G.168's test 2A after its path change, the cabin at 6 dB to the studio at 16, and test 12's
    /// three phases, each built as MuTap's rows build it: when the chain first fires after each change.
    template <typename Sample>
    void path_changes(const rate_setup& rs) {
        const double l               = -16.0;
        auto         cfg             = chain_config<Sample>(rs);
        cfg.postfilter.comfort_noise = false;
        const auto cab               = erl_path(room::cabin, rs, 6.0);
        const auto stu16             = erl_path(room::studio, rs, 16.0);
        {
            counted<Sample>                   c(cfg, rs.block);
            typename echo_sim<double>::config sc;
            sc.echo_path  = cab;
            sc.block_size = rs.block;
            echo_sim<double> sim(sc);
            run_chain_on(sim, c, rs.block, css_at_act(l, 20, rs));
            sim.set_echo_path(stu16.data(), stu16.size());
            const std::size_t h0 = c.hops;
            const std::size_t f0 = c.fires;
            run_chain_on(sim, c, rs.block, css_at_act(l, 30, rs));
            std::printf("[ rescue ] 2A's path change, %s at %s Hz: fires %zu, the first at %.2f s\n", format<Sample>(),
                        name(rs), c.fires - f0, c.first_after(h0, rs.block, rs.fs));
        }
        counted<Sample>                   c(cfg, rs.block);
        typename echo_sim<double>::config sc;
        sc.echo_path  = cab;
        sc.block_size = rs.block;
        echo_sim<double>                              sim(sc);
        const std::vector<const std::vector<double>*> phases  = {&cab, &stu16, &cab};
        const char* const                             names[] = {"A", "B", "A again"};
        for (std::size_t ph = 0; ph < phases.size(); ++ph) {
            sim.set_echo_path(phases[ph]->data(), phases[ph]->size());
            const std::size_t h0 = c.hops;
            const std::size_t f0 = c.fires;
            run_chain_on(sim, c, rs.block, css_at_act(l, 12, rs));
            std::printf("[ rescue ] 12's phase %s, %s at %s Hz: fires %zu, the first at %.2f s\n", names[ph],
                        format<Sample>(), name(rs), c.fires - f0, c.first_after(h0, rs.block, rs.fs));
        }
    }

    template <typename Sample>
    void all() {
        for (const auto& rs : required_rates()) {
            divergence<Sample>(rs, true);
            alternation<Sample>(rs);
            transfer<Sample>(rs);
            path_changes<Sample>(rs);
        }
    }

} // namespace

int main() {
    all<float>();
    all<double>();
    return 0;
}
