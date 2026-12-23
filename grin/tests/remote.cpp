// Copyright 2026 Timothy Place
#include "grin/remote.h"

#include <cstdlib>
namespace {
    using namespace grin;
    void require(bool ok) noexcept {
        if (!ok) {
            std::abort();
        }
    }
    void exercise() {
        constexpr byte    gain[] = "/gain";
        constexpr binding link{8, 3};
        const std::array  space{parameter{{gain, 5}, unit::linear, -1.F, 1.F, 0.F, range_policy::clamp, true}};
        std::array<parameter_state, 1> host{{{{3, 0, 0.F}}}};
        session<8, 1>                  server{8, 3};
        remote<3>                      client{link};
        byte                           req[128]{}, res[128]{}, change[128]{};
        bytes                          a{}, b{}, c{};
        message                        request{}, response{}, update{};
        observation                    result{};
        ticket                         t{};
        require(client.submit(static_cast<intent>(255), space[0], 0.F, 1, 10, {req, sizeof req}, a, t)
                    == outcome::rejected
                && !t.id);
        const auto submit = [&](intent what) {
            require(client.submit(what, space[0], 2.F, 1, 10, {req, sizeof req}, a, t) == outcome::ok);
            require(static_cast<bool>(decode(a, request)));
            require(server.request(8, 3, true, 1, 10, space, host, request, {res, sizeof res}, b) == outcome::ok);
            require(static_cast<bool>(decode(b, response)));
        };
        submit(intent::watch);
        host[0].target = {3, 1, 0.5F};
        require(server.poll(8, 3, true, 2, t.id, space, host, {change, sizeof change}, c) == outcome::ok
                && decode(c, update));
        require(client.receive(link, 2, update, result) == control_result::gap);
        require(client.receive(link, 3, response, result) == control_result::stale);
        submit(intent::watch);
        require(client.receive({8, 2}, 3, response, result) == control_result::denied);
        require(client.receive(link, 3, response, result) == control_result::ok && result.value.revision == 1);
        const auto active = t;
        submit(intent::set);
        const auto     original = response.path;
        constexpr byte wrong[]  = "/grin/value";
        response.path           = {wrong, sizeof(wrong) - 1};
        require(client.receive(link, 4, response, result) == control_result::invalid);
        response.path = original;
        require(client.receive(link, 4, response, result) == control_result::ok && !differs(result.value.value, 1.F));
        require(client.receive(link, 4, response, result) == control_result::stale);
        require(server.poll(8, 3, true, 5, active.id, space, host, {change, sizeof change}, c) == outcome::ok
                && decode(c, update));
        require(client.receive(link, 5, update, result) == control_result::ok && result.value.revision == 2);
        require(client.unwatch(active, 6, {req, sizeof req}, a) == outcome::ok && decode(a, request));
        require(server.request(8, 3, true, 6, 10, space, host, request, {res, sizeof res}, b) == outcome::ok
                && !b.size);
        submit(intent::get);
        require(client.receive(link, 10, response, result) == control_result::stale);
    }
    void bridge() {
        reply_map<2> routes{{9, 2}};
        ticket       a{{1, 1}, 42}, b{{2, 1}, 42}, x{}, y{}, out{};
        require(routes.reserve(a, 1, 7, x) == outcome::ok && routes.reserve(b, 1, 7, y) == outcome::ok);
        require(routes.reserve(a, 1, 7, out) == outcome::conflict);
        require(routes.reserve({{2, 1}, 43}, 1, 7, out) == outcome::busy);
        require(!routes.reverse({{9, 1}, x.id}, 2, out));
        require(routes.reverse(y, 2, out) && out.accepts(b));
        require(routes.reverse(x, 2, out) && out.accepts(a));
        require(!routes.reverse(x, 2, out));
        require(routes.reserve({{1, 2}, 1}, 2, 4, x) == outcome::ok && !routes.reverse(x, 4, out));
        require(routes.reserve({{1, 2}, 2}, 4, 8, x) == outcome::ok);
        routes.disconnect({1, 2});
        require(!routes.reverse(x, 5, out));
    }
} // namespace
int main() {
    exercise();
    bridge();
}
