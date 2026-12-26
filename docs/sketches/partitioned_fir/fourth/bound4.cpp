// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/fourth): a design whose `longest_taps` is not the
// binding's, in a chain, mono at Hop 128: what a host that leaves the number at 0 meets. At the
// boundary level nothing is said, and a longer response is cut; at audit the chain stops the next
// call, code 73, whichever way the number differs. Its own check_failed comes back here.

#include <csetjmp>
#include <cstdio>

#include "catenae/chain.h"
#include "rig4.h"

namespace {

    std::jmp_buf  g_back;
    volatile bool g_armed = false;
    volatile int  g_code  = 0;

    constexpr std::size_t Hop  = 128;
    constexpr std::size_t from = 30 * Hop; // the frame the second design is set at
    constexpr std::size_t end  = 100 * Hop;
    using Stage                = sketch4::partitioned_fir<float, 1, 1, Hop>;
    using design               = Stage::design_type;

    /// A design of `partitions` partitions, for a ring of `bound` of them, 0 its own.
    struct made {
        std::vector<float>           taps;
        std::vector<Stage::bin_type> table;
        design                       design_of;

        made(std::size_t partitions, std::size_t bound)
        : taps(model::noise_input<float>(partitions * 3 * Hop, 1, 40 + partitions))
        , table(design::table_size_for({taps.size()}))
        , design_of(*design::from_spec(
              design::spec_type{}.with_response(0, 0, taps).with_longest_taps(bound * 3 * Hop),
              catenae::span<Stage::bin_type>(table))) {}
    };

    /// `first`'s chain, `next` set at frame `from`. @return whether it did what `level` says.
    bool run(const char* what, const made& first, const made& next, bool cut, bool alike) {
        const std::vector<float> x    = model::noise_input<float>(end, 1, 5);
        const std::vector<float> want = rig::through<Stage>(
            made(next.taps.size() / (3 * Hop), 30).design_of, x); // in a ring that holds it
        auto                                chain = catenae::chain(Stage(first.design_of));
        catenae::memory_of<decltype(chain)> memory;
        std::vector<Stage::bin_type>        ring(chain.backing_sizes()[0]);
        std::vector<float>                  out(end + Hop);
        chain.reset(memory.state, catenae::backing<Stage>(ring));
        g_code = 0;
        if (setjmp(g_back) == 0) {
            g_armed              = true;
            const auto        in = catenae::span<const float>(x);
            const std::size_t n  = chain.process(memory, in.first(from), catenae::span<float>(out));
            catenae::apply_design<Stage>(chain, next.design_of);
            static_cast<void>(
                chain.process(memory, in.subspan(from), catenae::span<float>(out).subspan(n)));
        }
        g_armed                  = false;
        const std::size_t late   = from + 34 * Hop; // the new response heard whole
        const std::size_t unlike = rig::unlike(out.data() + late, want.data() + late, end - late);
        const bool        audit  = CATENAE_CHECKS == CATENAE_CHECKS_AUDIT;
        const int         code   = static_cast<int>(catenae::check::backing_changed);
        const bool ok = audit && !alike ? g_code == code : g_code == 0 && (unlike != 0) == cut;
        if (g_code != 0) {
            std::printf("  %-66s stopped, code %d%s\n", what, g_code, ok ? "" : "   <- FAIL");
        }
        else {
            std::printf("  %-66s runs, %zu of %zu values not the response's%s\n", what, unlike,
                        end - late, ok ? "" : "   <- FAIL");
        }
        return ok;
    }

} // namespace


void catenae::check_failed(check code) noexcept {
    if (!g_armed) {
        std::printf("FAIL  stopped by check %d\n", static_cast<int>(code));
        std::exit(1);
    }
    g_armed = false;
    g_code  = static_cast<int>(code);
    std::longjmp(g_back, 1);
}


int main() {
    std::printf("A design set in a chain of another, mono, Hop 128; `bound` its longest_taps, in "
                "partitions of\n384 taps.\n\n");
    bool ok = run("11 partitions, bound 0; then 16, bound 0", {11, 0}, {16, 0}, true, false);
    ok      = run("11 partitions, bound 0; then 6, bound 0", {11, 0}, {6, 0}, false, false) && ok;
    ok      = run("11 partitions, bound 20; then 6, bound 0", {11, 20}, {6, 0}, false, false) && ok;
    ok = run("11 partitions, bound 0; then silence, bound 0", {11, 0}, {0, 0}, false, false) && ok;
    ok = run("the default spec's silence; then 6 partitions, bound 0", {0, 0}, {6, 0}, true, false)
         && ok;
    ok = run("silence, bound 20; then 16 partitions, bound 20", {0, 20}, {16, 20}, false, true)
         && ok;
    ok = run("11 partitions, bound 20; then silence, bound 20", {11, 20}, {0, 20}, false, true)
         && ok;
    rig::verdict(ok, "a bound that is not the binding's: cut in silence, or stopped at audit");
    return rig::g_ok ? 0 : 1;
}
