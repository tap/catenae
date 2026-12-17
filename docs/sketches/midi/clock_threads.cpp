/// @file clock_threads.cpp
/// Throwaway (docs/sketches/midi): the frame clock's torn read, reached. The audio side begins and
/// ends buffers of 64 frames in a tight loop, each 128 ticks of a counter at twice the frame rate
/// after the last; a producer thread reads the counter and stamps it in a tight loop, and counts the
/// stamps that are not its reading's frame (now / 2 - 64, modulo 2^31). The window is a buffer
/// published while a producer makes its three reads, which a tight loop reaches: with the reader's
/// first form put back (`published - n < 2u` for `== n` in `stamp`) it counts wrong stamps in every
/// run; with the sketch's, none. Built under the thread sanitizer too. Its argument is the stamps
/// to take, a hundred million by default.
//
// Copyright 2026 Timothy Place

#include <atomic>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <thread>

#include "midi_sketch.h"

namespace {

sketch::frame_clock_state s_clock{};
std::uint32_t             s_ticks;

} // namespace

int main(int argc, char** argv) {
    namespace cd = catenae::detail;
    const unsigned long       stamps = argc > 1 ? std::strtoul(argv[1], nullptr, 10) : 100000000ul;
    const sketch::frame_clock clock{sketch::frame_clock::from_spec({2u, 1u, 64u}).value()};
    cd::atomic_store_relaxed(s_ticks, 128u);
    clock.begin(s_clock, 128u);
    clock.end(s_clock, 64u);
    std::atomic<bool> go{false};
    std::atomic<bool> stop{false};
    unsigned long     wrong = 0;
    std::thread producer([&] {
        while (!go.load()) {
        }
        for (unsigned long i = 0; i < stamps; ++i) {
            const std::uint32_t now   = cd::atomic_load_relaxed(s_ticks);
            const std::uint32_t stamp = clock.stamp(s_clock, now);
            wrong += ((stamp - ((now >> 1u) - 64u)) & 0x7FFFFFFFu) != 0u ? 1u : 0u;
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
    const bool ok = wrong == 0ul && buffers > 1000ul;
    std::printf("clock_threads: %lu stamps over %lu buffers, %lu not their reading's frame: %s\n", stamps, buffers, wrong,
                ok ? "ok" : "FAIL");
    return ok ? 0 : 1;
}
