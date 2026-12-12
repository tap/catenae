/// @file canceller_probe.cpp
/// @brief The link-stage gate's probe image for the canceller: its designer, which works in
/// float, and the stage running what it made, by each core.
//
// Copyright 2026 Timothy Place
//
// The gate (scripts/link_gate.py) refuses an image of the float profile that links a
// software-double or double-libm routine. The canceller's designer works in the stage's own type,
// so a float design is made, set and run without one operation in double, the conversion of its
// arguments and the maths library's `pow` included, and the gate holds that to the linker, for the
// Kalman core and for NLMS. Its hop and partitions are small, since what is measured is what
// links. It names nothing else of the library.

#include <array>
#include <cstddef>

#include "call_marker.h"
#include "catenae/canceller.h"
#include "catenae/compiler.h"

#if CATENAE_PROBE_STACK
#include <cstdio>

#include "stack_meter.h"
#endif

namespace catenae_probe {

    using canceller = catenae::canceller<float, 1, 1, 64, 4>;

    /// The same by NLMS.
    using nlms_canceller = catenae::canceller<float, 1, 1, 64, 4, catenae::nlms>;

    /// A callback's buffer: 64 frames of a reference and a microphone in, of them and the residual
    /// and the estimate out.
    using buffer_in  = std::array<float, 64 * 2>;
    using buffer_out = std::array<float, 64 * 3>;

    CATENAE_PROBE_NOINLINE bool probe_make(float rate) noexcept;
    CATENAE_PROBE_NOINLINE void probe_reset() noexcept;
    CATENAE_PROBE_NOINLINE void probe_process(const buffer_in& in, buffer_out& out) noexcept;

    namespace {

        /// The stage, made at start-up from a table so that its storage is constant-initialised;
        /// `probe_make` replaces its design.
        constexpr canceller::design_type k_first =
            canceller::design_type::from_table({0.9995f, 0.9f, 1.0f, 1.0f,  1e-12f, 0.0f, 0.0f, 0.0f,   0.0f, 0u, true,
                                                true,    0.9f, 20u,  16.0f, 0.5f,   24u,  375u, 0.999f, 2.0f, 56u});

        CATENAE_CONSTINIT canceller s_canceller{k_first};
        CATENAE_CONSTINIT canceller::state s_state{};
        CATENAE_CONSTINIT canceller::workspace s_workspace{};

        /// NLMS at MuTap's defaults with its control on.
        constexpr nlms_canceller::design_type k_nlms_first =
            nlms_canceller::design_type::from_table({true, true, 0.5f, 1e-12f, 0.0f, 1e-2f, 0.95f, true, 0.1f, 8.0f});

        CATENAE_CONSTINIT nlms_canceller s_nlms{k_nlms_first};
        CATENAE_CONSTINIT nlms_canceller::state s_nlms_state{};
        CATENAE_CONSTINIT nlms_canceller::workspace s_nlms_workspace{};

    } // namespace

    /// Designs made at run time, in float, from the echo canceller's spec and NLMS's defaults with
    /// its powers smoothed at `rate`, and set: the next hop runs them.
    CATENAE_PROBE_NOINLINE bool probe_make(float rate) noexcept {
        const auto design = canceller::design_type::from_spec(catenae::canceller_spec<float, 1, 1>::echo(rate));
        const auto nlms   = nlms_canceller::design_type::from_spec(
            catenae::canceller_spec<float, 1, 1, catenae::nlms>::defaults(rate).with_power_smoothing(0.9f));
        if (!design || !nlms) {
            return false;
        }
        s_canceller.set_design(*design);
        s_nlms.set_design(*nlms);
        return true;
    }

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept {
        s_canceller.reset(s_state);
        s_nlms.reset(s_nlms_state);
    }

    CATENAE_PROBE_NOINLINE void probe_process(const buffer_in& in, buffer_out& out) noexcept {
        static_cast<void>(s_canceller.run(s_state, s_workspace, in, out));
        static_cast<void>(s_nlms.run(s_nlms_state, s_nlms_workspace, in, out));
    }

} // namespace catenae_probe


int main() {
    catenae_probe::buffer_in  in{};
    catenae_probe::buffer_out out{};
    for (std::size_t i = 0; i < 64; ++i) {
        in[2 * i]     = (i % 7 < 3) ? 0.25f : -0.25f;
        in[2 * i + 1] = 0.5f * in[2 * i];
    }
#if CATENAE_PROBE_STACK
    bool              made    = false;
    const std::size_t reset   = catenae_probe::high_water([] { catenae_probe::probe_reset(); });
    const std::size_t make    = catenae_probe::high_water([&made] { made = catenae_probe::probe_make(16000.0f); });
    const std::size_t process = catenae_probe::high_water([&in, &out] { catenae_probe::probe_process(in, out); });
    std::printf("CATENAE_STACK reset %lu\n", static_cast<unsigned long>(reset));
    std::printf("CATENAE_STACK make %lu\n", static_cast<unsigned long>(make));
    std::printf("CATENAE_STACK process %lu\n", static_cast<unsigned long>(process));
    const std::size_t state     = sizeof(catenae_probe::canceller::state);
    const std::size_t workspace = sizeof(catenae_probe::canceller::workspace);
    const std::size_t design    = sizeof(catenae_probe::canceller::design_type);
    std::printf("CATENAE_SIZEOF state %lu\n", static_cast<unsigned long>(state));
    std::printf("CATENAE_SIZEOF workspace %lu\n", static_cast<unsigned long>(workspace));
    std::printf("CATENAE_SIZEOF design %lu\n", static_cast<unsigned long>(design));
    const bool ok = made && reset < catenae_probe::paint_bytes && make < catenae_probe::paint_bytes
                    && process < catenae_probe::paint_bytes;
    std::printf("CATENAE_PROBE_DONE ok=%d\n", ok ? 1 : 0);
#else
    catenae_probe::probe_reset();
    const bool made = catenae_probe::probe_make(16000.0f);
    catenae_probe::probe_process(in, out);
    static_cast<void>(made);
#endif
    return 0;
}
