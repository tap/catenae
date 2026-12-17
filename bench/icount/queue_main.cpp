/// @file queue_main.cpp
/// @brief The queue in the ratchet: items pushed and taken, as a receive interrupt and the audio
/// thread would.
//
// Copyright 2026 Timothy Place
//
// One scenario, catenae_icount_queue_push_take: 1000 rounds of 16 items pushed into a queue of 32
// and then taken, each item five words, a MIDI packet's four and its stamp. Every 50th round pushes
// 40, so that the queue fills and 8 are dropped. Each item taken is folded into a checksum, with
// the count of drops at the end.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/catenae.h"
#include "catenae/compiler.h"

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;
    constexpr int           k_rounds    = 1000;


    /// `hash` with `value`'s bytes folded in, FNV-1a-64.
    template <typename T>
    std::uint64_t fold(std::uint64_t hash, T value) noexcept {
        std::array<unsigned char, sizeof(T)> bytes{};
        std::memcpy(bytes.data(), &value, sizeof(T));
        for (const unsigned char b : bytes) {
            hash ^= b;
            hash *= k_fnv_prime;
        }
        return hash;
    }


    /// An item the size of a MIDI queue's slot: a packet's four words and its stamp.
    struct slot {
        std::array<std::uint32_t, 4> words;
        std::uint32_t                stamp;
    };

    using queue_t = catenae::queue<slot, 32>;

    CATENAE_CONSTINIT queue_t::state s_queue{};

} // namespace


// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    const queue_t q{};
    std::uint64_t hash = k_fnv_basis;
    std::uint32_t n    = 0;
    for (int r = 0; r < k_rounds; ++r) {
        const std::uint32_t pushes = r % 50 == 49 ? 40u : 16u;
        for (std::uint32_t i = 0; i < pushes; ++i, ++n) {
            static_cast<void>(q.push(s_queue, slot{{0x20903C64u ^ n, n, 0u, 0u}, n * 3u}));
        }
        for (const slot* s = q.front(s_queue); s != nullptr; s = q.front(s_queue)) {
            hash = fold(fold(hash, s->words[0]), s->stamp);
            q.pop(s_queue);
        }
    }
    return fold(hash, q.dropped(s_queue));
}


int main() {
    const std::uint64_t hash = catenae_host_counted();
    const auto          high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto          low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08" PRIx32 "%08" PRIx32 "\n", high, low);
    return 0;
}
