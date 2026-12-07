// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/fixed-ramp, R12): one section of saturating_cost.cpp, chosen by -DF=,
// run 10,000 times over noise at half scale through a +6 dB peak of Q 2 at 0.05 (q15's rows of
// biquad_design::make()), recursing on its own output. The difference of two images' counts under
// QEMU's counting plugin is what the section adds per call over one that returns its input.
// Not library code.
#include <cstdint>
#include <cstdio>
using j15 = std::int32_t;
using j31 = std::int64_t;
extern "C" j15 wrap15(const j15*, const std::int32_t*);
extern "C" j15 sat15(const j15*, const std::int32_t*);
extern "C" j31 wrap31(const j31*, const std::int32_t*);
extern "C" j31 sat31(const j31*, const std::int32_t*);
extern "C" j15 sat15e(const j15*, const std::int32_t*);
extern "C" j31 sat31e(const j31*, const std::int32_t*);
extern "C" __attribute__((noinline)) j15 none15(const j15* v, const std::int32_t*) { return v[0]; }
extern "C" __attribute__((noinline)) j31 none31(const j31* v, const std::int32_t*) { return v[0]; }
#ifndef JOINT
#define JOINT j15
#define SHIFT 14
#endif
int main() {
    static const std::int32_t c[5] = {1129157703, -1936469288, 906966602, 1936469288, -962382481};
    JOINT        v[5] = {0, 0, 0, 0, 0};
    std::uint32_t seed = 1;
    std::uint64_t sum  = 0;
    for (int i = 0; i < 10000; ++i) {
        seed = seed * 1664525u + 1013904223u;
        const auto x = static_cast<std::int16_t>(static_cast<std::int32_t>(seed) >> 17); // half scale
        v[2] = v[1];
        v[1] = v[0];
        v[0] = static_cast<JOINT>(static_cast<JOINT>(x) * (static_cast<JOINT>(1) << SHIFT));
        const JOINT y = F(v, c);
        v[4] = v[3];
        v[3] = y;
        sum += static_cast<std::uint64_t>(y);
    }
    std::printf("checksum %08lx\n", static_cast<unsigned long>(sum ^ (sum >> 32)));
    return 0;
}
