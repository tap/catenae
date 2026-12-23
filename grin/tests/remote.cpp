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
        constexpr byte    gain[] = "/gain";
        constexpr binding link{9, 2};
        const std::array  space{parameter{{gain, 5}, unit::linear, -1.F, 1.F, 0.F, range_policy::reject, true}};
        std::array<parameter_state, 1> host{{{{2, 0, 0.F}}}};
        session<3, 1>                  server{9, 2};
        remote<3>                      client{link};
        reply_map<2>                   routes{link};
        const ticket                   left{{1, 1}, 42}, right{{2, 1}, 42}, third{{2, 1}, 43};
        ticket                         local{}, x = left, y{}, out{};
        byte                           request[128]{}, answers[3][128]{};
        bytes                          packet{};
        message                        replies[3]{};
        observation                    result{};
        const storage                  dest{request, sizeof request};
        const auto                     answer = [&](std::size_t i) {
            message decoded{};
            bytes   response{};
            require(static_cast<bool>(decode(packet, decoded)));
            const storage output{answers[i], sizeof answers[i]};
            const auto    status = server.request(9, 2, true, 1, 7, space, host, decoded, output, response);
            require(status == outcome::ok && decode(response, replies[i]));
        };
        const auto forward = [&](remote<3>& upstream, ticket down, ticket& assigned) {
            return routes.forward(upstream, down, intent::get, space[0], 0.F, 1, 7, dest, packet, assigned);
        };

        // A local query has already consumed ID 1. Failed forwards must cost neither a slot nor an ID.
        require(client.submit(intent::get, space[0], 0.F, 1, 7, dest, packet, local) == outcome::ok && local.id == 1);
        answer(0);
        remote<3> other{{9, 3}};
        require(forward(other, left, out) == outcome::denied);
        require(forward(client, {{1, 1}, 0}, out) == outcome::denied);
        require(forward(client, {{1, 1}, 0x80000000U}, out) == outcome::denied);
        require(routes.forward(client, left, intent::get, space[0], 0.F, 1, 7, {request, 1}, packet, out)
                    == outcome::no_space
                && !out.id);
        // In-place ticket replacement must retain the original downstream ticket.
        require(routes.forward(client, x, intent::set, space[0], 0.5F, 1, 7, dest, packet, x) == outcome::ok
                && x.id == 2);
        answer(1);
        require(forward(client, left, out) == outcome::conflict && !out.id);
        // A transport retry reuses the first packet. The host sees one write.
        answer(1);
        require(host[0].target.revision == 1 && !differs(host[0].target.value, 0.5F));
        remote<3> restarted{link};
        require(forward(restarted, right, out) == outcome::expired);
        require(forward(client, right, y) == outcome::ok && y.id == 3);
        answer(2);

        require(client.receive(link, 1, replies[0], result) == control_result::ok && result.request.accepts(local));
        require(!routes.reverse(result.request, 1, out));
        require(forward(client, third, out) == outcome::busy && !out.id);
        require(!routes.reverse({{9, 1}, x.id}, 2, out));
        // Same downstream ID, different peers, reversed replies.
        require(client.receive(link, 2, replies[2], result) == control_result::ok && result.request.accepts(y));
        require(routes.reverse(result.request, 2, out) && out.accepts(right));
        require(client.receive(link, 2, replies[1], result) == control_result::ok && result.request.accepts(x));
        require(routes.reverse(result.request, 2, out) && out.accepts(left));
        require(!routes.reverse(x, 2, out));

        require(routes.forward(client, {{1, 2}, 1}, intent::get, space[0], 0.F, 2, 4, dest, packet, x) == outcome::ok
                && x.id == 4 && !routes.reverse(x, 4, out));
        require(routes.forward(client, {{1, 2}, 2}, intent::watch, space[0], 0.F, 4, 8, dest, packet, x)
                == outcome::ok);
        require(routes.reverse(x, 4, out, false) && out.accepts({{1, 2}, 2}));
        routes.disconnect({1, 2});
        require(!routes.reverse(x, 5, out));
    }
    void forwarded_watch() {
        constexpr byte    address[] = "/gain";
        constexpr binding upstream{7, 1};
        constexpr ticket  down{{20, 1}, 44};
        const std::array  space{parameter{{address, 5}, unit::linear, 0.F, 1.F, 1.F, range_policy::reject, true}};
        std::array<parameter_state, 1> host{{{{1, 0, 1.F}}}};
        remote<1>                      client{upstream};
        reply_map<1>                   routes{upstream};
        session<1, 1>                  server{7, 1};
        byte                           wire[128]{}, reply[128]{};
        bytes                          packet{}, response{};
        ticket                         up{}, back{};
        message                        request{};
        const storage                  dest{wire, sizeof wire}, answer{reply, sizeof reply};
        const auto                     receive = [&](time_tag now) {
            message     decoded{};
            observation result{};
            require(decode(response, decoded) && client.receive(upstream, now, decoded, result) == control_result::ok);
            require(routes.reverse(result.request, now, back, false) && back.accepts(down));
        };
        require(routes.forward(client, down, intent::watch, space[0], 0.F, 1, 8, dest, packet, up) == outcome::ok
                && decode(packet, request));
        require(server.request(7, 1, true, 1, 8, space, host, request, answer, response) == outcome::ok);
        receive(1);
        host[0].target = {1, 1, 0.5F};
        require(server.poll(7, 1, true, 2, up.id, space, host, answer, response) == outcome::ok);
        receive(2);
        require(client.unwatch(up, 3, dest, packet) == outcome::ok && decode(packet, request));
        require(server.request(7, 1, true, 3, 8, space, host, request, answer, response) == outcome::ok
                && !response.size);
        require(routes.reverse(up, 3, back) && back.accepts(down) && !routes.reverse(up, 3, back));
    }
} // namespace
int main() {
    exercise();
    bridge();
    forwarded_watch();
}
