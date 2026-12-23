// Copyright 2026 Timothy Place
#include "grin/schema.h"
namespace {
    constexpr grin::byte path[] = "/gain";
    constexpr grin::byte mute[] = "/mute";
    using gain                  = grin::method<path, float>;
    using toggle                = grin::method<mute, bool>;
    constexpr std::array nodes{gain::describe(), toggle::describe()};
    static_assert(grin::catalogue<nodes>::count == 2 && gain::size == 16 && toggle::size == 12);
    constexpr auto       route      = grin::name{}.child("channel").indexed(16).child("gain");
    constexpr grin::byte expected[] = "/channel/16/gain";
    static_assert(grin::equal(route.view(), {expected, 16}));
} // namespace
int main() {
    grin::byte  p[16]{};
    grin::bytes out{};
#ifdef GRIN_NEGATIVE
    if (!gain::write({p, 16}, out, 1)) {
        return 4;
    }
#endif
    if (!gain::write({p, 16}, out, 1.F) || out.size != 16 || p[12] != 63 || p[13] != 128) {
        return 1;
    }
    if (!toggle::write({p, 16}, out, false) || out.size != 12 || p[9] != 'F') {
        return 2;
    }
    grin::message m{};
    if (!grin::decode(out, m)) {
        return 3;
    }
    std::size_t   id = 0;
    grin::matches matches{&id, 1, 0};
    if (grin::resolve(nodes.data(), nodes.size(), m, matches) != grin::resolution::ok || id != 1) {
        return 5;
    }
    return 0;
}
