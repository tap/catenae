// Copyright 2026 Timothy Place
#include "wire.h"
#include <osctap/osc/OscOutboundPacketStream.h>
#include <osctap/osc/OscReceivedElements.h>
#include <cassert>
#include <cstdio>
using namespace sketch;
namespace o = tap::osc;
int main() {
    constexpr auto schema = define<std::int32_t,float>("/pair");
    alignas(8) char a[64]{};
    alignas(8) byte b[64]{};
    for (std::int32_t i = -512; i < 512; ++i) {
        const float f = float(i) / 16.f;
        o::OutboundPacketStream s(a,sizeof(a));
        s << o::BeginMessage("/pair") << i << f << o::EndMessage();
        assert(schema.write(b,sizeof(b),i,f));
        assert(s.Size()==schema.bytes && !std::memcmp(a,b,s.Size()));
        message m{};
        assert(decode({reinterpret_cast<const byte*>(a),s.Size()},m));
        assert(read(m.data.p)==word(i) && read(m.data.p+4)==bits(f));
        o::ReceivedMessage r{o::ReceivedPacket(reinterpret_cast<const char*>(b),schema.bytes)};
        auto it = r.ArgumentsBegin();
        assert(!std::strcmp(r.AddressPattern(),"/pair") && (*it).AsInt32()==i);
        ++it;
        assert(bits((*it).AsFloat())==bits(f));
    }
    std::puts("OscTap: 1024 pairs passed in both directions");
}
