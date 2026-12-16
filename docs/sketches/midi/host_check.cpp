/// @file host_check.cpp
/// Throwaway (docs/sketches/midi): the sketch's pieces checked on the host. Prints one line a
/// check and "host_check: N of N passed" at the end; exits 1 on any failure.
///
/// queue    order, full, the count of drops, the wrap of its words
/// clock    a stamp from the counter, before any buffer, before the latest buffer, across the wrap
/// parser   running status, real-time inside a message and inside SysEx, SysEx of 0 to 13 bytes,
///          a status that cuts a message, F4 and F5, F7 alone, data with no status, system common
/// scale    Min-Center-Max at its ends and its centre
/// trans    note on, velocity 0, CC, pitch bend, program change with a bank, RPN and NRPN gathered
/// play     a chain's call split at each packet against the same calls split by hand, bit for bit;
///          late packets; two queues merged by stamp; a handler writing a control from its frame
//
// Copyright 2026 Timothy Place

#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <vector>

#include "catenae/gain.h"
#include "lfo_sweep.h"
#include "midi_sketch.h"

namespace {

int s_passed = 0;
int s_failed = 0;

void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    (ok ? s_passed : s_failed) += 1;
}

std::vector<sketch::packet> parse(const std::vector<std::uint8_t>& bytes, std::uint32_t group = 0u) {
    const sketch::byte_parser    parser{{group}};
    sketch::byte_parser_state    st{};
    std::vector<sketch::packet>  out;
    for (const std::uint8_t b : bytes) {
        parser.feed(st, b, [&](const sketch::packet& p) { out.push_back(p); });
    }
    return out;
}

bool words_are(const std::vector<sketch::packet>& got, const std::vector<std::array<std::uint32_t, 2>>& want) {
    if (got.size() != want.size()) {
        return false;
    }
    for (std::size_t i = 0; i < got.size(); ++i) {
        if (got[i].words[0] != want[i][0] || got[i].words[1] != want[i][1]) {
            return false;
        }
    }
    return true;
}

void dump(const std::vector<sketch::packet>& got) {
    for (const auto& p : got) {
        std::printf("      %08" PRIX32 " %08" PRIX32 "\n", p.words[0], p.words[1]);
    }
}

void queue_checks() {
    using q_t = sketch::queue<std::uint32_t, 4>;
    const q_t      q{};
    static q_t::state st{};
    bool ok = true;
    for (std::uint32_t i = 0; i < 4; ++i) {
        ok = ok && q.push(st, i);
    }
    ok = ok && !q.push(st, 99u) && q.dropped(st) == 1u;
    for (std::uint32_t i = 0; i < 4; ++i) {
        const std::uint32_t* f = q.front(st);
        ok = ok && f != nullptr && *f == i;
        q.pop(st);
    }
    ok = ok && q.front(st) == nullptr;
    check(ok, "queue: four in order, the fifth dropped and counted, then empty");

    // The words wrap: start them near 2^32.
    static q_t::state w{};
    w.head = w.tail = 0xFFFFFFFEu;
    bool wrap = true;
    for (std::uint32_t round = 0; round < 10; ++round) {
        wrap = wrap && q.push(w, round) && q.push(w, round + 100u);
        wrap = wrap && *q.front(w) == round;
        q.pop(w);
        wrap = wrap && *q.front(w) == round + 100u;
        q.pop(w);
    }
    check(wrap && q.front(w) == nullptr, "queue: its words wrap through 2^32");
}

void clock_checks() {
    // 25 MHz at 48 kHz: 3125 ticks in 6 frames.
    const sketch::frame_clock clock{sketch::make_frame_clock(3125u, 6u, 64u)};
    sketch::frame_clock_state st{};
    check(clock.stamp(st, 12345u) == 0u, "clock: before any buffer a stamp is 0");
    clock.begin(st, 1000000u);
    clock.end(st, 64u);
    clock.begin(st, 1000000u + 33334u); // the second buffer, its 64 frames 33,333.3 ticks after
    bool exact = true;
    std::uint32_t worst_low = 0;
    for (std::uint32_t f = 0; f < 64; ++f) {
        // The tick a frame begins at, and the last tick inside it.
        const std::uint32_t t0 = 1000000u + 33334u + (f * 3125u + 5u) / 6u;
        const std::uint32_t t1 = 1000000u + 33334u + ((f + 1u) * 3125u + 5u) / 6u - 1u;
        exact = exact && clock.stamp(st, t0) == 64u + f && clock.stamp(st, t1) == 64u + f;
        worst_low = std::max(worst_low, 64u + f - clock.stamp(st, t0));
    }
    check(exact, "clock: each tick of the second buffer stamps its own frame");
    // A reading taken before the second buffer began, stamped after it was published: 1 tick
    // behind is frame 63, 520 ticks (0.998 frames) still 63, 521 ticks (1.0003 frames) 62.
    check(clock.stamp(st, 1033333u) == 63u && clock.stamp(st, 1033334u - 520u) == 63u &&
              clock.stamp(st, 1033334u - 521u) == 62u,
          "clock: a reading before the latest buffer began stamps the buffer before");

    // Across the counter's wrap.
    sketch::frame_clock_state wst{};
    clock.begin(wst, 0xFFFFFF00u);
    check(clock.stamp(wst, 0x00000100u) == (0x200u * 6u) / 3125u, "clock: a reading past the counter's wrap");
}

void parser_checks() {
    using V = std::vector<std::uint8_t>;
    using W = std::vector<std::array<std::uint32_t, 2>>;
    // Running status: one status, three notes, the last a note on of velocity 0.
    auto a = parse(V{0x90, 60, 100, 62, 90, 64, 0});
    check(words_are(a, W{{0x20903C64u, 0}, {0x20903E5Au, 0}, {0x20904000u, 0}}), "parser: running status");
    // A clock byte inside a note: it comes first, the note stays whole.
    auto b = parse(V{0x90, 60, 0xF8, 100});
    check(words_are(b, W{{0x10F80000u, 0}, {0x20903C64u, 0}}), "parser: real-time inside a message");
    // SysEx of each length 0 to 13, ended by F7.
    bool sx = true;
    for (int n = 0; n <= 13; ++n) {
        V bytes{0xF0};
        for (int i = 0; i < n; ++i) {
            bytes.push_back(static_cast<std::uint8_t>(i + 1));
        }
        bytes.push_back(0xF7);
        auto p   = parse(bytes);
        const std::size_t pieces = n <= 6 ? 1u : static_cast<std::size_t>((n + 5) / 6);
        sx = sx && p.size() == pieces;
        int seen = 0;
        for (std::size_t i = 0; i < p.size(); ++i) {
            const std::uint32_t kind  = (p[i].words[0] >> 20) & 0xFu;
            const std::uint32_t count = (p[i].words[0] >> 16) & 0xFu;
            const std::uint32_t want  = p.size() == 1 ? 0u : i == 0 ? 1u : i + 1 == p.size() ? 3u : 2u;
            sx = sx && kind == want && p[i].message_type() == 3u;
            seen += static_cast<int>(count);
        }
        sx = sx && seen == n;
    }
    check(sx, "parser: SysEx of 0 to 13 bytes, in pieces of six, complete, start, continue and end");
    // A clock inside SysEx leaves it whole.
    auto c = parse(V{0xF0, 1, 2, 0xF8, 3, 0xF7});
    check(words_are(c, W{{0x10F80000u, 0}, {0x30030102u, 0x03000000u}}), "parser: real-time inside SysEx");
    // A note on cut short by a control change: the half note is lost.
    auto d = parse(V{0x90, 60, 0xB0, 7, 100});
    check(words_are(d, W{{0x20B00764u, 0}}), "parser: a status cuts a message short");
    // F4 clears running status: the data after it are dropped.
    auto e = parse(V{0x90, 60, 100, 0xF4, 62, 90});
    check(words_are(e, W{{0x20903C64u, 0}}), "parser: F4 ignored, running status cleared");
    // F7 alone, and data with no status.
    auto f = parse(V{0xF7, 1, 2, 3});
    check(f.empty(), "parser: F7 alone and data with no status are dropped");
    // System common: song position, then running status is gone.
    auto g = parse(V{0x90, 60, 100, 0xF2, 0x10, 0x20, 62, 90});
    check(words_are(g, W{{0x20903C64u, 0}, {0x10F21020u, 0}}), "parser: system common clears running status");
    // SysEx cut by a status byte.
    auto h = parse(V{0xF0, 1, 2, 3, 0x90, 60, 100});
    check(words_are(h, W{{0x30030102u, 0x03000000u}, {0x20903C64u, 0}}), "parser: a status byte ends SysEx");
    // The group from the design.
    auto i = parse(V{0x90, 60, 100}, 5u);
    check(words_are(i, W{{0x25903C64u, 0}}), "parser: the group its design names");
}

void scale_checks() {
    using sketch::scale_up;
    bool ok = scale_up(0, 7, 16) == 0u && scale_up(64, 7, 16) == 0x8000u && scale_up(127, 7, 16) == 0xFFFFu
              && scale_up(0, 7, 32) == 0u && scale_up(64, 7, 32) == 0x80000000u && scale_up(127, 7, 32) == 0xFFFFFFFFu
              && scale_up(0x2000, 14, 32) == 0x80000000u && scale_up(0x3FFF, 14, 32) == 0xFFFFFFFFu
              && scale_up(1, 7, 16) == 0x200u && scale_up(10, 7, 16) == 0x1400u && scale_up(87, 7, 16) == 0xAEBAu
              && scale_up(0x2001, 14, 32) == 0x80040020u && scale_up(0x3000, 14, 32) == 0xC0020010u
              && scale_up(0x3FFE, 14, 32) == 0xFFFBFFDFu;
    check(ok, "scale: 0, the centre and the largest, 7 to 16, 7 to 32 and 14 to 32");
    // Monotone over every value.
    bool mono = true;
    for (std::uint32_t v = 1; v < 128; ++v) {
        mono = mono && scale_up(v, 7, 32) > scale_up(v - 1, 7, 32);
    }
    for (std::uint32_t v = 1; v < 16384; ++v) {
        mono = mono && scale_up(v, 14, 32) > scale_up(v - 1, 14, 32);
    }
    check(mono, "scale: rises with every value, 7 and 14 bits");
    std::printf("      7 to 16: 1 -> %04" PRIX32 ", 65 -> %04" PRIX32 ", 100 -> %04" PRIX32 ", 126 -> %04" PRIX32 "\n",
                scale_up(1, 7, 16), scale_up(65, 7, 16), scale_up(100, 7, 16), scale_up(126, 7, 16));
}

std::vector<sketch::packet> translate(const std::vector<std::uint8_t>& bytes) {
    const sketch::byte_parser   parser{};
    const sketch::translator    tr{};
    sketch::byte_parser_state   ps{};
    sketch::translator_state    ts{};
    std::vector<sketch::packet> out;
    for (const std::uint8_t b : bytes) {
        parser.feed(ps, b, [&](const sketch::packet& p) { tr.feed(ts, p, [&](const sketch::packet& q) { out.push_back(q); }); });
    }
    return out;
}

void translation_checks() {
    using V = std::vector<std::uint8_t>;
    using W = std::vector<std::array<std::uint32_t, 2>>;
    auto a = translate(V{0x91, 60, 127, 60, 0});
    check(words_are(a, W{{0x40913C00u, 0xFFFF0000u}, {0x40813C00u, 0x80000000u}}), "trans: note on, and velocity 0 a note off");
    auto b = translate(V{0xB2, 74, 64});
    check(words_are(b, W{{0x40B24A00u, 0x80000000u}}), "trans: a control change, 7 bits to 32");
    auto c = translate(V{0xE0, 0x00, 0x40, 0xE0, 0x7F, 0x7F});
    check(words_are(c, W{{0x40E00000u, 0x80000000u}, {0x40E00000u, 0xFFFFFFFFu}}), "trans: pitch bend's centre and top");
    auto d = translate(V{0xB0, 0, 5, 0xB0, 32, 3, 0xC0, 12});
    check(words_are(d, W{{0x40C00001u, 0x0C000503u}}), "trans: a program change carries the bank held");
    auto e = translate(V{0xB0, 101, 0, 100, 0, 6, 64, 38, 0});
    check(words_are(e, W{{0x40200000u, 0x80000000u}}), "trans: RPN 0 0 gathered into one message");
    auto f = translate(V{0xB0, 99, 1, 98, 8, 6, 0x7F, 38, 0x7F});
    check(words_are(f, W{{0x40300108u, 0xFFFFFFFFu}}), "trans: NRPN gathered");
    // A later CC 6 sends the held one with LSB 0; a new number sends the held one; CC 38 alone and
    // CC 6 with no number send nothing; the null function sends nothing.
    auto h = translate(V{0xB0, 101, 0, 100, 0, 6, 10, 6, 20, 38, 5});
    check(words_are(h, W{{0x40200000u, sketch::scale_up(10u << 7, 14, 32)}, {0x40200000u, sketch::scale_up((20u << 7) | 5u, 14, 32)}}),
          "trans: a later CC 6 sends the one held, its LSB 0");
    auto i = translate(V{0xB0, 101, 0, 100, 1, 6, 64, 101, 0, 100, 2, 6, 1, 38, 0});
    check(words_are(i, W{{0x40200001u, 0x80000000u}, {0x40200002u, sketch::scale_up(1u << 7, 14, 32)}}),
          "trans: a new number sends the one held");
    // M19: an RPN of index 0 to 31 by zero extension, any other value by Min-Center-Max. Pitch
    // bend range of 127 semitones, 0 cents: 0x3F80 shifted, where Min-Center-Max fills below.
    auto z = translate(V{0xB0, 101, 0, 100, 0, 6, 0x7F, 38, 0, 101, 0, 100, 32, 6, 0x7F, 38, 0,
                         99, 0, 98, 0, 6, 0x7F, 38, 0});
    check(words_are(z, W{{0x40200000u, 0x3F80u << 18}, {0x40200020u, sketch::scale_up(0x3F80u, 14, 32)},
                         {0x40300000u, sketch::scale_up(0x3F80u, 14, 32)}}) &&
              (0x3F80u << 18) != sketch::scale_up(0x3F80u, 14, 32),
          "trans: an RPN of index 0 to 31 zero-extended; index 32 and an NRPN by Min-Center-Max");
    auto j = translate(V{0xB0, 38, 5, 6, 64, 0xB1, 101, 0x7F, 100, 0x7F, 6, 1, 38, 1});
    check(j.empty(), "trans: CC 6 and 38 with no number, and the null function, send nothing");
    auto k = translate(V{0xB0, 7, 100, 39, 50});
    check(words_are(k, W{{0x40B00700u, sketch::scale_up(100, 7, 32)}, {0x40B02700u, sketch::scale_up(50, 7, 32)}}),
          "trans: a 14-bit pair, 7 and 39, is two messages");
    auto l = translate(V{0x90, 60, 10, 0xA0, 60, 70, 0xD0, 96});
    check(words_are(l, W{{0x40903C00u, 0x14000000u}, {0x40A03C00u, 0x8C30C30Cu}, {0x40D00000u, 0xC1041041u}}),
          "trans: the specification's examples, 10 to 0x1400 in 16 bits, 70 and 96 in 32");
    auto g = translate(V{0xF0, 1, 2, 0xF7});
    check(g.size() == 1 && g[0].message_type() == 3u, "trans: SysEx passes as it is");
    if (!words_are(e, W{{0x40200000u, 0x80000000u}})) {
        dump(e);
    }
}

// --- play ----------------------------------------------------------------------------------------

using voice_gain = catenae::gain<float, 2>;
constexpr std::size_t k_frames = 64;
constexpr std::size_t k_cap    = 16;

auto make_voice() {
    return voice_gain{catenae::gain_design<float>{1.0f, 32}} | example::lfo_filter;
}
using voice_t = decltype(make_voice());

/// What the handler does with a packet: a CC sets the gain, a note writes the cutoff from its frame.
struct actions {
    voice_t*            chain;
    std::vector<float>* cutoff;

    void operator()(const sketch::packet& p, std::size_t frame) const {
        const std::uint32_t op = (p.words[0] >> 20) & 0xFu;
        if (op == 0xBu) {
            const float level = static_cast<float>(p.words[1] >> 8) / 16777216.0f;
            catenae::apply_design<0>(*chain, chain->stage<0>().design().with_level(level));
        }
        else if (op == 0x9u) {
            const float c = static_cast<float>((p.words[0] >> 8) & 0x7Fu) / 128.0f;
            std::fill(cutoff->begin() + static_cast<std::ptrdiff_t>(frame), cutoff->end(), c);
        }
    }
};

struct event {
    std::uint32_t   frame; // absolute, where it is applied
    sketch::packet  what;
};

std::vector<float> input(std::size_t frames) {
    std::vector<float> in(frames * 2);
    std::uint32_t      x = 12345u;
    for (float& v : in) {
        x = x * 1664525u + 1013904223u;
        v = static_cast<float>(static_cast<std::int32_t>(x)) / 4294967296.0f;
    }
    return in;
}

sketch::packet cc(std::uint32_t value) {
    return sketch::packet{{0x40B00700u, value, 0u, 0u}};
}

sketch::packet note(std::uint32_t n) {
    return sketch::packet{{0x40900000u | (n << 8), 0xFFFF0000u, 0u, 0u}};
}

void play_checks() {
    const std::size_t calls = 8;
    const auto        in    = input(calls * k_frames);

    // The events, by the frame each arrives in; one buffer later each is applied.
    struct arrival {
        std::uint32_t   stamp;
        std::size_t     queue;
        sketch::packet  what;
    };
    const std::vector<arrival> arrivals = {
        {3, 0, cc(0x40000000u)},  {3, 1, note(40)}, {3, 0, note(80)},  {70, 0, cc(0xC0000000u)},
        {70, 1, cc(0x20000000u)}, {127, 0, note(20)}, {128, 1, note(100)}, {200, 0, cc(0xFFFFFFFFu)},
        {300, 1, note(60)}, {301, 1, note(61)}, {450, 0, cc(0x10000000u)},
    };

    // By play: the producer pushes each before the buffer it falls due in.
    voice_t                       chain = make_voice();
    static catenae::memory_of<voice_t> m{};
    chain.reset(m.state);
    const sketch::frame_clock      clock{sketch::make_frame_clock(3125u, 6u, k_frames)};
    sketch::frame_clock_state      cst{};
    static sketch::midi_queue<k_cap>::state q0{}, q1{};
    const sketch::midi_queue<k_cap> q{};
    sketch::sources<k_cap, 2>      src{&clock, &cst, {&q0, &q1}, 0u};
    std::vector<float>             cutoff(k_frames, 0.1f);
    std::vector<float>             out_play(calls * k_frames * 2);
    for (std::size_t call = 0; call < calls; ++call) {
        for (const auto& a : arrivals) {
            if (a.stamp / k_frames + 1 == call) {
                q.push(a.queue == 0 ? q0 : q1, sketch::stamped{a.what, a.stamp});
            }
        }
        std::fill(cutoff.begin(), cutoff.end(), cutoff.back());
        const auto ticks = static_cast<std::uint32_t>(call * k_frames * 3125u / 6u);
        if (call % 2u == 1u) {
            // A call of a fixed extent, its buffers' frames in their type: played as any other (M18).
            sketch::play(chain, m.state, m.workspace,
                         catenae::span<const float, k_frames * 2>(in.data() + call * k_frames * 2, k_frames * 2),
                         catenae::span<float, k_frames * 2>(out_play.data() + call * k_frames * 2, k_frames * 2), src,
                         ticks, actions{&chain, &cutoff},
                         catenae::control<example::lfo_filter_t, catenae::unit::frequency>(cutoff));
            continue;
        }
        sketch::play(chain, m.state, m.workspace, catenae::span<const float>(in).subspan(call * k_frames * 2, k_frames * 2),
                     catenae::span<float>(out_play).subspan(call * k_frames * 2, k_frames * 2), src, ticks,
                     actions{&chain, &cutoff},
                     catenae::control<example::lfo_filter_t, catenae::unit::frequency>(cutoff));
    }

    // By hand: the same calls cut at the same frames, the events in the order play gives them.
    std::vector<event> events;
    for (std::size_t qi = 0; qi < 2; ++qi) {
        for (const auto& a : arrivals) {
            if (a.queue == qi) {
                events.push_back({a.stamp + static_cast<std::uint32_t>(k_frames), a.what});
            }
        }
    }
    std::stable_sort(events.begin(), events.end(), [](const event& x, const event& y) { return x.frame < y.frame; });
    // At one frame the lower queue first: stable on a list made queue by queue.
    voice_t                        ref = make_voice();
    static catenae::memory_of<voice_t> rm{};
    ref.reset(rm.state);
    std::vector<float> rcut(k_frames, 0.1f);
    std::vector<float> out_ref(calls * k_frames * 2);
    std::size_t        next = 0;
    for (std::size_t call = 0; call < calls; ++call) {
        std::fill(rcut.begin(), rcut.end(), rcut.back());
        const std::uint32_t first = static_cast<std::uint32_t>(call * k_frames);
        std::size_t         done  = 0;
        const actions       act{&ref, &rcut};
        while (next < events.size() && events[next].frame < first + k_frames) {
            const std::size_t at = events[next].frame - first;
            if (at > done) {
                static_cast<void>(ref.process(rm, catenae::span<const float>(in).subspan((first + done) * 2, (at - done) * 2),
                                              catenae::span<float>(out_ref).subspan((first + done) * 2, (at - done) * 2),
                                              catenae::control<example::lfo_filter_t, catenae::unit::frequency>(
                                                  catenae::span<const float>(rcut).subspan(done, at - done))));
                done = at;
            }
            act(events[next].what, at);
            ++next;
        }
        static_cast<void>(ref.process(rm, catenae::span<const float>(in).subspan((first + done) * 2, (k_frames - done) * 2),
                                      catenae::span<float>(out_ref).subspan((first + done) * 2, (k_frames - done) * 2),
                                      catenae::control<example::lfo_filter_t, catenae::unit::frequency>(
                                          catenae::span<const float>(rcut).subspan(done, k_frames - done))));
    }
    check(std::memcmp(out_play.data(), out_ref.data(), out_play.size() * sizeof(float)) == 0,
          "play: eleven packets over two queues, every other call of a fixed extent, bit for bit the calls split by hand");
    check(src.late == 0u && q.front(q0) == nullptr && q.front(q1) == nullptr, "play: none late, both queues drained");

    // Late: a packet pushed after its frame has passed is applied at frame 0 of the next call, counted.
    voice_t                        lc = make_voice();
    static catenae::memory_of<voice_t> lm{};
    lc.reset(lm.state);
    sketch::frame_clock_state  lcst{};
    static sketch::midi_queue<k_cap>::state lq{};
    sketch::sources<k_cap, 1>  lsrc{&clock, &lcst, {&lq}, 0u};
    std::vector<float>         lcut(k_frames, 0.1f);
    std::vector<float>         lout(k_frames * 2);
    std::size_t                seen_at = 999;
    for (std::size_t call = 0; call < 4; ++call) {
        if (call == 3) {
            q.push(lq, sketch::stamped{cc(0x40000000u), 10u}); // due at frame 74, in call 1
        }
        sketch::play(lc, lm.state, lm.workspace, catenae::span<const float>(in).subspan(0, k_frames * 2),
                     catenae::span<float>(lout), lsrc, 0u,
                     [&](const sketch::packet&, std::size_t f) { seen_at = f; },
                     catenae::control<example::lfo_filter_t, catenae::unit::frequency>(lcut));
    }
    check(lsrc.late == 1u && seen_at == 0u, "play: a packet whose frame has passed at frame 0, counted late");
}

} // namespace

int main() {
    queue_checks();
    clock_checks();
    parser_checks();
    scale_checks();
    translation_checks();
    play_checks();
    std::printf("host_check: %d of %d passed\n", s_passed, s_passed + s_failed);
    return s_failed == 0 ? 0 : 1;
}
