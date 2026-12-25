/// @file test_play.cpp
/// @brief play's contract (include/catenae/play.h): a call split at each packet due in it.
//
// Copyright 2026 Timothy Place
//
// Each case plays packets from queues through a chain and compares the output with the same
// calls split by hand at the same frames, the same handler called between the pieces: the same
// bits. The voice is a ramped gain and the LFO example's filter, whose cutoff is a control; the
// keyed cases use the battery's `ducked` fixture, a stereo key and a level control. The cases of
// the entry's checks, of a call of no frames, of the order of late items and of a producer on a
// second thread play a mono gain, whose frames are not what they ask about: each expected frame,
// count and stamp there is written out from the requirement, not read from `play`.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <vector>

#if defined(CATENAE_TEST_THREADS)
#include <atomic>
#include <chrono>
#include <thread>
#endif

#include <gtest/gtest.h>

#include "catenae/gain.h"
#include "catenae/interleave.h"
#include "catenae/offset.h"
#include "catenae/play.h"
#include "catenae/resample.h"
#include "catenae/steady.h"
#include "catenae_fixtures/backed.h"
#include "catenae_fixtures/controlled.h"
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

    // @relation(CAT-PLAY-004, CAT-PLAY-009, scope=function)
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
            // The far-ahead item stays in the queue, so its state is this run's own: one kept from
            // an earlier run of the test would hold that item at its front.
            catenae::frame_clock_state        cst{};
            catenae::midi_queue<k_cap>::state qs{};
            catenae::sources<k_cap>           src{&clock, &cst, {&qs}, 0u};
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
        // A buffer that began at tick 1000 would put a reading of 1020 ten frames into it.
        const std::uint32_t unpublished = clock.stamp(cst, 1020u);
        CATENAE_EXPECT_CHECK(expected, static_cast<void>(catenae::play(
                                           chain, m, in, out, src, 1000u, counted{&calls},
                                           catenae::control<example::lfo_filter_t, catenae::unit::frequency>(cut))));
        EXPECT_NE(unpublished, 10u);
        EXPECT_EQ(clock.stamp(cst, 1020u), unpublished) << "the buffer was published before the check";
        EXPECT_NE(catenae::midi_queue<k_cap>{}.front(qs), nullptr) << "the item was taken before the check";
        EXPECT_EQ(src.late, 0u);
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
        // One frame more than the latency is refused, and the latency itself is taken (the case
        // below, and play.AWholeCallIsNotRefused).
        EXPECT_EQ(voice_call(130, 130, 65, 64, check::call_above_latency), 0);
        // Wrong both ways, the chain's checks come first: 65 frames with a control of 64 values
        // stop for the control's length, not for the latency.
        EXPECT_EQ(voice_call(130, 130, 64, 64, check::control_length), 0);
        // A call of no frames is checked as any other, in every build: half a frame of input, and
        // a control of one value for no frames.
        EXPECT_EQ(voice_call(1, 0, 0, 64, check::input_not_whole_frames), 0);
        EXPECT_EQ(voice_call(0, 0, 1, 64, check::control_length), 0);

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

    /// A mono gain of a half, the chain of the cases that ask where and when, not what.
    using mono_t = decltype(catenae::chain(catenae::gain<float, 1>{0.5f, 0}));

    mono_t make_mono() {
        return catenae::chain(catenae::gain<float, 1>{0.5f, 0});
    }

    // A counter of two ticks a frame and buffers of 64 frames. The first call begins at tick 0, so
    // its frames are 0 to 63. An item whose frame, 54, has passed is then pushed, and a call of no
    // frames begins at tick 140, six frames' ticks later than a buffer of 64 would: its buffer's
    // first frame is 64, the frames published before it. The item is applied at frame 0 and
    // counted, and a reading of 150, ten ticks into the published buffer, is frame 64 + 10 / 2.
    // Reckoned from the first buffer it would be 150 / 2 = 75.
    // @relation(CAT-PLAY-003, CAT-PLAY-004, scope=function)
    TEST(play, ACallOfNoFramesPublishesItsBufferAndAppliesWhatIsLate) {
        const mono_t                      chain = make_mono();
        static catenae::memory_of<mono_t> m{};
        m = catenae::memory_of<mono_t>{};
        chain.reset(m.state);
        const auto                    clock = make_clock(2u, 1u, 64u);
        catenae::frame_clock_state    cst{};
        catenae::midi_queue<4>::state qs{};
        const catenae::midi_queue<4>  q{};
        catenae::sources<4>           src{&clock, &cst, {&qs}, 0u};
        const std::vector<float>      in(64, 1.0f);
        std::vector<float>            out(64);
        recorded                      got{};
        EXPECT_EQ(catenae::play(chain, m, in, out, src, 0u, record{&got}), 64u);
        ASSERT_TRUE(q.push(qs, stamped{cc(7u), 0u - 10u})); // due at frame 54, which has passed
        const std::size_t written =
            catenae::play(chain, m, catenae::span<const float>(), catenae::span<float>(), src, 140u, record{&got});
        EXPECT_EQ(written, 0u);
        ASSERT_EQ(got.count, 1u);
        EXPECT_EQ(got.frames[0], 0u);
        EXPECT_EQ(got.values[0], 7u);
        EXPECT_EQ(src.late, 1u);
        EXPECT_EQ(q.front(qs), nullptr);
        constexpr std::uint32_t first = 64u; // the frames published before the empty buffer
        EXPECT_EQ(clock.stamp(cst, 150u), first + ((150u - 140u) / 2u));
        // The empty buffer counted no frame: the next begins at frame 64 too.
        EXPECT_EQ(catenae::play(chain, m, in, out, src, 300u, record{&got}), 64u);
        EXPECT_EQ(clock.stamp(cst, 320u), first + ((320u - 300u) / 2u));
    }

    /// What a call that must stop at its entry left behind: the handler's calls, whether its
    /// item is still its queue's front, the late count, and whether its buffer was published.
    struct stopped {
        int           handled;
        bool          kept;
        std::uint32_t late;
        bool          published;
    };

    using lag_t   = catenae_fixtures::lagged<float, 1>;
    using swept_t = catenae_fixtures::swept<1>;

    /// A delay of four frames over a backing ahead of a gain of a half, a chain with no control,
    /// or ahead of the battery's `swept`, which takes a level control: the two branches of the
    /// chain's entry, of its `check_call` and of its `run_call`.
    template <bool Controlled>
    auto make_lagged() {
        if constexpr (Controlled) {
            return lag_t{catenae_fixtures::lagged_design{4, 8}} | swept_t{};
        }
        else {
            return lag_t{catenae_fixtures::lagged_design{4, 8}} | catenae::gain<float, 1>{0.5f, 0};
        }
    }

    /// `play` of such a chain, its level control given where it takes one: a value a frame.
    template <typename Chain, typename Handle>
    void play_lagged(const Chain& chain, catenae::memory_of<Chain>& m, catenae::span<const float> in,
                     catenae::span<float> out, catenae::sources<4>& src, std::uint32_t ticks, const Handle& handle,
                     catenae::span<const float> level) {
        if constexpr (Chain::controls::size != 0) {
            static_cast<void>(catenae::play(chain, m, in, out, src, ticks, handle,
                                            catenae::control<swept_t, catenae::unit::level>(level)));
        }
        else {
            static_cast<void>(level);
            static_cast<void>(catenae::play(chain, m, in, out, src, ticks, handle));
        }
    }

    enum class fault { none, never_reset, backing_changed, backing_over_input };

    /// A delay over a backing and a gain, or with `Controlled` a stage that takes a control,
    /// played with one of the chain's own audit faults and an item due in the call (at frame 0,
    /// or at frame 10 for the backing over the input's frames 50 to 58, which only a later piece
    /// would reach); a call of no frames has the item late. `expected` is the code the call must
    /// stop with where `stops`.
    template <bool Controlled>
    stopped faulty_call(fault which, bool no_frames, bool stops, catenae::check expected) {
        auto chain = make_lagged<Controlled>();
        using c_t  = decltype(chain);
        static catenae::memory_of<c_t> m{};
        m = catenae::memory_of<c_t>{};
        static std::array<float, 200>    store{};
        catenae::span<float>             line(store.data(), 9);
        const std::size_t                frames = no_frames ? 0u : 64u;
        const catenae::span<const float> in(store.data() + 100, frames);
        std::vector<float>               out(frames, 0.0f);
        const std::vector<float>         level(frames, 0.5f);
        std::uint32_t                    due = 0u;
        switch (which) {
        case fault::never_reset:
            break; // nothing bound, nothing reset
        case fault::backing_changed:
            chain.reset(m.state, catenae::backing<lag_t>(line));
            catenae::apply_design<lag_t>(chain, catenae_fixtures::lagged_design{4, 16}); // a longer line than bound
            break;
        case fault::backing_over_input:
            line = catenae::span<float>(store.data() + 150, 9);
            chain.reset(m.state, catenae::backing<lag_t>(line));
            due = 10u;
            break;
        case fault::none:
            chain.reset(m.state, catenae::backing<lag_t>(line));
            break;
        }
        const auto                    clock = make_clock(1u, 1u, 64u);
        catenae::frame_clock_state    cst{};
        catenae::midi_queue<4>::state qs{};
        const catenae::midi_queue<4>  q{};
        catenae::sources<4>           src{&clock, &cst, {&qs}, 0u};
        EXPECT_TRUE(q.push(qs, stamped{cc(0u), due - (no_frames ? 74u : 64u)}));
        int calls = 0;
        // A buffer that began at tick 1000 puts a reading of 1020 twenty frames into it, where
        // the clock with no buffer puts it at frame 1020.
        const std::uint32_t unpublished = clock.stamp(cst, 1020u);
        const auto          call        = [&] { play_lagged(chain, m, in, out, src, 1000u, counted{&calls}, level); };
        if (stops) {
            CATENAE_EXPECT_CHECK(expected, call());
        }
        else {
            CATENAE_EXPECT_NO_CHECK(call());
        }
        return stopped{calls, q.front(qs) != nullptr, src.late, clock.stamp(cst, 1020u) != unpublished};
    }

    /// The chain's own audit checks, made for the whole call before the buffer is published, a
    /// call of no frames too: the call did nothing, so no handler ran, the item is still its
    /// queue's front, nothing is counted late and the clock stamps a reading as it did. And the
    /// same calls with no fault, which no check stops: the item handled and taken, late only
    /// where the call has no frame for it.
    template <bool Controlled>
    void audit_checks_stop_a_call_at_its_entry() {
        using catenae::check;
        if constexpr (catenae::detail::k_audit_level) {
            const auto nothing_done = [](const stopped& s, const char* what) {
                EXPECT_EQ(s.handled, 0) << what;
                EXPECT_TRUE(s.kept) << what;
                EXPECT_EQ(s.late, 0u) << what;
                EXPECT_FALSE(s.published) << what;
            };
            for (const bool no_frames : {false, true}) {
                nothing_done(faulty_call<Controlled>(fault::never_reset, no_frames, true, check::state_not_reset),
                             no_frames ? "never reset, no frames" : "never reset");
                nothing_done(faulty_call<Controlled>(fault::backing_changed, no_frames, true, check::backing_changed),
                             no_frames ? "a backing changed, no frames" : "a backing changed");
            }
            nothing_done(faulty_call<Controlled>(fault::backing_over_input, false, true, check::buffers_overlap),
                         "a backing over the input");
        }
        const stopped whole = faulty_call<Controlled>(fault::none, false, false, check::state_not_reset);
        EXPECT_EQ(whole.handled, 1);
        EXPECT_FALSE(whole.kept);
        EXPECT_EQ(whole.late, 0u);
        EXPECT_TRUE(whole.published);
        const stopped none = faulty_call<Controlled>(fault::none, true, false, check::state_not_reset);
        EXPECT_EQ(none.handled, 1);
        EXPECT_FALSE(none.kept);
        EXPECT_EQ(none.late, 1u);
        EXPECT_TRUE(none.published);
    }

    // The chain's own audit checks, made for the whole call before the buffer is published: the
    // clock stamps a reading as it did, no handler has run, the item is still in its queue and
    // nothing is counted late. Through `process` each of these calls stops with the same code.
    // @relation(CAT-PLAY-002, scope=function)
    TEST(play, TheChainsAuditChecksStopACallBeforeAnyHandlerRuns) {
        audit_checks_stop_a_call_at_its_entry<false>();
    }

    // The same faults in a chain that takes a control, whose checks are the other branch of the
    // chain's entry: each stops the call there too, before any handler runs and before the
    // buffer is published.
    // @relation(CAT-PLAY-002, scope=function)
    TEST(play, AControlledChainsAuditChecksStopACallBeforeAnyHandlerRuns) {
        audit_checks_stop_a_call_at_its_entry<true>();
    }

    /// A handler that counts its calls and sets a design asking a line of 17 frames, where 9 are
    /// bound.
    template <typename Chain>
    struct lengthening {
        Chain* chain;
        int*   calls;

        void operator()(const packet&, std::size_t) const noexcept {
            ++*calls;
            catenae::apply_design<lag_t>(*chain, catenae_fixtures::lagged_design{4, 16});
        }
    };

    /// A call of 64 frames whose handler, at frame 10, asks another backing. It passed its
    /// entry's checks, and the handler ran once. At the audit level the piece after the handler
    /// makes the chain's checks again and stops with `check::backing_changed`: frames 0 to 9 are
    /// written and none after. At the boundary level no check is made and the call runs whole.
    template <bool Controlled>
    void a_handler_asks_another_backing() {
        auto chain = make_lagged<Controlled>();
        using c_t  = decltype(chain);
        static catenae::memory_of<c_t> m{};
        m = catenae::memory_of<c_t>{};
        static std::array<float, 200> store{};
        chain.reset(m.state, catenae::backing<lag_t>(catenae::span<float>(store.data(), 9)));
        const catenae::span<const float> in(store.data() + 100, 64);
        constexpr float                  k_unwritten = -7.0f;
        std::vector<float>               out(64, k_unwritten);
        const std::vector<float>         level(64, 0.5f);
        const auto                       clock = make_clock(1u, 1u, 64u);
        catenae::frame_clock_state       cst{};
        catenae::midi_queue<4>::state    qs{};
        const catenae::midi_queue<4>     q{};
        catenae::sources<4>              src{&clock, &cst, {&qs}, 0u};
        ASSERT_TRUE(q.push(qs, stamped{cc(0u), 10u - 64u}));
        int        calls = 0;
        const auto call  = [&] { play_lagged(chain, m, in, out, src, 0u, lengthening<c_t>{&chain, &calls}, level); };
        if constexpr (catenae::detail::k_audit_level) {
            CATENAE_EXPECT_CHECK(catenae::check::backing_changed, call());
        }
        else {
            CATENAE_EXPECT_NO_CHECK(call());
        }
        EXPECT_EQ(calls, 1);
        EXPECT_EQ(q.front(qs), nullptr); // the item was handled and taken before the piece that stopped
        // The input is silence, so a frame written is 0.
        const std::size_t written = catenae::detail::k_audit_level ? 10u : 64u;
        for (std::size_t i = 0; i < out.size(); ++i) {
            EXPECT_EQ(out[i], i < written ? 0.0f : k_unwritten) << "frame " << i;
        }
    }

    // The checks of each piece, which the entry's cannot make: what a handler did between two
    // pieces. In a chain with no control and in one that takes a control.
    // @relation(CAT-PLAY-002, scope=function)
    TEST(play, AHandlerThatAsksAnotherBackingStopsTheCallInThePieceAfterItAtTheAuditLevel) {
        a_handler_asks_another_backing<false>();
        a_handler_asks_another_backing<true>();
    }

    // One array holds the control in its values 0 to 63 and the output in its values 36 to 99, and
    // an item falls due at frame 30. The call overlaps as a whole and in neither piece: frames 0
    // to 29 read the control's values 0 to 29 and write 36 to 65, and frames 30 to 63 read 30 to
    // 63 and write 66 to 99. Only a check of the whole call, at the entry, sees it.
    // @relation(CAT-PLAY-002, CAT-CHAIN-033, scope=function)
    TEST(play, AControlOverTheOutputAsAWholeCallIsCaughtAtTheAuditLevel) {
        const auto chain = catenae::chain(swept_t{});
        using c_t        = decltype(chain);
        static catenae::memory_of<c_t> m{};
        m = catenae::memory_of<c_t>{};
        chain.reset(m.state);
        const auto                       clock = make_clock(1u, 1u, 64u);
        catenae::frame_clock_state       cst{};
        catenae::midi_queue<4>::state    qs{};
        const catenae::midi_queue<4>     q{};
        catenae::sources<4>              src{&clock, &cst, {&qs}, 0u};
        std::vector<float>               store(100, 0.25f);
        std::vector<float>               apart(64, 0.25f);
        const std::vector<float>         in(64, 0.5f);
        const catenae::span<const float> over(store.data(), 64);
        const catenae::span<float>       out(store.data() + 36, 64);
        ASSERT_TRUE(q.push(qs, stamped{cc(0u), 30u - 64u}));
        int calls = 0;
        if constexpr (catenae::detail::k_audit_level) {
            CATENAE_EXPECT_CHECK(
                catenae::check::buffers_overlap,
                static_cast<void>(catenae::play(chain, m, catenae::span<const float>(in), out, src, 0u, counted{&calls},
                                                catenae::control<swept_t, catenae::unit::level>(over))));
            EXPECT_EQ(calls, 0);
            EXPECT_NE(q.front(qs), nullptr);
        }
        // A control apart from the output: no check, the item handled at its frame.
        CATENAE_EXPECT_NO_CHECK(
            static_cast<void>(catenae::play(chain, m, catenae::span<const float>(in), out, src, 0u, counted{&calls},
                                            catenae::control<swept_t, catenae::unit::level>(apart))));
        EXPECT_EQ(calls, 1);
    }

    /// A handler that stamps one reading of the counter each time it is called.
    struct stamping {
        const catenae::frame_clock*   clock;
        catenae::frame_clock_state*   state;
        std::uint32_t                 reading;
        std::array<std::uint32_t, 2>* seen;
        std::size_t*                  count;

        void operator()(const packet&, std::size_t) const noexcept {
            if (*count < seen->size()) {
                (*seen)[*count] = clock->stamp(*state, reading);
            }
            ++*count;
        }
    };

    // The second call begins at tick 140, where a buffer of 64 frames at two ticks a frame would
    // begin at 128, so a reading of 150 tells the two buffers apart: frame 64 + 10 / 2 = 69 from
    // the second's start, and 150 / 2 = 75 from the first's. The handler of an item at the call's
    // frame 0, before any piece, and of one at frame 10, after the first, each stamp it. Where
    // `end` stands no stamp can show, since a stamp reads the published buffer and not the count of
    // frames: it is shown by the clock's own word, the audio side's next frame, which a handler of
    // the third call still reads as that call's first frame, 128, and which is 192 after the call.
    // @relation(CAT-PLAY-003, scope=function)
    TEST(play, TheBufferIsPublishedBeforeTheFirstPieceAndCountedAfterTheLast) {
        const mono_t                      chain = make_mono();
        static catenae::memory_of<mono_t> m{};
        m = catenae::memory_of<mono_t>{};
        chain.reset(m.state);
        const auto                    clock = make_clock(2u, 1u, 64u);
        catenae::frame_clock_state    cst{};
        catenae::midi_queue<4>::state qs{};
        const catenae::midi_queue<4>  q{};
        catenae::sources<4>           src{&clock, &cst, {&qs}, 0u};
        const std::vector<float>      in(64, 1.0f);
        std::vector<float>            out(64);
        EXPECT_EQ(catenae::play(chain, m, in, out, src, 0u, ignore{}), 64u);
        ASSERT_TRUE(q.push(qs, stamped{cc(1u), 0u}));  // due at frame 64, the second call's first
        ASSERT_TRUE(q.push(qs, stamped{cc(2u), 10u})); // due at frame 74, its frame 10
        std::array<std::uint32_t, 2> seen{};
        std::size_t                  count = 0;
        EXPECT_EQ(catenae::play(chain, m, in, out, src, 140u, stamping{&clock, &cst, 150u, &seen, &count}), 64u);
        ASSERT_EQ(count, 2u);
        EXPECT_EQ(seen[0], 64u + ((150u - 140u) / 2u));
        EXPECT_EQ(seen[1], 64u + ((150u - 140u) / 2u));
        EXPECT_EQ(src.late, 0u);
        // Its 64 frames were counted: the third buffer's first frame is 128. And a call's frames
        // are counted after its last piece: at the third call's frame 10, after a piece of ten
        // frames, the next frame is still 128.
        ASSERT_TRUE(q.push(qs, stamped{cc(3u), 74u})); // due at frame 138, the third call's frame 10
        std::uint32_t next_in_handler = 0u;
        std::size_t   handled_at      = 0u;
        EXPECT_EQ(catenae::play(chain, m, in, out, src, 300u,
                                [&](const packet&, std::size_t frame) noexcept {
                                    next_in_handler = cst.next_frame;
                                    handled_at      = frame;
                                }),
                  64u);
        EXPECT_EQ(clock.stamp(cst, 320u), 128u + ((320u - 300u) / 2u));
        EXPECT_EQ(handled_at, 10u);
        EXPECT_EQ(next_in_handler, 128u);
        EXPECT_EQ(cst.next_frame, 192u);
    }

    /// A handler that asks, each time, whether the packet it was given is its queue's front.
    struct fronted {
        const catenae::midi_queue<4>*  queue;
        catenae::midi_queue<4>::state* state;
        std::array<bool, 2>*           was_front;
        std::size_t*                   count;

        void operator()(const packet& p, std::size_t) const noexcept {
            const stamped* front = queue->front(*state);
            if (*count < was_front->size()) {
                (*was_front)[*count] = front != nullptr && &front->what == &p;
            }
            ++*count;
        }
    };

    // The handler reads the queue's own slot, which stays the consumer's until the item is
    // taken: taken first, the slot would be the producer's to write while the handler read it.
    // @relation(CAT-PLAY-006, scope=function)
    TEST(play, AnItemIsItsQueuesFrontWhileItsHandlerRunsAndIsTakenAfter) {
        const mono_t                      chain = make_mono();
        static catenae::memory_of<mono_t> m{};
        m = catenae::memory_of<mono_t>{};
        chain.reset(m.state);
        const auto                    clock = make_clock(2u, 1u, 64u);
        catenae::frame_clock_state    cst{};
        catenae::midi_queue<4>::state qs{};
        const catenae::midi_queue<4>  q{};
        catenae::sources<4>           src{&clock, &cst, {&qs}, 0u};
        const std::vector<float>      in(64, 1.0f);
        std::vector<float>            out(64);
        ASSERT_TRUE(q.push(qs, stamped{cc(1u), 5u - 64u}));
        ASSERT_TRUE(q.push(qs, stamped{cc(2u), 9u - 64u}));
        std::array<bool, 2> was_front{};
        std::size_t         count = 0;
        EXPECT_EQ(catenae::play(chain, m, in, out, src, 0u, fronted{&q, &qs, &was_front, &count}), 64u);
        ASSERT_EQ(count, 2u);
        EXPECT_TRUE(was_front[0]);
        EXPECT_TRUE(was_front[1]);
        EXPECT_EQ(q.front(qs), nullptr);
    }

    // Queue 0 holds an item due at the call's frame 0, on time; queue 1 one whose frame, ten
    // before the call, has passed. Both are applied at frame 0, the lower queue's first, and one
    // is late: the count is the taken item's, not that of any front looked at.
    // @relation(CAT-PLAY-004, CAT-PLAY-005, scope=function)
    TEST(play, OneLateItemBesideAnItemOnTimeInAnotherQueueCountsOne) {
        const mono_t                      chain = make_mono();
        static catenae::memory_of<mono_t> m{};
        m = catenae::memory_of<mono_t>{};
        chain.reset(m.state);
        const auto                    clock = make_clock(2u, 1u, 64u);
        catenae::frame_clock_state    cst{};
        catenae::midi_queue<4>::state q0{};
        catenae::midi_queue<4>::state q1{};
        const catenae::midi_queue<4>  q{};
        catenae::sources<4, 4>        src{&clock, &cst, {&q0, &q1}, 0u};
        const std::vector<float>      in(64, 1.0f);
        std::vector<float>            out(64);
        ASSERT_TRUE(q.push(q0, stamped{cc(1u), 0u - 64u})); // due at frame 0
        ASSERT_TRUE(q.push(q1, stamped{cc(2u), 0u - 74u})); // due ten frames before the call
        recorded got{};
        EXPECT_EQ(catenae::play(chain, m, in, out, src, 0u, record{&got}), 64u);
        ASSERT_EQ(got.count, 2u);
        EXPECT_EQ(got.values[0], 1u);
        EXPECT_EQ(got.values[1], 2u);
        EXPECT_EQ(got.frames[0], 0u);
        EXPECT_EQ(got.frames[1], 0u);
        EXPECT_EQ(src.late, 1u);
    }

    // Both queues hold an item whose frame has passed, queue 1's the older by its stamp, and
    // each a second one behind it. Late items are all at the frame the call has reached, so they
    // are taken the lower queue first and not by stamp, each queue's own order kept.
    // @relation(CAT-PLAY-005, scope=function)
    TEST(play, LateItemsOfTwoQueuesAreTakenTheLowerQueueFirst) {
        const mono_t                      chain = make_mono();
        static catenae::memory_of<mono_t> m{};
        m = catenae::memory_of<mono_t>{};
        chain.reset(m.state);
        const auto                    clock = make_clock(2u, 1u, 64u);
        catenae::frame_clock_state    cst{};
        catenae::midi_queue<4>::state q0{};
        catenae::midi_queue<4>::state q1{};
        const catenae::midi_queue<4>  q{};
        catenae::sources<4, 4>        src{&clock, &cst, {&q0, &q1}, 0u};
        const std::vector<float>      in(64, 1.0f);
        std::vector<float>            out(64);
        ASSERT_TRUE(q.push(q0, stamped{cc(1u), 0u - 70u})); // six frames before the call
        ASSERT_TRUE(q.push(q0, stamped{cc(2u), 0u - 68u})); // four
        ASSERT_TRUE(q.push(q1, stamped{cc(3u), 0u - 90u})); // twenty-six: older than both of queue 0's
        ASSERT_TRUE(q.push(q1, stamped{cc(4u), 0u - 69u})); // five
        recorded got{};
        EXPECT_EQ(catenae::play(chain, m, in, out, src, 0u, record{&got}), 64u);
        ASSERT_EQ(got.count, 4u);
        for (std::size_t i = 0; i < 4; ++i) {
            EXPECT_EQ(got.values[i], i + 1u) << "item " << i;
            EXPECT_EQ(got.frames[i], 0u) << "item " << i;
        }
        EXPECT_EQ(src.late, 4u);
    }

    // The producer reads its counter in frame 61 of the first buffer and is held for three frames
    // or more: the second call, frames 64 to 127, has looked at the queue and found it empty when
    // the item is pushed. Its frame, 61 + 64 = 125, has passed when the third call finds it, so it
    // is applied at that call's frame 0 and counted late, though no call is longer than the
    // latency. Pushed before the second call looked, the same stamp is that call's frame 61.
    // @relation(CAT-PLAY-009, scope=function)
    TEST(play, AnItemPushedAfterItsCallLookedAtItsQueueIsLateInTheNextCall) {
        for (const bool held : {true, false}) {
            const mono_t                      chain = make_mono();
            static catenae::memory_of<mono_t> m{};
            m = catenae::memory_of<mono_t>{};
            chain.reset(m.state);
            const auto                    clock = make_clock(2u, 1u, 64u);
            catenae::frame_clock_state    cst{};
            catenae::midi_queue<4>::state qs{};
            const catenae::midi_queue<4>  q{};
            catenae::sources<4>           src{&clock, &cst, {&qs}, 0u};
            const std::vector<float>      in(64, 1.0f);
            std::vector<float>            out(64);
            recorded                      got{};
            EXPECT_EQ(catenae::play(chain, m, in, out, src, 0u, record{&got}), 64u);
            const std::uint32_t stamp = clock.stamp(cst, (2u * 61u) + 1u);
            ASSERT_EQ(stamp, 61u);
            if (!held) {
                ASSERT_TRUE(q.push(qs, stamped{cc(9u), stamp}));
            }
            EXPECT_EQ(catenae::play(chain, m, in, out, src, 128u, record{&got}), 64u);
            if (held) {
                EXPECT_EQ(got.count, 0u);
                ASSERT_TRUE(q.push(qs, stamped{cc(9u), stamp}));
            }
            EXPECT_EQ(catenae::play(chain, m, in, out, src, 256u, record{&got}), 64u);
            ASSERT_EQ(got.count, 1u);
            EXPECT_EQ(got.values[0], 9u);
            EXPECT_EQ(got.frames[0], held ? 0u : 61u);
            EXPECT_EQ(src.late, held ? 1u : 0u);
        }
    }

    // The fourth reason: the audio side counted frames it missed past the item's frame. A counter
    // of two ticks a frame, buffers of 64 frames and a latency of 64. The first call begins at
    // tick 0, and the second, due at tick 128, is not made: the audio side stalls until tick 512,
    // 384 ticks and 192 frames. A producer reads the counter at tick 200, in the stall, and pushes
    // at once: under the first buffer, still the latest, the reading is frame 200 / 2 = 100, so
    // the item is due at frame 164. No producer was held, no buffer began between the reading and
    // the push, and no stamp is ahead of it in its queue.
    // Counted, `end(state, 192)` before the call that resumes: that call's first frame is
    // 64 + 192 = 256, past frame 164, which no call held, so the item is applied where the call
    // stands, its frame 0, and counted late.
    // Not counted: the call that resumes begins at frame 64, and the stamp ran ahead of it. The
    // item is due 100 frames into a call of 64, so it stays; the call after, frames 128 to 191,
    // applies it at its frame 164 - 128 = 36, and nothing is late.
    // @relation(CAT-PLAY-009, scope=function)
    TEST(play, AnItemWhoseFrameTheAudioSideCountedAsMissedIsLate) {
        for (const bool counted_as_missed : {true, false}) {
            const mono_t                      chain = make_mono();
            static catenae::memory_of<mono_t> m{};
            m = catenae::memory_of<mono_t>{};
            chain.reset(m.state);
            const auto                    clock = make_clock(2u, 1u, 64u);
            catenae::frame_clock_state    cst{};
            catenae::midi_queue<4>::state qs{};
            const catenae::midi_queue<4>  q{};
            catenae::sources<4>           src{&clock, &cst, {&qs}, 0u};
            const std::vector<float>      in(64, 1.0f);
            std::vector<float>            out(64);
            recorded                      got{};
            EXPECT_EQ(catenae::play(chain, m, in, out, src, 0u, record{&got}), 64u);
            const std::uint32_t stamp = clock.stamp(cst, 200u);
            ASSERT_EQ(stamp, 100u);
            ASSERT_TRUE(q.push(qs, stamped{cc(5u), stamp}));
            if (counted_as_missed) {
                clock.end(cst, 192u); // the frames 64 to 255, which no call held
            }
            EXPECT_EQ(catenae::play(chain, m, in, out, src, 512u, record{&got}), 64u);
            EXPECT_EQ(clock.stamp(cst, 512u), counted_as_missed ? 256u : 64u); // the resumed buffer's first frame
            EXPECT_EQ(got.count, counted_as_missed ? 1u : 0u);
            EXPECT_EQ(catenae::play(chain, m, in, out, src, 640u, record{&got}), 64u);
            ASSERT_EQ(got.count, 1u);
            EXPECT_EQ(got.values[0], 5u);
            EXPECT_EQ(got.frames[0], counted_as_missed ? 0u : 36u);
            EXPECT_EQ(src.late, counted_as_missed ? 1u : 0u);
            EXPECT_EQ(q.front(qs), nullptr);
        }
    }

    // The frame an item falls due on is a signed distance of 32 bits: its stamp plus the latency,
    // less the call's first frame. With a taken latency L, an item stamped k frames past the
    // call's first frame is on time while k + L is under 2^31: here a later call's, left at its
    // queue's front. At k + L of 2^31 the distance reads as 2^31 frames before the call, so the
    // item is one whose frame has passed: applied at frame 0 and counted late. With the largest
    // latency the clock takes that is a stamp one frame into the call. The same at a first frame
    // the sum wraps past, and at one in the frames' upper half.
    // @relation(CAT-PLAY-010, scope=function)
    TEST(play, AStampPlusTheLatency2To31FramesPastTheCallsFirstFrameIsReadAsPassed) {
        constexpr std::uint32_t k_half = 0x80000000u;
        for (const std::uint32_t latency : {0x7FFFFFFFu, 0x40000000u, 64u}) {
            for (const std::uint32_t first : {0u, 0xFFFFFFE0u, 0x7FFFFFF0u}) {
                for (const bool past : {false, true}) {
                    const mono_t                      chain = make_mono();
                    static catenae::memory_of<mono_t> m{};
                    m = catenae::memory_of<mono_t>{};
                    chain.reset(m.state);
                    const auto                    clock = make_clock(2u, 1u, latency);
                    catenae::frame_clock_state    cst{};
                    catenae::midi_queue<4>::state qs{};
                    const catenae::midi_queue<4>  q{};
                    catenae::sources<4>           src{&clock, &cst, {&qs}, 0u};
                    const std::vector<float>      in(64, 1.0f);
                    std::vector<float>            out(64);
                    // The audio side counts `first` frames, so the call's first frame is `first`.
                    static_cast<void>(clock.begin(cst, 0u));
                    clock.end(cst, first);
                    const std::uint32_t k = k_half - latency - (past ? 0u : 1u);
                    ASSERT_TRUE(q.push(qs, stamped{cc(7u), first + k}));
                    recorded got{};
                    EXPECT_EQ(catenae::play(chain, m, in, out, src, 0u, record{&got}), 64u);
                    EXPECT_EQ(clock.stamp(cst, 0u), first);
                    SCOPED_TRACE(::testing::Message() << "latency " << latency << ", first frame " << first
                                                      << ", stamped " << k << " frames past it");
                    if (past) {
                        ASSERT_EQ(got.count, 1u);
                        EXPECT_EQ(got.values[0], 7u);
                        EXPECT_EQ(got.frames[0], 0u);
                        EXPECT_EQ(src.late, 1u);
                        EXPECT_EQ(q.front(qs), nullptr);
                    }
                    else {
                        EXPECT_EQ(got.count, 0u);
                        EXPECT_EQ(src.late, 0u);
                        ASSERT_NE(q.front(qs), nullptr);
                        EXPECT_EQ(q.front(qs)->stamp, first + k);
                    }
                }
            }
        }
    }

    // No queue: the call is the chain's own, bit for bit, and its buffer is still published. The
    // battery's warning set compiles it, so a parameter named only in the fold over the queues
    // is an error here.
    // @relation(CAT-PLAY-003, CAT-PLAY-005, scope=function)
    TEST(play, ACallWithNoQueueIsTheChainsCallAndPublishesItsBuffer) {
        const mono_t                      chain = make_mono();
        static catenae::memory_of<mono_t> m{};
        static catenae::memory_of<mono_t> rm{};
        m  = catenae::memory_of<mono_t>{};
        rm = catenae::memory_of<mono_t>{};
        chain.reset(m.state);
        chain.reset(rm.state);
        const auto                 clock = make_clock(2u, 1u, 64u);
        catenae::frame_clock_state cst{};
        catenae::sources_of<>      src{&clock, &cst, {}, 0u};
        const std::vector<float>   in = noise(64);
        std::vector<float>         out(64);
        std::vector<float>         rout(64);
        EXPECT_EQ(catenae::play(chain, m, in, out, src, 40u, ignore{}), 64u);
        EXPECT_EQ(chain.process(rm, in, rout), 64u);
        EXPECT_EQ(std::memcmp(out.data(), rout.data(), out.size() * sizeof(float)), 0);
        EXPECT_EQ(clock.stamp(cst, 40u + (2u * 17u)), 17u);
        EXPECT_EQ(src.late, 0u);
    }

    // A span of fixed extent in and a std::array out: `process` takes the pair as views and
    // checks it as it runs, returning the frames; `play` returns what `process` does, and checks
    // the two extents by the compiler (the compile-fail case play_fixed_mixed_output_too_small).
    // @relation(CAT-PLAY-001, scope=function)
    TEST(play, AFixedSpanAndAnArrayReturnTheFramesAsProcessDoes) {
        voice_t                            chain = make_voice();
        static catenae::memory_of<voice_t> m{};
        m = catenae::memory_of<voice_t>{};
        chain.reset(m.state);
        const auto                               clock = make_clock(2u, 1u, k_frames);
        catenae::frame_clock_state               cst{};
        catenae::midi_queue<4>::state            qs{};
        catenae::sources<4>                      src{&clock, &cst, {&qs}, 0u};
        const std::vector<float>                 in = noise(k_frames * 2);
        catenae::span<const float, k_frames * 2> fixed_in(in.data(), k_frames * 2);
        std::array<float, k_frames * 2>          fixed_out{};
        std::vector<float>                       cut(k_frames, 0.2f);
        static_assert(std::is_same<decltype(chain.process(m, fixed_in, fixed_out, cutoff_t(cut))), std::size_t>::value,
                      "process takes a fixed span and an array as views");
        static_assert(
            std::is_same<decltype(catenae::play(chain, m, fixed_in, fixed_out, src, 0u, ignore{}, cutoff_t(cut))),
                         std::size_t>::value,
            "play returns what process returns of the same arguments");
        EXPECT_EQ(catenae::play(chain, m, fixed_in, fixed_out, src, 0u, ignore{}, cutoff_t(cut)), k_frames);
    }

#if defined(CATENAE_TEST_THREADS)
    /// What the audio thread saw of the items a producer on another thread pushed.
    struct heard {
        std::uint32_t call;    ///< the buffer being played
        std::uint32_t handled; ///< items handled
        std::uint32_t skipped; ///< items whose number is not the one before's plus one
        std::uint32_t early;   ///< items handled before their stamp plus the latency
        std::uint32_t after;   ///< items handled after it
        std::uint32_t cut;     ///< items handled at a frame other than a call's first
        std::uint32_t last;    ///< the last item's number, counted from 1
    };

    struct hearing {
        heard* into;

        void operator()(const packet& p, std::size_t frame) const noexcept {
            heard&              h      = *into;
            const std::uint32_t number = p.words[1];
            const std::uint32_t due    = p.words[2] + static_cast<std::uint32_t>(k_frames);
            const std::uint32_t at =
                (h.call * static_cast<std::uint32_t>(k_frames)) + static_cast<std::uint32_t>(frame);
            const auto distance = static_cast<std::int32_t>(at - due);
            h.skipped += number != h.last + 1u ? 1u : 0u;
            h.early += distance < 0 ? 1u : 0u;
            h.after += distance > 0 ? 1u : 0u;
            h.cut += frame != 0 ? 1u : 0u;
            h.last = number;
            ++h.handled;
        }
    };

    /// The producer's side of the two threads' test: what it shares with the audio thread, and
    /// its own counter's last reading, random numbers and count of refused pushes, which the test
    /// reads after the thread has joined.
    struct producing {
        const catenae::frame_clock*       clock;
        catenae::frame_clock_state*       clock_state;
        catenae::midi_queue<16>::state*   queue_state;
        const std::atomic<std::uint32_t>* began; ///< the tick the buffer being played began at
        const std::atomic<bool>*          stop;  ///< the audio side gave up
        std::uint32_t                     reading;
        std::uint32_t                     x;
        std::uint32_t                     refused;
    };

    /// A buffer's ticks in the two threads' test, two to the frame.
    constexpr std::uint32_t k_buffer_ticks = 2u * static_cast<std::uint32_t>(k_frames);

    /// One reading of the counter stamped and pushed as item `number`: whether the queue kept it.
    /// The counter never falls: it is up to seven ticks past the buffer's start, or past the last
    /// reading where that is later (as a signed distance, so the counter may wrap), and never past
    /// the last tick of the buffer being played. Without that end each refused push took the counter
    /// further on, and a producer that tried faster than the calls ran stamped items ever further
    /// ahead of them, none due.
    bool stamp_and_push(producing& p, std::uint32_t number) noexcept {
        p.x ^= p.x << 13u;
        p.x ^= p.x >> 17u;
        p.x ^= p.x << 5u;
        const std::uint32_t start = p.began->load();
        const std::uint32_t from  = static_cast<std::int32_t>(p.reading - start) > 0 ? p.reading - start : 0u;
        p.reading                 = start + std::min(from + (p.x % 8u), k_buffer_ticks - 1u);
        const std::uint32_t stamp = p.clock->stamp(*p.clock_state, p.reading);
        return catenae::midi_queue<16>{}.push(*p.queue_state,
                                              stamped{packet{{0x40B00700u, number, stamp, p.reading}}, stamp});
    }

    /// Item `number` pushed until the queue keeps it, read and stamped again each time, each
    /// refused push counted and, where `yields`, the thread yielding after it. False where the
    /// audio side gave up first.
    bool push_until_kept(producing& p, std::uint32_t number, bool yields) noexcept {
        while (!stamp_and_push(p, number)) {
            if (p.stop->load()) {
                return false;
            }
            ++p.refused;
            if (yields) {
                std::this_thread::yield();
            }
        }
        return true;
    }

    /// The producer's thread: `items` items numbered from 1, yielding after a refused push only
    /// past the first `free`. Whether every item was kept.
    bool produce(producing& p, std::uint32_t items, std::uint32_t free) noexcept {
        for (std::uint32_t i = 1; i <= items; ++i) {
            if (!push_until_kept(p, i, i > free)) {
                return false;
            }
        }
        return true;
    }

    // The composition under two threads, which the thread sanitizer's leg runs: a producer reads
    // the counter, stamps its reading from the clock and pushes, while the audio thread plays
    // buffers of 64 frames, publishing each. The counter is up to seven ticks past the tick the
    // audio thread's buffer began at, or past the producer's last reading where that is later, and
    // within the buffer, so it never falls, stamps fall anywhere in a buffer, and an item is due
    // in the buffer after the one it was read in, however fast the producer tries. It pushes an
    // item until the queue keeps it, reading and stamping again each time. For the first 2000
    // items neither thread yields, so on several cores the two run at once; after them each yields
    // where it has nothing to do, so one core hands over without waiting for a time slice.
    // Whatever the interleaving: every item kept is handled once, in the order pushed; every push
    // refused is counted dropped; none is handled before its stamp plus the latency; and those
    // handled after it are the ones counted late.
    // @relation(CAT-PLAY-004, CAT-PLAY-005, CAT-PLAY-006, scope=function)
    TEST(play, AProducerOnAnotherThreadStampsAndPushesWhileTheCallsRun) {
        constexpr std::uint32_t           k_items = 20000u;
        constexpr std::uint32_t           k_free  = 2000u; // items for which neither thread yields
        const mono_t                      chain   = make_mono();
        static catenae::memory_of<mono_t> m{};
        m = catenae::memory_of<mono_t>{};
        chain.reset(m.state);
        const auto                            clock = make_clock(2u, 1u, static_cast<std::uint32_t>(k_frames));
        static catenae::frame_clock_state     cst{};
        static catenae::midi_queue<16>::state qs{};
        cst = catenae::frame_clock_state{};
        qs  = catenae::midi_queue<16>::state{};
        const catenae::midi_queue<16> q{};
        catenae::sources<16>          src{&clock, &cst, {&qs}, 0u};
        const std::vector<float>      in(k_frames, 1.0f);
        std::vector<float>            out(k_frames);
        std::atomic<std::uint32_t>    began{0u}; // the tick the buffer being played began at
        std::atomic<bool>             go{false};
        std::atomic<bool>             finished{false};
        std::atomic<bool>             stop{false}; // the audio side gave up: a failure, not a hang
        producing                     side{&clock, &cst, &qs, &began, &stop, 0u, 2463534242u, 0u};
        std::thread                   producer([&] {
            while (!go.load()) {
            }
            if (produce(side, k_items, k_free)) {
                finished.store(true);
            }
        });
        heard                         h{};
        const auto                    deadline = std::chrono::steady_clock::now() + std::chrono::seconds(120);
        go.store(true);
        while (!finished.load() || q.front(qs) != nullptr) {
            const std::uint32_t ticks = h.call * k_buffer_ticks;
            began.store(ticks);
            const std::size_t written = catenae::play(chain, m, in, out, src, ticks, hearing{&h});
            ++h.call;
            if (written != k_frames || ((h.call % 65536u) == 0u && std::chrono::steady_clock::now() > deadline)) {
                stop.store(true); // an item no call finds due would keep both threads here
                break;
            }
            if (h.last >= k_free && (h.call % 64u) == 0u && q.front(qs) == nullptr) {
                std::this_thread::yield(); // on one core the producer runs now, not a time slice later
            }
        }
        producer.join();
        ASSERT_FALSE(stop.load()) << "a call wrote other than its frames, or the items were not all handled in time";
        EXPECT_EQ(h.handled, k_items);
        EXPECT_EQ(h.skipped, 0u);
        EXPECT_EQ(q.dropped(qs), side.refused);
        EXPECT_EQ(h.early, 0u);
        EXPECT_EQ(h.after, src.late);
        RecordProperty("calls", static_cast<int>(h.call));
        RecordProperty("late", static_cast<int>(src.late));
        RecordProperty("cut", static_cast<int>(h.cut));
        RecordProperty("refused", static_cast<int>(side.refused));
    }
#endif

} // namespace
