/// @file test_play.cpp
/// @brief play's contract (include/catenae/play.h): a call split at each packet due in it.
//
// Copyright 2026 Timothy Place
//
// Each case plays packets from queues through a chain and compares the output with the same
// calls split by hand at the same frames, the same handler called between the pieces: the same
// bits. The voice is a ramped gain and the LFO example's filter, whose cutoff is a control; the
// keyed cases use the battery's `ducked` fixture, a stereo key and a level control.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/gain.h"
#include "catenae/interleave.h"
#include "catenae/offset.h"
#include "catenae/play.h"
#include "catenae/resample.h"
#include "catenae/steady.h"
#include "catenae_fixtures/keyed.h"
#include "catenae_test/audio_path.h"
#include "catenae_test/check_trap.h"
#include "lfo_sweep.h"
#include "segmented_region.h"

namespace {

    using catenae::packet;
    using catenae::stamped;

    constexpr std::size_t   k_frames = 64;
    constexpr std::size_t   k_cap    = 16;
    constexpr std::uint32_t k_n      = 3125u; // 25 MHz at 48 kHz: 3125 ticks in 6 frames
    constexpr std::uint32_t k_d      = 6u;

    using cutoff_t =
        catenae::control_view<example::lfo_filter_t, catenae::unit::frequency, float, catenae::dynamic_extent>;
    using voice_t = decltype(catenae::gain<float, 2>{catenae::gain_design<float>{1.0f, 32}} | example::lfo_filter);

    voice_t make_voice() {
        return catenae::gain<float, 2>{catenae::gain_design<float>{1.0f, 32}} | example::lfo_filter;
    }

    catenae::frame_clock make_clock(std::uint32_t n, std::uint32_t d, std::uint32_t latency) {
        return catenae::frame_clock::from_spec(catenae::frame_clock_spec{n, d, latency}).value();
    }

    /// The counter's reading where a buffer of k_frames, the `call`th, began.
    std::uint32_t ticks_of(std::size_t call) {
        return static_cast<std::uint32_t>(std::uint64_t{call} * k_frames * k_n / k_d);
    }

    std::vector<float> noise(std::size_t values) {
        std::vector<float> v(values);
        std::uint32_t      x = 12345u;
        for (float& s : v) {
            x = (x * 1664525u) + 1013904223u;
            s = static_cast<float>(static_cast<std::int32_t>(x)) / 4294967296.0f;
        }
        return v;
    }

    packet cc(std::uint32_t value) {
        return packet{{0x40B00700u, value, 0u, 0u}};
    }

    packet note(std::uint32_t n) {
        return packet{{0x40900000u | (n << 8u), 0xFFFF0000u, 0u, 0u}};
    }

    /// The voice's handler: a controller sets the gain's level from its top 24 bits, a note writes
    /// the cutoff control from its frame on.
    struct actions {
        voice_t*            chain;
        std::vector<float>* cutoff;

        void operator()(const packet& p, std::size_t frame) const {
            const std::uint32_t op = (p.words[0] >> 20u) & 0xFu;
            if (op == 0xBu) {
                const float level = static_cast<float>(p.words[1] >> 8u) / 16777216.0f;
                catenae::apply_design<0>(*chain, chain->stage<0>().design().with_level(level));
            }
            else if (op == 0x9u) {
                const float c = static_cast<float>((p.words[0] >> 8u) & 0x7Fu) / 128.0f;
                std::fill(cutoff->begin() + static_cast<std::ptrdiff_t>(frame), cutoff->end(), c);
            }
        }
    };

    struct ignore {
        void operator()(const packet&, std::size_t) const noexcept {}
    };

    /// Where each packet was handled, in order, in fixed storage.
    struct recorded {
        std::array<std::size_t, 8>   frames{};
        std::array<std::uint32_t, 8> values{};
        std::size_t                  count = 0;
    };

    struct record {
        recorded* into;

        void operator()(const packet& p, std::size_t frame) const noexcept {
            if (into->count < into->frames.size()) {
                into->frames[into->count] = frame;
                into->values[into->count] = p.words[1];
            }
            ++into->count;
        }
    };

    struct arrival {
        std::uint32_t stamp;
        std::size_t   queue;
        packet        what;
    };

    // Eleven packets over two queues, among them three at one stamp, a note on both queues at
    // stamp 70, and one at a buffer's last frame and one at the next's first.
    const std::vector<arrival>& arrivals() {
        static const std::vector<arrival> a = {
            {3, 0, cc(0x40000000u)},  {3, 1, note(40)},   {3, 0, note(80)},          {70, 0, cc(0xC0000000u)},
            {70, 1, cc(0x20000000u)}, {127, 0, note(20)}, {128, 1, note(100)},       {200, 0, cc(0xFFFFFFFFu)},
            {300, 1, note(60)},       {301, 1, note(61)}, {450, 0, cc(0x10000000u)},
        };
        return a;
    }

    // @relation(CAT-PLAY-001, CAT-PLAY-003, CAT-PLAY-005, CAT-PLAY-006, scope=function)
    TEST(play, SplitsACallAtEachPacketAsAHandSplitDoes) {
        constexpr std::size_t calls = 8;
        const auto            in    = noise(calls * k_frames * 2);

        voice_t                            chain = make_voice();
        static catenae::memory_of<voice_t> m{};
        chain.reset(m.state);
        const auto                               clock = make_clock(k_n, k_d, k_frames);
        catenae::frame_clock_state               cst{};
        static catenae::midi_queue<k_cap>::state q0{};
        static catenae::midi_queue<k_cap>::state q1{};
        const catenae::midi_queue<k_cap>         q{};
        catenae::sources<k_cap, k_cap>           src{&clock, &cst, {&q0, &q1}, 0u};
        std::vector<float>                       cutoff(k_frames, 0.1f);
        std::vector<float>                       out_play(calls * k_frames * 2);
        for (std::size_t call = 0; call < calls; ++call) {
            // The producer pushes each packet in the buffer it arrives in; it is due a buffer later.
            for (const arrival& a : arrivals()) {
                if (a.stamp / k_frames + 1 == call) {
                    ASSERT_TRUE(q.push(a.queue == 0 ? q0 : q1, stamped{a.what, a.stamp}));
                }
            }
            std::fill(cutoff.begin(), cutoff.end(), cutoff.back());
            if (call % 2u == 1u) {
                // A call of a fixed extent, played as any other and returning nothing.
                catenae::span<const float, k_frames * 2> fin(in.data() + (call * k_frames * 2), k_frames * 2);
                catenae::span<float, k_frames * 2>       fout(out_play.data() + (call * k_frames * 2), k_frames * 2);
                static_assert(std::is_void<decltype(catenae::play(chain, m.state, m.workspace, fin, fout, src, 0u,
                                                                  ignore{}, cutoff_t(cutoff)))>::value,
                              "a fixed extent through a frame-synchronous chain returns nothing");
                catenae::play(chain, m.state, m.workspace, fin, fout, src, ticks_of(call), actions{&chain, &cutoff},
                              catenae::control<example::lfo_filter_t, catenae::unit::frequency>(cutoff));
                continue;
            }
            const std::size_t written = catenae::play(
                chain, m, catenae::span<const float>(in).subspan(call * k_frames * 2, k_frames * 2),
                catenae::span<float>(out_play).subspan(call * k_frames * 2, k_frames * 2), src, ticks_of(call),
                actions{&chain, &cutoff}, catenae::control<example::lfo_filter_t, catenae::unit::frequency>(cutoff));
            EXPECT_EQ(written, k_frames);
        }

        // By hand: the same calls cut at the same frames, the lower queue first at one frame.
        struct event {
            std::uint32_t frame;
            packet        what;
        };
        std::vector<event> events;
        for (std::size_t qi = 0; qi < 2; ++qi) {
            for (const arrival& a : arrivals()) {
                if (a.queue == qi) {
                    events.push_back({a.stamp + static_cast<std::uint32_t>(k_frames), a.what});
                }
            }
        }
        std::stable_sort(events.begin(), events.end(),
                         [](const event& x, const event& y) { return x.frame < y.frame; });
        voice_t                            ref = make_voice();
        static catenae::memory_of<voice_t> rm{};
        ref.reset(rm.state);
        std::vector<float> rcut(k_frames, 0.1f);
        std::vector<float> out_ref(calls * k_frames * 2);
        std::size_t        next  = 0;
        const auto         piece = [&](std::size_t first, std::size_t from, std::size_t n) {
            const std::size_t got = ref.process(rm, catenae::span<const float>(in).subspan((first + from) * 2, n * 2),
                                                        catenae::span<float>(out_ref).subspan((first + from) * 2, n * 2),
                                                        catenae::control<example::lfo_filter_t, catenae::unit::frequency>(
                                                    catenae::span<const float>(rcut).subspan(from, n)));
            EXPECT_EQ(got, n);
        };
        for (std::size_t call = 0; call < calls; ++call) {
            std::fill(rcut.begin(), rcut.end(), rcut.back());
            const std::size_t first = call * k_frames;
            std::size_t       done  = 0;
            const actions     act{&ref, &rcut};
            while (next < events.size() && events[next].frame < first + k_frames) {
                const std::size_t at = events[next].frame - first;
                if (at > done) {
                    piece(first, done, at - done);
                    done = at;
                }
                act(events[next].what, at);
                ++next;
            }
            piece(first, done, k_frames - done);
        }
        EXPECT_EQ(std::memcmp(out_play.data(), out_ref.data(), out_play.size() * sizeof(float)), 0);
        EXPECT_EQ(src.late, 0u);
        EXPECT_EQ(q.front(q0), nullptr);
        EXPECT_EQ(q.front(q1), nullptr);
        // play published each buffer: the first tick of the frame after the last is that frame.
        const auto after = static_cast<std::uint32_t>(((std::uint64_t{calls} * k_frames * k_n) + k_d - 1u) / k_d);
        EXPECT_EQ(clock.stamp(cst, after), calls * k_frames);
        EXPECT_EQ(clock.stamp(cst, after - 1u), (calls * k_frames) - 1u);
    }

    // @relation(CAT-PLAY-004, scope=function)
    TEST(play, APacketWhoseFrameHasPassedIsAppliedWhereTheCallStandsAndCounted) {
        const auto                       in    = noise(k_frames * 2);
        const auto                       clock = make_clock(k_n, k_d, k_frames);
        std::vector<float>               cut(k_frames, 0.1f);
        std::vector<float>               out(k_frames * 2);
        const catenae::midi_queue<k_cap> q{};

        // Pushed after its frame, 74, has passed: frame 0 of the next call.
        {
            voice_t                            chain = make_voice();
            static catenae::memory_of<voice_t> m{};
            chain.reset(m.state);
            catenae::frame_clock_state               cst{};
            static catenae::midi_queue<k_cap>::state qs{};
            catenae::sources<k_cap>                  src{&clock, &cst, {&qs}, 0u};
            recorded                                 got{};
            for (std::size_t call = 0; call < 4; ++call) {
                if (call == 3) {
                    ASSERT_TRUE(q.push(qs, stamped{cc(1u), 10u}));
                }
                static_cast<void>(
                    catenae::play(chain, m, in, out, src, ticks_of(call), record{&got},
                                  catenae::control<example::lfo_filter_t, catenae::unit::frequency>(cut)));
            }
            EXPECT_EQ(got.count, 1u);
            EXPECT_EQ(got.frames[0], 0u);
            EXPECT_EQ(src.late, 1u);
        }

        // A stamp below the one before it, a call having begun late: where the call has reached.
        {
            voice_t                            chain = make_voice();
            static catenae::memory_of<voice_t> m{};
            chain.reset(m.state);
            catenae::frame_clock_state               cst{};
            static catenae::midi_queue<k_cap>::state qs{};
            catenae::sources<k_cap>                  src{&clock, &cst, {&qs}, 0u};
            ASSERT_TRUE(q.push(qs, stamped{cc(1u), 35u})); // frame 35 of the second call
            ASSERT_TRUE(q.push(qs, stamped{cc(2u), 1u}));  // frame 1, behind it in the queue
            recorded got{};
            for (std::size_t call = 0; call < 2; ++call) {
                static_cast<void>(
                    catenae::play(chain, m, in, out, src, ticks_of(call), record{&got},
                                  catenae::control<example::lfo_filter_t, catenae::unit::frequency>(cut)));
            }
            EXPECT_EQ(got.count, 2u);
            EXPECT_EQ(got.frames[0], 35u);
            EXPECT_EQ(got.frames[1], 35u);
            EXPECT_EQ(got.values[0], 1u);
            EXPECT_EQ(src.late, 1u);
        }

        // A call of no frames publishes its buffer and applies what is late at frame 0.
        {
            voice_t                            chain = make_voice();
            static catenae::memory_of<voice_t> m{};
            chain.reset(m.state);
            catenae::frame_clock_state               cst{};
            static catenae::midi_queue<k_cap>::state qs{};
            catenae::sources<k_cap>                  src{&clock, &cst, {&qs}, 0u};
            static_cast<void>(catenae::play(chain, m, in, out, src, ticks_of(0), ignore{},
                                            catenae::control<example::lfo_filter_t, catenae::unit::frequency>(cut)));
            ASSERT_TRUE(q.push(qs, stamped{cc(1u), 0u}));       // due at frame 64, the empty call's first
            ASSERT_TRUE(q.push(qs, stamped{cc(2u), 1000000u})); // far ahead: stays
            recorded          got{};
            const std::size_t written = catenae::play(
                chain, m, catenae::span<const float>(), catenae::span<float>(), src, ticks_of(1), record{&got},
                catenae::control<example::lfo_filter_t, catenae::unit::frequency>(catenae::span<const float>()));
            EXPECT_EQ(written, 0u);
            EXPECT_EQ(got.count, 0u); // due at the call's length, 0: the next call's frame 0, not late
            static_cast<void>(catenae::play(chain, m, in, out, src, ticks_of(1), record{&got},
                                            catenae::control<example::lfo_filter_t, catenae::unit::frequency>(cut)));
            EXPECT_EQ(got.count, 1u);
            EXPECT_EQ(got.frames[0], 0u);
            EXPECT_EQ(src.late, 0u);
            EXPECT_NE(q.front(qs), nullptr);
        }
    }

    // @relation(CAT-PLAY-003, scope=function)
    TEST(play, APacketDueAtTheCallsLengthIsTheNextCallsFirstFrame) {
        const auto                         in    = noise(k_frames * 2);
        const auto                         clock = make_clock(k_n, k_d, k_frames);
        std::vector<float>                 cut(k_frames, 0.1f);
        std::vector<float>                 out(k_frames * 2);
        voice_t                            chain = make_voice();
        static catenae::memory_of<voice_t> m{};
        chain.reset(m.state);
        catenae::frame_clock_state               cst{};
        static catenae::midi_queue<k_cap>::state qs{};
        const catenae::midi_queue<k_cap>         q{};
        catenae::sources<k_cap>                  src{&clock, &cst, {&qs}, 0u};
        ASSERT_TRUE(q.push(qs, stamped{cc(1u), 0u}));  // due at frame 64, the second call's first
        ASSERT_TRUE(q.push(qs, stamped{cc(2u), 63u})); // due at frame 127, the second call's last
        recorded got{};
        static_cast<void>(catenae::play(chain, m, in, out, src, ticks_of(0), record{&got},
                                        catenae::control<example::lfo_filter_t, catenae::unit::frequency>(cut)));
        EXPECT_EQ(got.count, 0u);
        static_cast<void>(catenae::play(chain, m, in, out, src, ticks_of(1), record{&got},
                                        catenae::control<example::lfo_filter_t, catenae::unit::frequency>(cut)));
        ASSERT_EQ(got.count, 2u);
        EXPECT_EQ(got.frames[0], 0u);
        EXPECT_EQ(got.frames[1], 63u);
        EXPECT_EQ(src.late, 0u);
    }

    /// A stereo key and a level control through the `ducked` fixture: the handler writes the
    /// level from its packet's frame on.
    using ducked_t = catenae_fixtures::ducked<2, 2>;
    using level_t  = catenae::control_view<ducked_t, catenae::unit::level, float, catenae::dynamic_extent>;

    struct duck_level {
        std::vector<float>* level;

        void operator()(const packet& p, std::size_t frame) const {
            std::fill(level->begin() + static_cast<std::ptrdiff_t>(frame), level->end(),
                      static_cast<float>(p.words[1]) / 8.0f);
        }
    };

    // @relation(CAT-PLAY-001, CAT-PLAY-006, scope=function)
    TEST(play, AKeyIsCutByItsChannelsAsAControlByOne) {
        auto chain = catenae::chain(ducked_t{});
        auto ref   = chain;
        using c_t  = decltype(chain);
        static catenae::memory_of<c_t> m{};
        static catenae::memory_of<c_t> rm{};
        chain.reset(m.state);
        ref.reset(rm.state);
        const auto                               in  = noise(k_frames * 2);
        const auto                               key = noise(k_frames * 3);
        const std::vector<float>                 stereo_key(key.begin(), key.begin() + (k_frames * 2));
        std::vector<float>                       out(k_frames * 2);
        std::vector<float>                       rout(k_frames * 2);
        std::vector<float>                       level(k_frames, 1.0f);
        const auto                               clock = make_clock(2u, 1u, k_frames);
        catenae::frame_clock_state               cst{};
        static catenae::midi_queue<k_cap>::state qs{};
        const catenae::midi_queue<k_cap>         q{};
        catenae::sources<k_cap>                  src{&clock, &cst, {&qs}, 0u};
        ASSERT_TRUE(q.push(qs, stamped{cc(3u), static_cast<std::uint32_t>(10u - k_frames)})); // frame 10
        ASSERT_TRUE(q.push(qs, stamped{cc(5u), static_cast<std::uint32_t>(41u - k_frames)})); // frame 41
        const std::size_t written =
            catenae::play(chain, m, in, out, src, 0u, duck_level{&level}, catenae::key<ducked_t>(stereo_key),
                          catenae::control<ducked_t, catenae::unit::level>(level));
        EXPECT_EQ(written, k_frames);

        std::vector<float> rlevel(k_frames, 1.0f);
        const duck_level   act{&rlevel};
        std::size_t        done = 0;
        for (const std::size_t at : {std::size_t{10}, std::size_t{41}, k_frames}) {
            const std::size_t got = ref.process(
                rm, catenae::span<const float>(in).subspan(done * 2, (at - done) * 2),
                catenae::span<float>(rout).subspan(done * 2, (at - done) * 2),
                catenae::key<ducked_t>(catenae::span<const float>(stereo_key).subspan(done * 2, (at - done) * 2)),
                level_t(catenae::span<const float>(rlevel).subspan(done, at - done)));
            EXPECT_EQ(got, at - done);
            if (at == 10) {
                act(cc(3u), at);
            }
            else if (at == 41) {
                act(cc(5u), at);
            }
            done = at;
        }
        EXPECT_EQ(std::memcmp(out.data(), rout.data(), out.size() * sizeof(float)), 0);
    }

    // @relation(CAT-PLAY-001, scope=function)
    TEST(play, APlanarChainsChannelsAndAnArrayWrittenInPlace) {
        // A planar chain: interleave, a gain, deinterleave, its channels in the caller's vectors.
        auto chain = catenae::interleave<float, 2>{} | catenae::gain<float, 2>{catenae::gain_design<float>{1.0f, 0}}
                     | catenae::deinterleave<float, 2>{};
        auto ref  = chain;
        using c_t = decltype(chain);
        static catenae::memory_of<c_t> m{};
        static catenae::memory_of<c_t> rm{};
        chain.reset(m.state);
        ref.reset(rm.state);
        const auto                               left  = noise(k_frames);
        const auto                               right = noise(k_frames * 2);
        std::array<std::vector<float>, 2>        in{left, std::vector<float>(right.begin() + k_frames, right.end())};
        std::array<std::vector<float>, 2>        out{std::vector<float>(k_frames), std::vector<float>(k_frames)};
        const auto                               clock = make_clock(2u, 1u, k_frames);
        catenae::frame_clock_state               cst{};
        static catenae::midi_queue<k_cap>::state qs{};
        const catenae::midi_queue<k_cap>         q{};
        catenae::sources<k_cap>                  src{&clock, &cst, {&qs}, 0u};
        ASSERT_TRUE(q.push(qs, stamped{cc(0u), static_cast<std::uint32_t>(24u - k_frames)})); // frame 24
        const auto        half    = catenae::gain_design<float>{0.5f, 0};
        const std::size_t written = catenae::play(
            chain, m, in, out, src, 0u, [&](const packet&, std::size_t) { catenae::apply_design<1>(chain, half); });
        EXPECT_EQ(written, k_frames);
        std::array<std::vector<float>, 2> in_a{std::vector<float>(in[0].begin(), in[0].begin() + 24),
                                               std::vector<float>(in[1].begin(), in[1].begin() + 24)};
        std::array<std::vector<float>, 2> in_b{std::vector<float>(in[0].begin() + 24, in[0].end()),
                                               std::vector<float>(in[1].begin() + 24, in[1].end())};
        std::array<std::vector<float>, 2> out_a{std::vector<float>(24), std::vector<float>(24)};
        std::array<std::vector<float>, 2> out_b{std::vector<float>(k_frames - 24), std::vector<float>(k_frames - 24)};
        EXPECT_EQ(ref.process(rm, in_a, out_a), 24u);
        catenae::apply_design<1>(ref, half);
        EXPECT_EQ(ref.process(rm, in_b, out_b), k_frames - 24);
        for (std::size_t c = 0; c < 2; ++c) {
            EXPECT_EQ(std::memcmp(out[c].data(), out_a[c].data(), 24 * sizeof(float)), 0);
            EXPECT_EQ(std::memcmp(out[c].data() + 24, out_b[c].data(), (k_frames - 24) * sizeof(float)), 0);
        }

        // An interleaved chain given a std::array of a fixed extent in and out: nothing returned,
        // the caller's array written in place; a vector in returns the frames.
        voice_t                            vc = make_voice();
        static catenae::memory_of<voice_t> vm{};
        vc.reset(vm.state);
        catenae::frame_clock_state               vcst{};
        static catenae::midi_queue<k_cap>::state vq{};
        catenae::sources<k_cap>                  vsrc{&clock, &vcst, {&vq}, 0u};
        const std::vector<float>                 vin = noise(k_frames * 2);
        std::array<float, k_frames * 2>          fixed_in{};
        std::array<float, k_frames * 2>          vout{};
        std::copy(vin.begin(), vin.end(), fixed_in.begin());
        std::vector<float> vcut(k_frames, 0.2f);
        static_assert(
            std::is_void<decltype(catenae::play(vc, vm, fixed_in, vout, vsrc, 0u, ignore{}, cutoff_t(vcut)))>::value,
            "a fixed extent through a frame-synchronous chain returns nothing");
        catenae::play(vc, vm, fixed_in, vout, vsrc, 0u, ignore{}, cutoff_t(vcut));
        EXPECT_TRUE(std::any_of(vout.begin(), vout.end(), [](float v) { return v > 0.0f || v < 0.0f; }));
        EXPECT_EQ(catenae::play(vc, vm, vin, vout, vsrc, 0u, ignore{}, cutoff_t(vcut)), k_frames);
    }

    /// A caller's own events from a control thread, whose item has a stamp and a `what`.
    struct level_event {
        float         what;
        std::uint32_t stamp;
    };

    // @relation(CAT-PLAY-005, scope=function)
    TEST(play, AnyQueueWhoseItemHasAStampBesideAMidiQueue) {
        const auto                         in    = noise(k_frames * 2);
        const auto                         clock = make_clock(2u, 1u, k_frames);
        std::vector<float>                 cut(k_frames, 0.1f);
        std::vector<float>                 out(k_frames * 2);
        voice_t                            chain = make_voice();
        static catenae::memory_of<voice_t> m{};
        chain.reset(m.state);
        catenae::frame_clock_state                                                  cst{};
        static catenae::midi_queue<4>::state                                        mq{};
        static catenae::queue<level_event, 8>::state                                eq{};
        catenae::sources_of<catenae::midi_queue<4>, catenae::queue<level_event, 8>> src{&clock, &cst, {&mq, &eq}, 0u};
        ASSERT_TRUE((catenae::queue<level_event, 8>{}.push(eq, level_event{0.25f, 5u - 64u})));
        ASSERT_TRUE((catenae::queue<level_event, 8>{}.push(eq, level_event{0.75f, 9u - 64u})));
        ASSERT_TRUE(catenae::midi_queue<4>{}.push(mq, stamped{cc(7u), 5u - 64u}));
        std::array<int, 3>         which{};
        std::array<std::size_t, 3> frames{};
        std::size_t                n = 0;
        struct either {
            std::array<int, 3>*         which;
            std::array<std::size_t, 3>* frames;
            std::size_t*                n;

            void operator()(const packet&, std::size_t f) const noexcept {
                (*which)[*n]  = 0;
                (*frames)[*n] = f;
                ++*n;
            }

            void operator()(float, std::size_t f) const noexcept {
                (*which)[*n]  = 1;
                (*frames)[*n] = f;
                ++*n;
            }
        };
        static_cast<void>(catenae::play(chain, m, in, out, src, static_cast<std::uint32_t>(2 * k_frames),
                                        either{&which, &frames, &n},
                                        catenae::control<example::lfo_filter_t, catenae::unit::frequency>(cut)));
        ASSERT_EQ(n, 3u);
        // At frame 5 the MIDI queue, of the lower index, first; then the event at 9.
        EXPECT_EQ(which, (std::array<int, 3>{0, 1, 1}));
        EXPECT_EQ(frames, (std::array<std::size_t, 3>{5u, 5u, 9u}));
    }

    /// A call that must trap at its entry: its packet, due at frame 10, is handled only if a piece
    /// ran before the check.
    struct counted {
        int* calls;

        void operator()(const packet&, std::size_t) const noexcept {
            ++*calls;
        }
    };

    int voice_call(std::size_t in_values, std::size_t out_values, std::size_t control_values, std::uint32_t latency,
                   catenae::check expected) {
        voice_t                            chain = make_voice();
        static catenae::memory_of<voice_t> m{};
        m = catenae::memory_of<voice_t>{};
        chain.reset(m.state);
        std::vector<float>                       in(in_values, 0.1f);
        std::vector<float>                       out(out_values);
        std::vector<float>                       cut(control_values, 0.2f);
        const auto                               clock = make_clock(2u, 1u, latency);
        catenae::frame_clock_state               cst{};
        static catenae::midi_queue<k_cap>::state qs{};
        qs = catenae::midi_queue<k_cap>::state{};
        catenae::sources<k_cap> src{&clock, &cst, {&qs}, 0u};
        EXPECT_TRUE(catenae::midi_queue<k_cap>{}.push(qs, stamped{cc(0u), 10u - latency}));
        int calls = 0;
        CATENAE_EXPECT_CHECK(expected, static_cast<void>(catenae::play(
                                           chain, m, in, out, src, 0u, counted{&calls},
                                           catenae::control<example::lfo_filter_t, catenae::unit::frequency>(cut))));
        return calls;
    }

    // @relation(CAT-PLAY-002, scope=function)
    TEST(play, RefusesABadCallAtItsEntryBeforeAnyPiece) {
        using catenae::check;
        EXPECT_EQ(voice_call(128, 128, 32, 64, check::control_length), 0);
        EXPECT_EQ(voice_call(128, 128, 65, 64, check::control_length), 0);
        EXPECT_EQ(voice_call(129, 128, 64, 64, check::input_not_whole_frames), 0);
        EXPECT_EQ(voice_call(128, 126, 64, 64, check::output_too_small), 0);
        EXPECT_EQ(voice_call(128, 128, 64, 32, check::call_above_latency), 0);

        // A stereo key of 127 values for 64 frames.
        auto                                       chain = catenae::chain(ducked_t{});
        static catenae::memory_of<decltype(chain)> m{};
        chain.reset(m.state);
        std::vector<float>                       in(128, 0.1f);
        std::vector<float>                       out(128);
        std::vector<float>                       key(127, 0.2f);
        std::vector<float>                       level(64, 1.0f);
        const auto                               clock = make_clock(2u, 1u, 64u);
        catenae::frame_clock_state               cst{};
        static catenae::midi_queue<k_cap>::state qs{};
        catenae::sources<k_cap>                  src{&clock, &cst, {&qs}, 0u};
        ASSERT_TRUE(catenae::midi_queue<k_cap>{}.push(qs, stamped{cc(0u), 10u - 64u}));
        int calls = 0;
        CATENAE_EXPECT_CHECK(
            check::key_length,
            static_cast<void>(catenae::play(chain, m, in, out, src, 0u, counted{&calls}, catenae::key<ducked_t>(key),
                                            catenae::control<ducked_t, catenae::unit::level>(level))));
        EXPECT_EQ(calls, 0);

        // The same calls right: no check, the packet handled.
        key.push_back(0.2f);
        CATENAE_EXPECT_NO_CHECK(
            static_cast<void>(catenae::play(chain, m, in, out, src, 0u, counted{&calls}, catenae::key<ducked_t>(key),
                                            catenae::control<ducked_t, catenae::unit::level>(level))));
        EXPECT_EQ(calls, 1);
    }

    // @relation(CAT-PLAY-002, scope=function)
    TEST(play, AWholeCallIsNotRefused) {
        voice_t                            chain = make_voice();
        static catenae::memory_of<voice_t> m{};
        chain.reset(m.state);
        std::vector<float>                       in(128, 0.1f);
        std::vector<float>                       out(128);
        std::vector<float>                       cut(64, 0.2f);
        const auto                               clock = make_clock(2u, 1u, 64u);
        catenae::frame_clock_state               cst{};
        static catenae::midi_queue<k_cap>::state qs{};
        catenae::sources<k_cap>                  src{&clock, &cst, {&qs}, 0u};
        ASSERT_TRUE(catenae::midi_queue<k_cap>{}.push(qs, stamped{cc(0u), 10u - 64u}));
        int calls = 0;
        CATENAE_EXPECT_NO_CHECK(
            static_cast<void>(catenae::play(chain, m, in, out, src, 0u, counted{&calls},
                                            catenae::control<example::lfo_filter_t, catenae::unit::frequency>(cut))));
        EXPECT_EQ(calls, 1);
    }

    // On the audio path: no allocation, no lock, the handler setting a design.
    // @relation(CAT-PLAY-006, scope=function)
    TEST(play, RunsOnTheAudioPath) {
        static voice_t                     chain = make_voice();
        static catenae::memory_of<voice_t> m{};
        chain.reset(m.state);
        static const std::vector<float>          in = noise(k_frames * 2);
        static std::vector<float>                out(k_frames * 2);
        static std::vector<float>                cut(k_frames, 0.3f);
        static const auto                        clock = make_clock(k_n, k_d, k_frames);
        static catenae::frame_clock_state        cst{};
        static catenae::midi_queue<k_cap>::state qs{};
        static catenae::sources<k_cap>           src{&clock, &cst, {&qs}, 0u};
        for (std::uint32_t i = 0; i < 4; ++i) {
            ASSERT_TRUE(catenae::midi_queue<k_cap>{}.push(qs, stamped{cc(0x10000000u * (i + 1u)), (7u * i) - 64u}));
        }
        const std::size_t written = catenae_test::on_audio_path([&]() noexcept {
            return catenae::play(
                chain, m, in, out, src, ticks_of(1),
                [](const packet& p, std::size_t) noexcept {
                    catenae::apply_design<0>(chain, chain.stage<0>().design().with_level(
                                                        static_cast<float>(p.words[1] >> 8u) / 16777216.0f));
                },
                catenae::control<example::lfo_filter_t, catenae::unit::frequency>(cut));
        });
        EXPECT_EQ(written, k_frames);
        EXPECT_EQ(catenae::midi_queue<k_cap>{}.front(qs), nullptr);
    }

    /// One chain's case of the limit: every frame of buffers of 64, 37 and 1 frames, a packet at
    /// each after buffers that fill the stages, into an offset whose design the handler sets from
    /// 0 to 1, its input silence; the first output frame of 1 is at f R. `I` is the offset's index.
    template <std::size_t I, std::size_t R, typename Chain>
    void lands_at_f_r(const Chain& proto) {
        using c_t = Chain;
        for (const std::size_t frames : {std::size_t{64}, std::size_t{37}, std::size_t{1}}) {
            for (std::size_t f = 0; f < frames; ++f) {
                c_t                            chain = proto;
                static catenae::memory_of<c_t> m{};
                m = catenae::memory_of<c_t>{};
                chain.reset(m.state);
                const auto                    clock = make_clock(2u, 1u, static_cast<std::uint32_t>(frames));
                catenae::frame_clock_state    cst{};
                catenae::midi_queue<8>::state qs{};
                catenae::sources<8>           src{&clock, &cst, {&qs}, 0u};
                const std::vector<float>      in(frames, 0.0f);
                std::vector<float>            out(c_t::max_outputs_for(frames));
                for (std::size_t fill = 0; fill < 4; ++fill) {
                    static_cast<void>(
                        catenae::play(chain, m, in, out, src, static_cast<std::uint32_t>(2 * frames * fill), ignore{}));
                }
                const auto at_reading = static_cast<std::uint32_t>((2 * frames * 3) + (2 * f));
                ASSERT_TRUE(catenae::midi_queue<8>{}.push(qs, stamped{cc(0u), clock.stamp(cst, at_reading)}));
                std::size_t       handled = frames;
                const std::size_t written =
                    catenae::play(chain, m, in, out, src, static_cast<std::uint32_t>(2 * frames * 4),
                                  [&](const packet&, std::size_t frame) {
                                      handled = frame;
                                      catenae::apply_design<I>(chain, catenae::offset_design<float>{1.0f});
                                  });
                ASSERT_EQ(handled, f);
                ASSERT_EQ(src.late, 0u);
                const auto landed = static_cast<std::size_t>(
                    std::find(out.begin(), out.begin() + static_cast<std::ptrdiff_t>(written), 1.0f) - out.begin());
                ASSERT_EQ(landed, f * R) << "buffers of " << frames << ", frame " << f;
            }
        }
    }

    // @relation(CAT-PLAY-008, scope=function)
    TEST(play, APacketLandsAtFRBehindAnIntegerRate) {
        using off = catenae::offset<float, 1>;
        const off zero{catenae::offset_design<float>{0.0f}};
        lands_at_f_r<1, 2>(catenae::up2<float, 1>{} | zero);
        lands_at_f_r<1, 3>(catenae::up3<float, 1>{} | zero);
        lands_at_f_r<2, 1>(catenae::up2<float, 1>{} | catenae::down2<float, 1>{} | zero);
        lands_at_f_r<1, 1>(catenae::steady<example::segmented_region<16>>{example::segmented_region<16>{}} | zero);
        lands_at_f_r<2, 2>(catenae::up2<float, 1>{} | example::segmented_region<2>{} | zero);
        lands_at_f_r<2, 2>(catenae::up2<float, 1>{}
                           | catenae::steady<example::segmented_region<8>>{example::segmented_region<8>{}} | zero);
    }

} // namespace
