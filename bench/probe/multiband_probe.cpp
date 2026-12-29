/// @file multiband_probe.cpp
/// @brief The link-stage gate's probe image for the holder of bands (D36, PLAN.md 7.3): a static
/// multiband of three stereo bands of gains, its crossover the example's table, in float.
//
// Copyright 2026 Timothy Place
//
// The gate (scripts/link_gate.py) refuses an image of the float profile that links a
// software-double or double-libm routine. The crossover's words are constants in ROM, so no
// designer is reachable: the image is the crossover, the holder's gathering of each band, its
// gains, and the sum. Two calls: `reset` and `process`. Its sizes are the multiband's
// configuration, state and workspace, the last the holder's saving over nested parallels.

#include <array>
#include <cstddef>

#include "call_marker.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/crossover.h"
#include "catenae/gain.h"
#include "catenae/multiband.h"
#include "three_bands_tables.h"

#if CATENAE_PROBE_STACK
#include <cstdio>

#include "stack_meter.h"
#endif

namespace catenae_probe {

    using split = catenae::crossover<float, 2, 3, 4, catenae::redesign::steps>;
    using level = catenae::gain<float, 2>;

    /// A callback's buffer, a fixed extent: 64 stereo frames.
    using buffer = std::array<float, 64 * 2>;

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept;
    CATENAE_PROBE_NOINLINE void probe_process(const buffer& in, buffer& out) noexcept;

    namespace {

        CATENAE_CONSTINIT auto s_bands =
            catenae::multiband_of(split{example::three_bands_design}, level{0.5f, 0}, level{1.0f, 0}, level{0.75f, 0});
        CATENAE_CONSTINIT catenae::memory_of<decltype(s_bands)> s_memory{};

    } // namespace


    CATENAE_PROBE_NOINLINE void probe_reset() noexcept {
        s_bands.reset(s_memory);
    }

    CATENAE_PROBE_NOINLINE void probe_process(const buffer& in, buffer& out) noexcept {
        s_bands.process(s_memory, in, out);
    }

} // namespace catenae_probe


int main() {
    catenae_probe::buffer in{};
    catenae_probe::buffer out{};
    in.fill(0.25f);
#if CATENAE_PROBE_STACK
    const std::size_t reset   = catenae_probe::high_water([] { catenae_probe::probe_reset(); });
    const std::size_t process = catenae_probe::high_water([&in, &out] { catenae_probe::probe_process(in, out); });
    std::printf("CATENAE_STACK reset %lu\n", static_cast<unsigned long>(reset));
    std::printf("CATENAE_STACK process %lu\n", static_cast<unsigned long>(process));
    using path                      = decltype(catenae_probe::s_bands);
    const std::size_t configuration = sizeof(path);
    const std::size_t state         = sizeof(catenae::state_of<path>);
    const std::size_t workspace     = sizeof(catenae::workspace_of<path>);
    std::printf("CATENAE_SIZEOF configuration %lu\n", static_cast<unsigned long>(configuration));
    std::printf("CATENAE_SIZEOF state %lu\n", static_cast<unsigned long>(state));
    std::printf("CATENAE_SIZEOF workspace %lu\n", static_cast<unsigned long>(workspace));
    const bool ok = reset < catenae_probe::paint_bytes && process < catenae_probe::paint_bytes;
    std::printf("CATENAE_PROBE_DONE ok=%d\n", ok ? 1 : 0);
#else
    catenae_probe::probe_reset();
    catenae_probe::probe_process(in, out);
#endif
    return 0;
}
