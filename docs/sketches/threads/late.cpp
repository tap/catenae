/// @file late.cpp
/// Every lateness up to a push (or two) of one pull on a clock, over every phase, both starts and
/// every pull of the pattern, on the C++ ring: the runs that resynced or underran and the most a
/// late pull found above the target. With -DHW1, over a copy of `handoff.h` whose high water is
/// one push above the target (`high_water_one.patch`). The audit of design/threads.md, findings
/// C8 and C9; the reviewer's program, as it was run. Throwaway.
//
// Copyright 2026 Timothy Place

#include <cstdio>
#include <memory>
#include <vector>
#include <numeric>
#include "catenae/handoff.h"

template <typename Ring>
struct res { unsigned resyncs, underruns; long late_found; };

template <typename Ring>
res<Ring> run(std::size_t push, std::size_t pull, std::size_t phase, int ahead, std::size_t at, std::size_t late, std::size_t skipped) {
    const Ring ring{};
    auto st = std::make_unique<typename Ring::state>();
    std::vector<float> in(push), out(pull);
    for (int i = 0; i < ahead; ++i) (void)ring.push(*st, catenae::span<const float>(in));
    std::size_t pulls = at + skipped + 60, next_push = phase;
    long late_found = 0;
    for (std::size_t n = 0; n < pulls; ++n) {
        if (n > at && n <= at + skipped) continue;
        std::size_t due = n * pull + (n == at ? late : 0);
        for (; next_push < due; next_push += push) (void)ring.push(*st, catenae::span<const float>(in));
        if (n == at) late_found = (long)ring.report(*st).fill_frames - (long)Ring::target_frames;
        (void)ring.pull(*st, catenae::span<float>(out));
    }
    auto r = ring.report(*st);
    return {r.resyncs, r.underruns, late_found};
}

template <typename Ring>
void sweep(const char* name, std::size_t push, std::size_t pull, std::size_t maxlate) {
    std::size_t g = std::gcd(push, pull);
    long most = -1000000; unsigned bad = 0; std::size_t first_bad = 0; std::size_t runs = 0;
    for (std::size_t late = 1; late <= maxlate; ++late)
        for (int ahead : {0, 3})
            for (std::size_t phase = 0; phase < push; ++phase)
                for (std::size_t at = 20; at < 20 + push / g; ++at) {
                    auto r = run<Ring>(push, pull, phase, ahead, at, late, 0);
                    ++runs;
                    if (r.resyncs || r.underruns) { ++bad; if (!first_bad) first_bad = late; }
                    if (r.late_found > most) most = r.late_found;
                }
    std::printf("%s: %zu runs, %u bad, first bad late %zu, most late found %ld (2P-g %zu)\n", name, runs, bad, first_bad, most, 2*push-g);
}

int main() {
#ifdef HW1
    sweep<catenae::handoff<float, 1, 1024, 128, 48>>("hw=T+P, clocks 48/64", 48, 64, 48);
    sweep<catenae::handoff<float, 1, 1024, 128, 64>>("hw=T+P, 64/64", 64, 64, 64);
#else
    sweep<catenae::handoff<float, 1, 1024, 128, 48>>("clocks 48/64", 48, 64, 48);
    sweep<catenae::handoff<float, 1, 1024, 128, 64>>("bench 64/64", 64, 64, 64);
    sweep<catenae::handoff<float, 1, 2048, 512, 480>>("480/64 all lates", 480, 64, 480);
    sweep<catenae::handoff<float, 1, 1024, 128, 64>>("64/63", 64, 63, 64);
    sweep<catenae::handoff<float, 1, 1024, 128, 48>>("clocks 48/64 to 2 pushes", 48, 64, 96);
#endif
}
