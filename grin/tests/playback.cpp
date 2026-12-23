// Copyright 2026 Timothy Place
// Hosted stress harness. Waiting is outside the simulated processing call.
#include <cstdlib>
#include <thread>

#include "catenae/queue.h"
#include "grin/events.h"
namespace {
    using namespace grin;
    constexpr word count  = 100000;
    constexpr word frames = 64;
    struct change {
        word revision;
        word cutoff;
        word resonance;
        bool muted;
    };
    using timeline = window<change, 4, 1>;
    struct report {
        std::uint64_t frame;
        change        applied;
        word          peak;
    };
    using forward = catenae::queue<timeline::plan, 8>;
    using reverse = catenae::queue<report, 8>;
    constexpr forward commands{};
    constexpr reverse observations{};
    void              require(bool value) noexcept {
        if (!value) {
            std::abort();
        }
    }
    change target(word rev) noexcept {
        return {rev, 200U + rev % 12000U, rev % 256U, rev % 7U == 0};
    }
    bool same(const change& a, const change& b) noexcept {
        return a.revision == b.revision && a.cutoff == b.cutoff && a.resonance == b.resonance && a.muted == b.muted;
    }
    word offset(word rev) noexcept {
        return (rev * 37U) % frames;
    }
    // Apply a single owned transaction at a sample boundary. A synthetic meter
    // depends on both fields, so a torn or off-by-one change corrupts the trace.
    report render(const timeline::plan& p, change& live, word block) noexcept {
        const auto start = p.start.frame;
        report     result{};
        const auto before = live;
        word       calls  = 0;
        for (word i = 0; i < frames;) {
            const auto size    = block < frames - i ? block : frames - i;
            word       cursor  = 0;
            const auto samples = [&](word end) noexcept {
                while (cursor < end) {
                    const auto frame = i + cursor;
                    require(same(live, frame < offset(before.revision + 1U) ? before : target(before.revision + 1U)));
                    const auto level = live.muted ? 0U : live.cutoff + live.resonance;
                    if (level > result.peak) {
                        result.peak = level;
                    }
                    ++cursor;
                }
            };
            const auto apply = [&](word relative, const change& item) noexcept {
                samples(relative);
                live           = item;
                result.frame   = start + i + relative;
                result.applied = live;
                ++calls;
            };
            require(timeline::visit(p, {start + i, 1}, size, apply) == timing::ok);
            samples(size);
            i += size;
        }
        require(calls == 1);
        return result;
    }
} // namespace
int main() {
    forward::state input{};
    reverse::state output{};
    std::thread    audio([&]() {
        auto live = target(0);
        for (word rev = 1; rev <= count; ++rev) {
            const timeline::plan* p = nullptr;
            while (!(p = commands.front(input))) {
                std::this_thread::yield();
            }
            const auto result = render(*p, live, 1U + (rev / frames) % frames);
            commands.pop(input);
            require(observations.push(output, result));
        }
    });
    word           received = 0;
    for (word sent = 0; received < count;) {
        // Reserve one slot on each link before accepting a new transaction.
        if (sent < count && sent - received < forward::capacity) {
            timeline   prepare{};
            const auto start       = sent * frames;
            const auto rev         = sent + 1U;
            prepare.pending.start  = {start, 1};
            prepare.pending.frames = frames;
            require(prepare.commit({start + offset(rev), 1}, rev % 2U, target(rev)) == timing::ok);
            timeline::plan owned{};
            require(prepare.seal(owned) == timing::ok);
            require(commands.push(input, owned));
            ++sent;
        }
        else if (const auto* r = observations.front(output)) {
            const auto rev = received + 1U;
            require(r->frame == received * frames + offset(rev) && same(r->applied, target(rev)));
            const auto old   = target(received);
            const auto first = offset(rev) && !old.muted ? old.cutoff + old.resonance : 0U;
            const auto last  = r->applied.muted ? 0U : r->applied.cutoff + r->applied.resonance;
            require(r->peak == (first > last ? first : last));
            observations.pop(output);
            ++received;
        }
        else {
            std::this_thread::yield();
        }
    }
    audio.join();
    require(!commands.dropped(input) && !observations.dropped(output));
    return 0;
}
