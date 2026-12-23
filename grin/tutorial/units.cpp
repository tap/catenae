// Copyright 2026 Timothy Place
#include <cmath>
#include <cstdio>

#include "grin/adapt.h"
#include "voice.h"

int main() {
    // ANCHOR: compare
    const auto&           synth_gain   = synth::controls[0];
    constexpr grin::byte  panel_path[] = "/synth/gain";
    const grin::parameter panel{
        {panel_path, sizeof panel_path - 1}, grin::unit::decibels, -96.F, 0.F, 0.F, grin::range_policy::reject, true};
    auto unknown  = synth_gain;
    unknown.units = grin::unit::unspecified;
    if (grin::compare(synth_gain, panel) != grin::compatibility::incompatible
        || grin::compare(synth_gain, unknown) != grin::compatibility::indeterminate) {
        return 1;
    }
    // ANCHOR_END: compare

    // ANCHOR: convert
    const auto to_gain = [&panel](float db, float& gain) noexcept {
        if (db < panel.minimum || db > panel.maximum) {
            return false;
        }
        gain = std::pow(10.F, db / 20.F);
        return true;
    };
    float result = 0.F;
    if (!grin::transform(-6.F, synth_gain, to_gain, result) || std::abs(result - 0.501187F) > 0.000001F) {
        return 2;
    }
    const float saved = result;
    if (grin::transform(6.F, synth_gain, to_gain, result) || grin::differs(result, saved)) {
        return 3;
    }
    // ANCHOR_END: convert
    std::printf("Automatic binding refused. -6 dB maps to %.6f. +6 dB rejected.\n", static_cast<double>(result));
}
