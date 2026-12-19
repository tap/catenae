/// @file feedback_delay_fixed_probe.cpp
/// @brief The link-stage gate's probe image for the feedback delay in fixed point (D36, PLAN.md
/// 7.3): a stereo Hermite `feedback_delay` in q31 over its DC blocker, its line a backing, its
/// design made at run time and glided to.
//
// Copyright 2026 Timothy Place
//
// The gate (scripts/link_gate.py) refuses an image that links a software-double or double-libm
// routine. In fixed point the feedback delay's designer works in integers alone: the glide's word
// from w t in Q3.61 and its tail's count by bit-by-bit logarithms, in the compiled core, and the
// mix's gains by the committed Q0.31 fit, so a design made at run time, set between calls and
// glided to links no operation in double. The chain is reset over a backing in static storage, so
// the image holds the line the caller supplies.

#include <array>
#include <cstddef>
#include <cstdint>

#include "call_marker.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/feedback_delay.h"

#if CATENAE_PROBE_STACK
#include <cstdio>

#include "stack_meter.h"
#endif

namespace catenae_probe {

    using echo = catenae::feedback_delay<catenae::q31, 2>;

    /// A callback's buffer, a fixed extent: 64 stereo frames.
    using block = std::array<std::int32_t, 64 * 2>;

    /// 0.5 in Q1.30.
    constexpr std::int32_t k_half = 1 << 29;

    /// The chain of one: its stage is made at run time, so main holds it.
    using path = catenae::chain<echo>;

    CATENAE_PROBE_NOINLINE bool probe_make(path& p, std::uint32_t frames, std::uint32_t fraction) noexcept;
    CATENAE_PROBE_NOINLINE void probe_reset(path& p) noexcept;
    CATENAE_PROBE_NOINLINE void probe_process(path& p, const block& in, block& out) noexcept;

    namespace {

        /// The longest time: a quarter of a second at 48 kHz.
        constexpr std::uint32_t k_longest = 12000;

        CATENAE_CONSTINIT catenae::memory_of<path> s_memory{};
        CATENAE_CONSTINIT std::array<std::int32_t, (k_longest + echo::design_type::span) * 2> s_line{};

    } // namespace


    /// A design made at run time, in integers, and set: the next call glides to it.
    CATENAE_PROBE_NOINLINE bool probe_make(path& p, std::uint32_t frames, std::uint32_t fraction) noexcept {
        const auto design = echo::design_type::from_spec({frames, fraction, k_longest, 480, k_half, k_half, 480});
        if (!design) {
            return false;
        }
        catenae::apply_design<echo>(p, *design);
        return true;
    }

    CATENAE_PROBE_NOINLINE void probe_reset(path& p) noexcept {
        p.reset(s_memory, catenae::backing<echo>(s_line));
    }

    CATENAE_PROBE_NOINLINE void probe_process(path& p, const block& in, block& out) noexcept {
        p.process(s_memory, in, out);
    }

} // namespace catenae_probe


int main() {
    const volatile std::uint32_t fraction = 1589137900u; // 0.37 in Q0.32, read at run time
    // 100 ms at 48 kHz, made at run time; the next design is glided to over 10 ms.
    const auto first = catenae_probe::echo::from_spec(
        {4800, fraction, catenae_probe::k_longest, 480, catenae_probe::k_half, catenae_probe::k_half, 480});
    if (!first) {
        return 1;
    }
    catenae_probe::path  p(*first);
    catenae_probe::block in{};
    catenae_probe::block out{};
    in.fill(1 << 29); // a quarter of full scale
#if CATENAE_PROBE_STACK
    bool              made  = false;
    const std::size_t reset = catenae_probe::high_water([&p] { catenae_probe::probe_reset(p); });
    const std::size_t make =
        catenae_probe::high_water([&p, &made, &fraction] { made = catenae_probe::probe_make(p, 7200, fraction); });
    const std::size_t process =
        catenae_probe::high_water([&p, &in, &out] { catenae_probe::probe_process(p, in, out); });
    std::printf("CATENAE_STACK reset %lu\n", static_cast<unsigned long>(reset));
    std::printf("CATENAE_STACK make %lu\n", static_cast<unsigned long>(make));
    std::printf("CATENAE_STACK process %lu\n", static_cast<unsigned long>(process));
    const std::size_t state = sizeof(catenae::state_of<catenae_probe::path>);
    std::printf("CATENAE_SIZEOF state %lu\n", static_cast<unsigned long>(state));
    const bool ok = made && reset < catenae_probe::paint_bytes && make < catenae_probe::paint_bytes
                    && process < catenae_probe::paint_bytes;
    std::printf("CATENAE_PROBE_DONE ok=%d\n", ok ? 1 : 0);
#else
    catenae_probe::probe_reset(p);
    const bool made = catenae_probe::probe_make(p, 7200, fraction);
    catenae_probe::probe_process(p, in, out);
    static_cast<void>(made);
#endif
    return 0;
}
