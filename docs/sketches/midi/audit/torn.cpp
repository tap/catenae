// Throwaway (docs/sketches/midi/audit): the lead's check that a test can reach the frame clock's torn
// read. The audio side begins and ends buffers of 64 frames in a tight loop, each 128 ticks of a
// counter at twice the frame rate later; a producer thread reads the counter and stamps it in a tight
// loop, and counts the stamps that are not its reading's frame (now / 2 - 64, modulo 2^31). Built
// twice: torn over the sketch's header as audited, torn_first_form over a copy whose reader takes a slot when
// published - n < 2, the form the sketch had first.
//
//   build-midi-audit/torn              wrong 0
//   build-midi-audit/torn_first_form   wrong more than 0 in every run
//
// Copyright 2026 Timothy Place

#include <atomic>
#include <cstdio>
#include <thread>

#include "midi_sketch.h"

namespace {

sketch::frame_clock_state s_clock{};
std::uint32_t s_ticks;

} // namespace

int main() {
    namespace cd = catenae::detail;
    const sketch::frame_clock clock{sketch::make_frame_clock(2u, 1u, 64u)};
    cd::atomic_store_relaxed(s_ticks, 128u);
    clock.begin(s_clock, 128u);
    clock.end(s_clock, 64u);
    std::atomic<bool> go{false};
    std::atomic<bool> stop{false};
    unsigned long wrong = 0;
    constexpr unsigned long k_stamps = 100000000ul;
    std::thread producer([&] {
        while (!go.load()) {
        }
        for (unsigned long i = 0; i < k_stamps; ++i) {
            const std::uint32_t now = cd::atomic_load_relaxed(s_ticks);
            const std::uint32_t stamp = clock.stamp(s_clock, now);
            if (((stamp - ((now >> 1u) - 64u)) & 0x7FFFFFFFu) != 0u) {
                ++wrong;
            }
        }
        stop = true;
    });
    go = true;
    unsigned long buffers = 0;
    while (!stop.load(std::memory_order_relaxed)) {
        const std::uint32_t now = cd::atomic_load_relaxed(s_ticks) + 128u;
        cd::atomic_store_relaxed(s_ticks, now);
        clock.begin(s_clock, now);
        clock.end(s_clock, 64u);
        ++buffers;
    }
    producer.join();
    std::printf("stamps %lu, buffers %lu, wrong %lu\n", k_stamps, buffers, wrong);
    return wrong != 0ul ? 1 : 0;
}
