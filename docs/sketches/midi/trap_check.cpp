/// @file trap_check.cpp
/// Throwaway (docs/sketches/midi): what `play` refuses at its entry (M23, M24), each case run in a
/// child process whose check handler exits with 100 + the code, the parent checking the status.
/// Prints one line a case and "trap_check: N of N passed"; exits 1 on any failure.
///
/// short_control   a control of 32 values for 64 frames        control_length, 10
/// long_control    a control of 65 values for 64 frames        control_length, 10
/// partial_frames  129 values of a stereo input                input_not_whole_frames, 1
/// short_key       a stereo key of 127 values for 64 frames    key_length, 11
/// small_output    an output of 126 values for 64 frames       output_too_small, 2
/// above_latency   a call of 64 frames, the clock's latency 32 the draft's code 12 (M24)
/// whole           each of them right                          no check: the handler runs, 50
/// whole_keyed     the keyed call right                        no check: the handler runs, 50
///
/// Each call carries a packet due at frame 10 whose handler exits with 50, so a check made after
/// the call's first piece, the packet handled, shows as 50 and not as its code.
//
// Copyright 2026 Timothy Place

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

#include "catenae/compressor.h"
#include "catenae/gain.h"
#include "ducking.h"
#include "lfo_sweep.h"
#include "midi_sketch.h"

CATENAE_BEGIN_NAMESPACE
void check_failed(check code) noexcept {
    std::fflush(stdout);
    std::_Exit(100 + static_cast<int>(code));
}
CATENAE_END_NAMESPACE

namespace {

constexpr std::size_t k_cap = 16;

using voice_t  = decltype(catenae::gain<float, 2>{catenae::gain_design<float>{1.0f, 32}} | example::lfo_filter);
using ducker_t = catenae::compressor<float, 2, catenae::detect::key<2>>;

/// The handler of a call that should trap at its entry: a packet due at frame 10 reaches it only
/// if the call ran its first piece before checking the rest, and then the child exits with 50.
struct handled_first {
    void operator()(const sketch::packet&, std::size_t) const noexcept {
        std::fflush(stdout);
        std::_Exit(50);
    }
};

/// The packet due at frame 10 of the first buffer, the clock's latency `latency`.
template <std::size_t Cap>
void push_packet(const sketch::midi_queue<Cap>& q, typename sketch::midi_queue<Cap>::state& s, std::uint32_t latency) {
    q.push(s, sketch::stamped{sketch::packet{{0x40B00000u, 0u, 0u, 0u}}, static_cast<std::uint32_t>(10u - latency)});
}

/// The voice by play over `in_values` of input, `out_values` of output and a control of
/// `control_values`, the clock's latency `latency`.
void voice(std::size_t in_values, std::size_t out_values, std::size_t control_values, std::uint32_t latency) {
    voice_t                            chain = catenae::gain<float, 2>{catenae::gain_design<float>{1.0f, 32}} | example::lfo_filter;
    static catenae::memory_of<voice_t> m{};
    chain.reset(m.state);
    std::vector<float> in(in_values, 0.1f), out(out_values), cut(control_values, 0.2f);
    const sketch::frame_clock               clock{sketch::frame_clock::from_spec({2u, 1u, latency}).value()};
    static sketch::frame_clock_state        cst{};
    static sketch::midi_queue<k_cap>::state q0{};
    sketch::sources<k_cap>                  src{&clock, &cst, {&q0}, 0u};
    push_packet(sketch::midi_queue<k_cap>{}, q0, latency);
    static_cast<void>(sketch::play(chain, m.state, m.workspace, in, out, src, 0u, handled_first{},
                                   catenae::control<example::lfo_filter_t, catenae::unit::frequency>(cut)));
}

void keyed(std::size_t key_values) {
    auto                               chain = catenae::chain(ducker_t{example::duck_design});
    static catenae::memory_of<decltype(chain)> m{};
    chain.reset(m.state);
    std::vector<float> in(128, 0.1f), out(128), key(key_values, 0.2f);
    const sketch::frame_clock               clock{sketch::frame_clock::from_spec({2u, 1u, 64u}).value()};
    static sketch::frame_clock_state        cst{};
    static sketch::midi_queue<k_cap>::state q0{};
    sketch::sources<k_cap>                  src{&clock, &cst, {&q0}, 0u};
    push_packet(sketch::midi_queue<k_cap>{}, q0, 64u);
    static_cast<void>(sketch::play(chain, m.state, m.workspace, in, out, src, 0u, handled_first{},
                                   catenae::key<ducker_t>(catenae::span<const float>(key))));
}

struct trial {
    const char* name;
    void (*run)();
    int         status; // the child's exit status: 0, or 100 + the check's code
};

const trial k_trials[] = {
    {"short_control", [] { voice(128, 128, 32, 64); }, 110},
    {"long_control", [] { voice(128, 128, 65, 64); }, 110},
    {"partial_frames", [] { voice(129, 128, 64, 64); }, 101},
    {"short_key", [] { keyed(127); }, 111},
    {"small_output", [] { voice(128, 126, 64, 64); }, 102},
    {"above_latency", [] { voice(128, 128, 64, 32); }, 112},
    {"whole", [] { voice(128, 128, 64, 64); }, 50},
    {"whole_keyed", [] { keyed(128); }, 50},
};

} // namespace

int main(int argc, char** argv) {
    int passed = 0;
    int total  = 0;
    for (const trial& t : k_trials) {
        if (argc > 1 && std::strcmp(argv[1], t.name) != 0) {
            continue;
        }
        ++total;
        std::fflush(stdout);
        const pid_t pid = fork();
        if (pid == 0) {
            t.run();
            std::_Exit(0);
        }
        int raw = 0;
        waitpid(pid, &raw, 0);
        const int  status = WIFEXITED(raw) ? WEXITSTATUS(raw) : -1;
        const bool ok     = status == t.status;
        std::printf("%s %-15s exit %d, want %d\n", ok ? "ok  " : "FAIL", t.name, status, t.status);
        passed += ok ? 1 : 0;
    }
    std::printf("trap_check: %d of %d passed\n", passed, total);
    return passed == total ? 0 : 1;
}
