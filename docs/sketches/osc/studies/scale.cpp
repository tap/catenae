// Copyright 2026 Timothy Place
#include "../wire.h"
#include <array>
using namespace sketch;
// All keys are canonical /c/0000 ... /c/4095 with one float.
using entry = method<8,float>;
constexpr auto catalogue() {
    std::array<std::array<byte,12>, COUNT> rows{};
    constexpr auto base = define<float>("/c/0000");
    for (size i=0;i<COUNT;++i) {
        for (size j=0;j<12;++j) rows[i][j]=base.prefix[j];
        size n=i;
        for (int j=6;j>=3;--j) {
            rows[i][j]=byte('0'+n%10);
            n/=10;
        }
    }
    return rows;
}
#if MODE != 2
constexpr auto rows=catalogue();
#endif
extern "C" int lookup(const byte* p, size n) noexcept {
    if (n!=16) return -1;
#if MODE == 0
    for (int i=0;i<COUNT;++i)
        if (!std::memcmp(rows[i].data(),p,12)) return i;
#elif MODE == 1
    int lo=0, hi=COUNT;
    while (lo<hi) {
        int mid=(lo+hi)/2;
        int cmp=std::memcmp(rows[mid].data(),p,12);
        if (cmp==0) return mid;
        if (cmp<0) lo=mid+1;
        else hi=mid;
    }
#else
    if (std::memcmp(p,"/c/",3) || std::memcmp(p+7,"\0,f\0",5)) return -1;
    int i=0;
    for (int j=3;j<=6;++j) {
        if (p[j]<'0' || p[j]>'9') return -1;
        i=i*10+p[j]-'0';
    }
    if (i<COUNT) return i;
#endif
    return -1;
}
