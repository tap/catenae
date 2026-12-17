/// @file test_midi.cpp
/// @brief byte_parser's and translator's contracts (include/catenae/midi.h).
//
// Copyright 2026 Timothy Place
//
// The cases are MIDI 1.0's rules (The Complete MIDI 1.0 Detailed Specification, pp. 5 and 6, 26
// to 30, Appendix A-2) and M2-104-UM's Appendix D.3 and D.1.3, with the documents' own numbers.

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/midi.h"
#include "catenae_test/audio_path.h"

namespace {

    using catenae::byte_parser;
    using catenae::byte_parser_design;
    using catenae::byte_parser_state;
    using catenae::min_center_max;
    using catenae::packet;
    using catenae::translator;
    using catenae::translator_state;

    static_assert(sizeof(byte_parser_state) == 14u && sizeof(translator_state) == 160u
                      && sizeof(catenae::stamped) == 20u,
                  "the parser's state is 14 bytes, the translation's 160, a slot 20");
    static_assert(sizeof(catenae::midi_queue<8>::state) == 172u && sizeof(catenae::midi_queue<32>::state) == 652u,
                  "a MIDI queue of 8 is 172 bytes, of 32 652");
    static_assert(std::is_trivially_default_constructible<byte_parser_state>::value
                      && std::is_trivially_default_constructible<translator_state>::value,
                  "their states are plain storage");
    static_assert(std::is_trivially_copyable<byte_parser>::value && std::is_empty<translator>::value,
                  "the parser and the translation are configurations");

    // The documents' numbers, in a constant expression: D.1's 10 and 87 to 16 bits, M2-115-U's 70
    // and 96 to 32, D.1.3's code on 14 bits.
    static_assert(min_center_max(10u, 7u, 16u) == 0x1400u && min_center_max(87u, 7u, 16u) == 0xAEBAu, "M2-104-UM D.1");
    static_assert(min_center_max(70u, 7u, 32u) == 0x8C30C30Cu && min_center_max(96u, 7u, 32u) == 0xC1041041u,
                  "M2-115-U");
    static_assert(min_center_max(0x2001u, 14u, 32u) == 0x80040020u && min_center_max(0x3FFFu, 14u, 32u) == 0xFFFFFFFFu,
                  "D.1.3 on 14 bits");

    using bytes = std::vector<std::uint8_t>;
    using words = std::vector<std::array<std::uint32_t, 2>>;

    /// The packets `in` makes, byte by byte, through a parser of `group`.
    std::vector<packet> parse(const bytes& in, std::uint32_t group = 0u) {
        const byte_parser   parser{byte_parser_design{group}};
        byte_parser_state   st{};
        std::vector<packet> out;
        for (const std::uint8_t b : in) {
            std::array<packet, 2> got{};
            const std::uint32_t   n = catenae_test::on_audio_path([&]() noexcept { return parser.parse(st, b, got); });
            for (std::uint32_t i = 0; i < n; ++i) {
                out.push_back(got[i]);
            }
        }
        return out;
    }

    /// The packets `in` makes through a parser of `group` and the translation.
    std::vector<packet> translate(const bytes& in, std::uint32_t group = 0u) {
        const byte_parser   parser{byte_parser_design{group}};
        const translator    tr{};
        byte_parser_state   ps{};
        translator_state    ts{};
        std::vector<packet> out;
        for (const std::uint8_t b : in) {
            parser.feed(ps, b, [&](const packet& p) { tr.feed(ts, p, [&](const packet& q) { out.push_back(q); }); });
        }
        return out;
    }

    /// The first two words of each packet; the others must be zero.
    words first_two(const std::vector<packet>& got) {
        words w;
        for (const packet& p : got) {
            EXPECT_EQ(p.words[2], 0u);
            EXPECT_EQ(p.words[3], 0u);
            w.push_back({p.words[0], p.words[1]});
        }
        return w;
    }

    // @relation(CAT-MIDI-002, scope=function)
    TEST(byte_parser, RunningStatus) {
        EXPECT_EQ(first_two(parse({0x90, 60, 100, 62, 90, 64, 0})),
                  (words{{0x20903C64u, 0}, {0x20903E5Au, 0}, {0x20904000u, 0}}));
        EXPECT_EQ(first_two(parse({0xC3, 5, 6})), (words{{0x20C30500u, 0}, {0x20C30600u, 0}})); // one data byte
        EXPECT_EQ(first_two(parse({0xD1, 99})), (words{{0x20D16300u, 0}}));
    }

    // @relation(CAT-MIDI-003, scope=function)
    TEST(byte_parser, RealTimeAnywhereAndAtOnce) {
        EXPECT_EQ(first_two(parse({0x90, 60, 0xF8, 100})), (words{{0x10F80000u, 0}, {0x20903C64u, 0}}));
        EXPECT_EQ(first_two(parse({0xF0, 1, 2, 0xF8, 3, 0xF7})), (words{{0x10F80000u, 0}, {0x30030102u, 0x03000000u}}));
        EXPECT_TRUE(parse({0xF9, 0xFD}).empty());
        EXPECT_EQ(first_two(parse({0xFE})), (words{{0x10FE0000u, 0}}));
        EXPECT_EQ(first_two(parse({0xFA, 0xFB, 0xFC, 0xFF})),
                  (words{{0x10FA0000u, 0}, {0x10FB0000u, 0}, {0x10FC0000u, 0}, {0x10FF0000u, 0}}));
        EXPECT_EQ(first_two(parse({0x90, 60, 100, 0xF8, 62, 90})), // running status kept
                  (words{{0x20903C64u, 0}, {0x10F80000u, 0}, {0x20903E5Au, 0}}));
    }

    // System Reset is sent as any real-time byte: the note under it and the bank held stay.
    // @relation(CAT-MIDI-003, scope=function)
    TEST(byte_parser, SystemResetLeavesTheStates) {
        EXPECT_EQ(first_two(parse({0x90, 60, 0xFF, 100, 62, 90})),
                  (words{{0x10FF0000u, 0}, {0x20903C64u, 0}, {0x20903E5Au, 0}}));
        EXPECT_EQ(first_two(translate({0xB0, 0, 5, 0xFF, 0xC0, 12})),
                  (words{{0x10FF0000u, 0}, {0x40C00001u, 0x0C000500u}}));
    }

    // @relation(CAT-MIDI-002, scope=function)
    TEST(byte_parser, AStatusCutsAMessageShort) {
        EXPECT_EQ(first_two(parse({0x90, 60, 0xB0, 7, 100})), (words{{0x20B00764u, 0}}));
        EXPECT_EQ(first_two(parse({0x90, 60, 0x90, 61, 100})), (words{{0x20903D64u, 0}}));
    }

    // @relation(CAT-MIDI-004, scope=function)
    TEST(byte_parser, SystemCommonClearsRunningStatus) {
        EXPECT_EQ(first_two(parse({0x90, 60, 100, 0xF2, 0x10, 0x20, 62, 90})),
                  (words{{0x20903C64u, 0}, {0x10F21020u, 0}}));
        EXPECT_EQ(first_two(parse({0xF1, 0x23, 0x45})), (words{{0x10F12300u, 0}}));
        EXPECT_EQ(first_two(parse({0xF3, 0x05})), (words{{0x10F30500u, 0}}));
        EXPECT_EQ(first_two(parse({0xF6})), (words{{0x10F60000u, 0}}));
        EXPECT_EQ(first_two(parse({0x90, 60, 100, 0xF4, 62, 90})), (words{{0x20903C64u, 0}}));
        EXPECT_EQ(first_two(parse({0x90, 60, 100, 0xF5, 62, 90})), (words{{0x20903C64u, 0}}));
        EXPECT_EQ(first_two(parse({0x90, 60, 100, 0xF6, 62, 90})), (words{{0x20903C64u, 0}, {0x10F60000u, 0}}));
        EXPECT_EQ(first_two(parse({0x90, 60, 100, 0xF7, 62, 90})), (words{{0x20903C64u, 0}}));
    }

    // @relation(CAT-MIDI-002, scope=function)
    TEST(byte_parser, AStrayF7AndDataWithNoStatusAreDropped) {
        EXPECT_TRUE(parse({0xF7, 1, 2, 3}).empty());
        EXPECT_TRUE(parse({1, 2, 3}).empty());
    }

    // @relation(CAT-MIDI-005, scope=function)
    TEST(byte_parser, SysExInPiecesOfSix) {
        for (int n = 0; n <= 13; ++n) {
            bytes in{0xF0};
            for (int i = 0; i < n; ++i) {
                in.push_back(static_cast<std::uint8_t>(i + 1));
            }
            in.push_back(0xF7);
            const std::vector<packet> p      = parse(in);
            const std::size_t         pieces = n <= 6 ? 1u : static_cast<std::size_t>((n + 5) / 6);
            ASSERT_EQ(p.size(), pieces) << n;
            int seen = 0;
            for (std::size_t i = 0; i < p.size(); ++i) {
                const std::uint32_t kind  = (p[i].words[0] >> 20u) & 0xFu;
                const std::uint32_t count = (p[i].words[0] >> 16u) & 0xFu;
                const std::uint32_t want  = p.size() == 1u ? 0u : i == 0u ? 1u : i + 1u == p.size() ? 3u : 2u;
                EXPECT_EQ(kind, want) << n << " " << i;
                EXPECT_EQ(p[i].message_type(), 3u);
                const std::array<std::uint32_t, 6> b = {(p[i].words[0] >> 8u) & 0xFFu, p[i].words[0] & 0xFFu,
                                                        p[i].words[1] >> 24u,          (p[i].words[1] >> 16u) & 0xFFu,
                                                        (p[i].words[1] >> 8u) & 0xFFu, p[i].words[1] & 0xFFu};
                for (std::uint32_t j = 0; j < 6u; ++j) {
                    EXPECT_EQ(b[j], j < count ? static_cast<std::uint32_t>(seen) + j + 1u : 0u) << n << " " << i;
                }
                seen += static_cast<int>(count);
            }
            EXPECT_EQ(seen, n);
        }
    }

    // @relation(CAT-MIDI-005, scope=function)
    TEST(byte_parser, SysExEndedByAStatusOrAnotherF0) {
        EXPECT_EQ(first_two(parse({0xF0, 1, 2, 3, 0x90, 60, 100})),
                  (words{{0x30030102u, 0x03000000u}, {0x20903C64u, 0}}));
        EXPECT_EQ(first_two(parse({0xF0, 1, 2, 0xF0, 3, 0xF7})), (words{{0x30020102u, 0}, {0x30010300u, 0}}));
        EXPECT_EQ(first_two(parse({0x90, 60, 100, 0xF0, 1, 0xF7, 62, 90})), // SysEx clears running status
                  (words{{0x20903C64u, 0}, {0x30010100u, 0}}));
    }

    // @relation(CAT-MIDI-001, CAT-MIDI-005, scope=function)
    TEST(byte_parser, OneByteTwoPackets) {
        const byte_parser     parser{};
        byte_parser_state     st{};
        std::array<packet, 2> out{};
        EXPECT_EQ(parser.parse(st, 0xF0, out), 0u);
        EXPECT_EQ(parser.parse(st, 0x01, out), 0u);
        ASSERT_EQ(parser.parse(st, 0xF6, out), 2u);
        EXPECT_EQ(out[0].words[0], 0x30010100u);
        EXPECT_EQ(out[1].words[0], 0x10F60000u);
    }

    // @relation(CAT-MIDI-006, scope=function)
    TEST(byte_parser, TheGroupAndItsRange) {
        EXPECT_EQ(first_two(parse({0x90, 60, 100}, 5u)), (words{{0x25903C64u, 0}}));
        EXPECT_EQ(first_two(parse({0xF8, 0xF0, 1, 0xF7}, 15u)), (words{{0x1FF80000u, 0}, {0x3F010100u, 0}}));
        EXPECT_EQ(byte_parser::from_spec({16u}).error(), catenae::status::invalid_argument);
        EXPECT_EQ(byte_parser::from_spec({0xFFFFFFFFu}).error(), catenae::status::invalid_argument);
        ASSERT_TRUE(byte_parser::from_spec(byte_parser_design{}.with_group(15u)).has_value());
        EXPECT_EQ(byte_parser::from_spec({15u})->design().group, 15u);
        EXPECT_EQ(byte_parser{}.design().group, 0u);
        const packet p = parse({0x90, 60, 100}, 9u)[0];
        EXPECT_EQ(p.group(), 9u);
        EXPECT_EQ(p.message_type(), 2u);
    }

    // @relation(CAT-MIDI-001, scope=function)
    TEST(midi, PacketSizes) {
        const std::array<std::uint32_t, 16> want = {1, 1, 1, 2, 2, 4, 1, 1, 2, 2, 2, 3, 3, 4, 4, 4};
        for (std::uint32_t t = 0; t < 16u; ++t) {
            EXPECT_EQ(catenae::packet_words(t), want[t]) << t;
        }
    }

    // @relation(CAT-MIDI-008, scope=function)
    TEST(min_center_max, TheDocumentsNumbersAndItsEnds) {
        EXPECT_EQ(min_center_max(0u, 7u, 16u), 0u);
        EXPECT_EQ(min_center_max(64u, 7u, 16u), 0x8000u);
        EXPECT_EQ(min_center_max(127u, 7u, 16u), 0xFFFFu);
        EXPECT_EQ(min_center_max(64u, 7u, 32u), 0x80000000u);
        EXPECT_EQ(min_center_max(127u, 7u, 32u), 0xFFFFFFFFu);
        EXPECT_EQ(min_center_max(0x2000u, 14u, 32u), 0x80000000u);
        EXPECT_EQ(min_center_max(1u, 7u, 16u), 0x200u);
        EXPECT_EQ(min_center_max(0x3000u, 14u, 32u), 0xC0020010u);
        EXPECT_EQ(min_center_max(0x3FFEu, 14u, 32u), 0xFFFBFFDFu);
        for (std::uint32_t v = 1; v < 128u; ++v) {
            EXPECT_GT(min_center_max(v, 7u, 32u), min_center_max(v - 1u, 7u, 32u)) << v;
            EXPECT_GT(min_center_max(v, 7u, 16u), min_center_max(v - 1u, 7u, 16u)) << v;
        }
        std::uint32_t falls = 0;
        for (std::uint32_t v = 1; v < 16384u; ++v) {
            falls += min_center_max(v, 14u, 32u) > min_center_max(v - 1u, 14u, 32u) ? 0u : 1u;
        }
        EXPECT_EQ(falls, 0u);
    }

    // @relation(CAT-MIDI-007, CAT-MIDI-008, scope=function)
    TEST(translator, NotesAndPressure) {
        EXPECT_EQ(first_two(translate({0x91, 60, 127, 60, 0})),
                  (words{{0x40913C00u, 0xFFFF0000u}, {0x40813C00u, 0x80000000u}}));
        EXPECT_EQ(first_two(translate({0x80, 60, 64})), (words{{0x40803C00u, 0x80000000u}}));
        EXPECT_EQ(first_two(translate({0x80, 60, 10})), (words{{0x40803C00u, 0x14000000u}}));
        EXPECT_EQ(first_two(translate({0x90, 60, 10, 0xA0, 60, 70, 0xD0, 96})),
                  (words{{0x40903C00u, 0x14000000u}, {0x40A03C00u, 0x8C30C30Cu}, {0x40D00000u, 0xC1041041u}}));
    }

    // @relation(CAT-MIDI-007, scope=function)
    TEST(translator, ControllersAndPitchBend) {
        EXPECT_EQ(first_two(translate({0xB2, 74, 64})), (words{{0x40B24A00u, 0x80000000u}}));
        EXPECT_EQ(first_two(translate({0xE0, 0x00, 0x40, 0xE0, 0x7F, 0x7F, 0xE0, 0x01, 0x40})),
                  (words{{0x40E00000u, 0x80000000u}, {0x40E00000u, 0xFFFFFFFFu}, {0x40E00000u, 0x80040020u}}));
        EXPECT_EQ(first_two(translate({0xB0, 7, 100, 39, 50})), // a 14-bit pair stays two
                  (words{{0x40B00700u, min_center_max(100u, 7u, 32u)}, {0x40B02700u, min_center_max(50u, 7u, 32u)}}));
    }

    // @relation(CAT-MIDI-009, scope=function)
    TEST(translator, AProgramChangeCarriesTheBank) {
        EXPECT_EQ(first_two(translate({0xC0, 12})), (words{{0x40C00000u, 0x0C000000u}})); // none held
        EXPECT_EQ(first_two(translate({0xB0, 0, 5, 0xB0, 32, 3, 0xC0, 12})), (words{{0x40C00001u, 0x0C000503u}}));
        EXPECT_EQ(first_two(translate({0xB0, 0, 5, 32, 3, 0xC0, 12, 13})),
                  (words{{0x40C00001u, 0x0C000503u}, {0x40C00001u, 0x0D000503u}}));
        EXPECT_EQ(first_two(translate({0xB0, 0, 1, 32, 5, 0xC0, 7, 0xB0, 0, 2, 0xC0, 8})),
                  (words{{0x40C00001u, 0x07000105u}, {0x40C00001u, 0x08000200u}}));
        EXPECT_EQ(first_two(translate({0xB0, 32, 9, 0xC1, 4, 0xC0, 4})), // each channel its own
                  (words{{0x40C10000u, 0x04000000u}, {0x40C00001u, 0x04000009u}}));
    }

    // @relation(CAT-MIDI-010, scope=function)
    TEST(translator, RpnAndNrpnGathered) {
        EXPECT_EQ(first_two(translate({0xB0, 101, 0, 100, 0, 6, 64, 38, 0})), (words{{0x40200000u, 0x80000000u}}));
        EXPECT_EQ(first_two(translate({0xB0, 99, 1, 98, 8, 6, 0x7F, 38, 0x7F})), (words{{0x40300108u, 0xFFFFFFFFu}}));
        EXPECT_EQ(first_two(translate({0xB0, 101, 0, 100, 0, 6, 10, 6, 20, 38, 5})),
                  (words{{0x40200000u, 10u << 25u}, {0x40200000u, ((20u << 7u) | 5u) << 18u}}));
        EXPECT_EQ(first_two(translate({0xB0, 101, 0, 100, 1, 6, 64, 101, 0, 100, 2, 6, 1, 38, 0})),
                  (words{{0x40200001u, 0x80000000u}, {0x40200002u, 1u << 25u}}));
    }

    // @relation(CAT-MIDI-010, scope=function)
    TEST(translator, WhatSendsNothing) {
        EXPECT_TRUE(translate({0xB0, 38, 5, 6, 64, 0xB1, 101, 0x7F, 100, 0x7F, 6, 1, 38, 1}).empty());
        EXPECT_TRUE(translate({0xB0, 101, 0, 98, 5, 6, 64, 38, 0}).empty()); // a change of kind
        EXPECT_EQ(first_two(translate({0xB0, 101, 0, 100, 0, 6, 2, 38, 0, 101, 0, 100, 1, 38, 5})),
                  (words{{0x40200000u, 0x04000000u}}));
        EXPECT_TRUE(translate({0xB0, 0, 1, 32, 2}).empty()); // a bank alone
    }

    // @relation(CAT-MIDI-010, scope=function)
    TEST(translator, ACc38AloneIsAFineAdjustment) {
        EXPECT_EQ(first_two(translate({0xB0, 101, 0, 100, 0, 6, 2, 38, 0, 38, 50})),
                  (words{{0x40200000u, 0x04000000u}, {0x40200000u, ((2u << 7u) | 50u) << 18u}}));
    }

    // @relation(CAT-MIDI-011, scope=function)
    TEST(translator, ZeroExtensionForAnRpnOfIndex0To31) {
        const std::vector<packet> z =
            translate({0xB0, 101, 0,  100, 0, 6,    0x7F, 38, 0,   101, 0,   100, 32, 6,    0x7F, 38,  0,
                       99,   0,   98, 0,   6, 0x7F, 38,   0,  101, 0,   100, 31,  6,  0x7F, 38,   0x7F});
        EXPECT_EQ(first_two(z), (words{{0x40200000u, 0x3F80u << 18u},
                                       {0x40200020u, min_center_max(0x3F80u, 14u, 32u)},
                                       {0x40300000u, min_center_max(0x3F80u, 14u, 32u)},
                                       {0x4020001Fu, 0xFFFC0000u}}));
        EXPECT_NE(0x3F80u << 18u, min_center_max(0x3F80u, 14u, 32u));
    }

    // @relation(CAT-MIDI-012, scope=function)
    TEST(translator, ACc6AloneIsHeldUntilTheNext) {
        EXPECT_EQ(first_two(translate({0xB0, 99, 1, 98, 8, 6, 10, 6, 20, 6, 30})),
                  (words{{0x40300108u, min_center_max(10u << 7u, 14u, 32u)},
                         {0x40300108u, min_center_max(20u << 7u, 14u, 32u)}}));
    }

    // @relation(CAT-MIDI-007, scope=function)
    TEST(translator, OtherPacketsPassAndTheGroupIsKept) {
        const std::vector<packet> g = translate({0xF0, 1, 2, 0xF7, 0xF8, 0xF2, 1, 2});
        EXPECT_EQ(first_two(g), (words{{0x30020102u, 0}, {0x10F80000u, 0}, {0x10F20102u, 0}}));
        EXPECT_EQ(first_two(translate({0x90, 60, 100}, 5u)),
                  (words{{0x45903C00u, min_center_max(100u, 7u, 16u) << 16u}}));
        // A packet of type 2 that is no channel voice message (its opcode below 8) gives nothing.
        const translator tr{};
        translator_state st{};
        packet           out{};
        EXPECT_FALSE(tr.translate(st, packet{{0x20700000u, 0u, 0u, 0u}}, out));
        const packet wide{{0x40903C00u, 0x12345678u, 0u, 0u}};
        ASSERT_TRUE(tr.translate(st, wide, out));
        EXPECT_EQ(out.words, wide.words);
    }

} // namespace
