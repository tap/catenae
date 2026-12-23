// Copyright 2026 Timothy Place
// Compare the public calls with the original explicit paths and generic requests.
#include <cstdio>

#include "grin/remote.h"
#include "grin/space.h"

namespace {
#if defined(TRIAL_ACCESS)
    constexpr auto editable = grin::access::read | grin::access::write | grin::access::observe;
    constexpr auto voice    = grin::group("synth", grin::leaf("gain", "f", grin::operation::parameter, editable));
    constexpr auto meter =
        grin::leaf("meter", "f", grin::operation::observation, grin::access::read | grin::access::observe);
    static_assert(meter.valid() && !meter.entries[0].writable);
#else
    constexpr auto voice = grin::group("synth", grin::leaf("gain", "f", grin::operation::parameter, true, true, true));
#endif
    constexpr grin::declared<voice> declared_voice{};
    constexpr auto&                 gain_node = voice.entries[0];
    static_assert(gain_node.readable && gain_node.writable && gain_node.observable);

#if defined(TRIAL_PATH)
    using gain = grin::writer_for<voice, 0>;
#else
    constexpr grin::byte gain_path[] = "/synth/gain";
    using gain                       = grin::method<gain_path, float>;
#endif
    constexpr grin::parameter spec{declared_voice.nodes[0].path, grin::unit::linear, 0.F, 1.F, 1.F,
                                   grin::range_policy::reject,   gain_node.writable};
    static_assert(grin::equal(gain::path, spec.path));

    bool emit(grin::bytes packet) {
        return std::fwrite(packet.data, 1, packet.size, stdout) == packet.size;
    }
} // namespace

int main() {
    grin::byte          wire[64]{};
    grin::bytes         packet{};
    const grin::storage dest{wire, sizeof wire};
    if (!gain::write(dest, packet, 0.5F) || !emit(packet)) {
        return 1;
    }
    grin::remote<3> controller{{7, 1}};
    grin::ticket    sent{};
#if defined(TRIAL_INTENT)
    const auto submit = [&](grin::request op) {
        return controller.submit(op, spec, 1, 9, dest, packet, sent) == grin::outcome::ok && emit(packet);
    };
    if (!submit(grin::get()) || !submit(grin::set(0.5F)) || !submit(grin::watch())) {
#else
    const auto submit = [&](grin::intent kind, float value) {
        return controller.submit(kind, spec, value, 1, 9, dest, packet, sent) == grin::outcome::ok && emit(packet);
    };
    if (!submit(grin::intent::get, 0.F) || !submit(grin::intent::set, 0.5F) || !submit(grin::intent::watch, 0.F)) {
#endif
        return 2;
    }
    return sent.id == 3 && !std::fflush(stdout) ? 0 : 3;
}
