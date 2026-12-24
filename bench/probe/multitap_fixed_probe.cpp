/// @file multitap_fixed_probe.cpp
/// @brief The link-stage gate's probe image for the multitap in fixed point (D36, PLAN.md 7.3): four
/// stereo Hermite taps of one line in q31, the line a backing, the design made at run time and glided
/// to.
//
// Copyright 2026 Timothy Place
//
// The gate (scripts/link_gate.py) refuses an image that links a software-double or double-libm
// routine. In fixed point the multitap's designer works in integers alone, the glide's word from w t
// in Q3.61 in the compiled core, so a design made at run time, set between calls and glided to links
// no operation in double. The chain is reset over a backing in static storage, so the image holds
// the line the caller supplies.

#include <array>
#include <cstddef>
#include <cstdint>

#include "call_marker.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/multitap.h"

#if CATENAE_PROBE_STACK
#include <cstdio>

#include "stack_meter.h"
#endif

namespace catenae_probe {

    using taps = catenae::multitap<catenae::q31, 2, 4>;

    /// A callback's buffer in, a fixed extent: 64 stereo frames.
    using block_in = std::array<std::int32_t, 64 * 2>;

    /// Its four taps out: 64 frames of eight channels.
    using block_out = std::array<std::int32_t, 64 * 2 * 4>;

    /// The chain of one: its stage is made at run time, so main holds it.
    using path = catenae::chain<taps>;

    CATENAE_PROBE_NOINLINE bool probe_make(path& p, std::uint32_t frames, std::uint32_t fraction) noexcept;
    CATENAE_PROBE_NOINLINE void probe_reset(path& p) noexcept;
    CATENAE_PROBE_NOINLINE void probe_process(path& p, const block_in& in, block_out& out) noexcept;

    namespace {

        /// The longest time: a quarter of a second at 48 kHz.
        constexpr std::uint32_t k_longest = 12000;

        CATENAE_CONSTINIT catenae::memory_of<path> s_memory{};
        CATENAE_CONSTINIT
        std::array<std::int32_t, catenae::line_frames_for<catenae::delay_read::hermite>(k_longest + 63u) * 2> s_line{};

        /// Tap t at `frames` (t + 1) / 4 and `fraction`, glided to over `glide` frames.
        taps::design_type::spec_type spec_of(std::uint32_t frames, std::uint32_t fraction,
                                             std::uint32_t glide) noexcept {
            taps::design_type::spec_type s{};
            for (std::uint32_t t = 0; t < 4u; ++t) {
                s.taps[t] = {frames * (t + 1u) / 4u, fraction};
            }
            return s.with_longest_frames(k_longest).with_glide_frames(glide);
        }

    } // namespace


    /// A design made at run time, in integers, and set: the next call glides to it.
    CATENAE_PROBE_NOINLINE bool probe_make(path& p, std::uint32_t frames, std::uint32_t fraction) noexcept {
        const auto design = taps::design_type::from_spec(spec_of(frames, fraction, 480));
        if (!design) {
            return false;
        }
        catenae::apply_design<taps>(p, *design);
        return true;
    }

    CATENAE_PROBE_NOINLINE void probe_reset(path& p) noexcept {
        p.reset(s_memory, catenae::backing<taps>(s_line));
    }

    CATENAE_PROBE_NOINLINE void probe_process(path& p, const block_in& in, block_out& out) noexcept {
        p.process(s_memory, in, out);
    }

} // namespace catenae_probe


int main() {
    const volatile std::uint32_t fraction = 1589137900u; // 0.37 in Q0.32, read at run time
    // Taps to 100 ms at 48 kHz, made at run time; the next design is glided to over 10 ms.
    const auto first = catenae_probe::taps::from_spec(catenae_probe::spec_of(4800, fraction, 480));
    if (!first) {
        return 1;
    }
    catenae_probe::path      p(*first);
    catenae_probe::block_in  in{};
    catenae_probe::block_out out{};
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
