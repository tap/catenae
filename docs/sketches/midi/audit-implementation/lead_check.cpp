// Copyright 2026 Timothy Place
//
// The lead's own checks for the audit of the MIDI implementation
// (docs/audits/2026-12-22-midi-implementation.md). Throwaway evidence: not library code.
//
// One program, a case named on the command line. It prints what the library does on an input,
// and `mutants.py` builds it again over each mutant, so a surviving mutant is shown to change
// behaviour. The cases of the audit level are built against an audit tree; the program's own
// check handler prints the code and ends the run.
//
//   lead_check zero_frame            a call of no frames with a late item, then a stamp
//   lead_check overlap_whole         a control over the output that no piece sees (audit)
//   lead_check entry <which> <how>   the chain's audit checks through play or process (audit)
//   lead_check parse B0 B1 ...       bytes through a parser of group 5
//   lead_check translate B0 B1 ...   bytes through a parser of group 5 and a translation
//   lead_check packet W0 W1 W2 W3    one packet through a translation
//   lead_check scale V FROM TO       min_center_max
//
// Built against a tree at each level, from the repository's root:
//
//   g++ -std=c++17 -O1 -fno-exceptions -fno-rtti -ffp-contract=off -Iinclude
//       -Ibuild-midi/generated/include -Itests/fixtures
//       docs/sketches/midi/audit-implementation/lead_check.cpp build-midi/libcatenae.a
//       -o build-midi/lead_check
//
// and the same with build-audit-midi, a tree configured with -DCATENAE_CHECKS=audit.
//
// It builds unchanged over the corrected tree (the head 69585d0e of the corrections), in trees of
// any name. What the audit's record quotes is what it printed over the tree at 4d50f86e. Over the
// corrected tree `entry <which> play` and `entry reset play0` print the check's code and no
// handler's line before it, `overlap_whole` prints "check 72", and `scale 1 1 7` prints 0000007F.

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "catenae/chain.h"
#include "catenae/check.h"
#include "catenae/frame_clock.h"
#include "catenae/gain.h"
#include "catenae/midi.h"
#include "catenae/play.h"
#include "catenae_fixtures/backed.h"
#include "catenae_fixtures/controlled.h"

CATENAE_BEGIN_NAMESPACE


void check_failed(check code) noexcept {
    std::printf("check %u\n", static_cast<unsigned>(code));
    std::fflush(stdout);
    std::_Exit(0);
}


CATENAE_END_NAMESPACE


namespace {

    using catenae::packet;
    using catenae::stamped;

    struct printing {
        const char* name;

        void operator()(const packet& p, std::size_t frame) const noexcept {
            std::printf("%s: handler called with %08X at frame %zu\n", name, static_cast<unsigned>(p.words[0]), frame);
            std::fflush(stdout);
        }
    };

    catenae::frame_clock clock_of(std::uint32_t n, std::uint32_t d, std::uint32_t latency) {
        return catenae::frame_clock::from_spec(catenae::frame_clock_spec{n, d, latency}).value();
    }

    // A call of 64 frames at tick 0, an item whose frame (54) has passed, a call of no frames begun
    // at tick 140, then a reading of 150 stamped. At 2 ticks a frame the stamp is 69 where the empty
    // call published its buffer (its first frame 64, and 10 ticks on), and 75 where the stamp is
    // still reckoned from the first buffer (frame 0 at tick 0).
    int zero_frame() {
        const auto                                 chain = catenae::chain(catenae::gain<float, 1>{0.5f, 0});
        static catenae::memory_of<decltype(chain)> m{};
        chain.reset(m.state);
        const catenae::frame_clock           clock = clock_of(2u, 1u, 64u);
        catenae::frame_clock_state           cst{};
        static catenae::midi_queue<4>::state qs{};
        const catenae::midi_queue<4>         q{};
        catenae::sources<4>                  src{&clock, &cst, {&qs}, 0u};
        std::vector<float>                   in(64, 1.0f);
        std::vector<float>                   out(64, 0.0f);
        static_cast<void>(catenae::play(chain, m, in, out, src, 0u, printing{"first call"}));
        static_cast<void>(q.push(qs, stamped{packet{{0x40903C00u, 0u, 0u, 0u}}, 0u - 10u})); // due at frame 54: passed
        const std::size_t written = catenae::play(chain, m, catenae::span<const float>(), catenae::span<float>(), src,
                                                  140u, printing{"call of no frames"});
        std::printf("call of no frames: written %zu, late %u, queue %s\n", written, static_cast<unsigned>(src.late),
                    q.front(qs) == nullptr ? "empty" : "still holds the item");
        std::printf("stamp(150) = %u\n", static_cast<unsigned>(clock.stamp(cst, 150u)));
        return 0;
    }

    // One array holds the control in its values 0 to 63 and the output in 36 to 99, and an item
    // falls due at frame 30. The call overlaps as a whole; neither piece does (frames 0 to 29
    // read control 0..29 and write 36..65; frames 30 to 63 read 30..63 and write 66..99).
    int overlap_whole() {
        using swept_t                                    = catenae_fixtures::swept<1>;
        const auto                                 chain = catenae::chain(swept_t{});
        static catenae::memory_of<decltype(chain)> m{};
        chain.reset(m.state);
        const catenae::frame_clock           clock = clock_of(1u, 1u, 64u);
        catenae::frame_clock_state           cst{};
        static catenae::midi_queue<4>::state qs{};
        const catenae::midi_queue<4>         q{};
        catenae::sources<4>                  src{&clock, &cst, {&qs}, 0u};
        std::vector<float>                   store(100, 0.25f);
        std::vector<float>                   in(64, 0.5f);
        const catenae::span<const float>     control(store.data(), 64);
        const catenae::span<float>           out(store.data() + 36, 64);
        static_cast<void>(q.push(qs, stamped{packet{{0x40903C00u, 0u, 0u, 0u}}, static_cast<std::uint32_t>(30 - 64)}));
        const std::size_t written =
            catenae::play(chain, m, catenae::span<const float>(in), out, src, 0u, printing{"overlap"},
                          catenae::control<swept_t, catenae::unit::level>(control));
        std::printf("overlap: returned %zu; out[10] %g, out[40] %g (0.125 each where the control is read as the "
                    "caller gave it)\n",
                    written, static_cast<double>(out[10]), static_cast<double>(out[40]));
        return 0;
    }

    // The chain's own audit checks at its entry: a state never reset (67), a backing whose size
    // moved since the reset (73), a backing over the call's input (72); each through process and
    // through play with an item due in the call.
    int entry(const char* which, const char* how) {
        using lag_t = catenae_fixtures::lagged<float, 1>;
        auto chain  = lag_t{catenae_fixtures::lagged_design{4, 8}} | catenae::gain<float, 1>{0.5f, 0};
        static catenae::memory_of<decltype(chain)> m{};
        static std::array<float, 200>              store{};
        catenae::span<float>                       line(store.data(), 9);
        catenae::span<const float>                 in(store.data() + 100, 64);
        std::vector<float>                         out(64, 0.0f);
        std::uint32_t                              due_frame = 10u;
        if (std::strcmp(which, "reset") == 0) {
            due_frame = 0u; // nothing bound, nothing reset
        }
        else if (std::strcmp(which, "changed") == 0) {
            chain.reset(m.state, catenae::backing<lag_t>(line));
            catenae::apply_design<lag_t>(chain, catenae_fixtures::lagged_design{4, 16}); // a longer line than bound
            due_frame = 0u;
        }
        else if (std::strcmp(which, "over") == 0) {
            line = catenae::span<float>(store.data() + 150, 9); // frames 50 to 58 of the input
            chain.reset(m.state, catenae::backing<lag_t>(line));
        }
        else {
            chain.reset(m.state, catenae::backing<lag_t>(line)); // a good call
        }
        if (std::strcmp(how, "process") == 0) {
            const std::size_t written = chain.process(m, in, out);
            std::printf("process: returned %zu\n", written);
            return 0;
        }
        const catenae::frame_clock           clock = clock_of(1u, 1u, 64u);
        catenae::frame_clock_state           cst{};
        static catenae::midi_queue<4>::state qs{};
        const catenae::midi_queue<4>         q{};
        catenae::sources<4>                  src{&clock, &cst, {&qs}, 0u};
        const bool none_given = std::strcmp(how, "play0") == 0; // a call of no frames, its item's frame passed
        static_cast<void>(q.push(qs, stamped{packet{{0x40903C00u, 0u, 0u, 0u}}, due_frame - (none_given ? 74u : 64u)}));
        if (none_given) {
            const std::size_t none = catenae::play(chain, m, catenae::span<const float>(), catenae::span<float>(), src,
                                                   0u, printing{"play of no frames"});
            std::printf("play of no frames: returned %zu, late %u\n", none, static_cast<unsigned>(src.late));
            return 0;
        }
        if (std::strcmp(how, "process0") == 0) {
            const std::size_t none = chain.process(m, catenae::span<const float>(), catenae::span<float>());
            std::printf("process of no frames: returned %zu\n", none);
            return 0;
        }
        const std::size_t written = catenae::play(chain, m, in, out, src, 0u, printing{"play"});
        std::printf("play: returned %zu\n", written);
        return 0;
    }

    void print_packet(const packet& p) {
        const std::uint32_t type  = p.words[0] >> 28u;
        const int           words = type <= 2u ? 1 : (type <= 4u ? 2 : (type == 5u ? 4 : (type <= 0xAu ? 2 : 4)));
        for (int i = 0; i < words; ++i) {
            std::printf(i == 0 ? " %08X" : ":%08X", static_cast<unsigned>(p.words[static_cast<std::size_t>(i)]));
        }
    }

    int bytes(int argc, char** argv, bool translated) {
        const catenae::byte_parser parser{catenae::byte_parser_design{5}};
        catenae::byte_parser_state pst{};
        const catenae::translator  tr{};
        catenae::translator_state  tst{};
        int                        count = 0;
        for (int i = 2; i < argc; ++i) {
            const auto b = static_cast<std::uint8_t>(std::strtoul(argv[i], nullptr, 16));
            parser.feed(pst, b, [&](const packet& p) {
                if (!translated) {
                    print_packet(p);
                    ++count;
                    return;
                }
                tr.feed(tst, p, [&](const packet& o) {
                    print_packet(o);
                    ++count;
                });
            });
        }
        std::printf(count == 0 ? " (nothing)\n" : "\n");
        return 0;
    }

    int one_packet(char** argv) {
        const catenae::translator tr{};
        catenae::translator_state tst{};
        packet                    in{};
        for (std::size_t i = 0; i < 4; ++i) {
            in.words[i] = static_cast<std::uint32_t>(std::strtoul(argv[2 + i], nullptr, 16));
        }
        int count = 0;
        tr.feed(tst, in, [&](const packet& o) {
            std::printf(" %08X:%08X:%08X:%08X", static_cast<unsigned>(o.words[0]), static_cast<unsigned>(o.words[1]),
                        static_cast<unsigned>(o.words[2]), static_cast<unsigned>(o.words[3]));
            ++count;
        });
        std::printf(count == 0 ? " (nothing)\n" : "\n");
        return 0;
    }

} // namespace


int main(int argc, char** argv) {
    if (argc < 2) {
        return 2;
    }
    const char* name = argv[1];
    if (std::strcmp(name, "zero_frame") == 0) {
        return zero_frame();
    }
    if (std::strcmp(name, "overlap_whole") == 0) {
        return overlap_whole();
    }
    if (std::strcmp(name, "entry") == 0 && argc == 4) {
        return entry(argv[2], argv[3]);
    }
    if (std::strcmp(name, "parse") == 0) {
        return bytes(argc, argv, false);
    }
    if (std::strcmp(name, "translate") == 0) {
        return bytes(argc, argv, true);
    }
    if (std::strcmp(name, "packet") == 0 && argc == 6) {
        return one_packet(argv);
    }
    if (std::strcmp(name, "scale") == 0 && argc == 5) {
        std::printf(" %08X\n", static_cast<unsigned>(catenae::min_center_max(
                                   static_cast<std::uint32_t>(std::strtoul(argv[2], nullptr, 16)),
                                   static_cast<std::uint32_t>(std::strtoul(argv[3], nullptr, 10)),
                                   static_cast<std::uint32_t>(std::strtoul(argv[4], nullptr, 10)))));
        return 0;
    }
    return 2;
}
