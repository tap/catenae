// Copyright 2026 Timothy Place
#include <cstdlib>

#include "device.h"

namespace {
    using namespace grin_board;
    void require(bool value) noexcept {
        if (!value) {
            std::abort();
        }
    }
    struct test_link {
        device board{};
        byte   buffer[128]{}, framed[258]{}, result[128]{};
        bytes  send(bytes path, const argument* args, std::size_t n) noexcept {
            bytes packet{}, stream{}, answer{};
            require(encode({buffer, sizeof buffer}, path, args, n, packet)
                     && frame(framing::slip, packet, {framed, sizeof framed}, stream));
            for (std::size_t i = 0; i < stream.size; ++i) {
                answer = board.receive(stream.data[i]);
                require(!answer.size || i + 1U == stream.size);
            }
            if (!answer.size) {
                return {};
            }
            framer decode_stream{};
            decode_stream.mode   = framing::slip;
            decode_stream.buffer = {result, sizeof result};
            const auto r         = decode_stream.advance(answer);
            require(r.state == progress::packet && r.consumed == answer.size);
            return r.packet;
        }
        bool connect(word nonce) noexcept {
            constexpr byte hello[] = "/grin/connect";
            const argument id{'i', nonce, {}};
            return send(view(hello), &id, 1).size != 0;
        }
        void read(word id, bytes target, float expected, word revision) noexcept {
            constexpr byte get[] = "/grin/get", value[] = "/grin/value";
            const argument a[] = {{'i', id, {}}, {'s', 0, target}};
            message        reply{};
            require(decode(send(view(get), a, 2), reply) && equal(reply.path, view(value)));
            arguments cursor{reply};
            argument  field{};
            require(cursor.next(field) && field.bits == id);
            require(cursor.next(field) && equal(field.data, target));
            require(cursor.next(field) && field.bits == revision);
            require(cursor.next(field) && field.bits == detail::native(expected).bits);
        }
    };
} // namespace
int main() {
    for (const auto& control : controls) {
        require(valid(control));
    }
    test_link link{};
    require(!link.connect(0) && !link.connect(0x80000000U));
    require(link.connect(1) && !link.connect(1));
    require(link.board.led_on());
    link.board.set_mute(true);
    require(!link.board.led_on());
    require(link.board.panel(-9.F) && !link.board.panel(14.F));
    link.read(1, view(gain), -9.F, 1);
    link.read(2, view(encoder), -9.F, 1);
    require(link.board.filter_pair(3000.F, 0.75F) && !link.board.filter_pair(700.F, 0.F));
    link.read(3, view(frequency), 3000.F, 1);
    link.read(4, view(resonance), 0.75F, 1);
    require(link.board.meter(0.5F) && !link.board.meter(-1.F));
    link.read(5, view(peak), 0.5F, 1);
    link.board.disconnect();
    require(!link.connect(1) && link.connect(2));
    link.read(1, view(gain), -9.F, 1);
    return 0;
}
