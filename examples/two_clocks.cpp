/// @file two_clocks.cpp
/// @brief A stream and a device on clocks 200 ppm apart, joined first by a handoff and then by
/// the asynchronous converter (guide: Two clocks). The stream pushes 48 frames a millisecond of
/// its own clock and the device pulls 64 frames a callback of its own. Both run on one thread,
/// whichever clock is due next, so two minutes of each take a few seconds and every count is the
/// same on every run.
// Copyright 2026 Timothy Place and the catenae contributors
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "catenae/async.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/handoff.h"
#include "catenae/span.h"

namespace {

    constexpr double      device_rate = 48000.0; // the device's clock, frames a second
    constexpr std::size_t push_frames = 48;      // a millisecond of the stream
    constexpr std::size_t pull_frames = 64;      // a callback of the device
    constexpr double      seconds     = 120.0;   // how long each run lasts, on the device's clock

    // ANCHOR: naive
    // A ring for one clock, between two. Its target holds a pull of 64 and a push of 48, less one
    // (111), rounded up to 128 frames: 2.7 ms at 48 kHz.
    constexpr catenae::handoff<float, 2, 1024, 128, 48> ring{};
    CATENAE_CONSTINIT catenae::state_of<decltype(ring)> s_ring{};
    // ANCHOR_END: naive

    // ANCHOR: converter
    // The asynchronous converter: the same capacity, target and push. Its target holds a pull of
    // up to 128 - 48 - 8 = 72 frames, a push and a margin of 8 that the servo breathes in. It
    // resamples the stream by the ratio of the two clocks, which it measures from the backlog.
    constexpr catenae::async<float, 2, 1024, 128, 48> converter{};
    CATENAE_CONSTINIT catenae::state_of<decltype(converter)> s_converter{};
    // ANCHOR_END: converter

    /// What one run shows: its events, when the first came, and where it ended.
    struct outcome {
        std::uint32_t underruns;   // pulls the junction could not fill
        std::uint32_t overruns;    // pushes it could not hold
        std::uint32_t resyncs;     // the converter's backlogs dropped to the target (none for a ring)
        double        first_event; // seconds to the first underrun or overrun, or -1
        double        locked_at;   // seconds to the converter's lock (track), or -1
        double        quiet_at;    // seconds to its narrow loop (quiet), or -1
        double        ppm;         // the converter's estimate, averaged over the last 10 s
        double        pulls;       // pulls in the last 10 s, which the average is over
        double        backlog;     // frames held at the end
        double        breath;      // the farthest its report's smoothed backlog went from the target once locked
    };

    std::array<float, push_frames * 2> s_in{};
    std::array<float, pull_frames * 2> s_out{};

    /// The stream's next millisecond: a 997 Hz sine at half scale, on the stream's own clock.
    void next_block(std::size_t& frame, double stream_rate) noexcept {
        constexpr double two_pi = 6.283185307179586;
        for (std::size_t i = 0; i < push_frames; ++i, ++frame) {
            const auto v =
                static_cast<float>(0.5 * std::sin(two_pi * 997.0 * static_cast<double>(frame) / stream_rate));
            s_in[2 * i]     = v;
            s_in[2 * i + 1] = v;
        }
    }

    /// Two clocks on one thread: the stream at 48 kHz (1 + ppm 1e-6), the device at 48 kHz, the
    /// one due next running. `J` is the ring or the converter; `report` reads its counts.
    template <typename J, typename Report>
    outcome run(const J& j, catenae::state_of<J>& st, double ppm, Report report) noexcept {
        j.reset(st);
        const double stream_rate = device_rate * (1.0 + ppm * 1e-6);
        double       t_in        = 0.0;
        double       t_out       = 0.0;
        std::size_t  frame       = 0;
        outcome      o{0, 0, 0, -1.0, -1.0, -1.0, 0.0, 0.0, 0.0, 0.0};
        while (t_out < seconds) {
            if (t_in <= t_out) {
                next_block(frame, stream_rate);
                static_cast<void>(j.push(st, catenae::span<const float>(s_in)));
                t_in += static_cast<double>(push_frames) / stream_rate;
                continue;
            }
            static_cast<void>(j.pull(st, catenae::span<float>(s_out)));
            t_out += static_cast<double>(pull_frames) / device_rate;
            report(j, st, t_out, o);
        }
        if (o.pulls > 0.0) {
            o.ppm /= o.pulls;
        }
        return o;
    }

    /// The ring's counts, and the time of its first event.
    void ring_report(const decltype(ring)& j, const catenae::state_of<decltype(ring)>& st, double now,
                     outcome& o) noexcept {
        const catenae::handoff_report r = j.report(st);
        if (o.first_event < 0.0 && r.underruns + r.overruns != 0) {
            o.first_event = now;
        }
        o.underruns = r.underruns;
        o.overruns  = r.overruns;
        o.backlog   = static_cast<double>(r.fill_frames);
    }

    /// The converter's counts, its lock and its estimate.
    void converter_report(const decltype(converter)& j, const catenae::state_of<decltype(converter)>& st, double now,
                          outcome& o) noexcept {
        const catenae::async_report r = j.report(st);
        if (o.first_event < 0.0 && r.underruns + r.overruns + r.resyncs != 0) {
            o.first_event = now;
        }
        const bool locked = r.phase == catenae::async_phase::track || r.phase == catenae::async_phase::quiet;
        if (o.locked_at < 0.0 && locked) {
            o.locked_at = now;
        }
        if (o.quiet_at < 0.0 && r.phase == catenae::async_phase::quiet) {
            o.quiet_at = now;
        }
        if (o.locked_at >= 0.0) {
            o.breath = std::fmax(o.breath, std::fabs(static_cast<double>(r.fill_frames) - 128.0));
        }
        o.underruns = r.underruns;
        o.overruns  = r.overruns;
        o.resyncs   = r.resyncs;
        if (now > seconds - 10.0) {
            o.ppm += static_cast<double>(r.ppm);
            o.pulls += 1.0;
        }
        o.backlog = static_cast<double>(r.fill_frames);
    }

} // namespace

int main() {
    bool ok = true;
    for (const double ppm : {200.0, -200.0}) {
        const outcome h = run(ring, s_ring, ppm, ring_report);
        std::printf("handoff, %+.0f ppm, %.0f s: %u underruns, %u overruns, the first at %.1f s; %.0f frames held "
                    "at the end\n",
                    ppm, seconds, static_cast<unsigned>(h.underruns), static_cast<unsigned>(h.overruns), h.first_event,
                    h.backlog);
        ok = ok && h.first_event > 0.0; // a ring for one clock does not survive two
    }
    for (const double ppm : {200.0, -200.0}) {
        const outcome a = run(converter, s_converter, ppm, converter_report);
        std::printf(
            "async, %+.0f ppm, %.0f s: locked at %.2f s, quiet at %.2f s, estimate %+.2f ppm over the last 10 s; "
            "%u underruns, %u overruns, %u resyncs; backlog within %.1f frames of 128 once locked\n",
            ppm, seconds, a.locked_at, a.quiet_at, a.ppm, static_cast<unsigned>(a.underruns),
            static_cast<unsigned>(a.overruns), static_cast<unsigned>(a.resyncs), a.breath);
        ok = ok && a.first_event < 0.0 && a.locked_at > 0.0 && a.quiet_at > 0.0 && std::fabs(a.ppm - ppm) < 1.0;
    }
    std::printf("CATENAE_EXAMPLE_DONE ok=%d\n", ok ? 1 : 0);
    return ok ? 0 : 1;
}
