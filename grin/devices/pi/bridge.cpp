// Copyright 2026 Timothy Place
// One trusted loopback client, one exclusive CDC link, one outstanding command.
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <arpa/inet.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <termios.h>
#include <unistd.h>

#include "grin/framing.h"
#include "grin/interface.h"

namespace {
    using namespace grin;
    using timer            = std::chrono::steady_clock;
    using limit            = timer::time_point;
    constexpr byte hello[] = "/grin/connect", get[] = "/grin/get", set[] = "/grin/set";
    constexpr byte value[] = "/grin/value", accepted[] = "/grin/accepted";
    constexpr byte gain[] = "/channel/1/gain", pan[] = "/channel/1/pan";
    constexpr byte read_tags[] = "is", write_tags[] = "isf", response_tags[] = "isif";
    template <std::size_t N>
    constexpr bytes view(const byte (&s)[N]) noexcept {
        return {s, N - 1};
    }

    bool ready(int fd, short events, limit end) {
        for (;;) {
            const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(end - timer::now()).count();
            if (ms <= 0) {
                return false;
            }
            pollfd     item{fd, events, 0};
            const auto result_code = ::poll(&item, 1, static_cast<int>(ms));
            if (result_code < 0 && errno == EINTR) {
                continue;
            }
            return result_code == 1 && (item.revents & events) != 0;
        }
    }
    template <bool Writing>
    bool transfer(int fd, std::conditional_t<Writing, const byte*, byte*> p, std::size_t size, limit end) {
        while (size) {
            if (!ready(fd, Writing ? POLLOUT : POLLIN, end)) {
                return false;
            }
            ssize_t n{};
            if constexpr (Writing) {
                n = ::write(fd, p, size);
            }
            else {
                n = ::read(fd, p, size);
            }
            if (n < 0 && (errno == EINTR || errno == EAGAIN)) {
                continue;
            }
            if (n <= 0) {
                return false;
            }
            p += n;
            size -= static_cast<std::size_t>(n);
        }
        return true;
    }
    struct device {
        int  input;
        int  output;
        byte rx[1024];
        byte tx[2050];
        bool exchange(bytes packet, bytes& reply) {
            const auto end = timer::now() + std::chrono::seconds(3);
            bytes      framed{};
            if (!frame(framing::slip, packet, {tx, sizeof tx}, framed)
                || !transfer<true>(output, framed.data, framed.size, end)) {
                return false;
            }
            framer decoder{};
            decoder.mode   = framing::slip;
            decoder.buffer = {rx, sizeof rx};
            for (std::size_t i = 0; i < sizeof tx; ++i) {
                byte c{};
                if (!transfer<false>(input, &c, 1, end)) {
                    return false;
                }
                const auto r = decoder.advance({&c, 1});
                if (r.state == progress::packet) {
                    reply = r.packet;
                    return true;
                }
                if (r.state != progress::more) {
                    return false;
                }
            }
            return false;
        }
        bool connect(word epoch) {
            // Force discard of an interrupted frame before the next leading END.
            constexpr byte discard[] = {219, 0, 192};
            if (!transfer<true>(output, discard, sizeof discard, timer::now() + std::chrono::seconds(3))) {
                return false;
            }
            byte           data[32]{};
            bytes          packet{}, reply{};
            const argument token{'i', epoch, {}};
            return encode({data, sizeof data}, view(hello), &token, 1, packet) && exchange(packet, reply)
                   && equal(packet, reply);
        }
    };
    bool allowed(const message& m) {
        const bool read  = equal(m.path, view(get)) && equal(m.tags, view(read_tags));
        const bool write = equal(m.path, view(set)) && equal(m.tags, view(write_tags));
        if (!read && !write) {
            return false;
        }
        arguments it{m};
        argument  id{}, target{}, number{};
        if (!it.next(id) || !id.bits || id.bits > 0x7fffffffU || !it.next(target)) {
            return false;
        }
        if (!equal(target.data, view(gain)) && !equal(target.data, view(pan))) {
            return false;
        }
        if (read) {
            return true;
        }
        if (!it.next(number) || (number.bits & 0x7f800000U) == 0x7f800000U) {
            return false;
        }
        const auto raw = static_cast<word>(number.bits);
        float      input{};
        std::memcpy(&input, &raw, sizeof input);
        return equal(target.data, view(gain)) ? input >= -96.F && input <= 12.F : input >= -1.F && input <= 1.F;
    }
    bool correlated(const message& request, bytes wire) {
        message reply{};
        if (!decode(wire, reply) || !equal(reply.tags, view(response_tags))) {
            return false;
        }
        if (!equal(reply.path, equal(request.path, view(get)) ? view(value) : view(accepted))) {
            return false;
        }
        arguments a{request}, b{reply};
        argument  id{}, rid{}, path{}, target{}, rev{}, number{};
        return a.next(id) && b.next(rid) && id.bits == rid.bits && a.next(path) && b.next(target)
               && equal(path.data, target.data) && b.next(rev) && rev.bits <= 0x7fffffffU && b.next(number)
               && (number.bits & 0x7f800000U) != 0x7f800000U;
    }
    bool serve(int fd, device& link, word& epoch) {
        byte buffer[1024]{};
        bool connected = false;
        for (;;) {
            byte       header[4]{};
            const auto end = timer::now() + std::chrono::seconds(10);
            if (!transfer<false>(fd, header, 4, end)) {
                return true;
            }
            reader input{{header, 4}, 0};
            word   size{};
            if (!input.read(size) || !size || size % 4 || size > sizeof buffer
                || !transfer<false>(fd, buffer, size, end)) {
                return true;
            }
            const bytes packet{buffer, size};
            message     request{};
            if (!decode(packet, request) || !allowed(request)) {
                return true;
            }
            if (!connected) {
                if (epoch >= 0x7fffffffU || !link.connect(++epoch)) {
                    return false;
                }
                connected = true;
            }
            bytes reply{}, framed{};
            if (!link.exchange(packet, reply) || !correlated(request, reply)) {
                return false;
            }
            if (!frame(framing::length, reply, {link.tx, sizeof link.tx}, framed)) {
                return false;
            }
            if (!transfer<true>(fd, framed.data, framed.size, timer::now() + std::chrono::seconds(3))) {
                return true;
            }
        }
    }
    int serial(const char* path) {
        const int fd = ::open(path, O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
        termios   t{};
        if (fd < 0 || ::flock(fd, LOCK_EX | LOCK_NB) < 0 || ::tcgetattr(fd, &t) < 0) {
            return -1;
        }
        ::cfmakeraw(&t);
        if (::cfsetspeed(&t, B115200) < 0 || ::tcsetattr(fd, TCSAFLUSH, &t) < 0) {
            return -1;
        }
        return fd;
    }
} // namespace
int main(int argc, char** argv) {
    if (argc != 3) {
        return 1;
    }
    char*      tail = nullptr;
    const auto port = std::strtoul(argv[2], &tail, 10);
    if (*tail || tail == argv[2] || port > 65535U) {
        return 1;
    }
    ::signal(SIGPIPE, SIG_IGN);
    device link{STDIN_FILENO, STDOUT_FILENO, {}, {}};
    if (std::strcmp(argv[1], "-") != 0) {
        link.input = serial(argv[1]);
        if (link.input < 0) {
            return 2;
        }
        link.output = link.input;
    }
    const int   listener = ::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    sockaddr_in local{};
    local.sin_family      = AF_INET;
    local.sin_port        = htons(static_cast<std::uint16_t>(port));
    local.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t len         = sizeof local;
    if (listener < 0 || ::bind(listener, reinterpret_cast<sockaddr*>(&local), len) || ::listen(listener, 1)
        || ::getsockname(listener, reinterpret_cast<sockaddr*>(&local), &len)) {
        return 3;
    }
    std::fprintf(stderr, "listening %u\n", static_cast<unsigned>(ntohs(local.sin_port)));
    word epoch = 0;
    for (;;) {
        const int fd = ::accept4(listener, nullptr, nullptr, SOCK_CLOEXEC | SOCK_NONBLOCK);
        if (fd < 0 && errno == EINTR) {
            continue;
        }
        if (fd < 0) {
            return 4;
        }
        const auto ok = serve(fd, link, epoch);
        ::close(fd);
        if (!ok) {
            return 5;
        }
    }
}
