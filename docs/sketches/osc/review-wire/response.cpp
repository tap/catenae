// Copyright 2026 Timothy Place
#include "../surface.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
using namespace sketch;

namespace {
constexpr auto gain = define<float>("/gain");
constexpr auto mute = define<float>("/mute");

// The runtime check also defends a dynamically assembled table.
template<class Lookup>
bool unique_finite(Lookup lookup, view item, change& out) noexcept {
    change draft{};
    if (!lookup(item,draft) || (draft.value & 0x7f800000U)==0x7f800000U) return false;
    out=draft;
    return true;
}

bool bind_flat(view packet, workspace& w, group& out) noexcept {
    group draft{};
    if (!prepare(packet,w,100,12,48000,draft)) return false;
    for (word i=0; i<draft.count; ++i)
        if ((draft.items[i].value & 0x7f800000U)==0x7f800000U) return false;
    out=draft;
    return true;
}

// This binding makes its own copy of the scalar word. Caller retains all views.
void check() {
    byte packet[56]="#bundle";
    put(packet+12,1);
    put(packet+16,16);
    put(packet+36,16);
    constexpr auto pan=define<float>("/pan");
    assert(gain.write(packet+20,16,0.5f) && pan.write(packet+40,16,0.25f));
    workspace w{};
    group published{};
    assert(bind_flat({packet,56},w,published));
    assert(published.count==2 && published.items[1].value==0x3e800000U);
    change dest{99,99};
    assert(!unique_finite(surface(gain,gain),{packet+20,16},dest));
    assert(dest.route==99 && dest.value==99);
    assert(unique_finite(surface(gain,mute),{packet+20,16},dest));
    assert(dest.route==0 && dest.value==0x3f000000U);
    put(packet+32,0x3f800000U);
    for (word v : {0x7fc01234U,0x7f800000U,0xff800000U,0x7fa12345U}) {
        put(packet+52,v);
        assert(!bind_flat({packet,56},w,published));
        assert(published.items[0].value==0x3f000000U);
        assert(published.items[1].value==0x3e800000U);
    }
    for (word v : {0x80000000U,0x00000001U,0x7f7fffffU}) {
        put(packet+52,v);
        assert(bind_flat({packet,56},w,published));
        assert(published.items[1].value==v);
    }
}
}
int main() {
    check();
    std::puts("staged result unchanged on duplicate and nonfinite second value");
}
