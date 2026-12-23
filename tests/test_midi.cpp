/// @file test_midi.cpp
/// @brief byte_parser's and translator's contracts (include/catenae/midi.h).
//
// Copyright 2026 Timothy Place
//
// The cases are MIDI 1.0's rules (The Complete MIDI 1.0 Detailed Specification, pp. 5 and 6, 26
// to 30, Appendix A-2) and Appendix D.3 and D.1.3 of M2-104-UM version 1.1.2, with the documents'
// own numbers. Every expected packet is written out by hand from those rules and from the
// packet's layout (M2-104-UM 7.3, 7.6 and 7.7: a type 1 or 2 packet is 1g ss d0 d1 or 2g ss d0
// d1, a type 3 packet 3g kn b0 b1 and b2 b3 b4 b5, k 0 complete, 1 start, 2 continue, 3 end, n
// its count of bytes). Every expected scaling is a number worked by hand, or is D.1.3's code
// written again here (`d13_scale_up`) and the scaling's definition in words taken a bit at a
// time (`by_bits`); none is the library's own `min_center_max`.

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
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
    // One bit, by M2-115-U's 3.3: a value of one is all bits set, and zero is zero.
    static_assert(min_center_max(1u, 1u, 16u) == 0xFFFFu && min_center_max(1u, 1u, 32u) == 0xFFFFFFFFu
                      && min_center_max(0u, 1u, 16u) == 0u && min_center_max(1u, 1u, 1u) == 1u,
                  "M2-115-U 3.3 on one bit");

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

    /// Bytes, and the packets they are to make through a parser and the translation, the first
    /// two words of each, written out by hand.
    struct made {
        bytes in;  ///< MIDI 1.0's bytes, the first a status
        words out; ///< what they make
    };

    /// `more` after `all`: its bytes after the bytes, and its packets after the packets.
    void add(made& all, const made& more) {
        all.in.insert(all.in.end(), more.in.begin(), more.in.end());
        all.out.insert(all.out.end(), more.out.begin(), more.out.end());
    }

    /// A parser that feeds a MIDI queue of two, and the consumer's side of that queue as a handler
    /// has it: each packet taken, and the queue's count of dropped items as the handler reads it
    /// at that packet, while the packet is the front and before its pop.
    struct queue_of_two {
        byte_parser                   parser; ///< the producer's, of the first group
        catenae::midi_queue<2>        q;      ///< the queue
        byte_parser_state             ps;     ///< the parser's state
        catenae::midi_queue<2>::state qs;     ///< the queue's
        std::vector<packet>           taken;  ///< each packet the consumer took, in order
        std::vector<std::uint32_t>    read;   ///< `dropped` read at each, while it was the front

        /// The producer: each packet `in` makes is pushed, and dropped where the queue is full.
        void push(const bytes& in) {
            for (const std::uint8_t b : in) {
                parser.feed(ps, b, [&](const packet& p) { static_cast<void>(q.push(qs, catenae::stamped{p, 0u})); });
            }
        }

        /// The consumer: every packet the queue holds, the count read at each before its pop.
        void take() {
            for (const catenae::stamped* item = q.front(qs); item != nullptr; item = q.front(qs)) {
                read.push_back(q.dropped(qs));
                taken.push_back(item->what);
                q.pop(qs);
            }
        }
    };

    /// What `in` becomes through one translation and the state `st`, packet by packet.
    std::vector<packet> translate_packets(translator_state& st, const std::vector<packet>& in) {
        const translator    tr{};
        std::vector<packet> out;
        for (const packet& p : in) {
            packet q{};
            if (catenae_test::on_audio_path([&]() noexcept { return tr.translate(st, p, q); })) {
                out.push_back(q);
            }
        }
        return out;
    }

    /// A packet of two words.
    packet two(std::uint32_t w0, std::uint32_t w1 = 0u) {
        return packet{{w0, w1, 0u, 0u}};
    }

    /// True where every byte of a translation's state is zero, as it is at rest.
    bool at_rest(const translator_state& st) {
        const translator_state zero{};
        return std::memcmp(&st, &zero, sizeof(st)) == 0;
    }

    /// M2-104-UM D.1.3's `scaleUp`, the document's code written again here, name for name. The
    /// document asks for a source of more than one bit.
    std::uint32_t d13_scale_up(std::uint32_t src_val, std::uint32_t src_bits, std::uint32_t dst_bits) {
        const std::uint32_t scale_bits        = dst_bits - src_bits;
        std::uint32_t       bit_shifted_value = src_val << scale_bits;
        const std::uint32_t src_center        = std::uint32_t{1} << (src_bits - 1u);
        if (src_val <= src_center) {
            return bit_shifted_value;
        }
        const std::uint32_t repeat_bits  = src_bits - 1u;
        const std::uint32_t repeat_mask  = (std::uint32_t{1} << repeat_bits) - 1u;
        std::uint32_t       repeat_value = src_val & repeat_mask;
        if (scale_bits > repeat_bits) {
            repeat_value <<= scale_bits - repeat_bits;
        }
        else {
            repeat_value >>= repeat_bits - scale_bits;
        }
        while (repeat_value != 0u) {
            bit_shifted_value |= repeat_value;
            repeat_value >>= repeat_bits;
        }
        return bit_shifted_value;
    }

    /// Min-Center-Max by its definition in words, a bit of the result at a time from the top: the
    /// value's own bits, then zeros at or below the centre, and above it the bits below the
    /// value's top one over and over. From two bits or more.
    std::uint32_t by_bits(std::uint32_t value, std::uint32_t from_bits, std::uint32_t to_bits) {
        const std::uint32_t centre = std::uint32_t{1} << (from_bits - 1u);
        std::uint64_t       result = 0u;
        for (std::uint32_t i = 0; i < to_bits; ++i) {
            std::uint32_t bit = 0u;
            if (i < from_bits) {
                bit = (value >> (from_bits - 1u - i)) & 1u;
            }
            else if (value > centre) {
                const std::uint32_t place = (i - from_bits) % (from_bits - 1u); // within the bits repeated
                bit                       = (value >> (from_bits - 2u - place)) & 1u;
            }
            result = (result << 1u) | bit;
        }
        return static_cast<std::uint32_t>(result);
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
        // A refusal is asked for as no value first: `error()` of a result that holds a value is a
        // check that stops the image, where this test should fail by its name.
        const auto sixteen = byte_parser::from_spec({16u});
        ASSERT_FALSE(sixteen.has_value());
        EXPECT_EQ(sixteen.error(), catenae::status::invalid_argument);
        const auto largest = byte_parser::from_spec({0xFFFFFFFFu});
        ASSERT_FALSE(largest.has_value());
        EXPECT_EQ(largest.error(), catenae::status::invalid_argument);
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
        EXPECT_EQ(first_two(translate({0xB0, 7, 100, 39, 50})),                     // a 14-bit pair stays two
                  (words{{0x40B00700u, 0xC9249249u}, {0x40B02700u, 0x64000000u}})); // 1 100100 100100 ..., and 50 << 25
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
        // 0x3F80 is 1 1111110000000: shifted alone FE000000; its thirteen low bits repeated,
        // 1 1111110000000 1111110000000 11111, FE03F01F.
        EXPECT_EQ(first_two(z), (words{{0x40200000u, 0xFE000000u},
                                       {0x40200020u, 0xFE03F01Fu},
                                       {0x40300000u, 0xFE03F01Fu},
                                       {0x4020001Fu, 0xFFFC0000u}}));
    }

    // @relation(CAT-MIDI-012, scope=function)
    TEST(translator, ACc6AloneIsHeldUntilTheNext) {
        EXPECT_EQ(first_two(translate({0xB0, 99, 1, 98, 8, 6, 10, 6, 20, 6, 30})),
                  (words{{0x40300108u, 0x14000000u}, {0x40300108u, 0x28000000u}})); // below the centre: << 18
    }

    // @relation(CAT-MIDI-007, scope=function)
    TEST(translator, OtherPacketsPassAndTheGroupIsKept) {
        const std::vector<packet> g = translate({0xF0, 1, 2, 0xF7, 0xF8, 0xF2, 1, 2});
        EXPECT_EQ(first_two(g), (words{{0x30020102u, 0}, {0x10F80000u, 0}, {0x10F20102u, 0}}));
        EXPECT_EQ(first_two(translate({0x90, 60, 100}, 5u)),
                  (words{{0x45903C00u, 0xC9240000u}})); // 1 100100 100100 100
        // A packet of type 2 that is no channel voice message (its opcode below 8) gives nothing.
        const translator tr{};
        translator_state st{};
        packet           out{};
        EXPECT_FALSE(tr.translate(st, packet{{0x20700000u, 0u, 0u, 0u}}, out));
        const packet wide{{0x40903C00u, 0x12345678u, 0u, 0u}};
        ASSERT_TRUE(tr.translate(st, wide, out));
        EXPECT_EQ(out.words, wide.words);
    }

    // What follows tries each clause that a wrong parser or translation once passed. Bytes are in
    // hexadecimal, as the documents print them.

    // A status cuts short the part before it whatever the status is: a system common one, F0,
    // or the end of a SysEx, and whatever the part is.
    // @relation(CAT-MIDI-002, CAT-MIDI-004, scope=function)
    TEST(byte_parser, ASystemCommonStatusCutsAMessageShort) {
        EXPECT_EQ(first_two(parse({0x90, 0x3C, 0xF1, 0x05})), (words{{0x10F10500u, 0}}));
        EXPECT_EQ(first_two(parse({0x90, 0x3C, 0xF2, 0x10, 0x20})), (words{{0x10F21020u, 0}}));
        EXPECT_EQ(first_two(parse({0x90, 0x3C, 0xF3, 0x05})), (words{{0x10F30500u, 0}}));
        EXPECT_EQ(first_two(parse({0xB0, 0x07, 0xF6, 0x40})), (words{{0x10F60000u, 0}}));
        EXPECT_TRUE(parse({0x90, 0x3C, 0xF4, 0x64}).empty());
        EXPECT_TRUE(parse({0x90, 0x3C, 0xF5, 0x64}).empty());
        EXPECT_TRUE(parse({0x90, 0x3C, 0xF7, 0x64}).empty());
        EXPECT_EQ(first_two(parse({0x90, 0x3C, 0xF0, 0x01, 0xF7, 0x64})), (words{{0x30010100u, 0}}));
        EXPECT_EQ(first_two(parse({0x90, 0x3C, 0xC0, 0x05})), (words{{0x20C00500u, 0}}));
        // A system common message's part is cut short as a channel message's is.
        EXPECT_EQ(first_two(parse({0xF2, 0x10, 0x90, 0x3C, 0x64})), (words{{0x20903C64u, 0}}));
        EXPECT_EQ(first_two(parse({0xF2, 0x10, 0xF1, 0x05})), (words{{0x10F10500u, 0}}));
        EXPECT_EQ(first_two(parse({0xF2, 0x10, 0xF2, 0x30, 0x40})), (words{{0x10F23040u, 0}}));
        EXPECT_EQ(first_two(parse({0xF2, 0x10, 0xF3, 0x05})), (words{{0x10F30500u, 0}}));
        EXPECT_EQ(first_two(parse({0xF2, 0x10, 0xF6, 0x20})), (words{{0x10F60000u, 0}}));
        EXPECT_EQ(first_two(parse({0xF1, 0x90, 0x3C, 0x64})), (words{{0x20903C64u, 0}}));
        EXPECT_EQ(first_two(parse({0xF2, 0x10, 0xF0, 0x01, 0xF7})), (words{{0x30010100u, 0}}));
        EXPECT_TRUE(parse({0xF2, 0x10, 0xF7, 0x20}).empty());
        EXPECT_TRUE(parse({0xF2, 0x10, 0xF4, 0x20}).empty());
    }

    // F9 and FD are no status: at rest, under a running status, inside a message, inside a system
    // common message and inside a SysEx they are dropped and nothing else moves.
    // @relation(CAT-MIDI-003, scope=function)
    TEST(byte_parser, F9AndFDAreDroppedWhereverTheyCome) {
        for (const std::uint8_t u : {std::uint8_t{0xF9}, std::uint8_t{0xFD}}) {
            EXPECT_TRUE(parse({u}).empty()) << int{u};
            EXPECT_EQ(first_two(parse({0x90, 0x3C, 0x64, u, 0x3E, 0x5A})), (words{{0x20903C64u, 0}, {0x20903E5Au, 0}}))
                << int{u};
            EXPECT_EQ(first_two(parse({0x90, 0x3C, u, 0x64})), (words{{0x20903C64u, 0}})) << int{u};
            EXPECT_EQ(first_two(parse({0x90, u, 0x3C, 0x64})), (words{{0x20903C64u, 0}})) << int{u};
            EXPECT_EQ(first_two(parse({0xC0, u, 0x05})), (words{{0x20C00500u, 0}})) << int{u};
            EXPECT_EQ(first_two(parse({0xF2, 0x10, u, 0x20})), (words{{0x10F21020u, 0}})) << int{u};
            EXPECT_EQ(first_two(parse({0xF1, u, 0x05})), (words{{0x10F10500u, 0}})) << int{u};
            EXPECT_EQ(first_two(parse({0xF0, 0x01, 0x02, u, 0x03, 0xF7})), (words{{0x30030102u, 0x03000000u}}))
                << int{u};
            EXPECT_EQ(first_two(parse({0xF0, 1, 2, 3, 4, 5, 6, 7, u, 8, 0xF7})),
                      (words{{0x30160102u, 0x03040506u}, {0x30320708u, 0}}))
                << int{u};
        }
    }

    // Each of the six real-time bytes is sent where it comes and leaves the running status, the
    // message it is inside, a system common message and a SysEx as they were.
    // @relation(CAT-MIDI-003, scope=function)
    TEST(byte_parser, EveryRealTimeByteLeavesWhatItIsInside) {
        for (const std::uint8_t rt : {std::uint8_t{0xF8}, std::uint8_t{0xFA}, std::uint8_t{0xFB}, std::uint8_t{0xFC},
                                      std::uint8_t{0xFE}, std::uint8_t{0xFF}}) {
            const std::array<std::uint32_t, 2> sent = {0x10000000u | (std::uint32_t{rt} << 16u), 0u}; // 1g ss 00 00
            EXPECT_EQ(first_two(parse({rt})), (words{sent})) << int{rt};
            EXPECT_EQ(first_two(parse({0x90, 0x3C, 0x64, rt, 0x3E, 0x5A})),
                      (words{{0x20903C64u, 0}, sent, {0x20903E5Au, 0}}))
                << int{rt};
            EXPECT_EQ(first_two(parse({0x90, 0x3C, rt, 0x64})), (words{sent, {0x20903C64u, 0}})) << int{rt};
            EXPECT_EQ(first_two(parse({0x90, rt, 0x3C, 0x64})), (words{sent, {0x20903C64u, 0}})) << int{rt};
            EXPECT_EQ(first_two(parse({0xC0, rt, 0x05, 0x06})), (words{sent, {0x20C00500u, 0}, {0x20C00600u, 0}}))
                << int{rt};
            EXPECT_EQ(first_two(parse({0xF2, 0x10, rt, 0x20})), (words{sent, {0x10F21020u, 0}})) << int{rt};
            EXPECT_EQ(first_two(parse({0xF3, rt, 0x05})), (words{sent, {0x10F30500u, 0}})) << int{rt};
            EXPECT_EQ(first_two(parse({0xF0, 0x01, 0x02, rt, 0x03, 0xF7})), (words{sent, {0x30030102u, 0x03000000u}}))
                << int{rt};
            EXPECT_EQ(first_two(parse({0xF0, 1, 2, 3, 4, 5, 6, rt, 0xF7})), (words{sent, {0x30060102u, 0x03040506u}}))
                << int{rt};
            // The start is sent when the seventh byte comes, so it is ahead of the real-time byte.
            EXPECT_EQ(first_two(parse({0xF0, 1, 2, 3, 4, 5, 6, 7, rt, 8, 0xF7})),
                      (words{{0x30160102u, 0x03040506u}, sent, {0x30320708u, 0}}))
                << int{rt};
        }
    }

    // F1, F2 and F3 are no running status: data after a complete one has no status to run.
    // @relation(CAT-MIDI-004, scope=function)
    TEST(byte_parser, ASystemCommonMessageIsNoRunningStatus) {
        EXPECT_EQ(first_two(parse({0xF3, 0x05, 0x06})), (words{{0x10F30500u, 0}}));
        EXPECT_EQ(first_two(parse({0xF1, 0x23, 0x45, 0x67})), (words{{0x10F12300u, 0}}));
        EXPECT_EQ(first_two(parse({0xF2, 0x10, 0x20, 0x30, 0x40})), (words{{0x10F21020u, 0}}));
        EXPECT_EQ(first_two(parse({0xF6, 0x05, 0x06})), (words{{0x10F60000u, 0}}));
        EXPECT_EQ(first_two(parse({0xF2, 0x7F, 0x7F})), (words{{0x10F27F7Fu, 0}}));
        EXPECT_EQ(first_two(parse({0xF2, 0x00, 0x7F})), (words{{0x10F2007Fu, 0}}));
        EXPECT_EQ(first_two(parse({0xF1, 0x7F})), (words{{0x10F17F00u, 0}}));
        EXPECT_EQ(first_two(parse({0xF3, 0x7F})), (words{{0x10F37F00u, 0}}));
        // F1 and F3 clear the running status as the others do.
        EXPECT_EQ(first_two(parse({0x90, 0x3C, 0x64, 0xF1, 0x05, 0x3E, 0x5A})),
                  (words{{0x20903C64u, 0}, {0x10F10500u, 0}}));
        EXPECT_EQ(first_two(parse({0x90, 0x3C, 0x64, 0xF3, 0x05, 0x3E, 0x5A})),
                  (words{{0x20903C64u, 0}, {0x10F30500u, 0}}));
    }

    // A message of one data byte carries nothing of the message before it.
    // @relation(CAT-MIDI-002, CAT-MIDI-004, scope=function)
    TEST(byte_parser, AMessageOfOneDataByteAfterOneOfTwo) {
        EXPECT_EQ(first_two(parse({0x90, 0x3C, 0x64, 0xC0, 0x05})), (words{{0x20903C64u, 0}, {0x20C00500u, 0}}));
        EXPECT_EQ(first_two(parse({0x90, 0x3C, 0x64, 0xD0, 0x05})), (words{{0x20903C64u, 0}, {0x20D00500u, 0}}));
        EXPECT_EQ(first_two(parse({0xB0, 0x07, 0x7F, 0xC5, 0x01, 0x02})),
                  (words{{0x20B0077Fu, 0}, {0x20C50100u, 0}, {0x20C50200u, 0}}));
        EXPECT_EQ(first_two(parse({0xF2, 0x10, 0x20, 0xF1, 0x05})), (words{{0x10F21020u, 0}, {0x10F10500u, 0}}));
        EXPECT_EQ(first_two(parse({0xF2, 0x10, 0x20, 0xF3, 0x05})), (words{{0x10F21020u, 0}, {0x10F30500u, 0}}));
        EXPECT_EQ(first_two(parse({0x90, 0x3C, 0x64, 0xF1, 0x05})), (words{{0x20903C64u, 0}, {0x10F10500u, 0}}));
        EXPECT_EQ(first_two(parse({0xF2, 0x10, 0x20, 0xD3, 0x05})), (words{{0x10F21020u, 0}, {0x20D30500u, 0}}));
    }

    // Each status of two data bytes takes two and each of one takes one, on any channel.
    // @relation(CAT-MIDI-002, scope=function)
    TEST(byte_parser, EveryChannelStatusTakesItsDataBytes) {
        EXPECT_EQ(first_two(parse({0x80, 0x3C, 0x40})), (words{{0x20803C40u, 0}}));
        EXPECT_EQ(first_two(parse({0x9F, 0x7F, 0x7F})), (words{{0x209F7F7Fu, 0}}));
        EXPECT_EQ(first_two(parse({0xA1, 0x3C, 0x40})), (words{{0x20A13C40u, 0}}));
        EXPECT_EQ(first_two(parse({0xBF, 0x7F, 0x00})), (words{{0x20BF7F00u, 0}}));
        EXPECT_EQ(first_two(parse({0xCF, 0x7F})), (words{{0x20CF7F00u, 0}}));
        EXPECT_EQ(first_two(parse({0xDF, 0x7F})), (words{{0x20DF7F00u, 0}}));
        EXPECT_EQ(first_two(parse({0xE0, 0x7F, 0x00})), (words{{0x20E07F00u, 0}}));
        EXPECT_EQ(first_two(parse({0xEF, 0x00, 0x7F, 0x01, 0x02})), (words{{0x20EF007Fu, 0}, {0x20EF0102u, 0}}));
        EXPECT_EQ(first_two(parse({0x80, 0x00, 0x00, 0x01, 0x02, 0x03})), (words{{0x20800000u, 0}, {0x20800102u, 0}}));
    }

    // Any status below F8 ends a SysEx and is then taken as itself: F1 to F3 start their message,
    // F4 and F5 are dropped, F6 is sent, and a channel status starts its message.
    // @relation(CAT-MIDI-005, scope=function)
    TEST(byte_parser, AnyStatusEndsASysExAndIsTakenAsItself) {
        EXPECT_EQ(first_two(parse({0xF0, 1, 2, 0xF1, 0x05})), (words{{0x30020102u, 0}, {0x10F10500u, 0}}));
        EXPECT_EQ(first_two(parse({0xF0, 1, 2, 0xF2, 0x10, 0x20})), (words{{0x30020102u, 0}, {0x10F21020u, 0}}));
        EXPECT_EQ(first_two(parse({0xF0, 1, 2, 0xF3, 0x05})), (words{{0x30020102u, 0}, {0x10F30500u, 0}}));
        EXPECT_EQ(first_two(parse({0xF0, 1, 2, 0xF4, 3, 0xF7})), (words{{0x30020102u, 0}}));
        EXPECT_EQ(first_two(parse({0xF0, 1, 2, 0xF5, 3, 0xF7})), (words{{0x30020102u, 0}}));
        EXPECT_EQ(first_two(parse({0xF0, 1, 2, 0xF6, 3, 0xF7})), (words{{0x30020102u, 0}, {0x10F60000u, 0}}));
        EXPECT_EQ(first_two(parse({0xF0, 1, 2, 0xF7, 3, 0xF7})), (words{{0x30020102u, 0}}));
        EXPECT_EQ(first_two(parse({0xF0, 1, 2, 0x83, 0x3C, 0x40})), (words{{0x30020102u, 0}, {0x20833C40u, 0}}));
        EXPECT_EQ(first_two(parse({0xF0, 1, 2, 0xA3, 0x3C, 0x40})), (words{{0x30020102u, 0}, {0x20A33C40u, 0}}));
        EXPECT_EQ(first_two(parse({0xF0, 1, 2, 0xB3, 0x07, 0x40})), (words{{0x30020102u, 0}, {0x20B30740u, 0}}));
        EXPECT_EQ(first_two(parse({0xF0, 1, 2, 0xC3, 0x05})), (words{{0x30020102u, 0}, {0x20C30500u, 0}}));
        EXPECT_EQ(first_two(parse({0xF0, 1, 2, 0xD3, 0x05})), (words{{0x30020102u, 0}, {0x20D30500u, 0}}));
        EXPECT_EQ(first_two(parse({0xF0, 1, 2, 0xE3, 0x00, 0x40})), (words{{0x30020102u, 0}, {0x20E30040u, 0}}));
        // F4 and F5 end a long one too, with an end.
        EXPECT_EQ(first_two(parse({0xF0, 1, 2, 3, 4, 5, 6, 7, 0xF4, 8, 0xF7})),
                  (words{{0x30160102u, 0x03040506u}, {0x30310700u, 0}}));
        EXPECT_EQ(first_two(parse({0xF0, 1, 2, 3, 4, 5, 6, 7, 0xF5, 8, 0xF7})),
                  (words{{0x30160102u, 0x03040506u}, {0x30310700u, 0}}));
    }

    // A SysEx of more than six bytes that a status ends has sent its start, so its last piece is an
    // end, never a complete one, and it is sent: a start has its end (M2-104-UM 7.7).
    // @relation(CAT-MIDI-005, scope=function)
    TEST(byte_parser, ALongSysExEndedByAStatusEndsWithAnEnd) {
        EXPECT_EQ(first_two(parse({0xF0, 1, 2, 3, 4, 5, 6, 7, 0x90, 0x3C, 0x64})),
                  (words{{0x30160102u, 0x03040506u}, {0x30310700u, 0}, {0x20903C64u, 0}}));
        EXPECT_EQ(first_two(parse({0xF0, 1, 2, 3, 4, 5, 6, 0x90, 0x3C, 0x64})), // six: one piece, complete
                  (words{{0x30060102u, 0x03040506u}, {0x20903C64u, 0}}));
        EXPECT_EQ(first_two(parse({0xF0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 0x90, 0x3C, 0x64})),
                  (words{{0x30160102u, 0x03040506u}, {0x30360708u, 0x090A0B0Cu}, {0x20903C64u, 0}}));
        EXPECT_EQ(first_two(parse({0xF0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 0x90, 0x3C, 0x64})),
                  (words{{0x30160102u, 0x03040506u}, {0x30260708u, 0x090A0B0Cu}, {0x30310D00u, 0}, {0x20903C64u, 0}}));
        EXPECT_EQ(first_two(parse({0xF0, 1, 2, 3, 4, 5, 6, 7, 0xF0, 8, 0xF7})),
                  (words{{0x30160102u, 0x03040506u}, {0x30310700u, 0}, {0x30010800u, 0}}));
        EXPECT_EQ(first_two(parse({0xF0, 1, 2, 3, 4, 5, 6, 7, 0xF6})),
                  (words{{0x30160102u, 0x03040506u}, {0x30310700u, 0}, {0x10F60000u, 0}}));
        EXPECT_EQ(first_two(parse({0xF0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 0xF1, 0x05})),
                  (words{{0x30160102u, 0x03040506u}, {0x30260708u, 0x090A0B0Cu}, {0x30310D00u, 0}, {0x10F10500u, 0}}));
        // One of no bytes is a complete piece of none, whatever ends it.
        EXPECT_EQ(first_two(parse({0xF0, 0xF7})), (words{{0x30000000u, 0}}));
        EXPECT_EQ(first_two(parse({0xF0, 0x90, 0x3C, 0x64})), (words{{0x30000000u, 0}, {0x20903C64u, 0}}));
        EXPECT_EQ(first_two(parse({0xF0, 0xF0, 0xF7})), (words{{0x30000000u, 0}, {0x30000000u, 0}}));
        // A second long one after the first starts again with a start.
        EXPECT_EQ(first_two(parse({0xF0, 1, 2, 3, 4, 5, 6, 7, 0xF7, 0xF0, 8, 9, 10, 11, 12, 13, 14, 0xF7})),
                  (words{{0x30160102u, 0x03040506u}, {0x30310700u, 0}, {0x30160809u, 0x0A0B0C0Du}, {0x30310E00u, 0}}));
    }

    // A SysEx's data bytes keep all seven of their bits, in every place of a piece.
    // @relation(CAT-MIDI-005, scope=function)
    TEST(byte_parser, SysExDataKeepsItsSevenBits) {
        EXPECT_EQ(first_two(parse({0xF0, 0x7F, 0x40, 0x55, 0x2A, 0x7F, 0x7F, 0xF7})),
                  (words{{0x30067F40u, 0x552A7F7Fu}}));
        EXPECT_EQ(first_two(parse({0xF0, 0x40, 0xF7})), (words{{0x30014000u, 0}}));
        EXPECT_EQ(first_two(parse(
                      {0xF0, 0x7F, 0x7F, 0x7F, 0x7F, 0x7F, 0x7F, 0x7F, 0x7F, 0x7F, 0x7F, 0x7F, 0x7F, 0x7F, 0xF7})),
                  (words{{0x30167F7Fu, 0x7F7F7F7Fu}, {0x30267F7Fu, 0x7F7F7F7Fu}, {0x30317F00u, 0}}));
        EXPECT_EQ(first_two(parse({0xF0, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0xF7})),
                  (words{{0x30164142u, 0x43444546u}, {0x30314700u, 0}}));
    }

    // The group is in every packet: a SysEx's start, continues and end, one a status ended, the
    // tune request, F1 to F3 and each real-time byte, for each of the sixteen groups.
    // @relation(CAT-MIDI-006, scope=function)
    TEST(byte_parser, EveryPacketCarriesTheGroup) {
        EXPECT_EQ(first_two(parse({0xF6}, 5u)), (words{{0x15F60000u, 0}}));
        EXPECT_EQ(first_two(parse({0xF1, 0x05}, 5u)), (words{{0x15F10500u, 0}}));
        EXPECT_EQ(first_two(parse({0xF2, 0x10, 0x20}, 5u)), (words{{0x15F21020u, 0}}));
        EXPECT_EQ(first_two(parse({0xF3, 0x05}, 5u)), (words{{0x15F30500u, 0}}));
        EXPECT_EQ(first_two(parse({0xF0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 0xF7}, 5u)),
                  (words{{0x35160102u, 0x03040506u}, {0x35260708u, 0x090A0B0Cu}, {0x35310D00u, 0}}));
        EXPECT_EQ(first_two(parse({0xF0, 1, 2, 3, 4, 5, 6, 7, 0x90, 0x3C, 0x64}, 5u)),
                  (words{{0x35160102u, 0x03040506u}, {0x35310700u, 0}, {0x25903C64u, 0}}));
        EXPECT_EQ(first_two(parse({0xF0, 1, 0xF6}, 5u)), (words{{0x35010100u, 0}, {0x15F60000u, 0}}));
        EXPECT_EQ(first_two(parse({0xC0, 0x05}, 5u)), (words{{0x25C00500u, 0}}));
        EXPECT_EQ(first_two(parse({0xFA, 0xFB, 0xFC, 0xFE, 0xFF}, 5u)),
                  (words{{0x15FA0000u, 0}, {0x15FB0000u, 0}, {0x15FC0000u, 0}, {0x15FE0000u, 0}, {0x15FF0000u, 0}}));
        // One stream through each group: the packets of the first group with the group's four
        // bits in their first word's bits 24 to 27.
        const bytes stream{0xF8, 0x90, 0x3C, 0x64, 0xC1, 0x05, 0xF2, 0x10, 0x20, 0xF1, 0x05, 0xF3, 0x06, 0xF6, 0xF0,
                           1,    2,    3,    4,    5,    6,    7,    8,    9,    10,   11,   12,   13,   0xF7};
        const words first{{0x10F80000u, 0},           {0x20903C64u, 0}, {0x20C10500u, 0}, {0x10F21020u, 0},
                          {0x10F10500u, 0},           {0x10F30600u, 0}, {0x10F60000u, 0}, {0x30160102u, 0x03040506u},
                          {0x30260708u, 0x090A0B0Cu}, {0x30310D00u, 0}};
        for (std::uint32_t g = 0; g < 16u; ++g) {
            words want = first;
            for (auto& w : want) {
                w[0] |= g << 24u;
            }
            EXPECT_EQ(first_two(parse(stream, g)), want) << g;
        }
    }

    // The constructor does not refuse: it takes the low four bits of its design's group, which
    // design() then gives, and its packets carry.
    // @relation(CAT-MIDI-006, scope=function)
    TEST(byte_parser, TheConstructorTakesTheGroupsLowFourBits) {
        EXPECT_EQ(byte_parser{byte_parser_design{21u}}.design().group, 5u); // 0x15
        EXPECT_EQ(byte_parser{byte_parser_design{16u}}.design().group, 0u);
        EXPECT_EQ(byte_parser{byte_parser_design{0xFFFFFFFFu}}.design().group, 15u);
        EXPECT_EQ(byte_parser{byte_parser_design{15u}}.design().group, 15u);
        static_assert(byte_parser{byte_parser_design{0x35u}}.design().group == 5u, "in a constant expression too");
        EXPECT_EQ(first_two(parse({0x90, 0x3C, 0x64}, 21u)), (words{{0x25903C64u, 0}}));
    }

    // feed calls its function with each packet a byte completes, in order, both where there are two.
    // @relation(CAT-MIDI-001, scope=function)
    TEST(byte_parser, FeedHandsEachPacketInOrder) {
        const byte_parser          parser{byte_parser_design{5u}};
        byte_parser_state          st{};
        std::vector<packet>        got;
        std::vector<std::uint32_t> calls;
        for (const std::uint8_t b : bytes{0xF0, 0x01, 0xF6, 0x90, 0x3C, 0x64, 0xF0, 1, 2, 3, 4, 5, 6, 7, 0xF6}) {
            std::uint32_t n = 0;
            parser.feed(st, b, [&](const packet& p) {
                got.push_back(p);
                ++n;
            });
            calls.push_back(n);
        }
        EXPECT_EQ(first_two(got), (words{{0x35010100u, 0},
                                         {0x15F60000u, 0},
                                         {0x25903C64u, 0},
                                         {0x35160102u, 0x03040506u},
                                         {0x35310700u, 0},
                                         {0x15F60000u, 0}}));
        EXPECT_EQ(calls, (std::vector<std::uint32_t>{0, 0, 2, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 2}));
    }

    // parse writes the packets it counts and no others' words: what it does not count it leaves.
    // @relation(CAT-MIDI-001, scope=function)
    TEST(byte_parser, ParseCountsWhatItWrites) {
        const byte_parser     parser{};
        byte_parser_state     st{};
        const packet          mark{{0xAAAAAAAAu, 0xBBBBBBBBu, 0xCCCCCCCCu, 0xDDDDDDDDu}};
        std::array<packet, 2> out{mark, mark};
        EXPECT_EQ(parser.parse(st, 0x90, out), 0u);
        EXPECT_EQ(parser.parse(st, 0x3C, out), 0u);
        ASSERT_EQ(parser.parse(st, 0x64, out), 1u);
        EXPECT_EQ(out[0].words, (std::array<std::uint32_t, 4>{0x20903C64u, 0u, 0u, 0u}));
        EXPECT_EQ(out[1].words, mark.words);
        ASSERT_EQ(parser.parse(st, 0xF8, out), 1u);
        EXPECT_EQ(out[0].words, (std::array<std::uint32_t, 4>{0x10F80000u, 0u, 0u, 0u}));
    }

    // One bit has no bits to repeat: by M2-115-U's 3.3 its 1 is every bit of the result set, and
    // its 0 is 0, at every width of the result.
    // @relation(CAT-MIDI-008, scope=function)
    TEST(min_center_max, OneBitsOneIsAllBitsSet) {
        EXPECT_EQ(min_center_max(1u, 1u, 16u), 0xFFFFu);
        EXPECT_EQ(min_center_max(1u, 1u, 32u), 0xFFFFFFFFu);
        EXPECT_EQ(min_center_max(1u, 1u, 7u), 0x7Fu);
        EXPECT_EQ(min_center_max(1u, 1u, 1u), 1u);
        EXPECT_EQ(min_center_max(1u, 1u, 2u), 3u);
        EXPECT_EQ(min_center_max(1u, 1u, 31u), 0x7FFFFFFFu);
        std::uint32_t ones = 0u; // 1, 3, 7, ...: a one shifted in for each bit of the result
        for (std::uint32_t to = 1; to <= 32u; ++to) {
            ones = (ones << 1u) | 1u;
            EXPECT_EQ(min_center_max(1u, 1u, to), ones) << to;
            EXPECT_EQ(min_center_max(0u, 1u, to), 0u) << to;
        }
    }

    // Where the bits added are no more than the bits repeated, the repeat is cut to its top bits:
    // numbers worked by hand from the bit patterns.
    // @relation(CAT-MIDI-008, scope=function)
    TEST(min_center_max, TheBitsAddedFewerThanTheBitsRepeated) {
        EXPECT_EQ(min_center_max(0x7Fu, 7u, 13u), 0x1FFFu);
        EXPECT_EQ(min_center_max(100u, 7u, 13u), 0x1924u); // 1 100100 100100
        EXPECT_EQ(min_center_max(100u, 7u, 12u), 0xC92u);  // 1 100100 10010
        EXPECT_EQ(min_center_max(100u, 7u, 10u), 0x324u);  // 1 100100 100
        EXPECT_EQ(min_center_max(100u, 7u, 8u), 0xC9u);    // 1 100100 1
        EXPECT_EQ(min_center_max(65u, 7u, 8u), 0x82u);     // 1 000001 0
        EXPECT_EQ(min_center_max(127u, 7u, 8u), 0xFFu);
        EXPECT_EQ(min_center_max(64u, 7u, 8u), 0x80u);
        EXPECT_EQ(min_center_max(10u, 7u, 8u), 20u);
        EXPECT_EQ(min_center_max(100u, 7u, 7u), 100u); // to its own width: itself
        EXPECT_EQ(min_center_max(127u, 7u, 7u), 127u);
        EXPECT_EQ(min_center_max(0x3FFFu, 14u, 16u), 0xFFFFu);
        EXPECT_EQ(min_center_max(0x3000u, 14u, 16u), 0xC002u); // 1 1000000000000 10
        EXPECT_EQ(min_center_max(0x2001u, 14u, 16u), 0x8004u); // 1 0000000000001 00
        EXPECT_EQ(min_center_max(0x3FFFu, 14u, 27u), 0x7FFFFFFu);
        EXPECT_EQ(min_center_max(0x2001u, 14u, 27u), 0x4002001u); // 1 0000000000001 0000000000001
        EXPECT_EQ(min_center_max(3u, 2u, 3u), 7u);
        EXPECT_EQ(min_center_max(3u, 2u, 2u), 3u);
    }

    // The scaling worked by hand where the bits added are more than those repeated, above the
    // centre, where it is no shift.
    // @relation(CAT-MIDI-008, scope=function)
    TEST(min_center_max, AboveTheCentreByHand) {
        EXPECT_EQ(min_center_max(100u, 7u, 16u), 0xC924u);     // 1 100100 100100 100
        EXPECT_EQ(min_center_max(65u, 7u, 16u), 0x8208u);      // 1 000001 000001 000
        EXPECT_EQ(min_center_max(126u, 7u, 16u), 0xFDF7u);     // 1 111110 111110 111
        EXPECT_EQ(min_center_max(100u, 7u, 32u), 0xC9249249u); // 1 100100 five times and 1
        EXPECT_EQ(min_center_max(65u, 7u, 32u), 0x82082082u);  // 1 000001 five times and 0
        EXPECT_EQ(min_center_max(0x3F80u, 14u, 32u), 0xFE03F01Fu);
        EXPECT_EQ(min_center_max(3u, 2u, 32u), 0xFFFFFFFFu);
        EXPECT_EQ(min_center_max(3u, 2u, 16u), 0xFFFFu);
        EXPECT_EQ(min_center_max(2u, 2u, 16u), 0x8000u);
        EXPECT_EQ(min_center_max(1u, 2u, 16u), 0x4000u);
        EXPECT_EQ(min_center_max(0x7FFFFFFFu, 31u, 32u), 0xFFFFFFFFu);
        EXPECT_EQ(min_center_max(0x40000001u, 31u, 32u), 0x80000002u); // its low thirty bits' top bit is 0
        EXPECT_EQ(min_center_max(0x60000000u, 31u, 32u), 0xC0000001u); // and here 1
    }

    // From two bits to thirty-one, to every width from its own to thirty-two, the scaling is
    // D.1.3's code and is the definition taken a bit at a time: every value of up to twelve bits
    // and of fourteen, and at the other widths the ends, the values about the centre, each single
    // bit and 1,500 drawn values. So giving one bit its rule moved no value of two bits or more.
    // @relation(CAT-MIDI-008, scope=function)
    TEST(min_center_max, FromTwoBitsUpItIsD13sCodeAtEveryWidth) {
        std::uint64_t compared = 0u;
        std::uint32_t differ   = 0u;
        // One value from `from` bits to every width from its own to 32.
        const auto compare = [&](std::uint32_t v, std::uint32_t from) {
            for (std::uint32_t to = from; to <= 32u && differ < 8u; ++to) {
                const std::uint32_t got = min_center_max(v, from, to);
                const std::uint32_t d13 = d13_scale_up(v, from, to);
                const std::uint32_t def = by_bits(v, from, to);
                if (got != d13 || got != def) {
                    ++differ;
                    ADD_FAILURE() << v << " from " << from << " to " << to << ": " << got << ", D.1.3's code " << d13
                                  << ", by its bits " << def;
                }
                ++compared;
            }
        };
        std::uint32_t draw = 0x2545F491u;
        for (std::uint32_t from = 2; from <= 31u; ++from) {
            const std::uint32_t largest = (std::uint32_t{1} << from) - 1u;
            const std::uint32_t centre  = std::uint32_t{1} << (from - 1u);
            if (from <= 12u || from == 14u) {
                for (std::uint32_t v = 0; v <= largest; ++v) {
                    compare(v, from);
                }
                continue;
            }
            const std::array<std::uint32_t, 9> ends = {0u,          1u,          2u,           centre - 1u, centre,
                                                       centre + 1u, centre + 2u, largest - 1u, largest};
            for (const std::uint32_t v : ends) {
                compare(v, from);
            }
            for (std::uint32_t b = 0; b < from; ++b) {
                compare(std::uint32_t{1} << b, from);
                compare(centre | (std::uint32_t{1} << b), from);
                compare(largest ^ (std::uint32_t{1} << b), from);
            }
            for (int i = 0; i < 1500; ++i) {
                draw = draw * 1664525u + 1013904223u; // Numerical Recipes' generator
                compare((draw >> 1u) & largest, from);
            }
        }
        EXPECT_EQ(differ, 0u);
        EXPECT_GT(compared, 750000u) << compared;
        // The two references give the documents' own numbers, so they are not wrong together.
        EXPECT_EQ(d13_scale_up(87u, 7u, 16u), 0xAEBAu);
        EXPECT_EQ(by_bits(87u, 7u, 16u), 0xAEBAu);
        EXPECT_EQ(d13_scale_up(70u, 7u, 32u), 0x8C30C30Cu);
        EXPECT_EQ(by_bits(96u, 7u, 32u), 0xC1041041u);
        EXPECT_EQ(by_bits(0x2001u, 14u, 32u), 0x80040020u);
        // And they give each number that the translation's cases have worked by hand.
        const std::array<std::array<std::uint32_t, 4>, 12> by_hand = {{{100u, 7u, 32u, 0xC9249249u},
                                                                       {50u, 7u, 32u, 0x64000000u},
                                                                       {65u, 7u, 32u, 0x82082082u},
                                                                       {100u, 7u, 16u, 0xC924u},
                                                                       {65u, 7u, 16u, 0x8208u},
                                                                       {126u, 7u, 16u, 0xFDF7u},
                                                                       {127u, 7u, 16u, 0xFFFFu},
                                                                       {0x3F80u, 14u, 32u, 0xFE03F01Fu},
                                                                       {0x3000u, 14u, 32u, 0xC0020010u},
                                                                       {0x3FFFu, 14u, 32u, 0xFFFFFFFFu},
                                                                       {10u << 7u, 14u, 32u, 0x14000000u},
                                                                       {20u << 7u, 14u, 32u, 0x28000000u}}};
        for (const auto& row : by_hand) {
            EXPECT_EQ(d13_scale_up(row[0], row[1], row[2]), row[3]) << row[0];
            EXPECT_EQ(by_bits(row[0], row[1], row[2]), row[3]) << row[0];
            EXPECT_EQ(min_center_max(row[0], row[1], row[2]), row[3]) << row[0];
        }
    }

    // A velocity above the centre is scaled, not shifted, for a Note Off as for a Note On, on
    // every channel; the velocities are worked by hand (87's is D.1's own).
    // @relation(CAT-MIDI-007, CAT-MIDI-008, scope=function)
    TEST(translator, AVelocityAboveTheCentreIsScaled) {
        EXPECT_EQ(first_two(translate({0x80, 0x3C, 0x7F})), (words{{0x40803C00u, 0xFFFF0000u}}));
        EXPECT_EQ(first_two(translate({0x80, 0x3C, 100})), (words{{0x40803C00u, 0xC9240000u}}));
        EXPECT_EQ(first_two(translate({0x80, 0x3C, 87})), (words{{0x40803C00u, 0xAEBA0000u}}));
        EXPECT_EQ(first_two(translate({0x80, 0x3C, 65})), (words{{0x40803C00u, 0x82080000u}}));
        EXPECT_EQ(first_two(translate({0x83, 0x3C, 126})), (words{{0x40833C00u, 0xFDF70000u}}));
        EXPECT_EQ(first_two(translate({0x80, 0x3C, 0})), (words{{0x40803C00u, 0x00000000u}})); // a Note Off's 0 stays 0
        EXPECT_EQ(first_two(translate({0x80, 0x3C, 1})), (words{{0x40803C00u, 0x02000000u}}));
        EXPECT_EQ(first_two(translate({0x90, 0x3C, 100})), (words{{0x40903C00u, 0xC9240000u}}));
        EXPECT_EQ(first_two(translate({0x90, 0x3C, 87})), (words{{0x40903C00u, 0xAEBA0000u}}));
        EXPECT_EQ(first_two(translate({0x90, 0x3C, 65})), (words{{0x40903C00u, 0x82080000u}}));
        EXPECT_EQ(first_two(translate({0x90, 0x3C, 64})), (words{{0x40903C00u, 0x80000000u}}));
        EXPECT_EQ(first_two(translate({0x90, 0x3C, 1})), (words{{0x40903C00u, 0x02000000u}}));
        EXPECT_EQ(first_two(translate({0x90, 0x7F, 0x7F})), (words{{0x40907F00u, 0xFFFF0000u}}));
        EXPECT_EQ(first_two(translate({0x80, 0x7F, 0x7F})), (words{{0x40807F00u, 0xFFFF0000u}}));
        for (std::uint32_t c = 0; c < 16u; ++c) {
            const auto on  = static_cast<std::uint8_t>(0x90u | c);
            const auto off = static_cast<std::uint8_t>(0x80u | c);
            EXPECT_EQ(first_two(translate({on, 0x3C, 100, off, 0x3C, 100, on, 0x3C, 0})),
                      (words{{0x40903C00u | (c << 16u), 0xC9240000u},
                             {0x40803C00u | (c << 16u), 0xC9240000u},
                             {0x40803C00u | (c << 16u), 0x80000000u}}))
                << c;
        }
    }

    // A Note On of velocity 0 is a Note Off of velocity 0x8000 with the Note On's own note, all
    // seven bits of it, its channel and its group: 4g 8c nn 00 and 8000 0000 (D.3.1), for every
    // note.
    // @relation(CAT-MIDI-007, scope=function)
    TEST(translator, ANoteOnOfVelocity0KeepsItsNote) {
        EXPECT_EQ(first_two(translate({0x90, 0x7F, 0x00})), (words{{0x40807F00u, 0x80000000u}}));
        EXPECT_EQ(first_two(translate({0x95, 0x48, 0x00}, 3u)), (words{{0x43854800u, 0x80000000u}}));
        EXPECT_EQ(first_two(translate({0x9F, 0x40, 0x00, 0x55, 0x00, 0x2A, 0x00})), // under running status
                  (words{{0x408F4000u, 0x80000000u}, {0x408F5500u, 0x80000000u}, {0x408F2A00u, 0x80000000u}}));
        for (std::uint32_t note = 0; note < 128u; ++note) {
            EXPECT_EQ(first_two(translate({0x9A, static_cast<std::uint8_t>(note), 0x00}, 15u)),
                      (words{{0x4F8A0000u | (note << 8u), 0x80000000u}}))
                << note;
        }
    }

    // Pressure, a controller and pitch bend above the centre, by hand, and pitch bend's LSB first.
    // @relation(CAT-MIDI-007, CAT-MIDI-008, scope=function)
    TEST(translator, PressureControllersAndPitchBendAboveTheCentre) {
        EXPECT_EQ(first_two(translate({0xA0, 0x3C, 0x7F})), (words{{0x40A03C00u, 0xFFFFFFFFu}}));
        EXPECT_EQ(first_two(translate({0xA5, 0x7F, 100})), (words{{0x40A57F00u, 0xC9249249u}}));
        EXPECT_EQ(first_two(translate({0xA0, 0x3C, 65})), (words{{0x40A03C00u, 0x82082082u}}));
        EXPECT_EQ(first_two(translate({0xD0, 0x7F})), (words{{0x40D00000u, 0xFFFFFFFFu}}));
        EXPECT_EQ(first_two(translate({0xD5, 65})), (words{{0x40D50000u, 0x82082082u}}));
        EXPECT_EQ(first_two(translate({0xDF, 10})), (words{{0x40DF0000u, 0x14000000u}}));
        EXPECT_EQ(first_two(translate({0xB0, 0x07, 0x7F})), (words{{0x40B00700u, 0xFFFFFFFFu}}));
        EXPECT_EQ(first_two(translate({0xBF, 0x7F, 65})), (words{{0x40BF7F00u, 0x82082082u}}));
        // Pitch bend: the first data byte is the low seven bits. 7F 00 is 0x007F, below the
        // centre, 0x7F << 18; 00 60 is 0x3000, 1 1000000000000 1000000000000 10000.
        EXPECT_EQ(first_two(translate({0xE3, 0x7F, 0x00})), (words{{0x40E30000u, 0x01FC0000u}}));
        EXPECT_EQ(first_two(translate({0xE0, 0x00, 0x60})), (words{{0x40E00000u, 0xC0020010u}}));
        EXPECT_EQ(first_two(translate({0xEF, 0x00, 0x7F})), (words{{0x40EF0000u, 0xFE03F01Fu}}));
        EXPECT_EQ(first_two(translate({0xE0, 0x00, 0x00})), (words{{0x40E00000u, 0x00000000u}}));
    }

    // Every controller but the eight held ones is sent as itself, CC 96 and 97, 88 and the channel
    // mode messages among them; the eight send nothing alone.
    // @relation(CAT-MIDI-007, CAT-MIDI-009, CAT-MIDI-010, scope=function)
    TEST(translator, EveryControllerButTheHeldOnesIsSentAsItself) {
        EXPECT_EQ(first_two(translate({0xB0, 96, 0x40})), (words{{0x40B06000u, 0x80000000u}}));
        EXPECT_EQ(first_two(translate({0xB0, 97, 0x7F})), (words{{0x40B06100u, 0xFFFFFFFFu}}));
        EXPECT_EQ(first_two(translate({0xB0, 96, 0x00, 97, 0x00})), (words{{0x40B06000u, 0u}, {0x40B06100u, 0u}}));
        for (std::uint32_t index = 0; index < 128u; ++index) {
            const bool held =
                index == 0u || index == 6u || index == 32u || index == 38u || (index >= 98u && index <= 101u);
            const std::vector<packet> got = translate({0xB4, static_cast<std::uint8_t>(index), 0x40});
            if (held) {
                EXPECT_TRUE(got.empty()) << index;
            }
            else {
                EXPECT_EQ(first_two(got), (words{{0x40B40000u | (index << 8u), 0x80000000u}})) << index;
            }
        }
    }

    // A packet of any type but 2 passes with all four of its words, and leaves the state at rest:
    // a type 4 packet that would be a parameter number's byte as a type 2 is not gathered.
    // @relation(CAT-MIDI-007, scope=function)
    TEST(translator, APacketOfAnotherTypePassesWhole) {
        const translator tr{};
        translator_state st{};
        for (std::uint32_t type = 0; type < 16u; ++type) {
            if (type == 2u) {
                continue;
            }
            const packet in{{(type << 28u) | 0x05B06500u, 0x11111111u, 0x22222222u, 0x33333333u}};
            packet       out{};
            ASSERT_TRUE(tr.translate(st, in, out)) << type;
            EXPECT_EQ(out.words, in.words) << type;
            EXPECT_TRUE(at_rest(st)) << type;
        }
        const packet d{{0xD0100000u, 0x11111111u, 0x22222222u, 0x33333333u}};
        packet       out{};
        ASSERT_TRUE(tr.translate(st, d, out));
        EXPECT_EQ(out.words, (std::array<std::uint32_t, 4>{0xD0100000u, 0x11111111u, 0x22222222u, 0x33333333u}));
        // And through feed.
        std::vector<packet> fed;
        tr.feed(st, d, [&](const packet& p) { fed.push_back(p); });
        ASSERT_EQ(fed.size(), 1u);
        EXPECT_EQ(fed[0].words, d.words);
    }

    // A packet of type 2 whose opcode is 0 to 7 or 15 is no channel voice message: it gives
    // nothing and leaves the state at rest, whatever its data.
    // @relation(CAT-MIDI-007, scope=function)
    TEST(translator, AType2PacketThatIsNoChannelVoiceMessageGivesNothing) {
        const translator tr{};
        for (const std::uint32_t op : {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 15u}) {
            for (const std::uint32_t data : {0x00000u, 0x33C64u, 0x06540u, 0xF7F7Fu, 0x00005u}) {
                translator_state st{};
                const packet     mark{{0xAAAAAAAAu, 0xBBBBBBBBu, 0xCCCCCCCCu, 0xDDDDDDDDu}};
                packet           out = mark;
                EXPECT_FALSE(tr.translate(st, two(0x25000000u | (op << 20u) | data), out)) << op << " " << data;
                EXPECT_TRUE(at_rest(st)) << op << " " << data;
                std::uint32_t calls = 0;
                tr.feed(st, two(0x25000000u | (op << 20u) | data), [&](const packet&) { ++calls; });
                EXPECT_EQ(calls, 0u) << op << " " << data;
            }
        }
    }

    // The translation reads seven bits of each data byte, and not the second data byte of a
    // channel pressure or a program change: a top bit and those bytes, which a packet of the MIDI
    // 1.0 protocol leaves zero, reach neither the message nor the state's index.
    // @relation(CAT-MIDI-007, scope=function)
    TEST(translator, WhatAPacketLeavesZeroIsNotRead) {
        translator_state st{};
        EXPECT_EQ(first_two(translate_packets(st, {two(0x2090BCE4u)})), (words{{0x40903C00u, 0xC9240000u}}));
        EXPECT_EQ(first_two(translate_packets(st, {two(0x20E08080u)})), (words{{0x40E00000u, 0u}}));
        EXPECT_EQ(first_two(translate_packets(st, {two(0x20D0FF80u)})), (words{{0x40D00000u, 0xFFFFFFFFu}}));
        EXPECT_EQ(first_two(translate_packets(st, {two(0x20B08785u)})), (words{{0x40B00700u, 0x0A000000u}}));
        EXPECT_EQ(first_two(translate_packets(st, {two(0x20C08C80u)})), (words{{0x40C00000u, 0x0C000000u}}));
        EXPECT_EQ(first_two(translate_packets(st, {two(0x20D0407Fu)})), (words{{0x40D00000u, 0x80000000u}}));
        EXPECT_EQ(first_two(translate_packets(st, {two(0x20C00C7Fu)})), (words{{0x40C00000u, 0x0C000000u}}));
    }

    // The translation keeps each of the sixteen groups, in every message it makes and in what
    // it passes: the first group's packets with the group's four bits in bits 24 to 27.
    // @relation(CAT-MIDI-006, scope=function)
    TEST(translator, EveryMessageKeepsItsGroup) {
        const bytes stream{0x93, 0x3C, 100,  0x83, 0x3C, 100,  0xB3, 0x07, 0x40, 0xB3, 0x65, 0x00,
                           0x64, 0x01, 0x06, 0x40, 0x26, 0x00, 0xB3, 0x00, 0x05, 0xC3, 0x0C, 0xE3,
                           0x00, 0x40, 0xD3, 0x40, 0xA3, 0x3C, 0x40, 0xF8, 0xF0, 0x01, 0xF7};
        const words first{{0x40933C00u, 0xC9240000u}, {0x40833C00u, 0xC9240000u}, {0x40B30700u, 0x80000000u},
                          {0x40230001u, 0x80000000u}, {0x40C30001u, 0x0C000500u}, {0x40E30000u, 0x80000000u},
                          {0x40D30000u, 0x80000000u}, {0x40A33C00u, 0x80000000u}, {0x10F80000u, 0u},
                          {0x30010100u, 0u}};
        for (std::uint32_t g = 0; g < 16u; ++g) {
            words want = first;
            for (auto& w : want) {
                w[0] |= g << 24u;
            }
            EXPECT_EQ(first_two(translate(stream, g)), want) << g;
        }
    }

    // A program change's program, its bank's two bytes at their ends, and a channel above 7.
    // @relation(CAT-MIDI-009, scope=function)
    TEST(translator, AProgramChangesFieldsAtTheirEnds) {
        EXPECT_EQ(first_two(translate({0xC0, 0x7F})), (words{{0x40C00000u, 0x7F000000u}}));
        EXPECT_EQ(first_two(translate({0xB0, 0, 0x7F, 32, 0x7F, 0xC0, 0x7F})), (words{{0x40C00001u, 0x7F007F7Fu}}));
        EXPECT_EQ(first_two(translate({0xB0, 0, 0x7F, 0xC0, 1})), (words{{0x40C00001u, 0x01007F00u}}));
        EXPECT_EQ(first_two(translate({0xB0, 32, 0x7F, 0xC0, 1})), (words{{0x40C00001u, 0x0100007Fu}}));
        // Channel 9's bank is not channel 1's, nor channel 15's channel 7's.
        EXPECT_EQ(first_two(translate({0xB9, 0, 5, 0xC1, 12, 0xC9, 12})),
                  (words{{0x40C10000u, 0x0C000000u}, {0x40C90001u, 0x0C000500u}}));
        EXPECT_EQ(first_two(translate({0xBF, 32, 5, 0xC7, 12, 0xCF, 12})),
                  (words{{0x40C70000u, 0x0C000000u}, {0x40CF0001u, 0x0C000005u}}));
        // A bank on one channel is carried by each later program change there, a new LSB kept
        // with the MSB before it.
        EXPECT_EQ(first_two(translate({0xB0, 0, 1, 32, 2, 0xC0, 3, 0xB0, 32, 4, 0xC0, 5})),
                  (words{{0x40C00001u, 0x03000102u}, {0x40C00001u, 0x05000104u}}));
    }

    // The null function 7F 7F sends nothing, registered or assignable; a number with one byte 7F
    // is a number and is sent.
    // @relation(CAT-MIDI-010, CAT-MIDI-011, scope=function)
    TEST(translator, TheNullFunctionOfEitherKindAndANumberWithOneByte7F) {
        EXPECT_TRUE(translate({0xB0, 0x63, 0x7F, 0x62, 0x7F, 0x06, 0x05, 0x26, 0x00}).empty());
        EXPECT_TRUE(translate({0xB0, 0x65, 0x7F, 0x64, 0x7F, 0x06, 0x05, 0x26, 0x00}).empty());
        EXPECT_TRUE(translate({0xB0, 0x63, 0x7F, 0x62, 0x7F, 0x06, 0x05, 0x06, 0x06, 0x63, 0x00}).empty());
        EXPECT_TRUE(translate({0xB0, 0x65, 0x7F, 0x64, 0x7F, 0x06, 0x05, 0x06, 0x06, 0x65, 0x00}).empty());
        // The value is 1 and 2, 0x82, below the centre: 0x82 << 18 by either scaling.
        EXPECT_EQ(first_two(translate({0xB0, 0x63, 0x7F, 0x62, 0x05, 0x06, 0x01, 0x26, 0x02})),
                  (words{{0x40307F05u, 0x02080000u}}));
        EXPECT_EQ(first_two(translate({0xB0, 0x63, 0x05, 0x62, 0x7F, 0x06, 0x01, 0x26, 0x02})),
                  (words{{0x4030057Fu, 0x02080000u}}));
        // Registered: an index of 5 is zero extended, one of 7F is not.
        EXPECT_EQ(first_two(translate({0xB0, 0x65, 0x7F, 0x64, 0x05, 0x06, 0x7F, 0x26, 0x7F})),
                  (words{{0x40207F05u, 0xFFFC0000u}}));
        EXPECT_EQ(first_two(translate({0xB0, 0x65, 0x05, 0x64, 0x7F, 0x06, 0x7F, 0x26, 0x7F})),
                  (words{{0x4020057Fu, 0xFFFFFFFFu}}));
    }

    // The index, the LSB, alone decides the zero extension: an RPN whose MSB is not 0 is zero
    // extended where its LSB is 0 to 31 (RP-049's 3D 00 to 08 among them) and scaled where it is
    // 32 or more, and an NRPN is always scaled.
    // @relation(CAT-MIDI-011, scope=function)
    TEST(translator, TheLsbAloneDecidesTheZeroExtension) {
        EXPECT_EQ(first_two(translate({0xB0, 0x65, 0x3D, 0x64, 0x00, 0x06, 0x7F, 0x26, 0x7F})),
                  (words{{0x40203D00u, 0xFFFC0000u}}));
        EXPECT_EQ(first_two(translate({0xB0, 0x65, 0x3D, 0x64, 0x08, 0x06, 0x7F, 0x26, 0x7F})),
                  (words{{0x40203D08u, 0xFFFC0000u}}));
        EXPECT_EQ(first_two(translate({0xB0, 0x65, 0x3D, 0x64, 0x20, 0x06, 0x7F, 0x26, 0x7F})),
                  (words{{0x40203D20u, 0xFFFFFFFFu}}));
        EXPECT_EQ(first_two(translate({0xB0, 0x63, 0x00, 0x62, 0x00, 0x06, 0x7F, 0x26, 0x7F})),
                  (words{{0x40300000u, 0xFFFFFFFFu}}));
        EXPECT_EQ(first_two(translate({0xB0, 0x63, 0x3D, 0x62, 0x1F, 0x06, 0x7F, 0x26, 0x7F})),
                  (words{{0x40303D1Fu, 0xFFFFFFFFu}}));
        // 0x3F80, by a CC 38 of 0 and by a later CC 6: FE000000 shifted, FE03F01F scaled.
        EXPECT_EQ(first_two(translate({0xB0, 0x65, 0x3D, 0x64, 0x00, 0x06, 0x7F, 0x26, 0x00})),
                  (words{{0x40203D00u, 0xFE000000u}}));
        EXPECT_EQ(first_two(translate({0xB0, 0x65, 0x3D, 0x64, 0x20, 0x06, 0x7F, 0x26, 0x00})),
                  (words{{0x40203D20u, 0xFE03F01Fu}}));
        EXPECT_EQ(first_two(translate({0xB0, 0x65, 0x3D, 0x64, 0x1F, 0x06, 0x7F, 0x06, 0x00})),
                  (words{{0x40203D1Fu, 0xFE000000u}}));
        EXPECT_EQ(first_two(translate({0xB0, 0x65, 0x3D, 0x64, 0x20, 0x06, 0x7F, 0x06, 0x00})),
                  (words{{0x40203D20u, 0xFE03F01Fu}}));
        for (const std::uint8_t msb :
             {std::uint8_t{0x00}, std::uint8_t{0x01}, std::uint8_t{0x3D}, std::uint8_t{0x7F}}) {
            for (std::uint32_t lsb = 0; lsb < 128u; ++lsb) {
                if (msb == 0x7Fu && lsb == 0x7Fu) {
                    continue; // the null function
                }
                const std::uint32_t number = (std::uint32_t{msb} << 8u) | lsb;
                EXPECT_EQ(first_two(translate(
                              {0xB0, 0x65, msb, 0x64, static_cast<std::uint8_t>(lsb), 0x06, 0x7F, 0x26, 0x7F})),
                          (words{{0x40200000u | number, lsb < 32u ? 0xFFFC0000u : 0xFFFFFFFFu}}))
                    << number;
                EXPECT_EQ(first_two(translate(
                              {0xB0, 0x63, msb, 0x62, static_cast<std::uint8_t>(lsb), 0x06, 0x7F, 0x26, 0x7F})),
                          (words{{0x40300000u | number, 0xFFFFFFFFu}}))
                    << number;
            }
        }
    }

    // The latest two bytes of a number are held within a kind: one new byte of the same kind
    // makes a new number with the other byte held. A byte of the other kind starts a number of
    // which neither byte has come, so a byte from before it is not kept across it.
    // @relation(CAT-MIDI-010, scope=function)
    TEST(translator, ANumbersBytesAreHeldWithinAKindAlone) {
        EXPECT_EQ(first_two(translate(
                      {0xB0, 0x65, 0x00, 0x64, 0x01, 0x06, 0x40, 0x26, 0x00, 0x64, 0x02, 0x06, 0x40, 0x26, 0x00})),
                  (words{{0x40200001u, 0x80000000u}, {0x40200002u, 0x80000000u}}));
        EXPECT_EQ(first_two(translate(
                      {0xB0, 0x63, 0x01, 0x62, 0x08, 0x06, 0x40, 0x26, 0x00, 0x63, 0x02, 0x06, 0x40, 0x26, 0x00})),
                  (words{{0x40300108u, 0x80000000u}, {0x40300208u, 0x80000000u}}));
        // RPN 0 1, then NRPN 1 8, then an RPN's LSB alone: its MSB has not come again.
        EXPECT_TRUE(
            translate({0xB0, 0x65, 0x00, 0x64, 0x01, 0x63, 0x01, 0x62, 0x08, 0x64, 0x02, 0x06, 0x40, 0x26, 0x00})
                .empty());
        EXPECT_TRUE(
            translate({0xB0, 0x63, 0x01, 0x62, 0x08, 0x65, 0x00, 0x64, 0x01, 0x62, 0x02, 0x06, 0x40, 0x26, 0x00})
                .empty());
        // A number with its MSB alone, or its LSB alone, is not whole.
        EXPECT_TRUE(translate({0xB0, 0x65, 0x00, 0x06, 0x40, 0x26, 0x00}).empty());
        EXPECT_TRUE(translate({0xB0, 0x64, 0x00, 0x06, 0x40, 0x26, 0x00}).empty());
        EXPECT_TRUE(translate({0xB0, 0x63, 0x00, 0x06, 0x40, 0x26, 0x00}).empty());
        EXPECT_TRUE(translate({0xB0, 0x62, 0x00, 0x06, 0x40, 0x26, 0x00}).empty());
        // The LSB may come first.
        EXPECT_EQ(first_two(translate({0xB0, 0x64, 0x01, 0x65, 0x00, 0x06, 0x40, 0x26, 0x00})),
                  (words{{0x40200001u, 0x80000000u}}));
        EXPECT_EQ(first_two(translate({0xB0, 0x62, 0x08, 0x63, 0x01, 0x06, 0x40, 0x26, 0x00})),
                  (words{{0x40300108u, 0x80000000u}}));
    }

    // What sends a number's value and when: a CC 38 sends once and leaves nothing held; a later
    // CC 6 and a new number each send what a CC 6 left held, its LSB 0; each channel gathers its
    // own.
    // @relation(CAT-MIDI-010, scope=function)
    TEST(translator, WhatSendsAParameterAndWhen) {
        // 2 and 5 are 0x105; 3 and 0 are 0x180; each << 18, RPN 0 0 being zero extended.
        EXPECT_EQ(first_two(translate({0xB0, 0x65, 0, 0x64, 0, 0x06, 2, 0x26, 5, 0x06, 3, 0x26, 0})),
                  (words{{0x40200000u, 0x04140000u}, {0x40200000u, 0x06000000u}}));
        // A new number after a CC 6 alone sends the number before, then gathers the new one.
        EXPECT_EQ(first_two(translate({0xB0, 0x63, 1, 0x62, 8, 0x06, 0x40, 0x63, 2, 0x62, 9, 0x06, 0x40, 0x26, 0})),
                  (words{{0x40300108u, 0x80000000u}, {0x40300209u, 0x80000000u}}));
        // Channel 3's number is not channel 4's value's.
        EXPECT_EQ(first_two(translate({0xB3, 0x65, 0, 0x64, 1, 0xB4, 0x06, 0x40, 0x26, 0, 0xB3, 0x06, 0x40, 0x26, 0})),
                  (words{{0x40230001u, 0x80000000u}}));
        // Channel 11's is not channel 3's.
        EXPECT_EQ(first_two(translate({0xBB, 0x65, 0, 0x64, 1, 0xB3, 0x06, 0x40, 0x26, 0, 0xBB, 0x06, 0x40, 0x26, 0})),
                  (words{{0x402B0001u, 0x80000000u}}));
        // An NRPN's value above the centre is scaled: 7F and 00 are 0x3F80.
        EXPECT_EQ(first_two(translate({0xB0, 0x63, 1, 0x62, 8, 0x06, 0x7F, 0x26, 0x00})),
                  (words{{0x40300108u, 0xFE03F01Fu}}));
        // The MSB is the value's high seven bits and the LSB its low seven: 01 and 7F are 0xFF.
        EXPECT_EQ(first_two(translate({0xB0, 0x65, 0, 0x64, 0, 0x06, 0x01, 0x26, 0x7F})),
                  (words{{0x40200000u, 0x03FC0000u}}));
    }

    // A new number of the other kind ends the message a CC 6 held as one of the same kind does.
    // The two clauses meet there, and in this order: the value goes out under the number it was
    // sent for, by that number's scaling, and then the change of kind drops that number, so the
    // new kind has one byte and a data entry after it sends nothing until its other byte comes.
    // @relation(CAT-MIDI-010, CAT-MIDI-012, scope=function)
    TEST(translator, ANewNumberOfTheOtherKindSendsWhatACc6Held) {
        // NRPN 1 8 and a CC 6 of 0x40: 0x2000, the centre, 0x80000000 scaled. Then an RPN's MSB.
        EXPECT_EQ(first_two(translate({0xB0, 0x63, 0x01, 0x62, 0x08, 0x06, 0x40, 0x65, 0x00})),
                  (words{{0x40300108u, 0x80000000u}}));
        // RPN 0 1 and the same CC 6: 0x2000 << 18 zero extended. Then an NRPN's LSB.
        EXPECT_EQ(first_two(translate({0xB0, 0x65, 0x00, 0x64, 0x01, 0x06, 0x40, 0x62, 0x08})),
                  (words{{0x40200001u, 0x80000000u}}));
        // The number is dropped after it is sent: a CC 6 and a CC 38 after the one byte of the new
        // kind find no whole number, neither the new kind's nor one made with a byte from before.
        EXPECT_EQ(first_two(translate({0xB0, 0x63, 0x01, 0x62, 0x08, 0x06, 0x40, 0x65, 0x00, 0x06, 0x05, 0x26, 0x00})),
                  (words{{0x40300108u, 0x80000000u}}));
        EXPECT_EQ(first_two(translate({0xB0, 0x65, 0x00, 0x64, 0x01, 0x06, 0x40, 0x62, 0x08, 0x06, 0x05, 0x26, 0x00})),
                  (words{{0x40200001u, 0x80000000u}}));
        // Each value by its own number's scaling, 7F and 00 being 0x3F80: FE03F01F scaled for the
        // NRPN and FE000000 shifted for RPN 0 1. The new kind's number, once whole, is sent with
        // its own value, and what was held is not sent again.
        EXPECT_EQ(first_two(translate(
                      {0xB0, 0x63, 0x01, 0x62, 0x08, 0x06, 0x7F, 0x65, 0x00, 0x64, 0x01, 0x06, 0x7F, 0x26, 0x7F})),
                  (words{{0x40300108u, 0xFE03F01Fu}, {0x40200001u, 0xFFFC0000u}}));
        EXPECT_EQ(first_two(translate(
                      {0xB0, 0x65, 0x00, 0x64, 0x01, 0x06, 0x7F, 0x62, 0x08, 0x63, 0x01, 0x06, 0x7F, 0x26, 0x00})),
                  (words{{0x40200001u, 0xFE000000u}, {0x40300108u, 0xFE03F01Fu}}));
    }

    // What comes between the parts of a gathered message leaves what is held: the half of a
    // number, the whole number, a CC 6 and that it is still valid, and a bank's two bytes. Each
    // message below is put between every two parts of RPN 0 1's messages and of a bank and its
    // program changes, and is itself translated where it comes.
    // @relation(CAT-MIDI-003, CAT-MIDI-009, CAT-MIDI-010, scope=function)
    TEST(translator, WhatComesBetweenLeavesWhatIsHeld) {
        const std::vector<made> between = {
            {{0x90, 0x48, 0x40}, {{0x40904800u, 0x80000000u}}}, // a Note On
            {{0x80, 0x48, 0x40}, {{0x40804800u, 0x80000000u}}}, // a Note Off
            {{0x90, 0x48, 0x00}, {{0x40804800u, 0x80000000u}}}, // a Note On of velocity 0
            {{0xA0, 0x48, 0x40}, {{0x40A04800u, 0x80000000u}}}, // poly pressure
            {{0xB0, 0x07, 0x40}, {{0x40B00700u, 0x80000000u}}}, // a controller sent as itself
            {{0xD0, 0x40}, {{0x40D00000u, 0x80000000u}}},       // channel pressure
            {{0xE0, 0x00, 0x40}, {{0x40E00000u, 0x80000000u}}}, // pitch bend
            {{0xC1, 0x05}, {{0x40C10000u, 0x05000000u}}},       // channel 1's program change
            {{0xF8}, {{0x10F80000u, 0u}}},                      // the timing clock
            {{0xFF}, {{0x10FF0000u, 0u}}},                      // System Reset
            {{0xF2, 0x10, 0x20}, {{0x10F21020u, 0u}}},          // a system common message
            {{0xF0, 0x01, 0xF7}, {{0x30010100u, 0u}}},          // a SysEx of one packet
            // A SysEx of two packets; channel 1's bank, and its NRPN 5 6 with a value of 0x2000;
            // and the channel's own bank, the one the program changes below carry.
            {{0xF0, 1, 2, 3, 4, 5, 6, 7, 0xF7}, {{0x30160102u, 0x03040506u}, {0x30310700u, 0u}}},
            {{0xB1, 0x00, 0x09, 0x20, 0x0A}, {}},
            {{0xB1, 0x63, 0x05, 0x62, 0x06, 0x06, 0x40, 0x26, 0x00}, {{0x40310506u, 0x80000000u}}},
            {{0xB0, 0x00, 0x05, 0x20, 0x03}, {}},
        };
        for (std::size_t i = 0; i < between.size(); ++i) {
            // RPN 0 1 on channel 0. 7F and 7F are 0x3FFF and 7F and 00 are 0x3F80, each << 18.
            made rpn{{0xB0, 0x65, 0x00}, {}};
            add(rpn, between[i]);
            add(rpn, {{0xB0, 0x64, 0x01}, {}});
            add(rpn, between[i]);
            add(rpn, {{0xB0, 0x06, 0x7F}, {}});
            add(rpn, between[i]);
            add(rpn, {{0xB0, 0x26, 0x7F}, {{0x40200001u, 0xFFFC0000u}}});
            add(rpn, between[i]);
            add(rpn, {{0xB0, 0x26, 0x00}, {{0x40200001u, 0xFE000000u}}}); // the CC 6 is still valid
            add(rpn, between[i]);
            add(rpn, {{0xB0, 0x06, 0x01}, {}});
            add(rpn, between[i]);
            add(rpn, {{0xB0, 0x06, 0x02}, {{0x40200001u, 0x02000000u}}}); // the CC 6 held: 01 and 00, 0x80 << 18
            EXPECT_EQ(first_two(translate(rpn.in)), rpn.out) << i;
            // A bank of 05 and 03, its program change and a later one.
            made bank{{0xB0, 0x00, 0x05}, {}};
            add(bank, between[i]);
            add(bank, {{0xB0, 0x20, 0x03}, {}});
            add(bank, between[i]);
            add(bank, {{0xC0, 0x0C}, {{0x40C00001u, 0x0C000503u}}});
            add(bank, between[i]);
            add(bank, {{0xC0, 0x0D}, {{0x40C00001u, 0x0D000503u}}});
            EXPECT_EQ(first_two(translate(bank.in)), bank.out) << i;
        }
        // The channel's own program change between the parts of an RPN, with no bank held.
        EXPECT_EQ(first_two(translate({0xB0, 0x65, 0x00, 0x64, 0x01, 0x06, 0x7F, 0xC0, 0x05, 0xB0, 0x26, 0x7F})),
                  (words{{0x40C00000u, 0x05000000u}, {0x40200001u, 0xFFFC0000u}}));
        EXPECT_EQ(first_two(translate({0xB0, 0x65, 0x00, 0x64, 0x01, 0x06, 0x01, 0xC0, 0x05, 0xB0, 0x06, 0x02})),
                  (words{{0x40C00000u, 0x05000000u}, {0x40200001u, 0x02000000u}}));
        // A number, and a whole RPN message, between the parts of a bank and its program change.
        EXPECT_EQ(first_two(translate({0xB0, 0x00, 0x05, 0x20, 0x03, 0x65, 0x00, 0x64, 0x01, 0xC0, 0x0C})),
                  (words{{0x40C00001u, 0x0C000503u}}));
        EXPECT_EQ(first_two(translate(
                      {0xB0, 0x00, 0x05, 0x65, 0x00, 0x64, 0x01, 0x06, 0x40, 0x26, 0x00, 0x20, 0x03, 0xC0, 0x0C})),
                  (words{{0x40200001u, 0x80000000u}, {0x40C00001u, 0x0C000503u}}));
    }

    // What the assumption of one group guards. The translation does not read a packet's group:
    // through one state an RPN selected on group 0 is completed by the controllers of group 1,
    // and group 0's bank goes out with group 1's program change. A state for each group keeps
    // them apart.
    // @relation(CAT-MIDI-006, scope=function)
    TEST(translator, OneStateGivenTwoGroupsMixesThem) {
        const std::vector<packet> select  = {two(0x20B06500u), two(0x20B06401u)}; // group 0: RPN 0 1
        const std::vector<packet> value_1 = {two(0x21B0067Fu), two(0x21B0267Fu)}; // group 1: CC 6 and 38
        const std::vector<packet> value_0 = {two(0x20B00640u), two(0x20B02600u)}; // group 0: CC 6 and 38
        {
            translator_state one{};
            EXPECT_TRUE(translate_packets(one, select).empty());
            EXPECT_EQ(first_two(translate_packets(one, value_1)), (words{{0x41200001u, 0xFFFC0000u}}));
        }
        {
            std::array<translator_state, 2> each{};
            EXPECT_TRUE(translate_packets(each[0], select).empty());
            EXPECT_TRUE(translate_packets(each[1], value_1).empty()); // group 1 has selected nothing
            EXPECT_EQ(first_two(translate_packets(each[0], value_0)), (words{{0x40200001u, 0x80000000u}}));
        }
        const std::vector<packet> bank    = {two(0x20B00005u)}; // group 0: CC 0 of 5
        const std::vector<packet> program = {two(0x21C00C00u)}; // group 1: program 12
        {
            translator_state one{};
            EXPECT_TRUE(translate_packets(one, bank).empty());
            EXPECT_EQ(first_two(translate_packets(one, program)), (words{{0x41C00001u, 0x0C000500u}}));
        }
        {
            std::array<translator_state, 2> each{};
            EXPECT_TRUE(translate_packets(each[0], bank).empty());
            EXPECT_EQ(first_two(translate_packets(each[1], program)), (words{{0x41C00000u, 0x0C000000u}}));
        }
    }

    // A full queue splices two SysEx. A queue of two holds the first one's start and continue
    // when its end arrives, and still when the second one's start arrives: both are dropped. The
    // consumer then takes two, and the second one's continue and end find room. What it takes is
    // a start, two continues and an end, well formed, whose bytes are the first one's first
    // twelve and the second one's last seven: neither message. Only the count of dropped items
    // says so: it moved by two when the drops happened, before the consumer took the spliced
    // start, so a handler reads it at each packet (CAT-QUEUE-008).
    // @relation(CAT-MIDI-013, CAT-QUEUE-008, scope=function)
    TEST(midi_queue, AFullQueueSplicesTwoSysEx) {
        queue_of_two s{};
        EXPECT_EQ(s.q.dropped(s.qs), 0u); // at rest, the 0 a handler's first reading is compared with
        s.push({0xF0, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0xF7});
        s.push({0xF0, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47}); // the second one's start is complete here
        s.take();
        s.push({0x48, 0x49, 0x4A, 0x4B, 0x4C, 0x4D, 0xF7});
        s.take();
        EXPECT_EQ(first_two(s.taken), (words{{0x30160102u, 0x03040506u},    // the first one's start
                                             {0x30260708u, 0x090A0B0Cu},    // and its continue
                                             {0x30264748u, 0x494A4B4Cu},    // the second one's continue
                                             {0x30314D00u, 0x00000000u}})); // and its end
        // The handler's readings, one at each packet while it was the front. The first, at the
        // spliced message's start, is not 0: the first one's end and the second one's start had
        // both been dropped by then, and the message that starts at that packet is in doubt. Read
        // at that start and again at its end the count is the same, so a handler that compared
        // those two readings alone would keep the spliced message.
        ASSERT_EQ(s.read.size(), 4u);
        EXPECT_EQ(s.read[0], 2u);
        EXPECT_EQ(s.read[3], s.read[0]);
        EXPECT_EQ(s.read, (std::vector<std::uint32_t>{2u, 2u, 2u, 2u})); // and it moved at no later packet
        EXPECT_EQ(s.q.dropped(s.qs), 2u);
    }

    // The count can move a packet before the spliced message's start. A whole SysEx of one packet
    // and the next one's start fill the queue of two; that one's end and a third one's start are
    // dropped; the third one's continue and end find room once the consumer has taken two. The
    // handler sees the count move at the whole message's packet, the first it takes, and the
    // spliced message starts at the packet after it: one of the `Capacity` - 1 taken after the
    // packet at which the count moved, which is as far as the rule reaches. From that start to
    // its end the count does not move again.
    // @relation(CAT-MIDI-013, CAT-QUEUE-008, scope=function)
    TEST(midi_queue, TheCountMovesAPacketBeforeTheSplicedSysExStarts) {
        static_assert(catenae::midi_queue<2>::capacity == 2u, "one packet is the capacity less one");
        queue_of_two s{};
        s.push({0xF0, 0x11, 0xF7});                                     // a whole message, one packet
        s.push({0xF0, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0xF7}); // a start, and an end that is dropped
        s.push({0xF0, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47});       // the third one's start, dropped too
        s.take();
        s.push({0x48, 0x49, 0x4A, 0x4B, 0x4C, 0x4D, 0xF7});
        s.take();
        EXPECT_EQ(first_two(s.taken), (words{{0x30011100u, 0x00000000u},    // the whole message
                                             {0x30162122u, 0x23242526u},    // the second one's start
                                             {0x30264748u, 0x494A4B4Cu},    // the third one's continue
                                             {0x30314D00u, 0x00000000u}})); // and its end
        ASSERT_EQ(s.read.size(), 4u);
        EXPECT_EQ(s.read[0], 2u);        // compared with 0, the count moved at the whole message's packet
        EXPECT_EQ(s.read[1], s.read[0]); // and not at the spliced message's start, the packet after it,
        EXPECT_EQ(s.read[3], s.read[1]); // nor between that start and its end
        EXPECT_EQ(s.read, (std::vector<std::uint32_t>{2u, 2u, 2u, 2u}));
    }

} // namespace
