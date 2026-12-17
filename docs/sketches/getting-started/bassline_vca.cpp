// The bassline with a stage of the reader's own after the filter, vca.h: every note now stops
// before the next begins. Written to bassline_vca.wav.

#include <catenae/catenae.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "vca.h"
#include "wav.h"

struct voice; // what the chain finds the oscillator by

int main() {
    const double rate    = 48000.0;
    const float  nyquist = 24000.0f;

    using saw_t    = catenae::oscillator<float, 2, catenae::oscillator_control::frequency>;
    using filter_t = catenae::svf<float, 2, 1, catenae::svf_control::frequency>;

    auto lowpass = filter_t::from_spec(
        catenae::svf_spec<float>{}.with_response(catenae::svf_response::lowpass).with_frequency(400.0 / rate).with_q(5.0),
        catenae::svf_control_range<float>{}.with_lowest_frequency(60.0 / rate).with_highest_frequency(6000.0 / rate));
    if (!lowpass) {
        return 1;
    }

    auto synth = catenae::name<voice>(catenae::emit{saw_t{catenae::oscillator_design<float>{}.with_amplitude(0.25f)}})
                 | *lowpass | vca<2>{};

    catenae::memory_of<decltype(synth)> memory{};
    synth.reset(memory.state);

    // Sixteen sixteenth-notes at 120 beats a minute, as MIDI note numbers, played four times.
    const int         tune[16] = {33, 33, 45, 33, 36, 33, 45, 48, 33, 33, 45, 33, 31, 31, 43, 38};
    const std::size_t step     = 48000 / 8;
    const std::size_t frames   = 4 * 16 * step;

    std::vector<float> pitch(frames);
    std::vector<float> cutoff(frames);
    std::vector<float> level(frames);
    for (std::size_t i = 0; i < frames; ++i) {
        const int   note    = tune[(i / step) % 16];
        const float seconds = static_cast<float>(i % step) / 48000.0f; // into this note
        const float pluck   = std::exp(-seconds * 14.0f);              // 1 at the note's start, falling
        const float sweep   = 0.5f - 0.5f * std::cos(6.2831853f * static_cast<float>(i) / static_cast<float>(frames));

        pitch[i]  = 440.0f * std::exp2(static_cast<float>(note - 69) / 12.0f) / nyquist;
        cutoff[i] = (120.0f + (400.0f + 4000.0f * sweep) * pluck) / nyquist;
        // Up in 2 ms, held, and down over the 30 ms before 100 ms: a gap of 25 ms between notes.
        level[i] = std::min(1.0f, seconds / 0.002f) * std::clamp((0.100f - seconds) / 0.030f, 0.0f, 1.0f);
    }

    std::vector<float> sound(frames * 2);
    const std::size_t  written = synth.process(memory, sound, sound, catenae::control<voice, catenae::unit::frequency>(pitch),
                                               catenae::control<filter_t, catenae::unit::frequency>(cutoff),
                                               catenae::control<vca<2>, catenae::unit::level>(level));

    return written == frames && write_wav("bassline_vca.wav", sound, 48000, 2) ? 0 : 1;
}
