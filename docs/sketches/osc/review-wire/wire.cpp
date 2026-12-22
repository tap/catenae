// Copyright 2026 Timothy Place
#include "../surface.h"
#include <cstdio>
#include <cassert>
#include <initializer_list>
using namespace sketch;

int main() {
    // Same path extent but different wire identities.
    constexpr auto gain = define<float>("/gain");
    constexpr auto mute = define<float>("/mute");
    static_assert(std::is_same_v<decltype(gain), decltype(mute)>);
    byte packet[36]="#bundle";
    put(packet+12,1);
    put(packet+16,16);
    auto* payload = packet+20;
    assert(gain.write(payload,16,-0.0f));
    assert(read(payload+12)==0x80000000U);
    change a{}, b{}, ambiguous{99,99};
    assert(surface(gain,mute)({payload,16},a));
    assert(surface(mute,gain)({payload,16},b));
    assert(a.route!=b.route && a.value==b.value);
    assert(!surface(gain,gain)({payload,16},ambiguous));
    std::printf("same signature, different order: %u %u; failed route left %u\n",
                a.route,b.route,ambiguous.route);

    // Exact-width tag controls the payload, including IEEE representations.
    workspace w{};
    group result{};
    for (word value : {0x7fc01234U,0x7f800000U,0xff800000U,0x00000001U}) {
        put(payload+12,value);
        assert(validate({packet,36},w));
        assert(prepare({packet,36},w,100,12,48000,result));
        assert(result.count==1 && result.items[0].value==value);
    }
    std::puts("4 raw values preserved through preparation; numerical binding absent");

    // Literal-only route vs a valid pattern that denotes a single method.
    const byte pattern[]="/gai?\0\0\0,f\0\0\x3f\x80\0\0";
    assert(validate({pattern,16},w));
    assert(!surface(gain,mute)({pattern,16},a));

    // Four bracket pairs, four arguments, only two payload words.
    const byte nested[]="/x\0\0,[[[[TiFf]]]]\0\0\0\0\0\0\1\x3f\x80\0\0";
    static_assert(sizeof(nested)==29);
    message m{};
    assert(decode({nested,28},m));
    assert(m.tags.n==13 && m.data.n==8);
    const byte tags[]="/x\0\0,TFNI\0\0\0";
    assert(decode({tags,12},m) && !m.data.n);
    const byte truth[]="/x\0\0,T\0\0";
    const byte falsity[]="/x\0\0,F\0\0";
    assert(validate({truth,8},w) && validate({falsity,8},w));
    assert(std::memcmp(truth,falsity,8)!=0);

    // A view follows caller storage when reused, copied words do not.
    assert(gain.write(payload,16,0.5f));
    assert(decode({payload,16},m));
    assert(prepare({packet,36},w,100,12,48000,result));
    assert(mute.write(payload,16,0.25f));
    assert(!std::memcmp(m.path.p,"/mute",5) && read(m.data.p)==bits(0.25f));
    assert(result.items[0].value==bits(0.5f));
    std::puts("literal dispatch, tag counts, bool and ownership cases passed");
}
