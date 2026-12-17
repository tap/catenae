/// @file delay_line_probe.cpp
/// @brief The link-stage gate's probe image for the delay line (D36, PLAN.md 7.3): a stereo
/// Hermite `delay_line` in float, its line a backing, its design made at run time and faded to.
//
// Copyright 2026 Timothy Place
//
// The gate (scripts/link_gate.py) refuses an image of the float profile that links a
// software-double or double-libm routine. The delay line's designer works in the stage's own type:
// a spec in frames and a fraction in float, the weights and the deviation's sums in float, so a
// design made at run time, set between calls and faded to links no operation in double. The chain
// is reset over a backing in static storage, so the image holds the line the caller supplies.

#include <array>
#include <cstddef>
#include <cstdint>

#include "call_marker.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/delay_line.h"

#if CATENAE_PROBE_STACK
#include <cstdio>

#include "stack_meter.h"
#endif

namespace catenae_probe {

    using line = catenae::delay_line<float, 2>;

    /// A callback's buffer, a fixed extent: 64 stereo frames.
    using block = std::array<float, 64 * 2>;

    CATENAE_PROBE_NOINLINE bool probe_make(std::uint32_t frames, float fraction) noexcept;
    CATENAE_PROBE_NOINLINE void probe_reset() noexcept;
    CATENAE_PROBE_NOINLINE void probe_process(const block& in, block& out) noexcept;

    namespace {

        /// 100 ms at 48 kHz, its longest a quarter of a second, a fade of 10 ms.
        constexpr auto k_first = *line::from_spec({4800, 0.0f, 12000, 480});

        CATENAE_CONSTINIT auto s_path = catenae::chain(k_first);

        CATENAE_CONSTINIT catenae::memory_of<decltype(s_path)> s_memory{};
        CATENAE_CONSTINIT std::array<float, k_first.backing_size()> s_line{};

    } // namespace

    /// A design made at run time, in float, and set: the next call fades to it.
    CATENAE_PROBE_NOINLINE bool probe_make(std::uint32_t frames, float fraction) noexcept {
        const auto design = line::design_type::from_spec({frames, fraction, 12000, 480});
        if (!design) {
            return false;
        }
        catenae::apply_design<line>(s_path, *design);
        return true;
    }

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept {
        s_path.reset(s_memory, catenae::backing<line>(s_line));
    }

    CATENAE_PROBE_NOINLINE void probe_process(const block& in, block& out) noexcept {
        s_path.process(s_memory, in, out);
    }

} // namespace catenae_probe


int main() {
    const volatile float fraction = 0.37f; // read at run time: the design is made there
    catenae_probe::block in{};
    catenae_probe::block out{};
    in.fill(0.25f);
#if CATENAE_PROBE_STACK
    bool              made  = false;
    const std::size_t reset = catenae_probe::high_water([] { catenae_probe::probe_reset(); });
    const std::size_t make =
        catenae_probe::high_water([&made, &fraction] { made = catenae_probe::probe_make(7200, fraction); });
    const std::size_t process = catenae_probe::high_water([&in, &out] { catenae_probe::probe_process(in, out); });
    std::printf("CATENAE_STACK reset %lu\n", static_cast<unsigned long>(reset));
    std::printf("CATENAE_STACK make %lu\n", static_cast<unsigned long>(make));
    std::printf("CATENAE_STACK process %lu\n", static_cast<unsigned long>(process));
    const std::size_t state = sizeof(catenae::state_of<decltype(catenae_probe::s_path)>);
    std::printf("CATENAE_SIZEOF state %lu\n", static_cast<unsigned long>(state));
    const bool ok = made && reset < catenae_probe::paint_bytes && make < catenae_probe::paint_bytes
                    && process < catenae_probe::paint_bytes;
    std::printf("CATENAE_PROBE_DONE ok=%d\n", ok ? 1 : 0);
#else
    catenae_probe::probe_reset();
    const bool made = catenae_probe::probe_make(7200, fraction);
    catenae_probe::probe_process(in, out);
    static_cast<void>(made);
#endif
    return 0;
}
