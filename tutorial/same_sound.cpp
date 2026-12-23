/// @file same_sound.cpp
/// @brief Getting started's check, not a step: step 3's render(), called for buffers of 256, 1,
/// 480, 63, 512, 1024 and 7 frames in turn, writes bassline.wav's samples, bit for bit.
//
// Copyright 2026 Timothy Place

// ANCHOR: all
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <vector>

#include "bassline.h"
#include "flush_to_zero.h"

int main() {
    synth.reset(memory.state);
    flush_subnormals_on_this_thread();

    std::vector<float> sound(8 * 48000 * 2);
    const std::size_t  sizes[] = {256, 1, 480, 63, 512, 1024, 7};
    std::size_t        done    = 0;
    for (std::size_t call = 0; done < sound.size() / 2; ++call) {
        const std::size_t n = std::min(sizes[call % 7], sound.size() / 2 - done);
        render(sound.data() + done * 2, n);
        done += n;
    }

    // Step 2's file: a header of 44 bytes, then the samples.
    std::vector<float> file(sound.size());
    std::ifstream      wav("bassline.wav", std::ios::binary);
    wav.seekg(44);
    wav.read(reinterpret_cast<char*>(file.data()), static_cast<std::streamsize>(file.size() * sizeof(float)));
    if (!wav) {
        std::puts("bassline.wav is missing or short: run ./bassline first");
        return 1;
    }

    const bool same = std::memcmp(file.data(), sound.data(), sound.size() * sizeof(float)) == 0;
    std::puts(same ? "the same bits" : "different bits");
    return same ? 0 : 1;
}


// ANCHOR_END: all
