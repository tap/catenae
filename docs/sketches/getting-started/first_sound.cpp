// Step 1: a saw through a resonant low-pass, four seconds of it, written to first_sound.wav.

#include <catenae/catenae.h>

#include <vector>

#include "wav.h"

int main() {
    const double rate = 48000.0;

    auto lowpass = catenae::svf<float, 2, 1>::from_spec(
        catenae::svf_spec<float>{}.with_response(catenae::svf_response::lowpass).with_frequency(700.0 / rate).with_q(4.0));
    if (!lowpass) {
        return 1;
    }

    auto synth = catenae::emit{catenae::oscillator<float, 2>{55.0 / rate, 0.25f}} | *lowpass;

    catenae::memory_of<decltype(synth)> memory{};
    synth.reset(memory.state);

    std::vector<float> sound(4 * 48000 * 2);
    synth.process(memory, sound, sound);

    return write_wav("first_sound.wav", sound, 48000, 2) ? 0 : 1;
}
