// Copyright 2026 Timothy Place
#ifndef GRIN_TUTORIAL_TONE_H
#define GRIN_TUTORIAL_TONE_H

#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>

namespace synth {
    inline constexpr unsigned rate = 48000;
    using samples                  = std::array<std::int16_t, rate>;

    // Offline mono oscillator. Fade both file edges over five milliseconds.
    inline std::int16_t sample(unsigned frame, float hz, float gain) {
        constexpr double tau      = 6.283185307179586;
        const auto       edge     = frame < rate / 2 ? frame : rate - 1U - frame;
        const double     envelope = edge < 240 ? static_cast<double>(edge) / 240.0 : 1.0;
        const double     phase    = tau * static_cast<double>(hz) * frame / rate;
        return static_cast<std::int16_t>(std::sin(phase) * 8192.0 * envelope * static_cast<double>(gain));
    }

    inline void little(std::ostream& file, std::uint32_t number, unsigned width) {
        for (unsigned i = 0; i < width; ++i) {
            file.put(static_cast<char>(number & 255U));
            number >>= 8U;
        }
    }

    inline bool write_wave(const char* filename, const samples& audio) {
        std::ofstream file(filename, std::ios::binary);
        if (!file) {
            return false;
        }
        file.write("RIFF", 4);
        little(file, 36 + 2 * rate, 4);
        file.write("WAVEfmt ", 8);
        little(file, 16, 4);
        little(file, 1, 2);
        little(file, 1, 2);
        little(file, rate, 4);
        little(file, 2 * rate, 4);
        little(file, 2, 2);
        little(file, 16, 2);
        file.write("data", 4);
        little(file, 2 * rate, 4);
        for (const auto value : audio) {
            little(file, static_cast<std::uint16_t>(value), 2);
        }
        file.close();
        return !file.fail();
    }
} // namespace synth

#endif
