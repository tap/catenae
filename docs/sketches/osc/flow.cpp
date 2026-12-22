// Copyright 2026 Timothy Place
#include "surface.h"
#include <cassert>
using namespace sketch;
int main() {
    byte packet[56]="#bundle";
    put(packet+8,100);
    put(packet+12,1U<<22);
    put(packet+16,16);
    constexpr auto gain=define<float>("/gain");
    constexpr auto pan=define<float>("/pan");
    // /pan occupies eight bytes including terminator and padding.
    static_assert(pan.bytes==16);
    assert(gain.write(packet+20,16,0.75f));
    put(packet+36,16);
    assert(pan.write(packet+40,16,-0.5f));
    workspace w{};
    group result{};
    change c{};
    assert(!surface(gain,gain)({packet+20,16},c));
    const tick anchor=tick(100)<<32;
    packet[41]='x';
    assert(!prepare({packet,56},w,anchor,1000,48000,result) && !result.count);
    packet[41]='p';
    assert(prepare({packet,56},w,anchor,1000,48000,result));
    std::memset(packet,0,sizeof(packet));
    calendar a{};
    assert(a.insert(result));
    word k=0;
    a.play(1000,47,[](word,change){assert(false);});
    a.play(1047,17,[&](word i,change item) {
        assert(i==0 && item.route==k && item.value==bits(k? -0.5f:0.75f));
        ++k;
    });
    assert(k==2);
}
