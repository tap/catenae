/// @file queue_threads.cpp
/// Throwaway (docs/sketches/midi): the queue and the frame clock between two real threads, built
/// under the thread sanitizer as well as without it. A producer pushes a million numbered items
/// into a queue of 64, stamping each by the clock; a consumer drains them while it publishes
/// buffers. The producer waits for a new buffer every thousand items, so the two threads overlap
/// over a thousand buffers whatever the machine's load. Every item taken is the next the producer
/// kept (each carries the producer's count of those kept before it), and those kept and those
/// dropped add to a million. The counter runs two ticks a frame and each buffer begins at tick 2
/// (frame + 64), so a stamp is floor(reading / 2) - 64 whichever buffer it is reckoned from, a
/// reading taken before the latest buffer began among them: a frame read from one buffer and a
/// tick from another would show.
//
// Copyright 2026 Timothy Place

#include <cinttypes>
#include <cstdio>
#include <thread>

#include "midi_sketch.h"

namespace {

constexpr std::uint32_t k_items = 1000000u;
constexpr std::uint32_t k_pace  = 1000u; // items the producer pushes between two of the consumer's buffers

struct item {
    std::uint32_t kept;  ///< how many the producer had kept before it: the consumer's next
    std::uint32_t stamp;
};

sketch::queue<item, 64>::state s_queue{};
sketch::frame_clock_state      s_clock{};
std::uint32_t                  s_ticks; // a counter both read: the producer's items, the consumer's buffers
std::uint32_t                  s_buffers; // the consumer's count of buffers, which paces the producer

} // namespace

int main() {
    namespace cd = catenae::detail;
    const sketch::queue<item, 64> q{};
    const sketch::frame_clock     clock{sketch::frame_clock::from_spec({2u, 1u, 64u}).value()};
    std::uint32_t                 kept  = 0;
    std::uint32_t                 paced = 0; // buffers the producer saw published while it ran
    bool                          exact = true;
    cd::atomic_store_relaxed(s_ticks, 128u);
    clock.begin(s_clock, 128u);
    clock.end(s_clock, 64u);
    std::thread producer([&] {
        std::uint32_t seen = cd::atomic_load_acquire(s_buffers);
        for (std::uint32_t i = 0; i < k_items; ++i) {
            if (i % k_pace == 0u) {
                // The two threads overlap: wait for a buffer the consumer has published since.
                std::uint32_t now_buffers = cd::atomic_load_acquire(s_buffers);
                while (now_buffers == seen) {
                    std::this_thread::yield();
                    now_buffers = cd::atomic_load_acquire(s_buffers);
                }
                paced += now_buffers - seen > 0u ? 1u : 0u;
                seen = now_buffers;
            }
            const std::uint32_t now   = cd::atomic_load_relaxed(s_ticks) + (i % 128u);
            const std::uint32_t stamp = clock.stamp(s_clock, now);
            exact                     = exact && stamp == (now >> 1) - 64u;
            if (q.push(s_queue, item{kept, stamp})) {
                ++kept;
            }
        }
    });
    std::uint32_t taken   = 0;
    bool          ordered = true;
    std::uint32_t buffers = 0;
    for (;;) {
        const std::uint32_t now = cd::atomic_load_relaxed(s_ticks) + 128u;
        cd::atomic_store_relaxed(s_ticks, now);
        clock.begin(s_clock, now);
        clock.end(s_clock, 64u);
        ++buffers;
        cd::atomic_store_release(s_buffers, buffers);
        while (const item* it = q.front(s_queue)) {
            ordered = ordered && it->kept == taken; // every item taken the next the producer kept
            ++taken;
            q.pop(s_queue);
        }
        if (q.dropped(s_queue) + taken == k_items) {
            break;
        }
    }
    producer.join();
    const std::uint32_t dropped = q.dropped(s_queue);
    const bool overlapped       = paced == k_items / k_pace && kept > 64u;
    const bool ok = ordered && exact && overlapped && kept == taken && kept + dropped == k_items;
    std::printf("queue_threads: %" PRIu32 " kept, %" PRIu32 " dropped, %" PRIu32 " buffers, %" PRIu32
                " of them waited for by the producer as it ran; each taken the next kept %d, every stamp its reading's "
                "frame %d: %s\n",
                kept, dropped, buffers, paced, ordered ? 1 : 0, exact ? 1 : 0, ok ? "ok" : "FAIL");
    return ok ? 0 : 1;
}
