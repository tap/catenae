// Writes interleaved float samples as a WAV file any player opens.
#pragma once

#include <cstdint>
#include <cstdio>
#include <vector>

inline bool write_wav(const char* path, const std::vector<float>& samples, std::uint32_t rate, std::uint16_t channels) {
    std::FILE* file = std::fopen(path, "wb");
    if (file == nullptr) {
        return false;
    }
    const auto bytes = static_cast<std::uint32_t>(samples.size() * sizeof(float));
    const auto u32   = [file](std::uint32_t v) { std::fwrite(&v, 4, 1, file); };
    const auto u16   = [file](std::uint16_t v) { std::fwrite(&v, 2, 1, file); };
    std::fputs("RIFF", file), u32(36 + bytes), std::fputs("WAVEfmt ", file), u32(16);
    u16(3), u16(channels), u32(rate), u32(rate * channels * 4), u16(static_cast<std::uint16_t>(channels * 4)), u16(32);
    std::fputs("data", file), u32(bytes);
    std::fwrite(samples.data(), sizeof(float), samples.size(), file);
    return std::fclose(file) == 0;
}
