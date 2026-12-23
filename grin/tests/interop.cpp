// Copyright 2026 Timothy Place
#include <cstdio>
#include <cstring>

#include <osctap/osc/OscOutboundPacketStream.h>
#include <osctap/osc/OscReceivedElements.h>

#include "grin/osc.h"

namespace ref = tap::osc;
int main() {
    using namespace grin;
    constexpr byte  path[] = "/pair";
    alignas(8) byte buffer[64]{};
    alignas(8) char other[64]{};
    for (std::int32_t i = -512; i < 512; ++i) {
        float v = static_cast<float>(i) / 16.F;
        word  bits{};
        static_assert(sizeof(v) == sizeof(bits));
        std::memcpy(&bits, &v, sizeof(v));
        const argument args[] = {{'i', static_cast<word>(i), {}}, {'f', bits, {}}};
        bytes          out{};
        if (!encode({buffer, 64}, {path, 5}, args, 2, out)) {
            return 1;
        }
        ref::OutboundPacketStream stream(other, sizeof(other));
        stream << ref::BeginMessage("/pair") << i << v << ref::EndMessage();
        if (out.size != stream.Size() || std::memcmp(buffer, other, out.size)) {
            return 2;
        }
        message decoded{};
        if (!decode({reinterpret_cast<const byte*>(other), out.size}, decoded)) {
            return 3;
        }
        arguments it{decoded};
        argument  a{};
        if (!it.next(a) || a.bits != static_cast<word>(i) || !it.next(a) || a.bits != bits) {
            return 4;
        }
        ref::ReceivedMessage peer{ref::ReceivedPacket(reinterpret_cast<const char*>(buffer), out.size)};
        auto                 item = peer.ArgumentsBegin();
        if ((*item).AsInt32() != i) {
            return 5;
        }
        ++item;
        const float result = (*item).AsFloat();
        word        received{};
        std::memcpy(&received, &result, sizeof(received));
        if (received != bits) {
            return 6;
        }
    }
    std::puts("GRIN and OscTap agreed on 1024 pairs in both directions");
}
