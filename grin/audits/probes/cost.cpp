// Copyright 2026 Timothy Place
// Compile the same translation unit against both revisions. No timers or board claims.
#if defined(PROBE_PERIODIC)
#include "grin/adapt.h"
extern "C" bool probe(float value, float lo, float hi, grin::cycle mode, float& result) noexcept;
extern "C" bool probe(float value, float lo, float hi, grin::cycle mode, float& result) noexcept {
    return grin::periodic(value, lo, hi, mode, result);
}
#elif defined(PAYLOAD_BYTES)
#include "grin/events.h"
#if PAYLOAD_BYTES == 4
using payload = grin::word;
#else
struct payload {
    grin::word words[PAYLOAD_BYTES / sizeof(grin::word)];
};
#endif
using timeline = grin::window<payload, 128, 0>;
extern "C" grin::timing probe(timeline&, grin::deadline, grin::word, const payload&) noexcept;
extern "C" grin::timing probe(timeline& owner, grin::deadline due, grin::word source, const payload& data) noexcept {
    return owner.commit(due, source, data);
}
#else
#include <cstdio>

#include "grin/remote.h"

int main(int argc, char**) {
    using namespace grin;
    static constexpr byte path[] = "/gain";
    constexpr parameter   spec{{path, 5}, unit::linear, -1.F, 1.F, 0.F, range_policy::reject, true};
    remote<3>             client{{9, 2}};
    reply_map<2>          routes{{9, 2}};
    ticket                down{{1, 1}, static_cast<word>(argc)}, up{}, result{};
    byte                  buf[128]{};
    bytes                 packet{};
#ifdef BEFORE_REVIEW
    ticket planned{};
    if (routes.reserve(down, 1, 7, planned) != outcome::ok
        || client.submit(intent::get, spec, 0.F, 1, 7, {buf, sizeof buf}, packet, up) != outcome::ok) {
        return 1;
    }
#else
    if (routes.forward(client, down, intent::get, spec, 0.F, 1, 7, {buf, sizeof buf}, packet, up) != outcome::ok) {
        return 2;
    }
#endif
    if (!routes.reverse(up, 2, result) || !result.accepts(down)) {
        return 3;
    }
    std::printf("map=%zu remote=%zu packet=%zu\n", sizeof routes, sizeof client, packet.size);
}
#endif
