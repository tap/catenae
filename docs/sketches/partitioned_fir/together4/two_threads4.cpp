// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/together4): the stage of the fourth sketch replaced by
// a second thread through the exchange. The control thread fills a slot with values that are not
// numbers, designs a response into it and posts it, 10,000 times a row; one in sixteen is of no
// path and views no slot, and after one in sixteen a design it holds is posted again. The audio
// thread runs calls of 0 to 2.5 hops of 128 frames, take_into() ahead of each. Then one thread runs
// the same calls with the same designs set before them, each in a table of its own, and every
// value is compared by its bits. Under the thread sanitizer a table read while it is written is a
// report.
//
//   two_threads4 [DESIGNS] [ROW]     10,000 designs and all 24 rows where they are not given

#include "together4.h"

namespace {

    using namespace together4;

    int g_fails = 0;

    template <typename Rig, std::size_t N>
    void row(const char* rule, take_up when, std::uint32_t designs) {
        const result r  = run_threads<Rig, N>(designs, when);
        const bool   ok = r.done && r.bits.unlike == 0u && r.posted == designs;
        g_fails += ok ? 0 : 1;
        std::printf("%s  %-17s %-20s %zu slots  %6u posted %6llu set %6llu inside a hop  %6llu "
                    "calls  %9llu values, %llu unlike\n",
                    ok ? "PASS" : "FAIL", rule, Rig::name, N, r.posted,
                    static_cast<unsigned long long>(r.taken),
                    static_cast<unsigned long long>(r.inside),
                    static_cast<unsigned long long>(r.callbacks),
                    static_cast<unsigned long long>(r.bits.values),
                    static_cast<unsigned long long>(r.bits.unlike));
        std::fflush(stdout);
    }

    template <change Change, take_up When, typename Run>
    void rows(const char* rule, std::uint32_t designs, Run&& run) {
        using stage = convolver<128, Change, When>;
        run([&] { row<bare<stage>, 2>(rule, When, designs); });
        run([&] { row<bare<stage>, 3>(rule, When, designs); });
        run([&] { row<chained<stage>, 2>(rule, When, designs); });
        run([&] { row<chained<stage>, 3>(rule, When, designs); });
        run([&] { row<paired<stage>, 2>(rule, When, designs); });
        run([&] { row<paired<stage>, 3>(rule, When, designs); });
    }

} // namespace


int main(int argc, char** argv) {
    const std::uint32_t designs =
        argc > 1 ? static_cast<std::uint32_t>(std::strtoul(argv[1], nullptr, 10)) : 10000u;
    const int  only = argc > 2 ? std::atoi(argv[2]) : 0;
    int        n    = 0;
    const auto run  = [&](auto&& call) {
        ++n;
        if (only == 0 || only == n) {
            call();
        }
    };
    rows<change::step, take_up::next_hop>("next hop, step", designs, run);
    rows<change::fade, take_up::next_hop>("next hop, fade", designs, run);
    rows<change::step, take_up::first_frame>("first frame, step", designs, run);
    rows<change::fade, take_up::first_frame>("first frame, fade", designs, run);
    std::printf("%d FAIL\n", g_fails);
    return g_fails;
}
