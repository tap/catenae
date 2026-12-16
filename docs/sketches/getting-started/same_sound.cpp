// A check, not a step: the bassline made in callbacks of odd sizes is step 2's file, bit for bit.

#include <cstdio>
#include <cstring>
#include <vector>

#include "bassline.h"

int main() {
    bassline           song;
    std::vector<float> sound(8 * 48000 * 2);
    const std::size_t  sizes[] = {256, 1, 480, 63, 512, 1024, 7};
    std::size_t        done    = 0;
    for (std::size_t call = 0; done < sound.size() / 2; ++call) {
        const std::size_t n = std::min(sizes[call % 7], sound.size() / 2 - done);
        song.render(sound.data() + done * 2, n);
        done += n;
    }

    std::vector<float> file(sound.size());
    std::FILE*         wav = std::fopen("bassline.wav", "rb");
    if (wav == nullptr || std::fseek(wav, 44, SEEK_SET) != 0
        || std::fread(file.data(), sizeof(float), file.size(), wav) != file.size()) {
        std::puts("bassline.wav is missing or short: run ./bassline first");
        return 1;
    }
    const bool same = std::memcmp(file.data(), sound.data(), sound.size() * sizeof(float)) == 0;
    std::puts(same ? "the same bits" : "DIFFERENT");
    return same ? 0 : 1;
}
