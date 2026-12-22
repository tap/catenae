// Copyright 2026 Timothy Place
#include "delivery.h"
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdio>
using namespace sketch;
bool fixed(byte*,size,float) noexcept;
bool runtime(byte*,size,float,view) noexcept;
word exact(view) noexcept;
word general(view) noexcept;
bool packet(view,workspace&) noexcept;
bool schedule(calendar&,const group&) noexcept;

template<class F> void measure(const char* name, F run) {
    using clock = std::chrono::steady_clock;
    double times[11]{};
    word sum=0;
    for (double& t : times) {
        const auto start=clock::now();
        for (word i=0;i<200000;++i) sum+=run(i);
        t=std::chrono::duration<double,std::nano>(clock::now()-start).count()/200000;
    }
    std::sort(times,times+11);
    std::printf("%-20s %8.2f %8.2f %8.2f  %u\n",name,times[0],times[5],times[10],sum);
}
int main() {
    byte p[16]{}, q[16]{}, b[528]="#bundle";
    const byte path[]="/gain";
    auto write_dynamic=[&](word i){return runtime(q,16,float(i),{path,5});};
    assert(fixed(p,16,1.f) && write_dynamic(1) && !std::memcmp(p,q,16));
    assert(exact({p,16})==bits(1.f) && general({p,16})==bits(1.f));
    std::puts("ns/call                   min   median      max  checksum");
    measure("fixed write",[&](word i){return fixed(p,16,float(i));});
    measure("runtime write",write_dynamic);
    measure("exact read",[&](word){return exact({p,16});});
    measure("general read",[&](word){return general({p,16});});
    workspace w{};
    put(b+12,1);
    for (size i=0;i<32;++i) {
        put(b+16+16*i,12);
        std::memcpy(b+20+16*i,"/a\0\0,i\0\0\0\0\0",12);
    }
    assert(packet({b,528},w));
    measure("32 elements",[&](word){return packet({b,528},w);});
    b[521]='?';
    assert(!packet({b,528},w));
    measure("bad final tag",[&](word){return packet({b,528},w);});
    measure("8 reverse inserts",[](word i){
        calendar a{};
        for (word j=8;j;--j) schedule(a,{i+j,1,{}});
        return word(a.slots[0].due);
    });
}
