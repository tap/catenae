// Copyright 2026 Timothy Place
#include "grin/schema.h"
namespace {
    constexpr grin::byte path[] = "/gain";
    constexpr grin::byte mute[] = "/mute";
#ifdef GRIN_TOO_DEEP
    using row  = std::array<bool, 1>;
    using grid = std::array<std::array<row, 1>, 1>;
    using deep = std::array<std::array<grid, 1>, 1>;
    static_assert(grin::method<path, deep>::size > 0);
#endif
#ifdef GRIN_TOO_WIDE
    static_assert(grin::method<path, std::array<bool, 31>>::size > 0);
#endif
    using gain   = grin::method<path, float>;
    using toggle = grin::method<mute, bool>;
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
    using pair  = std::tuple<float, bool>;
    using bank  = std::array<pair, 2>;
    using ids   = grin::repeat<std::int32_t, 2>;
    using scene = grin::method<path, ids, bank>;
    static_assert(scene::size == 36);
    constexpr grin::byte signature[] = "ii[fTfT]";
    static_assert(grin::equal(scene::describe().signature, {signature, 8}));
    grin::byte wire[scene::size]{};
    const ids  numbers{{1, 2}};
    const bank channels{pair{1.F, false}, pair{2.F, true}};
    if (scene::write({wire, sizeof(wire) - 1}, out, numbers, channels)) {
        return 6;
    }
    if (!scene::write({wire, sizeof wire}, out, numbers, channels) || out.size != sizeof wire
        || !grin::decode(out, m)) {
        return 7;
    }
    constexpr grin::byte actual[] = "ii[fFfT]";
    if (!grin::equal(m.tags, {actual, 8}) || m.payload.size != 16 || m.payload.data[3] != 1 || m.payload.data[7] != 2
        || m.payload.data[12] != 64) {
        return 8;
    }
    if (!grin::method<path>::write({wire, sizeof wire}, out) || out.size != 12) {
        return 9;
    }
    return 0;
}
