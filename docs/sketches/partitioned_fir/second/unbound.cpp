// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/second): what the revised stage's audit checks say of a
// state that is not bound. "unbound 1" resets a state with a backing too short for one spectrum;
// "unbound 2" runs a state that was never reset, all zeros; "unbound 3" runs a state whose count
// of gathered frames was written past the hop. The program's handler prints the failed check's
// code and leaves; at the boundary level nothing is checked, and the program says how each ended
// (it does not then run the stage over the bad state: that is undefined). README.md.

#include <cstdio>
#include <cstdlib>
#include <vector>

#include "partitioned_fir_sketch2.h"

void catenae::check_failed(catenae::check code) noexcept {
    std::printf("check %d failed (catenae/check.h: check::invariant is %d)\n", static_cast<int>(code),
                static_cast<int>(catenae::check::invariant));
    std::fflush(stdout);
    std::_Exit(0);
}

int main(int argc, char** argv) {
    constexpr std::size_t hop = 64;
    using stage_t             = sketch2::partitioned_fir<float, 1, 1, hop, 32>;
    using design_t            = stage_t::design_type;
    const int which           = argc > 1 ? std::atoi(argv[1]) : 1;
    const bool audit          = CATENAE_CHECKS == CATENAE_CHECKS_AUDIT;

    std::vector<float> taps(3 * hop, 0.0f);
    taps[0] = 1.0f;
    std::vector<design_t::bin_type> table(design_t::table_size_for({taps.size()}));
    const catenae::span<design_t::scratch_type, design_t::scratch_size> scratch(nullptr, std::size_t{0});
    const auto made = stage_t::from_spec(design_t::spec_type{}.with_response(0, 0, taps), table, scratch);
    if (!made) {
        return 2;
    }
    const stage_t&                       stage = *made;
    std::vector<stage_t::state>          st(1);
    std::vector<stage_t::workspace>      ws(1);
    std::vector<catenae::complex<float>> ring(stage.backing_size());
    std::vector<float>                   in(8, 1.0f);
    std::vector<float>                   out(hop);

    std::printf("%s level, %d: ", audit ? "audit" : "boundary", which);
    std::fflush(stdout);
    if (which == 1) {
        std::printf("reset with a backing of %zu bins, one short of a spectrum: ", hop);
        std::fflush(stdout);
        stage.reset(st[0], catenae::span<catenae::complex<float>>(ring.data(), hop));
        std::printf("the reset returned, the state bound for %u spectra\n", static_cast<unsigned>(st[0].bound));
    }
    else if (which == 2) {
        std::printf("a state never reset, all zeros, run: ");
        std::fflush(stdout);
        if (audit) {
            static_cast<void>(stage.run(st[0], ws[0], in, out));
        }
        std::printf("not checked, and not run here: its ring is null\n");
    }
    else {
        stage.reset(st[0], ring);
        st[0].count = static_cast<std::uint32_t>(hop + 5);
        std::printf("a state whose count of gathered frames reads %zu, run: ", hop + 5);
        std::fflush(stdout);
        if (audit) {
            static_cast<void>(stage.run(st[0], ws[0], in, out));
        }
        std::printf("not checked, and not run here: it would write past `held`\n");
    }
    return 0;
}
