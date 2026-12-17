/// @file trim_probe.cpp
/// @brief The outside library's size and stack probe: its trim made at run time, which calls its
/// compiled word, and run over a callback's stereo buffer.
//
// Copyright 2026 Timothy Place
//
// Built as outside_probe_trim (sizes, from its map) and outside_stack_trim (the stack painted and
// bounded), as catenae's probes are, and measured by catenae's scripts/ceilings.py over this
// project's workshop.toml. Its roots are in a namespace of its own, outside_probe; the stack meter
// is catenae's.

#include <array>
#include <cstddef>

#include "catenae/chain.h"
#include "outside/trim.h"

#if CATENAE_PROBE_STACK
#include <cstdio>

#include "stack_meter.h"
#endif

namespace outside_probe {

    /// A callback's buffer: 64 stereo frames.
    using block = std::array<float, 64 * 2>;

    [[gnu::noinline]] void probe_reset() noexcept;
    [[gnu::noinline]] void probe_process(const block& in, block& out) noexcept;

    namespace {

        catenae::memory_of<decltype(catenae::chain(outside::trim<2>{32}))> s_memory{};

    } // namespace

    [[gnu::noinline]] void probe_reset() noexcept {
        catenae::chain(outside::trim<2>{32}).reset(s_memory.state);
    }

    /// The trim made from its number, which calls the library's compiled word, then run.
    [[gnu::noinline]] void probe_process(const block& in, block& out) noexcept {
        const auto halved = catenae::chain(outside::trim<2>{32});
        halved.process(s_memory, in, out);
    }

} // namespace outside_probe


int main() {
    outside_probe::block in{};
    outside_probe::block out{};
    in.fill(0.25f);
#if CATENAE_PROBE_STACK
    const std::size_t reset   = catenae_probe::high_water([] { outside_probe::probe_reset(); });
    const std::size_t process = catenae_probe::high_water([&in, &out] { outside_probe::probe_process(in, out); });
    std::printf("CATENAE_STACK reset %lu\n", static_cast<unsigned long>(reset));
    std::printf("CATENAE_STACK process %lu\n", static_cast<unsigned long>(process));
    const bool ok = reset < catenae_probe::paint_bytes && process < catenae_probe::paint_bytes;
    std::printf("CATENAE_PROBE_DONE ok=%d\n", ok ? 1 : 0);
#else
    outside_probe::probe_reset();
    outside_probe::probe_process(in, out);
#endif
    return 0;
}
