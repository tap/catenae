/// @file freeze_battery.cpp
/// @brief The battery of the stage written in freeze.h (guide: A line of your own), run with the
/// library's own on every leg.
//
// Copyright 2026 Timothy Place

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae_test/harness.h"
#include "freeze.h"

namespace {

    bool same(float a, float b) {
        return std::memcmp(&a, &b, sizeof a) == 0;
    }


    /// A freeze over its own line, run by hand.
    template <std::size_t Ch>
    struct rig {
        example::freeze<Ch>                     stage;
        typename example::freeze<Ch>::state     st{};
        typename example::freeze<Ch>::workspace ws{};
        std::vector<float>                      backing;

        explicit rig(const example::freeze_design& design)
        : stage(design)
        , backing(stage.backing_size()) {
            stage.reset(st, backing);
        }

        std::vector<float> run(const std::vector<float>& in) {
            std::vector<float> out(in.size());
            EXPECT_EQ(stage.run(st, ws, in, out), in.size() / Ch);
            return out;
        }

        void set(bool frozen, float speed) {
            example::freeze_design d = stage.design();
            d.frozen                 = frozen;
            d.speed                  = speed;
            stage.set_design(d);
        }
    };


    /// Frames 1 to n of a mono ramp, each its own number.
    std::vector<float> ramp(std::size_t n) {
        std::vector<float> v(n);
        for (std::size_t i = 0; i < n; ++i) {
            v[i] = static_cast<float>(i + 1);
        }
        return v;
    }

    // ANCHOR: battery
    // @relation(CAT-STAGE-009, CAT-STAGE-010, CAT-STAGE-011, CAT-STAGE-012, CAT-STAGE-025, CAT-LINE-002,
    // scope=function)
    TEST(freeze, PassesTheGenericTests) {
        for (const bool frozen : {false, true}) {
            for (const float speed : {1.0f, -0.75f, 0.5f}) {
                const example::freeze<2> stage{{40u, 17u, speed, frozen}};
                EXPECT_TRUE(catenae_test::reset_ignores_storage(stage, 200));
                EXPECT_TRUE(catenae_test::counts_are_exact(stage, 200));
                EXPECT_TRUE(catenae_test::arrival_numbers_hold(stage, true, 64));
                EXPECT_TRUE(catenae_test::splitting_is_bit_exact(stage, 300));
            }
        }
    }
    // ANCHOR_END: battery

    // ANCHOR: card_tests
    // Not frozen, every frame leaves as it came, bit for bit, and is written into the line.
    // @relation(CAT-LINE-003, scope=function)
    TEST(freeze, NotFrozenItIsItsInput) {
        rig<2>                   r{{8u, 4u, 1.0f, false}};
        const std::vector<float> in{0.25f, -1.0f, 3.0e-39f, 7.0f, -0.0f, 0.5f};
        const std::vector<float> out = r.run(in);
        for (std::size_t i = 0; i < in.size(); ++i) {
            EXPECT_TRUE(same(out[i], in[i])) << i;
        }
        EXPECT_EQ(r.st.line.write, 3u);
    }


    // Frozen at a speed of 1, the loop is the L frames before the newest, played forward round and
    // round, the first frame out the one just before the newest; at -1 the same frames backward.
    // Hermite's cubic at a whole time is the frame itself.
    // @relation(CAT-LINE-003, CAT-LINE-006, scope=function)
    TEST(freeze, FrozenItLoopsTheFramesBeforeTheNewest) {
        for (const float speed : {1.0f, -1.0f}) {
            rig<1> r{{8u, 4u, 1.0f, false}};
            static_cast<void>(r.run(ramp(20))); // the newest frame is 20
            r.set(true, speed);
            const std::vector<float>    out = r.run(std::vector<float>(10, 0.0f));
            const std::array<float, 10> forward{19.0f, 16.0f, 17.0f, 18.0f, 19.0f, 16.0f, 17.0f, 18.0f, 19.0f, 16.0f};
            const std::array<float, 10> backward{19.0f, 18.0f, 17.0f, 16.0f, 19.0f, 18.0f, 17.0f, 16.0f, 19.0f, 18.0f};
            for (std::size_t n = 0; n < out.size(); ++n) {
                EXPECT_TRUE(same(out[n], speed > 0.0f ? forward[n] : backward[n])) << speed << ' ' << n;
            }
        }
    }


    // A speed longer than the loop takes the point round as many turns as it passes, so it stays on
    // the loop: on a loop of 4 frames, speeds of 5, 9 and 13 read what 1 reads, and -5, -9 and -13
    // what -1 reads, bit for bit, where one turn a frame would leave the loop.
    // @relation(CAT-LINE-006, scope=function)
    TEST(freeze, ASpeedPastTheLoopStaysOnIt) {
        const auto frozen_at = [](float speed) -> std::vector<float> {
            rig<1> r{{8u, 4u, 1.0f, false}};
            static_cast<void>(r.run(ramp(20)));
            r.set(true, speed);
            return r.run(std::vector<float>(12, 0.0f));
        };
        for (const float base : {1.0f, -1.0f}) {
            const std::vector<float> expect = frozen_at(base);
            for (const float turns : {1.0f, 2.0f, 3.0f}) {
                const float              speed = base * (1.0f + (4.0f * turns)); // 5, 9, 13 frames a frame
                const std::vector<float> out   = frozen_at(speed);
                for (std::size_t n = 0; n < out.size(); ++n) {
                    EXPECT_TRUE(same(out[n], expect[n])) << speed << ' ' << n;
                }
            }
        }
    }


    // Frozen, the line holds what it held: its values and the frame written next do not move, and
    // a second call goes on where the first left off.
    // @relation(CAT-LINE-003, scope=function)
    TEST(freeze, FrozenTheLineHoldsWhatItHeld) {
        rig<1> r{{8u, 4u, 1.0f, false}};
        static_cast<void>(r.run(ramp(20)));
        const std::vector<float> before = r.backing;
        const std::uint32_t      write  = r.st.line.write;
        r.set(true, 1.0f);
        const std::vector<float> first  = r.run(std::vector<float>(3, 5.0f));
        const std::vector<float> second = r.run(std::vector<float>(3, 5.0f));
        EXPECT_EQ(std::memcmp(r.backing.data(), before.data(), before.size() * sizeof(float)), 0);
        EXPECT_EQ(r.st.line.write, write);
        const std::array<float, 6> expect{19.0f, 16.0f, 17.0f, 18.0f, 19.0f, 16.0f};
        for (std::size_t n = 0; n < 3; ++n) {
            EXPECT_TRUE(same(first[n], expect[n])) << n;
            EXPECT_TRUE(same(second[n], expect[n + 3])) << n;
        }
    }


    // At half speed the loop plays an octave down: on a ramp, which Keys' cubic reproduces, each
    // read between two frames is their mean.
    TEST(freeze, AtHalfSpeedEachReadBetweenTwoFramesIsTheirMean) {
        rig<1> r{{16u, 8u, 1.0f, false}};
        static_cast<void>(r.run(ramp(40))); // the newest frame is 40
        r.set(true, 0.5f);
        const std::vector<float> out = r.run(std::vector<float>(4, 0.0f));
        // From 1 frame behind, 39, round to 8.5 behind, 31.5, and on: 32, 32.5.
        const std::array<float, 4> expect{39.0f, 31.5f, 32.0f, 32.5f};
        for (std::size_t n = 0; n < out.size(); ++n) {
            EXPECT_NEAR(out[n], expect[n], 1e-5f) << n;
        }
    }


    // The hold: a loop longer than the line its state was reset with, or a speed that is not a
    // number, reads only frames the line holds: every value out is one that went in.
    // @relation(CAT-LINE-006, scope=function)
    TEST(freeze, EveryTimeIsHeldToTheLine) {
        rig<1> r{{8u, 4u, 1.0f, false}};
        static_cast<void>(r.run(ramp(20)));
        // A design whose line would be far longer, set without a reset.
        r.stage.set_design({100000u, 90000u, 3.75f, true});
        for (const float y : r.run(std::vector<float>(200, 0.0f))) {
            EXPECT_TRUE(y >= 10.0f && y <= 20.0f) << y; // the line holds frames 9 to 20, read inside
        }
        r.set(true, std::numeric_limits<float>::quiet_NaN());
        const std::vector<float> still = r.run(std::vector<float>(5, 0.0f));
        for (std::size_t n = 1; n < still.size(); ++n) {
            EXPECT_TRUE(same(still[n], 19.0f)) << n; // held to Hermite's least, 1 frame behind the newest
        }
    }


    // The card's Limits: a loop of a tone that is not a whole number of its periods steps where it
    // wraps; one of whole periods does not, and is the tone again.
    TEST(freeze, TheLoopsEndsClickUnlessTheyMeet) {
        constexpr double two_pi = 6.283185307179586476925;
        for (const std::uint32_t loop : {100u, 90u}) {
            rig<1>             r{{256u, loop, 1.0f, false}};
            std::vector<float> tone(512);
            for (std::size_t n = 0; n < tone.size(); ++n) {
                tone[n] = static_cast<float>(std::sin(two_pi * 0.02 * static_cast<double>(n))); // 50 frames a period
            }
            static_cast<void>(r.run(tone));
            r.set(true, 1.0f);
            const std::vector<float> out     = r.run(std::vector<float>(400, 0.0f));
            float                    largest = 0.0f;
            for (std::size_t n = 1; n < out.size(); ++n) {
                largest = std::max(largest, std::fabs(out[n] - out[n - 1]));
            }
            // A step of a tone at 0.02 cycles a frame is at most 2 sin(pi 0.02), 0.1256.
            if (loop == 100u) {
                EXPECT_LT(largest, 0.1257f);
            }
            else {
                EXPECT_GT(largest, 0.3f); // the loop's ends a fifth of a period apart
            }
        }
    }


    // The card's Limits: frozen, it never rests, and its tail is 0, so a flush writes nothing.
    TEST(freeze, FrozenItNeverRests) {
        rig<1> r{{8u, 4u, 1.0f, false}};
        static_cast<void>(r.run(ramp(20)));
        r.set(true, 1.0f);
        const std::vector<float> out = r.run(std::vector<float>(10000, 0.0f));
        EXPECT_TRUE(same(out.back(), 18.0f)); // its 10,000th frame: 19, 16, 17, 18, round and round
        EXPECT_EQ(r.stage.tail_frames(), 0u);
    }


    // The card's Limits: a NaN that went in is in every turn of the loop.
    TEST(freeze, ANonFiniteFrameIsInEveryTurn) {
        rig<1>             r{{8u, 4u, 1.0f, false}};
        std::vector<float> in = ramp(20);
        in[17]                = std::numeric_limits<float>::quiet_NaN(); // frame 18
        static_cast<void>(r.run(in));
        r.set(true, 1.0f);
        const std::vector<float> out = r.run(std::vector<float>(12, 0.0f));
        // Hermite's four points around frames 16 to 19 each take frame 18 in some turn.
        for (const std::size_t turn : {0u, 4u, 8u}) {
            bool spoiled = false;
            for (std::size_t n = turn; n < turn + 4; ++n) {
                spoiled = spoiled || std::isnan(out[n]);
            }
            EXPECT_TRUE(spoiled) << turn;
        }
    }
    // ANCHOR_END: card_tests

    // ANCHOR: chain_tests
    // Through a chain, the line the caller's, bound at the chain's reset, and frozen by a design
    // set between calls.
    // @relation(CAT-CHAIN-025, CAT-LINE-002, scope=function)
    TEST(freeze, ItsLineIsTheCallersInAChain) {
        auto                            c = catenae::chain(example::freeze<1>{{8u, 4u, 1.0f, false}});
        catenae::memory_of<decltype(c)> memory{};
        std::vector<float>              line(c.backing_sizes()[0], 9.0f);
        c.reset(memory.state, catenae::backing<example::freeze<1>>(line));
        for (const float v : line) {
            EXPECT_TRUE(same(v, 0.0f));
        }
        const std::vector<float> in = ramp(20);
        std::vector<float>       out(20);
        EXPECT_EQ(c.process(memory, catenae::span<const float>(in), catenae::span<float>(out)), 20u);
        auto design   = c.stage<example::freeze<1>>().design();
        design.frozen = true;
        catenae::apply_design<example::freeze<1>>(c, design);
        std::vector<float> held(5);
        EXPECT_EQ(c.process(memory, catenae::span<const float>(in.data(), 5), catenae::span<float>(held)), 5u);
        const std::array<float, 5> expect{19.0f, 16.0f, 17.0f, 18.0f, 19.0f};
        for (std::size_t n = 0; n < held.size(); ++n) {
            EXPECT_TRUE(same(held[n], expect[n])) << n;
        }
    }
    // ANCHOR_END: chain_tests

} // namespace
