/// @file svf_rows_probe.cpp
/// @brief The link-stage gate's probe image for a caller's own sections of the state-variable filter
/// (catenae/svf_rows.h, PLAN.md 7.3): `svf_design<float, 2>::from_rows()`, measured and with its
/// latency stated, and a float `svf` ramping to what it made.
//
// Copyright 2026 Timothy Place
//
// The gate (scripts/link_gate.py) refuses an image of the float profile that links a software-double
// or double-libm routine. The rows are worked out here in `float`, as a library's own formula is, and
// their design's latency, tails and residue are worked out in `float` too, so that an equalizer built
// on them runs on a core with no double unit. It names nothing else of the library.

#include <array>
#include <cstddef>

#include "call_marker.h"
#include "catenae/compiler.h"
#include "catenae/latency_band.h"
#include "catenae/svf.h"
#include "catenae/svf_design.h"
#include "catenae/svf_rows.h"

#if CATENAE_PROBE_STACK
#include <cstdio>

#include "stack_meter.h"
#endif

namespace catenae_probe {

    using filter = catenae::svf<float, 2, 2>;

    /// A callback's buffer, a fixed extent: 64 stereo frames.
    using block = std::array<float, 64 * 2>;

    CATENAE_PROBE_NOINLINE bool probe_make(float g) noexcept;
    CATENAE_PROBE_NOINLINE bool probe_make_stated(float g) noexcept;
    CATENAE_PROBE_NOINLINE void probe_reset() noexcept;
    CATENAE_PROBE_NOINLINE void probe_process(const block& in, block& out) noexcept;

    namespace {

        /// The stage, made at start-up from rows that pass their input, so that its storage is
        /// constant-initialised; `probe_make` replaces its design.
        constexpr filter::design_type k_first = filter::design_type::from_table(
            {{{0.5f, 2.0f, 1.0f, 0.0f, 0.0f}, {0.5f, 2.0f, 1.0f, 0.0f, 0.0f}}}, {0.0f, 0.0f, 0, 0, 0.0f});

        CATENAE_CONSTINIT filter s_filter{k_first};
        CATENAE_CONSTINIT filter::state s_state{};

        /// Two bells about g, one a boost and one a cut two octaves above it.
        constexpr catenae::svf_rows<float, 2> bells(float g) noexcept {
            return catenae::svf_rows<float, 2>{}
                .with_rows({{{g, 0.5f, 1.0f, 0.5f, 0.0f}, {4.0f * g, 2.0f, 1.0f, -1.0f, 0.0f}}})
                .with_ramp_frames(96);
        }

    } // namespace

    /// A design made at run time from rows, in float, and set: the next buffer ramps to it.
    CATENAE_PROBE_NOINLINE bool probe_make(float g) noexcept {
        const auto design = filter::design_type::from_rows(bells(g));
        if (!design) {
            return false;
        }
        s_filter.set_design(*design);
        return true;
    }

    /// The same with a latency its author states.
    CATENAE_PROBE_NOINLINE bool probe_make_stated(float g) noexcept {
        const auto design = filter::design_type::from_rows(bells(g), catenae::stage_latency{0.0f, 64.0f});
        if (!design) {
            return false;
        }
        s_filter.set_design(*design);
        return true;
    }

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept {
        s_filter.reset(s_state);
    }

    CATENAE_PROBE_NOINLINE void probe_process(const block& in, block& out) noexcept {
        catenae::no_workspace none{};
        static_cast<void>(s_filter.run(s_state, none, in, out));
    }

} // namespace catenae_probe


int main() {
    catenae_probe::block in{};
    catenae_probe::block out{};
    in.fill(0.25f);
#if CATENAE_PROBE_STACK
    bool              made    = false;
    bool              told    = false;
    const std::size_t reset   = catenae_probe::high_water([] { catenae_probe::probe_reset(); });
    const std::size_t make    = catenae_probe::high_water([&made] { made = catenae_probe::probe_make(0.02f); });
    const std::size_t stated  = catenae_probe::high_water([&told] { told = catenae_probe::probe_make_stated(0.03f); });
    const std::size_t process = catenae_probe::high_water([&in, &out] { catenae_probe::probe_process(in, out); });
    std::printf("CATENAE_STACK reset %lu\n", static_cast<unsigned long>(reset));
    std::printf("CATENAE_STACK make %lu\n", static_cast<unsigned long>(make));
    std::printf("CATENAE_STACK make_stated %lu\n", static_cast<unsigned long>(stated));
    std::printf("CATENAE_STACK process %lu\n", static_cast<unsigned long>(process));
    const std::size_t state  = sizeof(catenae_probe::filter::state);
    const std::size_t design = sizeof(catenae_probe::filter::design_type);
    std::printf("CATENAE_SIZEOF state %lu\n", static_cast<unsigned long>(state));
    std::printf("CATENAE_SIZEOF design %lu\n", static_cast<unsigned long>(design));
    const bool ok = made && told && reset < catenae_probe::paint_bytes && make < catenae_probe::paint_bytes
                    && stated < catenae_probe::paint_bytes && process < catenae_probe::paint_bytes;
    std::printf("CATENAE_PROBE_DONE ok=%d\n", ok ? 1 : 0);
#else
    catenae_probe::probe_reset();
    const bool made = catenae_probe::probe_make(0.02f);
    catenae_probe::probe_process(in, out);
    const bool told = catenae_probe::probe_make_stated(0.03f);
    static_cast<void>(made);
    static_cast<void>(told);
#endif
    return 0;
}
