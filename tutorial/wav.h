/// @file wav.h
/// @brief Writes interleaved `float` samples as a WAV file, which any player opens.
//
// Copyright 2026 Timothy Place
//
// Not part of catenae: the tutorial's own, the least a program needs to be heard. A WAV file of
// 32-bit floats is a header of 44 bytes and the samples as they are in memory.

#ifndef CATENAE_TUTORIAL_WAV_H
#define CATENAE_TUTORIAL_WAV_H

#include <cstdint>
#include <fstream>
#include <vector>

/// Writes `samples`, `channels` to a frame at `rate` frames a second, to the file at `path`, and
/// says whether it could.
inline bool write_wav(const char* path, const std::vector<float>& samples, std::uint32_t rate, std::uint16_t channels) {
    std::ofstream file(path, std::ios::binary);
    const auto    u32   = [&file](std::uint32_t v) { file.write(reinterpret_cast<const char*>(&v), 4); };
    const auto    u16   = [&file](std::uint16_t v) { file.write(reinterpret_cast<const char*>(&v), 2); };
    const auto    bytes = static_cast<std::uint32_t>(samples.size() * sizeof(float));
    file.write("RIFF", 4);
    u32(36 + bytes);
    file.write("WAVEfmt ", 8);
    u32(16);
    u16(3); // the samples are floats
    u16(channels);
    u32(rate);
    u32(rate * channels * 4);
    u16(static_cast<std::uint16_t>(channels * 4));
    u16(32);
    file.write("data", 4);
    u32(bytes);
    file.write(reinterpret_cast<const char*>(samples.data()), static_cast<std::streamsize>(bytes));
    return static_cast<bool>(file);
}

#endif // CATENAE_TUTORIAL_WAV_H
