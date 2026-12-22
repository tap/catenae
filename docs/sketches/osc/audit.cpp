// Copyright 2026 Timothy Place
#include "wire.h"
#include <cassert>
#include <cstdio>
using namespace sketch;
int main() {
    constexpr auto gain = define<float>("/gain");
    byte seed[36]="#bundle";
    put(seed+12,1);
    put(seed+16,16);
    assert(gain.write(seed+20,16,0.75f));
    workspace w{};
    word accepted=0;
    // Exact-size allocation in the host test puts ASan's red zone at the end.
    for (size n=1;n<=36;++n) {
        auto* p=new byte[n];
        for (size j=0;j<n;++j) {
            for (unsigned k=0;k<256;++k) {
                std::memcpy(p,seed,n);
                p[j]=byte(k);
                if (validate({p,n},w)) {
                    assert(n==16 || n==36);
                    ++accepted;
                }
            }
        }
        delete[] p;
    }
    std::printf("accepted %u of 170496 prefix mutations\n",accepted);
    word x=17;
    for (size i=0;i<50000;++i) {
        byte p[16];
        for (auto& v:p) {
            x=x*1664525U+1013904223U;
            v=byte(x>>24);
        }
        if (i%2) std::memcpy(p,seed+20,12);
        message m{};
        const bool routed=decode({p,16},m) && m.path.n==5 &&
            !std::memcmp(m.path.p,"/gain",5) && m.tags.n==2 && m.tags.p[1]=='f';
        assert(routed==gain.matches({p,16}));
    }
}
