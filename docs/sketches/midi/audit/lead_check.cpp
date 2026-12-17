// Throwaway (docs/sketches/midi/audit): the lead's checks of the MIDI design audit's major findings,
// over the sketch's header as it was audited (as_audited/midi_sketch.h, from 7fb7268). One case a
// run, by its name; a failed check prints its code and exits with 100 + the code, so a case that a
// check stops is seen as a status.
//
//   build-midi-audit/lead_check boundary_control   play() over a control of 32 values for 64 frames
//   build-midi-audit/lead_check boundary_frames    play() over 129 values of a stereo input
//   build-midi-audit/lead_check process_control    the same control through process(): code 10
//   build-midi-audit/lead_check stereo_key         a keyed compressor, a stereo key, a packet at frame 10
//   build-midi-audit/lead_check wrap               the clock's count of buffers wrapping to 0
//   build-midi-audit/lead_check backwards          a buffer begun late: two stamps that fall, and play()
//   build-midi-audit/lead_check fine               an RPN, then a CC 38 alone
//   build-midi-audit/lead_check held               an NRPN by CC 6 alone, three values
//   build-midi-audit/lead_check twice              the input group of the oscillator example's chains
//                                                  at twice the rate, which play() refuses above 1
//
// Copyright 2026 Timothy Place

#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "catenae/compressor.h"
#include "catenae/gain.h"
#include "ducking.h"
#include "lfo_sweep.h"
#include "midi_sketch.h"
#include "voice.h"

CATENAE_BEGIN_NAMESPACE
void check_failed(check code) noexcept {
    std::printf("check_failed: code %d\n", static_cast<int>(code));
    std::fflush(stdout);
    std::exit(100 + static_cast<int>(code));
}
CATENAE_END_NAMESPACE

namespace {

using voice_t = decltype(catenae::gain<float, 2>{catenae::gain_design<float>{1.0f, 32}} | example::lfo_filter);

constexpr std::uint32_t k_cap = 16;

sketch::packet cc_packet() {
    return sketch::packet{{0x40B00000u | (74u << 8), 0x80000000u, 0u, 0u}};
}

struct counts {
    std::vector<std::size_t> frames;
};

int boundary(bool frames_case, bool through_process) {
    voice_t                            chain = catenae::gain<float, 2>{catenae::gain_design<float>{1.0f, 32}} | example::lfo_filter;
    static catenae::memory_of<voice_t> m{};
    chain.reset(m.state);
    std::vector<float> in(frames_case ? 129 : 128, 0.1f);
    std::vector<float> out(128);
    std::vector<float> cutoff(frames_case ? 64 : 32, 0.1f);
    if (through_process) {
        static_cast<void>(chain.process(m, catenae::span<const float>(in), catenae::span<float>(out),
                                        catenae::control<example::lfo_filter_t, catenae::unit::frequency>(
                                            catenae::span<const float>(cutoff))));
        std::printf("process returned: no check\n");
        return 0;
    }
    const sketch::frame_clock                  clock{sketch::make_frame_clock(2u, 1u, 64u)};
    static sketch::frame_clock_state           cst{};
    static sketch::midi_queue<k_cap>::state    q0{};
    sketch::sources<k_cap, 1>                  src{&clock, &cst, {&q0}, 0u};
    const std::size_t n = sketch::play(chain, m.state, m.workspace, catenae::span<const float>(in), catenae::span<float>(out),
                                       src, 0u, [](const sketch::packet&, std::size_t) {},
                                       catenae::control<example::lfo_filter_t, catenae::unit::frequency>(
                                           catenae::span<const float>(cutoff)));
    std::printf("play over %zu input values and a control of %zu values returned %zu frames: no check\n", in.size(),
                cutoff.size(), n);
    return 0;
}

int stereo_key() {
    using ducker_t = catenae::compressor<float, 2, catenae::detect::key<2>>;
    auto                                chain = catenae::chain(ducker_t{example::duck_design});
    using chain_t                       = decltype(chain);
    static catenae::memory_of<chain_t>  m{};
    chain.reset(m.state);
    std::vector<float> in(128, 0.1f), out(128), key(128, 0.2f); // 64 frames, a key of two channels
    const sketch::frame_clock               clock{sketch::make_frame_clock(2u, 1u, 64u)};
    static sketch::frame_clock_state        cst{};
    static sketch::midi_queue<k_cap>::state q0{};
    const sketch::midi_queue<k_cap>         q{};
    sketch::sources<k_cap, 1>               src{&clock, &cst, {&q0}, 0u};
    clock.begin(cst, 0u);
    clock.end(cst, 64u);
    q.push(q0, sketch::stamped{cc_packet(), 10u}); // applied at 74, frame 10 of the next call
    const std::size_t n = sketch::play(chain, m.state, m.workspace, catenae::span<const float>(in), catenae::span<float>(out),
                                       src, 128u, [](const sketch::packet&, std::size_t f) { std::printf("handler at %zu\n", f); },
                                       catenae::key<ducker_t>(catenae::span<const float>(key)));
    std::printf("play with a stereo key of %zu values returned %zu frames\n", key.size(), n);
    return 0;
}

int wrap() {
    const sketch::frame_clock clock{sketch::make_frame_clock(3125u, 6u, 64u)};
    sketch::frame_clock_state st{};
    st.published  = 0xFFFFFFFFu; // 2^32 - 1 buffers published
    st.next_frame = 0x12345640u;
    const std::uint32_t first = clock.begin(st, 1000000u);
    const std::uint32_t s     = clock.stamp(st, 1000000u + 5209u); // 10 frames in
    std::printf("after 2^32 buffers: published %" PRIu32 ", the buffer's first frame %08" PRIX32
                ", a reading 10 frames in stamped %08" PRIX32 "\n",
                st.published, first, s);
    return 0;
}

int backwards() {
    // Two ticks a frame. Buffer 0 begins at tick 0; buffer 1 should begin at tick 128 and begins at
    // 148, ten frames late. A reading at tick 140, before it began, is reckoned from buffer 0; one at
    // tick 150, after, from buffer 1.
    const sketch::frame_clock clock{sketch::make_frame_clock(2u, 1u, 64u)};
    static sketch::frame_clock_state cst{};
    static sketch::midi_queue<k_cap>::state q0{};
    const sketch::midi_queue<k_cap> q{};
    voice_t chain = catenae::gain<float, 2>{catenae::gain_design<float>{1.0f, 32}} | example::lfo_filter;
    static catenae::memory_of<voice_t> m{};
    chain.reset(m.state);
    sketch::sources<k_cap, 1> src{&clock, &cst, {&q0}, 0u};
    std::vector<float> in(128, 0.1f), out(128), cutoff(64, 0.1f);
    auto run = [&](std::uint32_t ticks) {
        sketch::play(chain, m.state, m.workspace, catenae::span<const float>(in), catenae::span<float>(out), src, ticks,
                     [](const sketch::packet&, std::size_t f) { std::printf("handler at frame %zu\n", f); },
                     catenae::control<example::lfo_filter_t, catenae::unit::frequency>(catenae::span<const float>(cutoff)));
    };
    run(0u);
    const std::uint32_t a = clock.stamp(cst, 140u);
    q.push(q0, sketch::stamped{cc_packet(), a});
    run(148u);
    const std::uint32_t b = clock.stamp(cst, 150u);
    q.push(q0, sketch::stamped{cc_packet(), b});
    std::printf("stamps: tick 140 -> %" PRIu32 ", tick 150 -> %" PRIu32 "\n", a, b);
    run(276u);
    std::printf("late %" PRIu32 "\n", src.late);
    return 0;
}

void print_translated(const std::vector<std::uint8_t>& bytes) {
    const sketch::byte_parser parser{};
    const sketch::translator  tr{};
    sketch::byte_parser_state ps{};
    sketch::translator_state  ts{};
    int                       count = 0;
    for (std::uint8_t b : bytes) {
        parser.feed(ps, b, [&](const sketch::packet& p) {
            tr.feed(ts, p, [&](const sketch::packet& o) {
                std::printf("  %08" PRIX32 " %08" PRIX32 "\n", o.words[0], o.words[1]);
                ++count;
            });
        });
    }
    std::printf("  %d packets\n", count);
}

} // namespace

int main(int argc, char** argv) {
    const char* c = argc > 1 ? argv[1] : "";
    if (std::strcmp(c, "boundary_control") == 0) return boundary(false, false);
    if (std::strcmp(c, "boundary_frames") == 0) return boundary(true, false);
    if (std::strcmp(c, "process_control") == 0) return boundary(false, true);
    if (std::strcmp(c, "stereo_key") == 0) return stereo_key();
    if (std::strcmp(c, "wrap") == 0) return wrap();
    if (std::strcmp(c, "backwards") == 0) return backwards();
    if (std::strcmp(c, "fine") == 0) {
        std::printf("RPN 0 0, CC 6 = 2, CC 38 = 0, then CC 38 = 50 alone:\n");
        print_translated({0xB0, 101, 0, 100, 0, 6, 2, 38, 0, 38, 50});
        return 0;
    }
    if (std::strcmp(c, "held") == 0) {
        std::printf("NRPN 1 8, CC 6 = 10, 20, 30, no CC 38:\n");
        print_translated({0xB0, 99, 1, 98, 8, 6, 10, 6, 20, 6, 30});
        return 0;
    }
    if (std::strcmp(c, "twice") == 0) {
        std::printf("example::twice input_group %zu, example::twice_iir input_group %zu, the voice %zu\n",
                    static_cast<std::size_t>(decltype(example::twice)::input_group),
                    static_cast<std::size_t>(decltype(example::twice_iir)::input_group),
                    static_cast<std::size_t>(voice_t::input_group));
        return 0;
    }
    std::printf("lead_check: name a case (see the file's opening comment)\n");
    return 2;
}
