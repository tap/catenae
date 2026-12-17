/// @file measure.cpp
/// Throwaway (docs/sketches/midi): what docs/design/midi.md quotes that is not a count.
///
/// clock   for each counter and rate, how far past a buffer's start the producer's multiply alone
///         gives the frame exactly, and whether the corrected conversion is exact over 2^32 ticks
/// bytes   the most bytes, and so packets, a UART at 31,250 baud completes in one buffer
/// sizes   the bytes of each piece's state
//
// Copyright 2026 Timothy Place

#include <cinttypes>
#include <cstdio>

#include "midi_sketch.h"

namespace {

void clock_reach(const char* what, std::uint32_t numerator, std::uint32_t denominator) {
    const sketch::frame_clock_design d = sketch::frame_clock_design::from_spec({numerator, denominator, 64u}).value();
    const sketch::frame_clock        clock{d};
    // A wrong frame can only come where the exact quotient is just below a whole number: at the last
    // tick of each frame. The first such tick the multiply alone converts wrong bounds its reach;
    // the clock's frames_since, with its correction, is checked at every frame's last tick and first
    // over the counter's 2^32 ticks.
    std::uint64_t first_wrong = 0;
    bool          exact       = true;
    for (std::uint64_t k = 1; k < (1ull << 32); ++k) {
        const std::uint64_t last_tick = (k * numerator + denominator - 1u) / denominator - 1u; // ceil(k n / d) - 1
        if (last_tick + 1u >= (1ull << 32)) {
            break;
        }
        const std::uint64_t got = (last_tick * d.frames_per_tick_q32) >> 32;
        if (got != k - 1u && first_wrong == 0) {
            first_wrong = last_tick;
        }
        exact = exact && clock.frames_since(static_cast<std::uint32_t>(last_tick)) == k - 1u &&
                clock.frames_since(static_cast<std::uint32_t>(last_tick + 1u)) == k;
    }
    const double frames = static_cast<double>(first_wrong) * denominator / numerator;
    std::printf("clock %-22s the multiply alone exact to %" PRIu64 " ticks (%.0f frames, %.0f buffers of 64); "
                "corrected, exact over 2^32 ticks: %s\n",
                what, first_wrong, frames, frames / 64.0, exact ? "yes" : "NO");
}

void bytes_per_buffer(std::uint32_t frames, std::uint32_t rate) {
    // A byte is 320 us; in a window of frames / rate seconds at most floor(window / 320 us) + 1 bytes
    // end, the first at the window's start.
    const std::uint64_t window_ns = 1000000000ull * frames / rate;
    const std::uint64_t most      = window_ns / 320000ull + 1u;
    std::printf("bytes %4" PRIu32 " frames at %6" PRIu32 " Hz: %.3f ms, at most %" PRIu64 " bytes end in it\n", frames, rate,
                static_cast<double>(window_ns) / 1e6, most);
}

} // namespace

int main() {
    clock_reach("25 MHz at 48 kHz", 3125u, 6u);
    clock_reach("25 MHz at 44.1 kHz", 250000u, 441u);
    clock_reach("150 MHz at 48 kHz", 3125u, 1u);
    clock_reach("168 MHz at 44.1 kHz", 560000u, 147u);
    clock_reach("480 MHz at 48 kHz", 10000u, 1u);
    clock_reach("1 MHz timer at 48 kHz", 125u, 6u);
    for (const std::uint32_t rate : {44100u, 48000u, 96000u}) {
        for (const std::uint32_t frames : {32u, 64u, 128u, 256u, 512u}) {
            bytes_per_buffer(frames, rate);
        }
    }
    std::printf("sizes parser %zu, translator %zu, clock %zu, a slot %zu, a queue of 8 %zu, of 32 %zu bytes\n",
                sizeof(sketch::byte_parser_state), sizeof(sketch::translator_state), sizeof(sketch::frame_clock_state),
                sizeof(sketch::stamped), sizeof(sketch::midi_queue<8>::state), sizeof(sketch::midi_queue<32>::state));
    return 0;
}
