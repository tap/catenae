// Copyright 2026 Timothy Place
#include "grin/remote.h"

#include <cstdlib>
#include <utility>
namespace {
    using namespace grin;
#ifdef GRIN_EMPTY_SET
    constexpr auto missing_value = grin::set({});
#endif
    template <class, class... Args>
    constexpr bool accepts_set = false;
    template <class... Args>
    constexpr bool accepts_set<std::void_t<decltype(grin::set(std::declval<Args>()...))>, Args...> = true;
    static_assert(accepts_set<void, float> && accepts_set<void, const float&>);
    static_assert(!accepts_set<void> && !accepts_set<void, float, float>);
    static_assert(!accepts_set<void, double> && !accepts_set<void, int> && !accepts_set<void, bool>);
    static_assert(!std::is_invocable_v<decltype(&grin::get), float>
                  && !std::is_invocable_v<decltype(&grin::watch), float>);
    static_assert(!std::is_constructible_v<request, intent, float> && !std::is_default_constructible_v<request>
                  && std::is_trivially_copyable_v<request>);
    void require(bool ok) noexcept {
        if (!ok) {
            std::abort();
        }
    }
    void typed_requests() {
        constexpr byte    gain[] = "/gain";
        constexpr binding upstream{9, 2};
        const parameter   spec{{gain, 5}, unit::linear, 0.F, 1.F, 1.F, range_policy::reject, true};
        remote<3>         generic{upstream}, direct{upstream}, forwarded{upstream};
        reply_map<3>      routes{upstream};
        const auto        compare = [&](request op, intent kind, float value, word id) {
            byte         a[64]{}, b[64]{}, c[64]{};
            bytes        original{}, packet{}, relayed{};
            ticket       first{}, second{}, third{};
            const ticket down{{20, 3}, id + 10};
            require(generic.submit(kind, spec, value, 1, 5, {a, sizeof a}, original, first) == outcome::ok);
            require(direct.submit(op, spec, 1, 5, {b, sizeof b}, packet, second) == outcome::ok);
            require(routes.forward(forwarded, down, op, spec, 1, 5, {c, sizeof c}, relayed, third) == outcome::ok);
            require(first.id == id && first.accepts(second) && first.accepts(third));
            require(equal(original, packet) && equal(packet, relayed));
        };
        // The generic read and watch ignore their input, even when it is nonzero.
        compare(get(), intent::get, 1.F, 1);
        compare(set(0.5F), intent::set, 0.5F, 2);
        compare(watch(), intent::watch, 1.F, 3);
    }
    void typed_rejections() {
        constexpr byte    gain[] = "/gain";
        constexpr binding upstream{9, 2};
        const parameter   spec{{gain, 5}, unit::linear, 0.F, 1.F, 1.F, range_policy::reject, true};
        remote<1>         client{upstream};
        reply_map<1>      routes{upstream};
        const ticket      down{{20, 3}, 11};
        byte              wire[64]{42};
        const storage     dest{wire, sizeof wire};
        bytes             out{wire, 1};
        ticket            sent = down;
        require(client.submit(get(), spec, 2, 2, dest, out, sent) == outcome::expired);
        require(routes.forward(client, down, watch(), spec, 2, 2, dest, out, sent) == outcome::expired);
        require(routes.forward(client, down, set(2.F), spec, 2, 3, dest, out, sent) == outcome::rejected);
        require(routes.forward(client, down, get(), spec, 2, 3, {wire, 1}, out, sent) == outcome::no_space);
        require(out.data == wire && out.size == 1 && wire[0] == 42 && sent.accepts(down));
        require(routes.forward(client, down, watch(), spec, 2, 3, dest, out, sent) == outcome::ok && sent.id == 1);
        require(client.submit(get(), spec, 2, 5, dest, out, sent) == outcome::busy && sent.id == 1);
        ticket back{};
        require(!routes.reverse(sent, 3, back));
        require(client.submit(get(), spec, 3, 5, dest, out, sent) == outcome::ok && sent.id == 2);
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
        const auto submit = [&](grin::request what) {
            require(client.submit(what, space[0], 1, 10, {req, sizeof req}, a, t) == outcome::ok);
            require(static_cast<bool>(decode(a, request)));
            require(server.request(8, 3, true, 1, 10, space, host, request, {res, sizeof res}, b) == outcome::ok);
            require(static_cast<bool>(decode(b, response)));
        };
        submit(watch());
        host[0].target = {3, 1, 0.5F};
        require(server.poll(8, 3, true, 2, t.id, space, host, {change, sizeof change}, c) == outcome::ok
                && decode(c, update));
        require(client.receive(link, 2, update, result) == control_result::gap);
        require(client.receive(link, 3, response, result) == control_result::stale);
        submit(watch());
        require(client.receive({8, 2}, 3, response, result) == control_result::denied);
        require(client.receive(link, 3, response, result) == control_result::ok && result.value.revision == 1);
        const auto active = t;
        submit(set(2.F));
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
        submit(get());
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
        require(routes.forward(client, down, watch(), space[0], 1, 8, dest, packet, up) == outcome::ok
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
    typed_requests();
    typed_rejections();
    exercise();
    bridge();
    forwarded_watch();
}
