/// @file report_wrap.cpp
/// The report pre-empted between its load of `tail` and its load of `head` while the two sides move
/// 2^32 - 64 frames: the modular difference wraps and the report under-estimates the fill. The
/// audit of design/threads.md, finding A2; the reviewer's program, as it was run, over a copy of
/// `handoff.h` that `report_hook.patch` gives a hook between the two loads. Throwaway.
//
// Copyright 2026 Timothy Place

#include <array>
#include <cstdint>
#include <cstdio>

#include "catenae/handoff.h"

using ring_t = catenae::handoff<float, 1, 1024, 128, 64>;
static ring_t::state st{};
static const ring_t  ring{};

int main() {
    static std::array<float, 64> block{};
    // Steady state: start, then push 64 / pull 64 so the ring holds 128 frames as each pull returns.
    for (int i = 0; i < 3; ++i) {
        static_cast<void>(ring.push(st, catenae::span<const float>(block)));
    }
    static_cast<void>(ring.pull(st, catenae::span<float>(block))); // starts: 192 held, 128 kept, 64 out
    std::printf("before: head %u tail %u, true fill %u, report %u\n", st.head, st.tail, st.head - st.tail,
                ring.report(st).fill_frames);
    catenae::report_hook = [] {
        catenae::report_hook = nullptr;
        // The producer and the consumer keep time, 64 frames each, (2^32 - 64) / 64 times.
        const std::uint64_t pairs = ((std::uint64_t{1} << 32) - 64u) / 64u;
        for (std::uint64_t n = 0; n < pairs; ++n) {
            static_cast<void>(ring.push(st, catenae::span<const float>(block)));
            static_cast<void>(ring.pull(st, catenae::span<float>(block)));
        }
    };
    const auto r = ring.report(st); // reads tail, is "preempted", then reads head
    std::printf("after:  head %u tail %u, true fill %u; the preempted report said %u (underruns %u resyncs %u "
                "overruns %u)\n",
                st.head, st.tail, st.head - st.tail, r.fill_frames, r.underruns, r.resyncs, r.overruns);
    return 0;
}
