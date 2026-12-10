/// @file oscillator_main.cpp
/// The workloads docs/design/oscillator.md counts, one a binary, chosen at compile time as the
/// ratchet's are (bench/icount/generators_main.cpp): 200 calls of 64 frames, each call between
/// tools/probe/call_marker.h's markers, so the counting plugin's total over its calls is the
/// figure. Throwaway.
//
// Copyright 2026 Timothy Place
//
// Every workload is float, at an amplitude of 0.5, and stereo unless it says otherwise; a
// frequency is of a rate of 48 kHz; a generator's generate() is called bare unless the workload
// is a chain. A design is a constant the compiler sees, as a chain's is in the library's
// examples, except in the workloads named _rt, whose design is made at run time from values the
// compiler cannot see, as a voice that sets its frequency for each note is. OS_KIND:
//
//    1  tone_chain        the library's tone<float, 2> at 440 Hz, as emit{} in a chain, in place
//    2  tone              the same, its generate() called bare
//    3  saw_free          the two-point oscillator, a saw at 440 Hz
//    4  pulse_free        a pulse of width 0.3
//    5  triangle_free     a triangle
//    6  sine_free         its sine
//    7  saw_free_high     a saw at 7040 Hz: an edge every 6.8 frames
//    8  saw_free_chain    kind 3 as emit{} in a chain, in place
//    9  saw_fm            a saw with a frequency control: 440 Hz moved 220 Hz either way at 110 Hz
//   10  saw_fm_still      the same type, its control never moving
//   11  sine_fm           the sine with the control of kind 9
//   12  saw_sync          a saw at 1043 Hz synced to a phasor's phase at 440 Hz
//   13  saw_fm_sync       the same with the control of kind 9 about 1043 Hz as well
//   14  phasor            a phasor at 440 Hz: one channel, a control's
//   15  phasor_fm         with the control of kind 9
//   16  saw4_free         the four-point oscillator, a saw at 440 Hz
//   17  saw4_free_high    at 7040 Hz
//   18  saw4_fm           with the control of kind 9
//   19  saw_x2_down2      emit{saw at 440 Hz of 96 kHz} | down2<float, 2>: 128 frames in, 64 out
//   20  saw_x2_iir_down2  the same into iir_down2<float, 2>
//   21  saw_only_rt       kind 28 with the shape fixed in the type: an image with no other shape
//   22  sine_only_rt      kind 31 the same way
//   23  saw_free_mono     kind 3 on one channel
//   24  triangle_fm       a triangle with the control of kind 9
//   25  pulse_sync        kind 12 with a pulse of width 0.3
//   26  pulse_free_high   a pulse of width 0.3 at 7040 Hz: two edges a cycle
//   27  tone_rt           kind 2, its design made at run time
//   28  saw_free_rt       kind 3 the same way
//   29  pulse_free_rt     kind 4
//   30  triangle_free_rt  kind 5
//   31  sine_free_rt      kind 6
//   32  saw_fm_rt         kind 9
//   33  saw_sync_rt       kind 12
//   34  saw_fm_sync_rt    kind 13
//   35  saw_fm_rounded    kind 9 with the control rounded to the nearest increment (SKETCH_ROUND_CONTROL)
//   36  saw4_free_rt      kind 16, its design made at run time
//   37  saw_free_high_rt  kind 7
//   38  saw4_free_high_rt kind 17
//   39  saw_loops_rt      kind 28, the loop chosen by shape once a call (carries::any_loops)
//   40  pulse_loops_rt    kind 29 the same way
//   41  saw_loops_high_rt kind 37 the same way
//   42  saw_fm_loops_rt   kind 32 the same way
//   43  triangle_free_high      a triangle at 7040 Hz: two edges a cycle (the audit's finding 4)
//   44  saw_sync_loops_rt       kind 33, the loop chosen by shape once a call (the audit's finding 7)
//   45  saw_fm_sync_loops_rt    kind 34 the same way
//   46  pulse_free_high_rt      kind 26, its design made at run time
//   47  triangle_free_high_rt   kind 43 the same way

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "call_marker.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/emit.h"
#include "catenae/iir_halfband.h"
#include "catenae/resample.h"
#include "catenae/tone.h"
#include "oscillator_sketch.h"

#ifndef OS_KIND
#error "OS_KIND"
#endif

namespace {

constexpr int           k_calls     = 200;
constexpr std::size_t   k_frames    = 64;
constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
constexpr std::uint64_t k_fnv_prime = 1099511628211ull;
constexpr double        k_rate      = 48000.0;
constexpr float         k_amplitude = 0.5f;

using sketch::carries;
using control = sketch::oscillator_control;
using shape   = sketch::oscillator_shape;

constexpr sketch::oscillator_design<float> design_at(shape form, double hz, double rate = k_rate) noexcept {
    sketch::oscillator_design<float> d;
    d.shape     = form;
    d.frequency = hz / rate;
    d.amplitude = k_amplitude;
    d.width     = 0.3;
    return d;
}

template <typename V>
void mix_in(std::uint64_t& hash, const V& v) noexcept {
    std::uint64_t bits = 0;
    std::memcpy(&bits, &v, sizeof v);
    hash ^= bits;
    hash *= k_fnv_prime;
}

#define OS_CHAIN (OS_KIND == 1 || OS_KIND == 8 || OS_KIND == 19 || OS_KIND == 20)
#define OS_TWICE (OS_KIND == 19 || OS_KIND == 20)
#define OS_FREQUENCY                                                                                                   \
    (OS_KIND == 9 || OS_KIND == 10 || OS_KIND == 11 || OS_KIND == 13 || OS_KIND == 15 || OS_KIND == 18 || OS_KIND == 24 || \
     OS_KIND == 32 || OS_KIND == 34 || OS_KIND == 35 || OS_KIND == 42 || OS_KIND == 45)
#define OS_SYNC (OS_KIND == 12 || OS_KIND == 13 || OS_KIND == 25 || OS_KIND == 33 || OS_KIND == 34 || OS_KIND == 44 || OS_KIND == 45)
#define OS_BOTH (OS_KIND == 13 || OS_KIND == 34 || OS_KIND == 45)
#define OS_RUNTIME                                                                                                     \
    (OS_KIND == 21 || OS_KIND == 22 || (OS_KIND >= 27 && OS_KIND <= 34) || (OS_KIND >= 36 && OS_KIND <= 42) ||       \
     (OS_KIND >= 44 && OS_KIND <= 47))
#define OS_MONO (OS_KIND == 23 || OS_KIND == 14 || OS_KIND == 15)

#if OS_MONO
constexpr std::size_t k_ch = 1;
#else
constexpr std::size_t k_ch = 2;
#endif

// --- What runs: a chain, or a generator's type with its shape and its frequency ------------------
#if OS_KIND == 1
constexpr auto k_path = catenae::chain(catenae::emit{catenae::tone<float, 2>{440.0 / k_rate, k_amplitude}});
#elif OS_KIND == 8
constexpr auto k_path = catenae::chain(catenae::emit{sketch::oscillator<float, 2>{design_at(shape::saw, 440.0)}});
#elif OS_KIND == 19
constexpr auto k_path =
    catenae::emit{sketch::oscillator<float, 2>{design_at(shape::saw, 440.0, 2.0 * k_rate)}} | catenae::down2<float, 2>{};
#elif OS_KIND == 20
constexpr auto k_path =
    catenae::emit{sketch::oscillator<float, 2>{design_at(shape::saw, 440.0, 2.0 * k_rate)}} | catenae::iir_down2<float, 2>{};
#elif OS_KIND == 2 || OS_KIND == 27
#define OS_TONE 1
using generator = catenae::tone<float, 2>;
#elif OS_KIND == 14
#define OS_PHASOR 1
using generator = sketch::phasor<float>;
#elif OS_KIND == 15
#define OS_PHASOR 1
using generator = sketch::phasor<float, sketch::phasor_control::frequency>;
#elif OS_KIND == 3 || OS_KIND == 23 || OS_KIND == 28
using generator = sketch::oscillator<float, k_ch>;
constexpr shape  k_shape = shape::saw;
constexpr double k_hz    = 440.0;
#elif OS_KIND == 4 || OS_KIND == 29
using generator = sketch::oscillator<float, 2>;
constexpr shape  k_shape = shape::pulse;
constexpr double k_hz    = 440.0;
#elif OS_KIND == 5 || OS_KIND == 30
using generator = sketch::oscillator<float, 2>;
constexpr shape  k_shape = shape::triangle;
constexpr double k_hz    = 440.0;
#elif OS_KIND == 6 || OS_KIND == 31
using generator = sketch::oscillator<float, 2>;
constexpr shape  k_shape = shape::sine;
constexpr double k_hz    = 440.0;
#elif OS_KIND == 7 || OS_KIND == 37
using generator = sketch::oscillator<float, 2>;
constexpr shape  k_shape = shape::saw;
constexpr double k_hz    = 7040.0;
#elif OS_KIND == 26 || OS_KIND == 46
using generator = sketch::oscillator<float, 2>;
constexpr shape  k_shape = shape::pulse;
constexpr double k_hz    = 7040.0;
#elif OS_KIND == 43 || OS_KIND == 47
using generator = sketch::oscillator<float, 2>;
constexpr shape  k_shape = shape::triangle;
constexpr double k_hz    = 7040.0;
#elif OS_KIND == 9 || OS_KIND == 10 || OS_KIND == 32 || OS_KIND == 35
using generator = sketch::oscillator<float, 2, control::frequency>;
constexpr shape  k_shape = shape::saw;
constexpr double k_hz    = 440.0;
#elif OS_KIND == 24
using generator = sketch::oscillator<float, 2, control::frequency>;
constexpr shape  k_shape = shape::triangle;
constexpr double k_hz    = 440.0;
#elif OS_KIND == 11
using generator = sketch::oscillator<float, 2, control::frequency>;
constexpr shape  k_shape = shape::sine;
constexpr double k_hz    = 440.0;
#elif OS_KIND == 12 || OS_KIND == 33
using generator = sketch::oscillator<float, 2, control::sync>;
constexpr shape  k_shape = shape::saw;
constexpr double k_hz    = 1043.0;
#elif OS_KIND == 25
using generator = sketch::oscillator<float, 2, control::sync>;
constexpr shape  k_shape = shape::pulse;
constexpr double k_hz    = 1043.0;
#elif OS_KIND == 13 || OS_KIND == 34
using generator = sketch::oscillator<float, 2, control::frequency | control::sync>;
constexpr shape  k_shape = shape::saw;
constexpr double k_hz    = 1043.0;
#elif OS_KIND == 16 || OS_KIND == 36
using generator = sketch::oscillator4<float, 2>;
constexpr shape  k_shape = shape::saw;
constexpr double k_hz    = 440.0;
#elif OS_KIND == 17 || OS_KIND == 38
using generator = sketch::oscillator4<float, 2>;
constexpr shape  k_shape = shape::saw;
constexpr double k_hz    = 7040.0;
#elif OS_KIND == 18
using generator = sketch::oscillator4<float, 2, control::frequency>;
constexpr shape  k_shape = shape::saw;
constexpr double k_hz    = 440.0;
#elif OS_KIND == 21
using generator = sketch::oscillator<float, 2, control::none, carries::saw>;
constexpr shape  k_shape = shape::saw;
constexpr double k_hz    = 440.0;
#elif OS_KIND == 22
using generator = sketch::oscillator<float, 2, control::none, carries::sine>;
constexpr shape  k_shape = shape::sine;
constexpr double k_hz    = 440.0;
#elif OS_KIND == 39
using generator = sketch::oscillator<float, 2, control::none, carries::any_loops>;
constexpr shape  k_shape = shape::saw;
constexpr double k_hz    = 440.0;
#elif OS_KIND == 40
using generator = sketch::oscillator<float, 2, control::none, carries::any_loops>;
constexpr shape  k_shape = shape::pulse;
constexpr double k_hz    = 440.0;
#elif OS_KIND == 41
using generator = sketch::oscillator<float, 2, control::none, carries::any_loops>;
constexpr shape  k_shape = shape::saw;
constexpr double k_hz    = 7040.0;
#elif OS_KIND == 42
using generator = sketch::oscillator<float, 2, control::frequency, carries::any_loops>;
constexpr shape  k_shape = shape::saw;
constexpr double k_hz    = 440.0;
#elif OS_KIND == 44
using generator = sketch::oscillator<float, 2, control::sync, carries::any_loops>;
constexpr shape  k_shape = shape::saw;
constexpr double k_hz    = 1043.0;
#elif OS_KIND == 45
using generator = sketch::oscillator<float, 2, control::frequency | control::sync, carries::any_loops>;
constexpr shape  k_shape = shape::saw;
constexpr double k_hz    = 1043.0;
#else
#error "OS_KIND: see the list above"
#endif

#if OS_CHAIN
using path_t = decltype(k_path);
CATENAE_CONSTINIT catenae::memory_of<path_t> s_memory{};
#else
// The generator: a constant, or one whose design main() sets from what the compiler cannot see.
#if defined(OS_TONE)
#define OS_MADE generator{440.0 / k_rate, k_amplitude}
#elif defined(OS_PHASOR)
#define OS_MADE generator{440.0 / k_rate}
#else
#define OS_MADE generator{design_at(k_shape, k_hz)}
#endif
#if OS_RUNTIME
generator       s_generator = OS_MADE;
volatile double g_hz        = 0.0;
volatile int    g_shape     = 0;
#else
constexpr generator s_generator = OS_MADE;
#endif
CATENAE_CONSTINIT generator::state s_state{};
#endif

#if OS_TWICE
CATENAE_CONSTINIT std::array<float, 2 * k_frames * k_ch> s_in{};
#endif
CATENAE_CONSTINIT std::array<float, k_frames * k_ch> s_out{};

#if OS_FREQUENCY
// The frequency control, a fraction of Nyquist: a centre and a sine about it, made outside the count.
constexpr catenae::tone<float, 1> k_modulator{110.0 / k_rate, 1.0f};
CATENAE_CONSTINIT catenae::tone<float, 1>::state s_modulator{};
CATENAE_CONSTINIT std::array<float, k_frames> s_frequency{};

void fill_frequency() noexcept {
#if OS_BOTH
    constexpr float centre = static_cast<float>(2.0 * 1043.0 / k_rate);
#else
    constexpr float centre = static_cast<float>(2.0 * 440.0 / k_rate);
#endif
#if OS_KIND == 10
    constexpr float depth = 0.0f;
#else
    constexpr float depth = static_cast<float>(2.0 * 220.0 / k_rate);
#endif
    k_modulator.generate(s_modulator, catenae::span<float>(s_frequency));
    for (float& v : s_frequency) {
        v = centre + depth * v;
    }
}
#endif

#if OS_SYNC
// The sync source's phase, a phasor's at 440 Hz, made outside the count.
constexpr sketch::phasor<float> k_source{440.0 / k_rate};
CATENAE_CONSTINIT sketch::phasor<float>::state s_source{};
CATENAE_CONSTINIT std::array<float, k_frames> s_sync{};
#endif

} // namespace


int main() {
    std::uint64_t hash = k_fnv_basis;
#if OS_CHAIN
    k_path.reset(s_memory.state);
#else
#if OS_RUNTIME
#if defined(OS_TONE)
    g_hz = 440.0;
    s_generator.set_design(catenae::tone_design<float>{g_hz / k_rate, k_amplitude, 0.0});
#else
    g_hz    = k_hz;
    g_shape = static_cast<int>(k_shape);
    s_generator.set_design(design_at(static_cast<shape>(static_cast<int>(g_shape)), g_hz));
#endif
#endif
    s_generator.reset(s_state);
#endif
#if OS_FREQUENCY
    k_modulator.reset(s_modulator);
#endif
#if OS_SYNC
    k_source.reset(s_source);
#endif
    for (int call = 0; call < k_calls; ++call) {
#if OS_FREQUENCY
        fill_frequency();
#endif
#if OS_SYNC
        k_source.generate(s_source, catenae::span<float>(s_sync));
#endif
        catenae_call_begin();
#if OS_TWICE
        const std::size_t made = k_path.process(s_memory, s_in, s_out);
#elif OS_CHAIN
        k_path.process(s_memory, s_out, s_out);
#elif OS_BOTH
        s_generator.generate(s_state, catenae::span<float>(s_out), catenae::span<const float>(s_frequency),
                             catenae::span<const float>(s_sync));
#elif OS_FREQUENCY
        s_generator.generate(s_state, catenae::span<float>(s_out), catenae::span<const float>(s_frequency));
#elif OS_SYNC
        s_generator.generate(s_state, catenae::span<float>(s_out), catenae::span<const float>(s_sync));
#else
        s_generator.generate(s_state, catenae::span<float>(s_out));
#endif
        catenae_call_end();
#if OS_TWICE
        if (made != k_frames) {
            return 1;
        }
#endif
        mix_in(hash, s_out[0]);
        mix_in(hash, s_out[s_out.size() - 1]);
    }
    const auto high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08" PRIx32 "%08" PRIx32 "\n", high, low);
    return 0;
}
