// Copyright 2026 Timothy Place
// Demonstration engine. All transport state lives in the caller.
#include <new>

#include "grin/framing.h"
#include "grin/session.h"

namespace {
    using namespace grin;
    constexpr auto       channel   = name{}.child("channel").indexed(1);
    constexpr auto       gain_path = channel.child("gain");
    constexpr auto       pan_path  = channel.child("pan");
    constexpr std::array controls{
        parameter{gain_path.view(), unit::decibels, -96.F, 12.F, 0.F, range_policy::reject, true},
        parameter{pan_path.view(), unit::linear, -1.F, 1.F, 0.F, range_policy::reject, true}};
    constexpr byte       f[] = "f";
    constexpr std::array nodes{descriptor{controls[0].path, {f, 1}, operation::parameter},
                               descriptor{controls[1].path, {f, 1}, operation::parameter}};
    static_assert(catalogue<nodes>::count == controls.size() && valid(controls[0]) && valid(controls[1]));
    using mixer = endpoint<controls.size(), 0>;
    struct device {
        mixer                       peer;
        word                        generation{};
        session<8, controls.size()> requests{1, 0};
        time_tag                    tick{};
        byte                        received[1024];
        byte                        link[2050];
    };
} // namespace

extern "C" {
std::size_t grin_demo_size();
int         grin_demo_control(device*, unsigned, const byte**, float*, float*, float*, unsigned*);
std::size_t grin_demo_exchange(device*, const byte*, std::size_t, byte*, std::size_t);
void        grin_demo_init(void*);
void        grin_demo_connect(device*);
const char* grin_demo_unit(unsigned);
}

// Use opaque storage of sufficient size and alignment from the host.
extern "C" void grin_demo_init(void* address) {
    auto* d = ::new (address) device{};
    for (std::size_t i = 0; i < controls.size(); ++i) {
        d->peer.hosts[i].target = {1, 0, controls[i].initial};
    }
}
extern "C" std::size_t grin_demo_size() {
    return sizeof(device);
}

extern "C" int grin_demo_control(device* d, unsigned i, const byte** path, float* minimum, float* maximum, float* value,
                                 unsigned* revision) {
    if (i >= controls.size()) {
        return 0;
    }
    const auto& p = controls[i];
    *path         = p.path.data;
    *minimum      = p.minimum;
    *maximum      = p.maximum;
    *value        = d->peer.hosts[i].target.value;
    *revision     = d->peer.hosts[i].target.revision;
    return static_cast<int>(p.path.size);
}

extern "C" const char* grin_demo_unit(unsigned index) {
    if (index >= controls.size()) {
        return nullptr;
    }
    switch (controls[index].units) {
    case unit::decibels:
        return "dB";
    case unit::linear:
        return "linear";
    case unit::hertz:
        return "Hz";
    case unit::unspecified:
        return nullptr;
    }
    return nullptr;
}

extern "C" void grin_demo_connect(device* d) {
    ++d->generation;
    d->requests = session<8, controls.size()>{1, d->generation};
}

// Single trusted local peer. Only exact targets are readable, never pattern queries.
extern "C" std::size_t grin_demo_exchange(device* d, const byte* input, std::size_t n, byte* output,
                                          std::size_t capacity) {
    bytes serial{};
    if (!frame(framing::slip, {input, n}, {d->link, sizeof(d->link)}, serial)) {
        return 0;
    }
    framer receiver{};
    receiver.mode          = framing::slip;
    receiver.buffer        = {d->received, sizeof(d->received)};
    const auto step_result = receiver.advance(serial);
    message    m{};
    if (step_result.state != progress::packet || !decode(step_result.packet, m)) {
        return 0;
    }
    bytes result_bytes{};
    if (m.path.size >= 6 && std::memcmp(m.path.data, "/grin/", 6) == 0) {
        const auto now    = ++d->tick;
        const auto status = d->requests.request(1, d->generation, true, now, now + 16, controls, d->peer.hosts, m,
                                                {output, capacity}, result_bytes);
        return status == outcome::ok ? result_bytes.size : 0;
    }
    std::size_t indices[controls.size()]{};
    matches     selected{indices, controls.size(), 0};
    if (resolve(nodes.data(), nodes.size(), m, selected) != resolution::ok || capacity < n) {
        return 0;
    }
    auto proposed = d->peer;
    for (std::size_t i = 0; i < selected.used; ++i) {
        const auto index = selected.indices[i];
        // The dispatcher has already matched a concrete target.
        const message resolved{controls[index].path, m.tags, m.payload};
        if (proposed.hosts[index].write(controls[index], resolved, true) != control_result::ok) {
            return 0;
        }
    }
    d->peer = proposed;
    for (std::size_t i = 0; i < n; ++i) {
        output[i] = input[i];
    }
    return n;
}
