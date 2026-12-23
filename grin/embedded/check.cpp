// Copyright 2026 Timothy Place
#include <cstdlib>
#include <initializer_list>
#include <thread>

#include "grin/prepared.h"
#include "mailbox.h"

namespace {
    using namespace grin;
    using namespace grin::embedded;
    constexpr binding port{5, 7};
    constexpr binding old{5, 6};
    constexpr byte    path[] = "/gain";
    constexpr byte    raw[]  = {'/', 'g', 'a', 'i', 'n', 0, 0, 0, ',', 'f', 0, 0, 0x3f, 192, 219, 1};
    constexpr bytes   gain{raw, sizeof raw};
    void              check(bool passed) noexcept {
        if (!passed) {
            std::abort();
        }
    }
    bool same(bytes data) noexcept {
        if (data.size != gain.size) {
            return false;
        }
        for (std::size_t i = 0; i < data.size; ++i) {
            if (data.data[i] != gain.data[i]) {
                return false;
            }
        }
        return true;
    }
    void test_prepared() {
        using method = prepared<path, 'f'>;
        static_assert(method::size == 16);
        byte  wire[18]{};
        bytes out{};
        for (std::size_t i = 0; i < method::size; ++i) {
            const auto r = method::write({wire + 1, i}, 0x3fc0db01U, out);
            check(r.code == fault::no_space && r.offset == 16 && !out.size);
            for (auto x : wire) {
                check(!x);
            }
        }
        check(method::write({wire + 1, 16}, 0x3fc0db01U, out) && same(out) && !wire[0] && !wire[17]);
        message m{};
        check(prepared<path, 'i'>::write({wire, 17}, 0xff800001U, out) && decode(out, m));
        arguments it{m};
        argument  a{};
        check(it.next(a) && a.bits == 0xff800001U && a.tag == 'i');
    }

    void test_serial(framing mode) {
        byte  wire[34]{}, scratch[16]{};
        bytes frame_bytes{};
        check(static_cast<bool>(frame(mode, gain, {wire, sizeof wire}, frame_bytes)));
        for (std::size_t mtu = 1; mtu <= frame_bytes.size; ++mtu) {
            sender  uart(port, granularity::stream);
            stream  receiver(port, mode, {scratch, sizeof scratch});
            offer   issued{};
            release token{};
            check(!uart.accept(old, 1, frame_bytes, 1, 30) && !uart.take(token));
            check(uart.accept(port, 1, frame_bytes, 1, 30) && uart.deadline() == 30);
            check(!uart.accept(port, 2, frame_bytes, 1, 30));
            check(uart.issue(2, mtu, issued) && uart.ack(issued.id, completion::blocked, 0));
            check(!uart.take(token) && uart.remaining() == frame_bytes.size);
            const auto previous = issued.id;
            for (std::size_t i = 0; i < frame_bytes.size; ++i) {
                check(uart.issue(3, mtu, issued) && issued.data.data == wire + i);
                check(!uart.ack(previous, completion::progress, 1));
                const auto received_byte = receiver.advance(port, 3 + i, issued.data, 1);
                check(received_byte.arrival == 3 + i && received_byte.part.consumed == 1);
                const auto part = received_byte.part;
                if (i + 1 == frame_bytes.size) {
                    check(part.state == progress::packet && same(part.packet));
                }
                else {
                    check(part.state == progress::more && !uart.take(token));
                }
                check(uart.ack(issued.id, completion::progress, 1));
            }
            check(uart.take(token) && token.reason == terminal::sent && token.token == 1 && !uart.take(token));
            check(receiver.advance(old, 23, frame_bytes, 1).part.state == progress::invalid);
            check(receiver.advance(port, 23, frame_bytes, 1, true).part.state == progress::closed);
            check(receiver.advance(port, 24, frame_bytes, 1).part.state == progress::closed);
        }
    }
    void test_cancellation() {
        for (auto why : {terminal::cancelled, terminal::disconnected, terminal::expired}) {
            for (std::size_t cut = 0; cut < gain.size; ++cut) {
                sender  dma(port, granularity::stream);
                offer   pending{};
                release token{};
                check(dma.accept(port, 9, gain, 2, 100));
                if (cut) {
                    check(dma.issue(3, cut, pending) && dma.ack(pending.id, completion::progress, cut));
                }
                check(dma.issue(4, 16, pending));
                if (why == terminal::expired) {
                    dma.tick(100);
                }
                if (why == terminal::disconnected) {
                    dma.disconnect();
                }
                dma.cancel();
                check(!dma.take(token) && dma.draining() && !dma.issue(5, 1, pending));
                check(!dma.ack({old, pending.id.sequence}, completion::error, 0));
                check(dma.ack(pending.id, completion::error, 0) && !dma.ack(pending.id, completion::error, 0));
                check(dma.take(token) && token.token == 9 && token.reason == why && !dma.take(token));
                check(dma.disconnected() && !dma.accept(port, 10, gain, 100, 110));
            }
        }
    }
    void test_datagram() {
        sender  source(port, granularity::atomic_packet);
        offer   issued{};
        release token{};
        check(source.accept(port, 1, gain, 1, 2) && !source.issue(1, 15, issued));
        check(source.issue(1, 16, issued) && source.ack(issued.id, completion::progress, 15));
        check(source.take(token) && token.reason == terminal::error);
        check(source.accept(port, 2, gain, 2, 3) && !source.issue(3, 16, issued));
        check(source.take(token) && token.reason == terminal::expired);
        check(source.accept(port, 3, gain, 3, 4) && source.issue(3, 16, issued));
        check(source.ack(issued.id, completion::progress, 16) && source.take(token) && token.reason == terminal::sent);
        struct pbuf {
            pbuf*          next;
            const void*    payload;
            unsigned short tot_len;
            unsigned short len;
        };
        pbuf          tail{nullptr, raw + 5, 11, 11};
        pbuf          head{&tail, raw, 16, 5};
        byte          buffer[16]{};
        const storage scratch{buffer, sizeof buffer};
        check(udp(port, 1, &head, scratch, 1).part.state == progress::discard);
        check(udp(port, 1, &head, scratch, 2, true).part.state == progress::discard);
        tail.next = &head;
        check(udp(port, 1, &head, scratch, 10).part.state == progress::discard && !buffer[0]);
        tail.next         = nullptr;
        const auto joined = udp(port, 2, &head, scratch, 2);
        check(joined.part.packet.data == buffer && same(joined.part.packet));
        head = {nullptr, raw, 16, 16};
        check(udp(port, 3, &head, scratch, 1).part.packet.data == raw);
    }
    void test_spi() {
        byte  data[21]{};
        bytes transaction{};
        check(static_cast<bool>(frame(framing::length, gain, {data, sizeof data}, transaction)));
        for (std::size_t i = 0; i <= 21; ++i) {
            const auto rx = spi(port, 1, {data, i});
            if (i == 20) {
                check(same(rx.part.packet));
            }
            else {
                check(rx.part.state == progress::discard);
            }
        }
        check(spi(port, 2, transaction, true).part.state == progress::discard);
    }
    void test_shared() {
        mailbox<16>    pipe{};
        constexpr word count = 100000;
        check(pipe.publish(port, 0, gain) && !pipe.publish(port, 0, gain));
        received sample{};
        check(pipe.front(sample) && same(sample.part.packet));
        pipe.pop();
        std::thread producer([&]() {
            for (word i = 1; i <= count; ++i) {
                byte  packet[16]{};
                bytes out{};
                check(static_cast<bool>(prepared<path, 'i'>::write({packet, sizeof packet}, i, out)));
                while (!pipe.publish(port, i, out)) {
                    std::this_thread::yield();
                }
            }
        });
        for (word i = 1; i <= count; ++i) {
            while (!pipe.front(sample)) {
                std::this_thread::yield();
            }
            message m{};
            check(sample.link.matches(port) && sample.arrival == i && decode(sample.part.packet, m));
            arguments it{m};
            argument  value{};
            check(it.next(value) && value.bits == i);
            pipe.pop();
        }
        producer.join();
    }
} // namespace
int main() {
    test_prepared();
    test_serial(grin::framing::length);
    test_serial(grin::framing::slip);
    test_cancellation();
    test_datagram();
    test_spi();
    test_shared();
    return 0;
}
