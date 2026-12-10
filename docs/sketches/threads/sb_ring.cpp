/// @file sb_ring.cpp
/// Store buffering through `handoff`: an outcome no interleaving of whole or partial calls gives.
/// The audit of design/threads.md, finding A1; the reviewer's program, as it was run. Throwaway.
///
/// Ring: capacity 256, target 128, push 64 (high water 256). Each round starts running with 192
/// frames held. Producer: push 64 (push1), push 64 (push2). Consumer: pull 128 (pull1), pull 128
/// (pull2). Under any interleaving (sequential consistency), push1's head store precedes push2's
/// tail load, and pull1's tail store precedes pull2's head load, so if push2 reads the old tail
/// (an overrun: room 0) then pull2 reads the new head (no underrun), and vice versa. Both at once
/// is the store-buffering outcome that release/acquire permits.
//
// Copyright 2026 Timothy Place

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <thread>
#include <array>

#include "catenae/handoff.h"

using ring_t = catenae::handoff<float, 1, 256, 128, 64>;

static ring_t::state       st{};
static std::atomic<int>    go{0};
static std::atomic<int>    done{0};
static std::size_t         p2, c1, c2, p1;

int main(int argc, char** argv) {
    const long rounds = argc > 1 ? std::atol(argv[1]) : 2000000;
    const ring_t ring{};
    long both = 0, overrun_only = 0, underrun_only = 0, resync = 0;
    std::thread producer([&] {
        std::array<float, 64> in{};
        for (long r = 1; r <= rounds; ++r) {
            while (go.load(std::memory_order_acquire) != r) {
            }
            p1 = ring.push(st, catenae::span<const float>(in));
            p2 = ring.push(st, catenae::span<const float>(in));
            done.fetch_add(1, std::memory_order_acq_rel);
        }
    });
    std::thread consumer([&] {
        std::array<float, 128> out{};
        for (long r = 1; r <= rounds; ++r) {
            while (go.load(std::memory_order_acquire) != r) {
            }
            c1 = ring.pull(st, catenae::span<float>(out));
            c2 = ring.pull(st, catenae::span<float>(out));
            done.fetch_add(1, std::memory_order_acq_rel);
        }
    });
    std::uint32_t base = 0;
    for (long r = 1; r <= rounds; ++r) {
        // Set the round up while neither side runs (ordered by go's release and acquire).
        base += 1000u;
        ring.reset(st);
        st.tail    = base;
        st.head    = base + 192u;
        st.running = 1u;
        done.store(0, std::memory_order_relaxed);
        go.store(static_cast<int>(r), std::memory_order_release);
        while (done.load(std::memory_order_acquire) != 2) {
        }
        const auto rep = ring.report(st);
        if (rep.resyncs != 0) {
            ++resync;
            continue;
        }
        const bool over  = p2 == 0;
        const bool under = c2 < 128;
        both += over && under;
        overrun_only += over && !under;
        underrun_only += under && !over;
    }
    producer.join();
    consumer.join();
    std::printf("rounds %ld: push2 overran and pull2 underran in the same round: %ld; overrun alone %ld; "
                "underrun alone %ld; resynced rounds %ld\n",
                rounds, both, overrun_only, underrun_only, resync);
    return 0;
}
