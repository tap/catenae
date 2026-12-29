// Copyright 2026 Timothy Place

/// @file floor.cpp
/// @brief How many of a band meter's results depend on how its calls are cut, a level falling through
/// the smallest normal value. checks.sh builds it twice: over the sketch's header, which raises the
/// level to nothing at the end of every piece of a call, and over a copy that does so at the hop alone.
///
/// Throwaway (docs/sketches/multiband/audit).

#include <cstring>

#include "sketch/band_meter.h"
#include "sketch/bands.h"
#include "support.h"

namespace {

    using meter = sketch::band_meter<float, 1, 1, 1, 16>;


    /// Every result, a value every 16 frames, of calls of `call` frames.
    std::vector<float> results(const meter& stage, const std::vector<float>& in, std::size_t call) {
        meter::state       state{};
        std::vector<float> out;
        std::uint32_t      seen = 0;
        for (std::size_t at = 0; at < in.size(); at += call) {
            const std::size_t frames = std::min(call, in.size() - at);
            stage.analyze(state, catenae::span<const float>(in).subspan(at, frames));
            if (stage.results_ready(state) != seen) {
                seen = stage.results_ready(state);
                out.push_back(stage.result(state)[0]);
            }
        }
        return out;
    }

} // namespace


int main() {
    sketch::band_meter_spec<float, 1> spec{};
    spec.bank.fit             = sketch::band_fit::centre;
    spec.bank.bands.centre    = {0.01F};
    spec.bank.bands.q         = {20.0F};
    spec.time_constant_frames = 16.0F;
    const auto         stage  = meter::from_spec(spec).value();
    std::vector<float> in(64 + 16 * 6000, 0.0F);
    for (std::size_t n = 0; n < 64; ++n) {
        in[n] = static_cast<float>(std::sin(2.0 * audit::k_pi * 0.01 * static_cast<double>(n)));
    }
    for (const bool flushed : {false, true}) {
        if (flushed) {
            audit::flush_to_zero();
        }
        const auto whole = results(stage, in, 16);
        const auto cut   = results(stage, in, 1);
        int        apart = 0;
        for (std::size_t i = 0; i < whole.size(); ++i) {
            apart += std::memcmp(&whole[i], &cut[i], sizeof(float)) != 0 ? 1 : 0;
        }
        std::printf("  %s: %d of %zu results differ between calls of 16 frames and of 1; the last is %g\n",
                    flushed ? "subnormals flushed" : "nothing flushed   ", apart, whole.size(),
                    static_cast<double>(cut.back()));
    }
    return 0;
}
