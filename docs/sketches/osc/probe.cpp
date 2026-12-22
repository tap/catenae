// Copyright 2026 Timothy Place
#include "delivery.h"
using namespace sketch;
constexpr auto gain = define<float>("/gain");
bool fixed(byte* p, size n, float f) noexcept { return gain.write(p,n,f); }
bool runtime(byte* p, size n, float f, view path) noexcept {
    if (!path.n || path.n > 64) return false;
    const auto k = pad(path.n+1);
    if (n < k+8) return false;
    std::memcpy(p,path.p,path.n);
    std::memset(p+path.n,0,k-path.n);
    put(p+k,0x2c660000U);
    put(p+k+4,bits(f));
    return true;
}
word exact(view v) noexcept { return gain.matches(v) ? read(v.p+12) : 0; }
word general(view v) noexcept {
    message m{};
    if (!decode(v,m) || m.path.n!=5 || std::memcmp(m.path.p,"/gain",5) ||
        m.tags.n!=2 || m.tags.p[1]!='f') return 0;
    return read(m.data.p);
}
bool packet(view v, workspace& w) noexcept { return validate(v,w); }
bool schedule(calendar& a, const group& g) noexcept { return a.insert(g); }
