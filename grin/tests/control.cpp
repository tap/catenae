// Copyright 2026 Timothy Place
#include "grin/control.h"

#define CHECK(test)                                                                                                    \
    do {                                                                                                               \
        if (!(test)) {                                                                                                 \
            return 1;                                                                                                  \
        }                                                                                                              \
    } while (false)
namespace {
    using namespace grin;
    constexpr byte      path[] = "/gain";
    constexpr parameter gain{{path, 5}, unit::decibels, -96.F, 12.F, 0.F, range_policy::reject, true};
    constexpr parameter unknown{{path, 5}, unit::unspecified, -96.F, 12.F, 0.F, range_policy::reject, true};
    constexpr parameter clamp{{path, 5}, unit::decibels, -96.F, 12.F, 0.F, range_policy::clamp, true};
    static_assert(compare(gain, gain) == compatibility::compatible);
    static_assert(compare(gain, unknown) == compatibility::indeterminate);
    static_assert(compare(gain, clamp) == compatibility::incompatible);
} // namespace
int main() {
    using namespace grin;
    endpoint<1, 1> peer{};
    auto           invalid = gain;
    invalid.units          = static_cast<unit>(255);
    CHECK(!valid(invalid));
    invalid        = gain;
    invalid.policy = static_cast<range_policy>(255);
    CHECK(compare(invalid, invalid) == compatibility::incompatible);
    auto& h          = peer.hosts[0];
    h.target         = {3, 0, gain.initial};
    auto& r          = peer.remotes[0];
    r.watch          = 1;
    r.cached.session = 3;
    CHECK(r.receive(1, h.target, false) == control_result::gap);
    CHECK(r.receive(1, h.target, true) == control_result::stale);
    r = {{3, 0, 0.F}, 2, false, false};
    CHECK(r.receive(2, h.target, true) == control_result::ok);
    byte    buffer[16]{};
    bytes   out{};
    message m{};
    for (word raw : {0x7fc00001U, 0xff800000U, 0x7f800000U, 0x41c00000U}) {
        const argument a{'f', raw, {}};
        CHECK(encode({buffer, 16}, gain.path, &a, 1, out) && decode(out, m));
        CHECK(h.write(gain, m, false) == control_result::denied);
        CHECK(h.write(gain, m, true) == control_result::invalid && h.target.revision == 0);
    }
    CHECK(h.write(clamp, m, true) == control_result::ok && !differs(h.target.value, 12.F));
    CHECK(r.receive(2, h.target, false) == control_result::ok);
    CHECK(r.receive(2, h.target, false) == control_result::stale);
    CHECK(r.receive(2, {4, 2, 1.F}, false) == control_result::stale);
    CHECK(r.receive(2, {3, 3, 1.F}, false) == control_result::gap);
    CHECK(r.cached.revision == 1 && r.stale);
    return 0;
}
