/// @file async_probe.cpp
/// @brief The asynchronous converter's memory, start-up and stack: a stereo float converter on
/// the balanced bank, a ring of 1,024 frames, pushes of 64 and pulls of up to 128; the
/// converter's image for the link-stage gate (D36).
// Copyright 2026 Timothy Place and the catenae contributors
//
// Built twice (bench/CMakeLists.txt; scripts/ceilings.py measures both): the size probe, whose
// .rodata holds the bank and whose .bss the state, and the stack probe, the painted high-water
// of a push and of the pull that starts paying out (the deepest: it primes the window). The
// configuration is a constant and the servo runs in float, so the gate finds no software double.
#include <array>

#include "call_marker.h"
#include "catenae/async.h"
#include "catenae/compiler.h"

#if CATENAE_PROBE_STACK
#include <cstdio>

#include "stack_meter.h"
#endif

namespace catenae_probe {

    using link_t = catenae::async<float, 2, 1024, 200, 64>;

    /// A callback's block: 64 stereo frames.
    using block = std::array<float, 64 * 2>;

    CATENAE_PROBE_NOINLINE void probe_push(const block& in) noexcept;
    CATENAE_PROBE_NOINLINE void probe_pull(block& out) noexcept;

    namespace {
        constexpr link_t k_link{};
        // The junction's state: plain storage, at rest all zero, in .bss.
        CATENAE_CONSTINIT link_t::state s_link{};
    } // namespace

    // The producer's callback.
    CATENAE_PROBE_NOINLINE void probe_push(const block& in) noexcept {
        static_cast<void>(k_link.push(s_link, catenae::span<const float>(in)));
    }

    // The consumer's callback.
    CATENAE_PROBE_NOINLINE void probe_pull(block& out) noexcept {
        static_cast<void>(k_link.pull(s_link, catenae::span<float>(out)));
    }

} // namespace catenae_probe

int main() {
    catenae_probe::block in{};
    catenae_probe::block out{};
    in.fill(0.25f);
#if CATENAE_PROBE_STACK
    const std::size_t push = catenae_probe::high_water([&in] { catenae_probe::probe_push(in); });
    for (int i = 0; i < 4; ++i) { // 320 frames: the target and a window, and more
        catenae_probe::probe_push(in);
    }
    const std::size_t pull = catenae_probe::high_water([&out] { catenae_probe::probe_pull(out); });
    std::printf("CATENAE_STACK push %lu\n", static_cast<unsigned long>(push));
    std::printf("CATENAE_STACK pull %lu\n", static_cast<unsigned long>(pull));
    const std::size_t state = sizeof(catenae_probe::link_t::state);
    std::printf("CATENAE_SIZEOF state %lu\n", static_cast<unsigned long>(state));
    const bool ok = push < catenae_probe::paint_bytes && pull < catenae_probe::paint_bytes;
    std::printf("CATENAE_PROBE_DONE ok=%d\n", ok ? 1 : 0);
#else
    for (int i = 0; i < 5; ++i) {
        catenae_probe::probe_push(in);
    }
    catenae_probe::probe_pull(out);
#endif
    return 0;
}
