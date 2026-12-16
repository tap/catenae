/// @file queue_threads.cpp
/// Throwaway (docs/sketches/midi): the queue and the frame clock between two real threads, built
/// under the thread sanitizer as well as without it. A producer pushes a million numbered items
/// as fast as it can into a queue of 64, stamping each by the clock; a consumer drains them while
/// it publishes buffers. Every item taken is the next the producer kept, and those kept and those
/// dropped add to a million; every stamp is at or after the one before it.
//
// Copyright 2026 Timothy Place

#include <cinttypes>
#include <cstdio>
#include <thread>

#include "midi_sketch.h"

namespace {

constexpr std::uint32_t k_items = 1000000u;

struct item {
    std::uint32_t number;
    std::uint32_t stamp;
};

sketch::queue<item, 64>::state s_queue{};
sketch::frame_clock_state      s_clock{};
std::uint32_t                  s_ticks; // a counter both read: the producer's items, the consumer's buffers

} // namespace

int main() {
    const sketch::queue<item, 64> q{};
    const sketch::frame_clock     clock{sketch::make_frame_clock(1u, 1u, 64u)};
    std::uint32_t                 kept = 0;
    std::thread producer([&] {
        for (std::uint32_t i = 0; i < k_items; ++i) {
            const std::uint32_t now = catenae::detail::atomic_load_relaxed(s_ticks);
            if (q.push(s_queue, item{i, clock.stamp(s_clock, now)})) {
                ++kept;
            }
        }
    });
    std::uint32_t taken      = 0;
    std::uint32_t last       = 0;
    std::uint32_t last_stamp = 0;
    bool          ordered    = true;
    bool          monotone   = true;
    std::uint32_t buffers    = 0;
    for (;;) {
        const std::uint32_t now = catenae::detail::atomic_load_relaxed(s_ticks) + 64u;
        catenae::detail::atomic_store_relaxed(s_ticks, now);
        clock.begin(s_clock, now);
        clock.end(s_clock, 64u);
        ++buffers;
        while (const item* it = q.front(s_queue)) {
            ordered    = ordered && (taken == 0 || it->number > last);
            monotone   = monotone && it->stamp >= last_stamp;
            last       = it->number;
            last_stamp = it->stamp;
            ++taken;
            q.pop(s_queue);
        }
        if (last + 1u == k_items || (taken > 0 && q.dropped(s_queue) + taken == k_items)) {
            break;
        }
    }
    producer.join();
    while (q.front(s_queue) != nullptr) {
        ++taken;
        q.pop(s_queue);
    }
    const std::uint32_t dropped = q.dropped(s_queue);
    const bool          ok      = ordered && monotone && kept == taken && kept + dropped == k_items;
    std::printf("queue_threads: %" PRIu32 " kept, %" PRIu32 " dropped, %" PRIu32 " buffers; in order %d, stamps rising %d: %s\n",
                kept, dropped, buffers, ordered ? 1 : 0, monotone ? 1 : 0, ok ? "ok" : "FAIL");
    return ok ? 0 : 1;
}
