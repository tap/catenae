// Step 3: the bassline of step 2, made a few frames at a time, for a sound card's callback.
#pragma once

#include <catenae/catenae.h>

#include <algorithm>
#include <array>
#include <cmath>

struct voice; // what the chain finds the oscillator by

using saw_t    = catenae::oscillator<float, 2, catenae::oscillator_control::frequency>;
using filter_t = catenae::svf<float, 2, 1, catenae::svf_control::frequency>;

inline auto make_synth() {
    const double rate    = 48000.0;
    const auto   lowpass = filter_t::from_spec(
        catenae::svf_spec<float>{}.with_response(catenae::svf_response::lowpass).with_frequency(400.0 / rate).with_q(5.0),
        catenae::svf_control_range<float>{}.with_lowest_frequency(60.0 / rate).with_highest_frequency(6000.0 / rate));

    // value() stops the program if the designer refused the spec.
    return catenae::name<voice>(catenae::emit{saw_t{catenae::oscillator_design<float>{}.with_amplitude(0.25f)}})
           | lowpass.value();
}

class bassline {
  public:
    bassline() {
        synth.reset(memory.state);
    }

    // Writes the next `frames` stereo frames to `out`, carrying on where the last call stopped.
    void render(float* out, std::size_t frames) {
        while (frames > 0) {
            const std::size_t n = std::min(frames, pitch.size());
            for (std::size_t i = 0; i < n; ++i, ++position) {
                const int   note    = tune[(position / step) % 16];
                const float seconds = static_cast<float>(position % step) / 48000.0f;
                const float pluck   = std::exp(-seconds * 14.0f);
                const float sweep   = 0.5f - 0.5f * std::cos(6.2831853f * static_cast<float>(position % phrase) / phrase);

                pitch[i]  = 440.0f * std::exp2(static_cast<float>(note - 69) / 12.0f) / 24000.0f;
                cutoff[i] = (120.0f + (400.0f + 4000.0f * sweep) * pluck) / 24000.0f;
            }

            const catenae::span<float> sound{out, n * 2};
            synth.process(memory, sound, sound,
                          catenae::control<voice, catenae::unit::frequency>(catenae::span<const float>{pitch.data(), n}),
                          catenae::control<filter_t, catenae::unit::frequency>(catenae::span<const float>{cutoff.data(), n}));
            out += n * 2;
            frames -= n;
        }
    }

  private:
    static constexpr int         tune[16] = {33, 33, 45, 33, 36, 33, 45, 48, 33, 33, 45, 33, 31, 31, 43, 38};
    static constexpr std::size_t step     = 48000 / 8;
    static constexpr std::size_t phrase   = 4 * 16 * step;

    decltype(make_synth())              synth = make_synth();
    catenae::memory_of<decltype(synth)> memory{};
    std::size_t                         position = 0;
    std::array<float, 512>              pitch{};
    std::array<float, 512>              cutoff{};
};
