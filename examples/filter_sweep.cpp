/// @file filter_sweep.cpp
/// @brief A low-pass swept from 200 Hz to 8 kHz in a second: a control thread makes each design
/// and posts it through a mailbox, and the audio thread ramps to it over a callback (guide: A
/// filter that moves). Hosted builds with threads.
//
// Copyright 2026 Timothy Place

#include "filter_sweep.h"

#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <thread>
#include <vector>

#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/config.h"
#include "catenae/mailbox.h"
#include "flush_to_zero.h"

namespace {

    using example::sweep_design_t;
    using example::sweep_filter_t;

    // ANCHOR: mailbox
    // The strip, and a mailbox for its designs. Both static, both built by constant initialisation.
    CATENAE_CONSTINIT auto s_strip = catenae::chain(example::sweep_filter);
    CATENAE_CONSTINIT catenae::memory_of<decltype(s_strip)> s_strip_memory{};
    CATENAE_CONSTINIT catenae::mailbox<sweep_design_t> s_next_design;

    // Control thread: make the design for a cutoff in Hz and post it. The designer runs here, in
    // float; the audio thread never calls it.
    bool move_to(float hz, const catenae::svf_spec<float>& spec = example::sweep_spec) noexcept {
        const auto made = sweep_design_t::from_spec(spec.with_frequency(hz / 48000.0f));
        if (made) {
            s_next_design.post(*made);
        }
        return made.has_value();
    }

    // Audio thread, at the top of its callback: collect the newest design, if one came, and
    // process. The filter ramps to it over the design's ramp_frames, a callback.
    void audio_callback(const std::array<float, 64 * 2>& in, std::array<float, 64 * 2>& out) noexcept {
        s_next_design.take(
            [](const sweep_design_t& posted) noexcept { s_strip.stage<sweep_filter_t>().set_design(posted); });
        s_strip.process(s_strip_memory, in, out);
    }

    // ANCHOR_END: mailbox

    // ANCHOR: sweep
    // The sweep: 750 callbacks of 64 frames, a second at 48 kHz, the cutoff rising from 200 Hz to
    // 8 kHz by the same ratio at each callback.
    constexpr int k_calls = 750;

    float cutoff(int call) noexcept {
        return static_cast<float>(200.0 * std::pow(40.0, call / (k_calls - 1.0)));
    }

    // What the filter hears: a sawtooth at 110 Hz, -12 dBFS, in both channels.
    void sawtooth(std::size_t first, std::array<float, 64 * 2>& block) noexcept {
        for (std::size_t i = 0; i < 64; ++i) {
            const double phase = std::fmod(110.0 * static_cast<double>(first + i) / 48000.0, 1.0);
            block[2 * i]       = static_cast<float>(0.25 * (2.0 * phase - 1.0));
            block[2 * i + 1]   = block[2 * i];
        }
    }

    // One sweep on one thread, the control thread's post and the audio thread's callback taking
    // turns, from 200 Hz at rest. Its designs are made from `spec`; it returns the left channel.
    std::vector<float> sweep(const catenae::svf_spec<float>& spec) {
        s_strip.stage<sweep_filter_t>().set_design(example::sweep_low);
        s_strip.reset(s_strip_memory.state);
        std::vector<float>        left;
        std::array<float, 64 * 2> in{};
        std::array<float, 64 * 2> out{};
        for (int call = 0; call < k_calls; ++call) {
            if (!move_to(cutoff(call), spec)) {
                left.clear();
                break;
            }
            sawtooth(64 * static_cast<std::size_t>(call), in);
            audio_callback(in, out);
            for (std::size_t i = 0; i < 64; ++i) {
                left.push_back(out[2 * i]);
            }
        }
        return left;
    }

    // ANCHOR_END: sweep

    // How far `y` is from `reference`, in dB of the reference's power.
    double distance_db(const std::vector<float>& y, const std::vector<float>& reference) {
        double error = 0.0;
        double power = 0.0;
        for (std::size_t n = 0; n < reference.size(); ++n) {
            const double d = static_cast<double>(y[n]) - static_cast<double>(reference[n]);
            error += d * d;
            power += static_cast<double>(reference[n]) * static_cast<double>(reference[n]);
        }
        return 10.0 * std::log10(error / power);
    }

} // namespace


int main() {
#if CATENAE_FLUSH_TO_ZERO
    example::flush_subnormals_on_this_thread(); // the audio thread's, before its first callback (AOU-008)
#endif
    bool ok = true;

    // ANCHOR: jump
    // The same sweep twice: each design reached over a callback, and each jumped to at once.
    const std::vector<float> ramped = sweep(example::sweep_spec);
    const std::vector<float> jumped = sweep(example::sweep_spec.with_ramp_frames(0));
    // ANCHOR_END: jump
    ok                   = ok && ramped.size() == 64 * k_calls && jumped.size() == ramped.size();
    const double jump_db = ok ? distance_db(jumped, ramped) : 0.0;
    ok                   = ok && jump_db > -60.0 && jump_db < -20.0;

    // A control thread sweeps while the audio thread runs its callbacks.
    s_strip.stage<sweep_filter_t>().set_design(example::sweep_low);
    s_strip.reset(s_strip_memory.state);
    std::atomic<bool>         swept{false};
    std::atomic<bool>         made{true};
    std::thread               control([&swept, &made] {
        for (int call = 0; call < k_calls; ++call) {
            if (!move_to(cutoff(call))) {
                made.store(false);
            }
        }
        swept.store(true);
    });
    std::array<float, 64 * 2> in{};
    std::array<float, 64 * 2> out{};
    sawtooth(0, in);
    while (!swept.load()) {
        audio_callback(in, out);
    }
    control.join();
    audio_callback(in, out); // collects the last post, if it came after the last look
    const auto last  = sweep_design_t::from_spec(example::sweep_spec.with_frequency(cutoff(k_calls - 1) / 48000.0f));
    const bool ended = made.load() && last && s_strip.stage<sweep_filter_t>().design().rows() == last->rows();
    ok               = ok && ended;

    std::printf("a low-pass at Q 4 swept from 200 Hz to 8 kHz in a second, a design every callback of 64 frames:\n");
    std::printf("  jumping to each design lands %.1f dB from ramping to it over the callback\n", jump_db);
    std::printf("  from a control thread through a mailbox, the filter ends at 8 kHz's design: %s\n",
                ended ? "yes" : "no");
    std::printf("CATENAE_EXAMPLE_DONE ok=%d\n", ok ? 1 : 0);
    return ok ? 0 : 1;
}
