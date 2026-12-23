// Copyright 2026 Timothy Place
#include "grin/session.h"
#define CHECK(x)                                                                                                       \
    do {                                                                                                               \
        if (!(x))                                                                                                      \
            return __LINE__;                                                                                           \
    } while (false)
int main() {
    using namespace grin;
    constexpr byte   p[] = "/gain";
    const std::array space{parameter{{p, 5}, unit::decibels, -96, 12, 0, range_policy::reject, true}};
    endpoint<1, 1>   node{};
    node.hosts[0].target = {3, 0, 0};
    session<2, 1> link{9, 3};
    byte          wire[128]{}, reply[128]{};
    bytes         out{};
    auto run = [&](const char* path, word serial, float value, word epoch, std::size_t capacity, time_tag now) {
        argument   args[] = {{'i', serial, {}}, {'s', 0, {p, 5}}, detail::native(value)};
        bytes      packet{};
        message    m{};
        const auto count = std::strcmp(path, "/grin/unwatch") == 0 ? 1U : std::strcmp(path, "/grin/set") == 0 ? 3U : 2U;
        if (!encode({wire, sizeof wire}, {reinterpret_cast<const byte*>(path), std::strlen(path)}, args, count, packet)
            || !decode(packet, m)) {
            return outcome::malformed;
        }
        return link.request(9, epoch, true, now, now + 10, space, node.hosts, m, {reply, capacity}, out);
    };
    CHECK(run("/grin/watch", 1, 0, 3, 128, 1) == outcome::ok);
    message        first{};
    constexpr byte initial[] = "/grin/snapshot";
    CHECK(decode(out, first) && equal(first.path, {initial, sizeof(initial) - 1}));
    CHECK(run("/grin/set", 2, -6, 2, 128, 2) == outcome::denied);
    CHECK(run("/grin/set", 2, -6, 3, 1, 2) == outcome::no_space);
    CHECK(node.hosts[0].target.revision == 0);
    CHECK(run("/grin/set", 2, -6, 3, 128, 2) == outcome::ok);
    CHECK(run("/grin/set", 2, -6, 3, 128, 3) == outcome::ok);
    CHECK(run("/grin/set", 2, -3, 3, 128, 3) == outcome::conflict);
    CHECK(node.hosts[0].target.revision == 1);
    CHECK(run("/grin/get", 3, 0, 3, 128, 4) == outcome::busy);
    auto poll = [&](std::size_t n) { return link.poll(9, 3, true, 5, 1, space, node.hosts, {reply, n}, out); };
    CHECK(poll(1) == outcome::no_space);
    CHECK(poll(128) == outcome::ok);
    message m{};
    CHECK(decode(out, m));
    constexpr byte update[] = "/grin/update";
    CHECK(equal(m.path, {update, sizeof(update) - 1}));
    arguments it{m};
    argument  a{};
    CHECK(it.next(a) && a.bits == 1);
    CHECK(it.next(a) && equal(a.data, space[0].path));
    CHECK(it.next(a) && a.bits == 1);
    CHECK(it.next(a) && a.bits == detail::native(-6.F).bits);
    CHECK(poll(128) == outcome::ok && out.size == 0);
    CHECK(run("/grin/unwatch", 1, 0, 3, 128, 5) == outcome::ok);
    CHECK(poll(128) == outcome::expired);
    // Watch 1 expires at 11. Set 2 is still retained until 12.
    CHECK(run("/grin/unwatch", 1, 0, 3, 0, 10) == outcome::ok && out.size == 0);
    CHECK(run("/grin/watch", 1, 0, 3, 128, 10) == outcome::conflict);
    CHECK(run("/grin/watch", 3, 0, 3, 128, 10) == outcome::busy);
    CHECK(run("/grin/unwatch", 1, 0, 3, 0, 11) == outcome::expired);
    CHECK(run("/grin/watch", 1, 0, 3, 128, 11) == outcome::expired);
    CHECK(run("/grin/watch", 3, 0, 3, 128, 11) == outcome::ok);
    CHECK(run("/grin/set", 2, -6, 3, 128, 11) == outcome::ok && node.hosts[0].target.revision == 1);
    CHECK(run("/grin/set", 2, -6, 3, 128, 12) == outcome::expired);
    CHECK(run("/grin/get", 4, 0, 3, 128, 12) == outcome::ok);
    return 0;
}
