// Copyright 2026 Timothy Place
#include <cstdio>

#include "voice.h"

namespace {
    // ANCHOR: apply
    constexpr grin::byte gain_address[] = "/synth/gain";
    using fader                         = grin::method<gain_address, float>;

    grin::control_result apply(float value, grin::parameter_state& state) {
        grin::byte    buffer[fader::size]{};
        grin::bytes   packet{};
        grin::message request{};
        if (!fader::write({buffer, sizeof buffer}, packet, value) || !grin::decode(packet, request)) {
            return grin::control_result::invalid;
        }
        const auto&   routes = synth::published.nodes;
        std::size_t   index{};
        grin::matches found{&index, 1, 0};
        if (grin::resolve(routes.data(), routes.size(), request, found) != grin::resolution::ok || found.used != 1
            || index != 0) {
            return grin::control_result::invalid;
        }
        constexpr bool allowed = true;
        return state.write(synth::controls[index], request, allowed);
    }
    // ANCHOR_END: apply
} // namespace

int main() {
    if (!grin::valid(synth::controls[0]) || !grin::valid(synth::controls[1])
        || !grin::equal(fader::path, synth::controls[0].path)) {
        return 1;
    }
    // ANCHOR: edit
    const auto&           gain = synth::controls[0];
    grin::parameter_state state{{1, 0, gain.initial}};
    if (apply(0.5F, state) != grin::control_result::ok || state.target.revision != 1
        || grin::differs(state.target.value, 0.5F)) {
        return 2;
    }
    if (apply(-6.F, state) != grin::control_result::invalid || state.target.revision != 1
        || grin::differs(state.target.value, 0.5F)) {
        return 3;
    }
    // ANCHOR_END: edit
    std::printf("pitch %.0f Hz, gain %.2f (revision %lu)\n", static_cast<double>(synth::controls[1].initial),
                static_cast<double>(state.target.value), static_cast<unsigned long>(state.target.revision));
    std::puts("Rejected -6 as a linear gain. Revision unchanged.");
    return 0;
}
