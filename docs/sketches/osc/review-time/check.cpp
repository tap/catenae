// Copyright 2026 Timothy Place
// Independent witnesses against the first OSC sketch. No Catenae implementation.
#include "../surface.h"
#include <cassert>
#include <cstdio>
#include <type_traits>
using namespace sketch;

static_assert(std::is_trivially_copyable_v<group>);
static_assert(std::is_trivially_default_constructible_v<group>);

// Decompose seconds, then divide the residual with remainder as an independent
// check on convert's single multiply plus bias.
static void rounding() {
    constexpr tick second = tick{1} << 32;
    constexpr tick anchor = second * 123;
    constexpr word rates[] = {1, 44100, 48000, 96000, 192000};
    constexpr tick offsets[] = {0, 1, second/2, second-1, second, 8*second-1, 8*second};
    word count=0;
    for (word rate : rates) for (tick dt : offsets) {
        const tick numerator = (dt % second) * rate;
        const tick expected = 101 + (dt / second) * rate + numerator / second
                            + tick(numerator % second != 0);
        tick due=0;
        assert(convert(anchor,anchor+dt,101,rate,due) && due==expected);
        ++count;
    }
    std::printf("ceil boundary checks %u\n",count);
}

static void arrivals() {
    constexpr tick second = tick{1} << 32;
    byte p[36]="#bundle";
    put(p+16,16);
    assert(define<float>("/gain").write(p+20,16,0.25f));
    workspace w{};
    group g{};
    put(p+12,1);
    assert(prepare({p,36},w,100*second,1000,48000,g));
    assert(g.due==1000);
    // Analytical D69 stamp + latency contract. This is no call to play.
    constexpr tick latency = 64;
    assert(g.due+latency==1064);
    put(p+8,100);
    put(p+12,1U<<22);
    assert(prepare({p,36},w,100*second,1000,48000,g));
    assert(g.due==1047 && g.due+latency==1111);
    std::puts("T1 immediate 1000 vs D69 1064, absolute 1047 vs double policy 1111");
    put(p+8,99);
    put(p+12,0xffffffffU);
    assert(!prepare({p,36},w,100*second,1000,48000,g));
    std::puts("T2 one NTP fraction before anchor rejected");
}

static void partition() {
    // Exhaust the 2^7 partitions of [100,108) using admitted, owned groups.
    for (unsigned mask=0; mask<128; ++mask) {
        calendar a{};
        assert(a.insert({108,1,{{4,0}}}));
        assert(a.insert({103,2,{{1,0},{2,0}}}));
        assert(a.insert({99,1,{{0,0}}}));
        assert(a.insert({103,1,{{3,0}}}));
        word first=100, next=0;
        for (word end=101; end<=108; ++end) {
            if (end!=108 && !(mask & (1U<<(end-101)))) continue;
            a.play(first,end-first,[&](word offset,change item) {
                assert(item.route==next && first+offset==(next==0 ? 100U : 103U));
                ++next;
            });
            first=end;
        }
        assert(next==4 && a.used==1 && a.slots[0].due==108);
    }
    std::puts("128 partitions agree, frame 108 retained");
}

static void pressure() {
    calendar a{};
    for (word i=0;i<8;++i) assert(a.insert({1000+i,1,{{i,0}}}));
    assert(!a.insert({100,1,{{8,0}}}));
    std::puts("T3 an immediate group loses to eight future groups");
    calendar b{};
    for (word i=0;i<8;++i) assert(b.insert({100+i,1,{{i,0}}}));
    word delivered=0;
    b.play(100,8,[&](word,change){++delivered;});
    assert(delivered==8);
    std::puts("T4 eight one-frame budgets of one fit separately but give eight in one larger call");
    calendar c{};
    assert(c.insert({102,2,{{0,7},{1,8}}}));
    word state[2]{};
    bool intermediate=false;
    c.play(100,4,[&](word,change x){
        state[x.route]=x.value;
        if (state[0]==7 && state[1]==0) intermediate=true;
    });
    assert(intermediate);
    std::puts("T5 per-change callback observes intermediate state");
}
int main() {
    rounding();
    arrivals();
    partition();
    pressure();
}
