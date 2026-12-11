/// @file svf_float_designer_probe.cpp
/// @brief The link-stage gate's probe image for a designer that works in float (D36, D58,
/// PLAN.md 7.3): `svf_design<float, 4>::from_spec()` and a float `svf` ramping to what it made.
//
// Copyright 2026 Timothy Place
//
// The gate (scripts/link_gate.py) refuses an image of the float profile that links a
// software-double or double-libm routine. Every other gated image takes its designs from tables,
// since the library's other designers work in double. This one links a designer: `svf`'s works in
// the stage's own type, so a float design is made, set and ramped to without one operation in
// double, the conversion of its arguments included, and the gate holds that to the linker. It
// names nothing else of the library.

#include <array>
#include <cstddef>

#include "call_marker.h"
#include "catenae/compiler.h"
#include "catenae/svf.h"
#include "catenae/svf_design.h"

#if CATENAE_PROBE_STACK
#include <cstdio>

#include "stack_meter.h"
#endif

namespace catenae_probe {

    using filter = catenae::svf<float, 2, 4>;

    /// A callback's buffer, a fixed extent: 64 stereo frames.
    using block = std::array<float, 64 * 2>;

    CATENAE_PROBE_NOINLINE bool probe_make(float frequency) noexcept;
    CATENAE_PROBE_NOINLINE void probe_reset() noexcept;
    CATENAE_PROBE_NOINLINE void probe_process(const block& in, block& out) noexcept;

    namespace {

        constexpr catenae::svf_spec<float> k_spec = catenae::svf_spec<float>{}
                                                        .with_response(catenae::svf_response::lowpass)
                                                        .with_frequency(0.01f)
                                                        .with_resonance(0.5f)
                                                        .with_ramp_frames(96);

        /// The stage, made at start-up from a table of one row a section so that its storage is
        /// constant-initialised; `probe_make` replaces its design.
        constexpr filter::design_type k_first = filter::design_type::from_table({{{0.5f, 1.0f, 0.0f, 0.0f, 1.0f},
                                                                                  {0.5f, 1.0f, 0.0f, 0.0f, 1.0f},
                                                                                  {0.5f, 1.0f, 0.0f, 0.0f, 1.0f},
                                                                                  {0.5f, 1.0f, 0.0f, 0.0f, 1.0f}}},
                                                                                {0.0f, 0.0f, 0, 0, 0.0f});

        CATENAE_CONSTINIT filter s_filter{k_first};
        CATENAE_CONSTINIT filter::state s_state{};

    } // namespace

    /// A design made at run time, in float, and set: the next buffer ramps to it.
    CATENAE_PROBE_NOINLINE bool probe_make(float frequency) noexcept {
        const auto design = filter::design_type::from_spec(k_spec.with_frequency(frequency));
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
    const std::size_t reset   = catenae_probe::high_water([] { catenae_probe::probe_reset(); });
    const std::size_t make    = catenae_probe::high_water([&made] { made = catenae_probe::probe_make(0.02f); });
    const std::size_t process = catenae_probe::high_water([&in, &out] { catenae_probe::probe_process(in, out); });
    std::printf("CATENAE_STACK reset %lu\n", static_cast<unsigned long>(reset));
    std::printf("CATENAE_STACK make %lu\n", static_cast<unsigned long>(make));
    std::printf("CATENAE_STACK process %lu\n", static_cast<unsigned long>(process));
    const std::size_t state  = sizeof(catenae_probe::filter::state);
    const std::size_t design = sizeof(catenae_probe::filter::design_type);
    std::printf("CATENAE_SIZEOF state %lu\n", static_cast<unsigned long>(state));
    std::printf("CATENAE_SIZEOF design %lu\n", static_cast<unsigned long>(design));
    const bool ok = made && reset < catenae_probe::paint_bytes && make < catenae_probe::paint_bytes
                    && process < catenae_probe::paint_bytes;
    std::printf("CATENAE_PROBE_DONE ok=%d\n", ok ? 1 : 0);
#else
    catenae_probe::probe_reset();
    const bool made = catenae_probe::probe_make(0.02f);
    catenae_probe::probe_process(in, out);
    static_cast<void>(made);
#endif
    return 0;
}
