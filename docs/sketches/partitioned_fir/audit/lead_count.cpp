// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/audit): the lead's counted workloads, for valgrind's
// callgrind on the host (lead_count.py collects inside lead_counted() alone and dumps after each
// call of it, as the sketches' count.py does with its own function). Written new, not from
// pfir3_main.cpp: the third sketch's stage over the second sketch's kernel, which is what the
// design's counts are of, with the lead's taps and input.
//
//   lead_count callbacks PHASE [SET]   LEAD_CH by LEAD_CH paths of 0.5 s (LEAD_TAPS) at Hop 512
//                                (LEAD_HOP), callbacks of LEAD_CALL frames, the first counted one
//                                PHASE frames into a hop; SET 1: another design before every hop
//                                begins. Its last line says which counted callbacks complete a hop:
//                                'e' on the callback's last frame, 's' inside it, so that the
//                                callback holds frames of the next hop too, '.' none.
//   lead_count designer P        one from_spec() of P partitions at the hop, one path
//   lead_count hop P             one hop of the stage that runs that design, in one call

#include <cstdlib>
#include <string>

#include "lead.h"

#ifndef LEAD_CH
#define LEAD_CH 1
#endif
#ifndef LEAD_SPREAD
#define LEAD_SPREAD 448
#endif
#ifndef LEAD_FADE
#define LEAD_FADE 0
#endif
#ifndef LEAD_CALL
#define LEAD_CALL 64
#endif
#ifndef LEAD_TAPS
#define LEAD_TAPS 24000
#endif
#ifndef LEAD_HOP
#define LEAD_HOP 512
#endif

extern "C" void lead_counted() noexcept;

namespace {

    constexpr std::size_t k_hop  = LEAD_HOP;
    constexpr std::size_t k_ch   = LEAD_CH;
    constexpr std::size_t k_call = LEAD_CALL;
    using bin                    = catenae::complex<float>;
    using stage_t  = sketch3::partitioned_fir<float, k_ch, k_ch, k_hop, LEAD_SPREAD,
                                              LEAD_FADE ? sketch3::change::fade : sketch3::change::step>;
    using design_t = stage_t::design_type;
    using mono_t   = sketch3::partitioned_fir<float, 1, 1, k_hop>;

    void (*g_work)() noexcept = nullptr;

    stage_t*            g_stage = nullptr;
    stage_t::state*     g_state = nullptr;
    stage_t::workspace* g_ws    = nullptr;
    std::vector<float>  g_in;
    std::vector<float>  g_out;
    std::size_t         g_wrote = 0;

    void callback() noexcept {
        g_wrote = g_stage->run(*g_state, *g_ws, g_in, g_out);
    }

    mono_t*                    g_mono       = nullptr;
    mono_t::state*             g_mono_state = nullptr;
    mono_t::workspace*         g_mono_ws    = nullptr;
    mono_t::design_type::spec_type g_spec{};
    std::vector<bin>           g_table;
    bool                       g_made = false;

    void design_once() noexcept {
        const catenae::span<mono_t::design_type::scratch_type, mono_t::design_type::scratch_size> none{};
        g_made = mono_t::design_type::from_spec(g_spec, catenae::span<bin>(g_table), none).has_value();
    }

    void one_hop() noexcept {
        g_wrote = g_mono->run(*g_mono_state, *g_mono_ws, g_in, g_out);
    }

    int callbacks(std::size_t phase, bool sets) {
        const std::size_t               taps       = LEAD_TAPS;
        const std::size_t               partitions = (taps + k_hop - 1) / k_hop;
        std::vector<std::vector<float>> h;
        std::vector<bin>                table[2];
        std::vector<design_t>           designs;
        std::array<std::size_t, k_ch * k_ch> lengths{};
        lengths.fill(taps);
        for (std::size_t d = 0; d < 2; ++d) {
            design_t::spec_type spec{};
            for (std::size_t p = 0; p < k_ch * k_ch; ++p) {
                h.push_back(lead::taps_of<float>(taps, 11 + 7 * d + p));
            }
            for (std::size_t i = 0; i < k_ch; ++i) {
                for (std::size_t o = 0; o < k_ch; ++o) {
                    spec = spec.with_response(i, o, h[d * k_ch * k_ch + i * k_ch + o]);
                }
            }
            spec = spec.with_most_partitions(static_cast<std::uint32_t>(partitions));
            table[d].resize(design_t::table_size_for(lengths));
            designs.push_back(lead::design_in<design_t>(spec, table[d]));
        }
        stage_t                         stage(designs[0]);
        std::vector<bin>                ring(stage.backing_size());
        std::vector<stage_t::state>     st(1);
        std::vector<stage_t::workspace> ws(1);
        stage.reset(st[0], ring);
        g_stage = &stage;
        g_state = &st[0];
        g_ws    = &ws[0];
        lead::noise g(99);
        g_out.assign((stage_t::max_outputs_for(k_call) + k_hop) * k_ch, 0.0f);
        if (phase != 0) {
            g_in.assign(phase * k_ch, 0.0f);
            for (float& v : g_in) {
                v = static_cast<float>(g.next() * 0.5);
            }
            callback();
        }
        g_in.assign(k_call * k_ch, 0.0f);
        const std::size_t fill    = (partitions + 2) * k_hop / k_call + 1;
        const std::size_t counted = 8 * k_hop / k_call + (k_hop % k_call != 0 ? 24 : 0);
        std::size_t       which   = 0;
        double            sum     = 0.0;
        std::string       kinds;
        g_work                    = callback;
        for (std::size_t call = 0; call < fill + counted; ++call) {
            for (float& v : g_in) {
                v = static_cast<float>(g.next() * 0.5);
            }
            if (sets && (st[0].count == 0u || st[0].count + k_call > k_hop)) {
                which ^= 1u;
                stage.set_design(designs[which]);
            }
            if (call >= fill) {
                const std::size_t before = st[0].count;
                kinds += before + k_call < k_hop ? '.' : before + k_call == k_hop ? 'e' : 's';
                lead_counted();
            }
            else {
                callback();
            }
            for (std::size_t n = 0; n < g_wrote * k_ch; ++n) {
                sum += static_cast<double>(g_out[n]);
            }
        }
        std::printf("LEAD_DONE sum=%.9g\nLEAD_KINDS %s\n", sum, kinds.c_str());
        return 0;
    }

    int designer(std::size_t partitions, bool run_hop) {
        const std::vector<float>         h = lead::taps_of<float>(partitions * k_hop, 31);
        const std::array<std::size_t, 1> lengths{{h.size()}};
        g_table.resize(mono_t::design_type::table_size_for(lengths));
        g_spec = mono_t::design_type::spec_type{}.with_response(0, 0, h);
        if (!run_hop) {
            g_work = design_once;
            lead_counted();
            std::printf("LEAD_DONE made=%d\n", static_cast<int>(g_made));
            return g_made ? 0 : 1;
        }
        design_once();
        const catenae::span<mono_t::design_type::scratch_type, mono_t::design_type::scratch_size> none{};
        mono_t stage(*mono_t::design_type::from_spec(g_spec, catenae::span<bin>(g_table), none));
        std::vector<bin>               ring(stage.backing_size());
        std::vector<mono_t::state>     st(1);
        std::vector<mono_t::workspace> ws(1);
        stage.reset(st[0], ring);
        g_mono       = &stage;
        g_mono_state = &st[0];
        g_mono_ws    = &ws[0];
        lead::noise g(99);
        g_in.assign(k_hop, 0.0f);
        g_out.assign(k_hop, 0.0f);
        g_work = one_hop;
        for (std::size_t hop = 0; hop < partitions + 6; ++hop) {
            for (float& v : g_in) {
                v = static_cast<float>(g.next() * 0.5);
            }
            if (hop >= partitions + 2) {
                lead_counted();
            }
            else {
                one_hop();
            }
        }
        std::printf("LEAD_DONE wrote=%zu\n", g_wrote);
        return 0;
    }

} // namespace


extern "C" __attribute__((noinline)) void lead_counted() noexcept {
    g_work();
}


int main(int argc, char** argv) {
    const std::string mode = argc > 1 ? argv[1] : "";
    const std::size_t n    = argc > 2 ? static_cast<std::size_t>(std::strtoul(argv[2], nullptr, 10)) : 0u;
    if (mode == "callbacks") {
        return callbacks(n, argc > 3 && std::string(argv[3]) == "1");
    }
    if (mode == "designer") {
        return designer(n, false);
    }
    if (mode == "hop") {
        return designer(n, true);
    }
    std::printf("lead_count callbacks PHASE [SET] | designer P | hop P\n");
    return 2;
}
