// Copyright 2026 Timothy Place
#include <initializer_list>
#include "delivery.h"
#include <cassert>
#include <cstdio>
using namespace sketch;
constexpr auto gain = define<float>("/gain");
constexpr auto pair_method = define<std::int32_t, float>("/pair");
constexpr auto frequency = define<float>("/oscillator/4/frequency");
static_assert(frequency.bytes == 32 && pair_method.bytes == 20);
#ifdef REJECT
auto bad = gain.write(nullptr, 0, 1);
#endif
static void wrap(byte* p, size n, word t = 1) {
    std::memmove(p + 20, p, n);
    std::memcpy(p, "#bundle", 8);
    put(p + 8, 0);
    put(p + 12, t);
    put(p + 16, word(n));
}
int main() {
    workspace w{};
    message m{};
    byte buf[1026]{};
    byte* p = buf + 1;
    const byte golden[] = "/oscillator/4/frequency\0,f\0\0\x43\xdc\0\0";
    assert(frequency.write(p, 32, 440.f) && !std::memcmp(p, golden, 32));
    assert(decode({p,32}, m) && read(m.data.p) == bits(440.f));
    for (size i = 0; i < 32; ++i) {
        assert(!frequency.write(p, i, 1.f) && !std::memcmp(p, golden, 32));
        assert(!validate({p,i}, w));
    }
    assert(!validate({p,36}, w) && !validate({p,1028}, w));
    assert(pair_method.write(p,20,std::int32_t(-2),1.f));
    assert(pair_method.matches({p,20}) && decode({p,20},m) && read(m.data.p)==0xfffffffeU);
    const byte mixed[] = "/a\0\0,[sbT]i\0hi\0\0\0\0\0\1X\0\0\0\0\0\0\7";
    std::memcpy(p,mixed,28);
    assert(validate({p,28},w));
    for (int i : {3,5,6,9,11,15,16,21}) {
        p[i] ^= 128;
        assert(!validate({p,28},w));
        p[i] ^= 128;
    }
    p[9] = '[';
    assert(!validate({p,28},w));
    p[9] = ']';
    put(p+16,0xffffffffU);
    assert(!validate({p,28},w));
    assert(gain.write(p,16,0.5f));
    for (size i=0; i<5; ++i) {
        wrap(p,16+20*i);
        assert(validate({p,36+20*i},w) == (i<4));
    }
    assert(gain.write(p,16,0.5f));
    wrap(p,16,2);
    wrap(p,36,3);
    assert(!validate({p,56},w));
    put(p+12,2);
    assert(validate({p,56},w));
    for (word n=0; n<=64; ++n) {
        put(p+16,n);
        assert(validate({p,56},w) == (n==36 || n==16));
    }
    put(p+12,1);
    for (size i=0; i<33; ++i) {
        put(p+16+12*i,8);
        std::memcpy(p+20+12*i,"/x\0\0,\0\0",8);
        assert(validate({p,28+12*i},w) == (i<32));
    }
    p[20+31*12+5]='?';
    assert(!validate({p,400},w));
    tick due = 0;
    assert(convert(100,101,20,48000,due) && due==21);
    assert(convert(100,100+(tick(1)<<31),20,48000,due) && due==24020);
    assert(!convert(100,99,20,48000,due) && !convert(100,101,~tick(0),48000,due));
    assert(!convert(0,1,0,1,due) && !convert(0,tick(9)<<32,0,1,due));
    calendar a{};
    for (word i : {14U,12U,12U,9U}) assert(a.insert({i,2,{{i,0},{i,1}}}));
    word k=0;
    a.play(10,4,[&](word off, change c) {
        assert(off==(k<2?0U:2U) && c.value==k%2);
        ++k;
    });
    assert(k==6 && a.used==1 && a.slots[0].due==14);
    for (word i=1;i<8;++i) assert(a.insert({14,1,{{i,0}}}));
    assert(!a.insert({13,1,{}}));
    k=0;
    a.play(14,1,[&](word off, change c) {
        assert(!off && c.route==(k<2?14U:k-1));
        ++k;
    });
    assert(k==9 && !a.used);
    std::printf("view=%zu message=%zu workspace=%zu group=%zu calendar=%zu\n",
                sizeof(view),sizeof(message),sizeof(w),sizeof(group),sizeof(a));
}
