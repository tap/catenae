// Copyright 2026 Timothy Place
// Reproduce findings without making the current shortcomings correctness requirements.
#include <cstdio>
#include <cstdlib>
#include <functional>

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
        outcome                        round_trip(intent kind, ticket& assigned) {
            byte        question[80]{}, answer[80]{};
            bytes       a{}, b{};
            message     request{}, response{};
            observation receipt{};
            const auto  sent = client.submit(kind, controls[0], 0.F, 1, 20, {question, sizeof question}, a, assigned);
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
        ticket       local{}, reserved{}, sent{}, result{};
        reply_map<1> routes{peer};
        require(up.round_trip(intent::get, local) == outcome::ok);
        require(routes.reserve(down, 1, 20, reserved) == outcome::ok);
        require(up.round_trip(intent::get, sent) == outcome::ok);
        const bool matched = routes.reverse(sent, 1, result);
        std::printf("bridge local=%u reserved=%u sent=%u reversed=%d\n", local.id, reserved.id, sent.id, matched);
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
        std::printf("watch third_id=%u host_busy=%d\n", next.id, status == outcome::busy);
    }
    // A generic caller can supply a native float to a raw-word writer.
    template <class Raw>
    void print_float(byte (&packet)[32], bytes& view) {
        if constexpr (std::is_invocable_v<decltype(&Raw::write), storage, float, bytes&>) {
            message  decoded{};
            argument field{};
            require(std::invoke(&Raw::write, storage{packet, sizeof packet}, 0.5F, view) && decode(view, decoded)
                    && arguments{decoded}.next(field));
            std::printf("prepared accepts_float=1 raw_bits=%08x\n", static_cast<word>(field.bits));
        }
        else {
            std::puts("prepared accepts_float=0");
        }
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
        print_float<raw>(packet, view);
    }
    void names() {
        constexpr char missing_nul[] = {'f', 'i'};
        constexpr auto bad           = leaf("gain", missing_nul, operation::parameter, true, true, true);
        registry<1>    directory{};
        const bool     published = directory.publish(bad.entries.data(), bad.count);
        std::printf("leaf valid=%d published=%d tag_count=%zu\n", bad.valid(), published, bad.entries[0].used);
    }
    void wrap() {
        float control{}, value{};
        require(periodic(0.F, -1.F, 1.F, cycle::wrap, control) && !differs(control, 0.F));
        const bool accepted = periodic(0.F, -1.F, 1.e-20F, cycle::wrap, value);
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
