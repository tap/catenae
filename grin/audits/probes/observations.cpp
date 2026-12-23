// Copyright 2026 Timothy Place
// Exercise the six public API dispositions from a standalone client.
#include <cstdio>
#include <cstdlib>
#include <type_traits>

#include "grin/adapt.h"
#include "grin/events.h"
#include "grin/framing.h"
#include "grin/prepared.h"
#include "grin/remote.h"
#include "grin/space.h"

namespace {
    using namespace grin;
    void require(bool ok) {
        if (!ok) {
            std::abort();
        }
    }
    constexpr byte       gain_path[] = "/gain";
    constexpr std::array controls{parameter{{gain_path, 5}, unit::linear, 0.F, 1.F, 1.F, range_policy::reject, true}};
    constexpr binding    peer{8, 1};
    struct pair {
        remote<2>                      client{peer};
        session<2, 1>                  server{peer.peer, peer.session};
        std::array<parameter_state, 1> host{{{{peer.session, 0, controls[0].initial}}}};
        outcome round_trip(intent kind, ticket& assigned, reply_map<1>* routes = nullptr, ticket down = {}) {
            byte          question[80]{}, answer[80]{};
            bytes         a{}, b{};
            message       request{}, response{};
            observation   receipt{};
            const storage dest{question, sizeof question};
            const auto sent = routes ? routes->forward(client, down, kind, controls[0], 0.F, 1, 20, dest, a, assigned)
                                     : client.submit(kind, controls[0], 0.F, 1, 20, dest, a, assigned);
            require(sent == outcome::ok && decode(a, request));
            const storage destination{answer, sizeof answer};
            const auto    status =
                server.request(peer.peer, peer.session, true, 1, 20, controls, host, request, destination, b);
            if (status == outcome::ok) {
                require(static_cast<bool>(decode(b, response)));
                require(client.receive(peer, 1, response, receipt) == control_result::ok);
                require(receipt.request.accepts(assigned));
            }
            return status;
        }
    };
    void bridge() {
        pair         up{};
        const ticket down{{2, 1}, 87};
        ticket       local{}, sent{}, result{};
        reply_map<1> routes{peer};
        require(up.round_trip(intent::get, local) == outcome::ok);
        require(up.round_trip(intent::get, sent, &routes, down) == outcome::ok);
        require(!routes.reverse(local, 1, result) && routes.reverse(sent, 1, result) && result.accepts(down));
        std::printf("bridge local=%u sent=%u downstream=%u\n", local.id, sent.id, result.id);
    }
    void renewal() {
        pair   up{};
        ticket watch{}, replacement{}, next{};
        require(up.round_trip(intent::watch, watch) == outcome::ok);
        byte question[80]{}, answer[80]{};
        for (unsigned i = 0; i < 2; ++i) {
            bytes   a{}, b{};
            message request{};
            require(up.client.unwatch(watch, 1, {question, sizeof question}, a) == outcome::ok && decode(a, request));
            require(up.server.request(peer.peer, peer.session, true, 1, 20, controls, up.host, request,
                                      {answer, sizeof answer}, b)
                        == outcome::ok
                    && !b.size);
            require(up.server.poll(peer.peer, peer.session, true, 1, watch.id, controls, up.host,
                                   {answer, sizeof answer}, b)
                    == outcome::expired);
            if (i == 0) {
                require(up.round_trip(intent::watch, replacement) == outcome::ok);
                watch = replacement;
            }
        }
        const auto status = up.round_trip(intent::watch, next);
        require(next.id == 3 && status == outcome::busy);
        std::printf("watch third_id=%u host_busy=1 (retained until tick 20)\n", next.id);
    }
    void prepared_input() {
        byte     packet[32]{};
        bytes    view{};
        message  decoded{};
        argument field{};
        using raw   = prepared<gain_path, 'f'>;
        using typed = method<gain_path, float>;
        require(typed::write({packet, sizeof packet}, view, 0.5F) && decode(view, decoded)
                && arguments{decoded}.next(field));
        require(field.bits == 0x3f000000U);
        require(raw::write({packet, sizeof packet}, 0x3f000000U, view) && decode(view, decoded)
                && arguments{decoded}.next(field) && field.bits == 0x3f000000U);
        static_assert(!std::is_invocable_v<decltype(&raw::write), storage, float, bytes&>);
        std::puts("prepared accepts_float=0 typed_and_raw=3f000000");
    }
    void names() {
        constexpr char missing_nul[] = {'f', 'i'};
        constexpr auto bad           = leaf("gain", missing_nul, operation::parameter, true, true, true);
        registry<1>    directory{};
        require(!bad.valid() && !directory.publish(bad) && !directory.publish(bad.entries.data(), bad.count));
        require(directory.generation() == 0);
        std::puts("leaf valid=0 published=0 raw_published=0");
    }
    void wrap() {
        float control{}, value{};
        require(periodic(0.F, -1.F, 1.F, cycle::wrap, control) && !differs(control, 0.F));
        const bool accepted = periodic(0.F, -1.F, 1.e-20F, cycle::wrap, value);
        require(accepted && !differs(value, 0.F));
        std::printf("wrap accepted=%d result=%.9g\n", accepted, static_cast<double>(value));
    }
    void wire() {
        using raw           = prepared<gain_path, 'f'>;
        constexpr word bits = 0x3fc0db01U; // Both SLIP escape values in one legal float.
        byte           packet[raw::size]{}, framed[2 * raw::size + 2]{}, scratch[raw::size]{};
        bytes          original{}, bytes_out{};
        require(raw::write({packet, sizeof packet}, bits, original)
                && frame(framing::slip, original, {framed, sizeof framed}, bytes_out));
        require(bytes_out.size == sizeof packet + 4);
        for (std::size_t i = 1; i < bytes_out.size; ++i) {
            framer parser{};
            parser.mode   = framing::slip;
            parser.buffer = {scratch, sizeof scratch};
            const auto a  = parser.advance({framed, i});
            const auto b  = parser.advance({framed + i, bytes_out.size - i});
            require(a.state == progress::more && a.consumed == i && b.state == progress::packet
                    && b.consumed == bytes_out.size - i && equal(original, b.packet));
        }
        const auto short_frame = frame(framing::slip, original, {framed, bytes_out.size - 1}, bytes_out);
        require(short_frame.code == fault::no_space && short_frame.offset == sizeof packet + 4);
        std::printf("slip interior_splits=%zu required_bytes=%zu\n", bytes_out.size - 1, short_frame.offset);
    }
    void insertion() {
        using calendar = window<word, 3, 0>;
        calendar events{};
        events.pending.frames = 4;
        require(events.commit({2, 0}, 0, 11) == timing::ok && events.commit({3, 0}, 0, 22) == timing::ok);
        const auto before = events.pending.entries[1].payload;
        require(events.commit({1, 0}, 0, events.pending.entries[1].payload) == timing::ok);
        calendar::plan result{};
        require(events.seal(result) == timing::ok);
        require(result.used == 3 && result.entries[0].payload == before && before == 22);
        std::printf("insertion expected=%u actual=%u\n", before, result.entries[0].payload);
    }
} // namespace
int main() {
    bridge();
    renewal();
    prepared_input();
    names();
    wrap();
    insertion();
    wire();
}
