// Copyright 2026 Timothy Place
#include <cstdio>

#include "grin/events.h"
#include "tone.h"
#include "voice.h"

namespace {
    constexpr grin::byte gain_address[] = "/synth/gain";
    using fader                         = grin::method<gain_address, float>;
    // ANCHOR: window
    using timeline = grin::window<float, 1, 0>;
    // ANCHOR_END: window

    // ANCHOR: date
    constexpr grin::time_tag origin      = grin::time_tag{100} << 32U;
    constexpr grin::time_tag half_second = grin::time_tag{1} << 31U;
    constexpr grin::mapping  clock_map{origin, {0, 7}, synth::rate, synth::rate};
    // ANCHOR_END: date

    bool make_plan(timeline::plan& plan) {
        grin::byte            field[fader::size]{}, wire[64]{};
        grin::bytes           packet{}, dated{};
        grin::level           stack[1]{};
        const grin::workspace scratch{stack, 1};
        // ANCHOR: bundle
        if (!fader::write({field, sizeof field}, packet, 0.5F)
            || !grin::bundle({wire, sizeof wire}, origin + half_second, &packet, 1, scratch, dated)) {
            return false;
        }
        grin::dated_message item{};
        grin::traversal     list{&item, 1, 0};
        if (!grin::inspect(dated, scratch, list) || list.used != 1 || item.depth != 1) {
            return false;
        }
        // ANCHOR_END: bundle
        grin::parameter_state host{{1, 0, synth::controls[0].initial}};
        if (host.write(synth::controls[0], item.value, true) != grin::control_result::ok) {
            return false;
        }
        // ANCHOR: commit
        const auto when = grin::at(item.date, clock_map, {0, 7}, 64);
        timeline   owner{};
        owner.pending.start  = {0, 7};
        owner.pending.frames = synth::rate;
        return when.code == grin::timing::ok && owner.commit(when.due, 0, host.target.value) == grin::timing::ok
               && owner.seal(plan) == grin::timing::ok;
        // ANCHOR_END: commit
    }

    bool render(const timeline::plan& plan, unsigned block_size, synth::samples& audio) {
        float    gain  = synth::controls[0].initial;
        unsigned edits = 0;
        for (unsigned start = 0; start < synth::rate; start += block_size) {
            const auto left  = synth::rate - start;
            const auto count = left < block_size ? left : block_size;
            // ANCHOR: render
            unsigned   cursor = 0;
            const auto fill   = [&](unsigned end) noexcept {
                for (; cursor < end; ++cursor) {
                    audio[start + cursor] = synth::sample(start + cursor, synth::controls[1].initial, gain);
                }
            };
            const auto change = [&](unsigned offset, float level) noexcept {
                fill(offset);
                gain = level;
                ++edits;
            };
            if (timeline::visit(plan, {start, 7}, count, change) != grin::timing::ok) {
                return false;
            }
            fill(count);
            // ANCHOR_END: render
        }
        return edits == 1 && !grin::differs(gain, 0.5F);
    }
} // namespace

int main(int argc, char** argv) {
    timeline::plan plan{};
    if (!make_plan(plan) || plan.used != 1 || plan.entries[0].offset != 24000) {
        return 1;
    }
    synth::samples reference{}, audio{};
    if (!render(plan, 1, reference)) {
        return 2;
    }
    for (const unsigned size : {64U, 127U}) {
        if (!render(plan, size, audio) || audio != reference) {
            return 3;
        }
    }
    for (unsigned i = 0; i < synth::rate; ++i) {
        if (audio[i] != synth::sample(i, 440.F, i < 24000 ? 1.F : 0.5F)) {
            return 4;
        }
    }
    std::puts("Gain changed at frame 24000. Blocks of 1, 64 and 127 gave identical samples.");
    if (argc > 2 || (argc == 2 && !synth::write_wave(argv[1], audio))) {
        return 5;
    }
    return 0;
}
