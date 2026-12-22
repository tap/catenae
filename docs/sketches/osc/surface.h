// Copyright 2026 Timothy Place
#pragma once
#include "delivery.h"

namespace sketch {
// Registration order gives the route ID. Reject ambiguous duplicate signatures.
template<size... N>
constexpr auto surface(method<N, float>... methods) noexcept {
    return [=](view v, change& result) noexcept {
        word route = 0, hits = 0;
        auto try_method = [&](const auto& entry) noexcept {
            if (entry.matches(v)) {
                ++hits;
                result = {route, read(v.p + v.n - 4)};
            }
            ++route;
        };
        (try_method(methods), ...);
        return hits == 1;
    };
}
// Only single-float controls participate in this demonstration.
inline constexpr auto routes = surface(define<float>("/gain"), define<float>("/pan"));
inline bool prepare(view v, workspace& w, tick anchor, tick frame, word rate,
                    group& out) noexcept {
    if (!validate(v,w) || v.p[0]!='#') return false;
    const tick stamp = tick(read(v.p+8)) << 32 | read(v.p+12);
    group g{};
    if (stamp==1) g.due=frame;
    else if (!convert(anchor,stamp,frame,rate,g.due)) return false;
    for (size i=16;i<v.n;) {
        const word n=read(v.p+i);
        i+=4;
        if (g.count==4 || !routes({v.p+i,n},g.items[g.count])) return false;
        ++g.count;
        i+=n;
    }
    if (!g.count) return false;
    out=g;
    return true;
}
} // namespace sketch
