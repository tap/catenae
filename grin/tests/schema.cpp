// Copyright 2026 Timothy Place
#include "grin/schema.h"

#include "grin/prepared.h"
namespace {
    constexpr grin::byte path[] = "/gain";
    constexpr grin::byte mute[] = "/mute";
    // Client-generated path, including under GCC address instrumentation.
    template <unsigned Channel>
    struct channel {
        static constexpr grin::byte address[] = {'/', static_cast<grin::byte>('0' + Channel), 0};
    };
    static_assert(grin::method<channel<1>::address, float>::size == 12);
#ifdef GRIN_POINTER_PATH
    constexpr grin::byte address[] = "/123456";
    constexpr auto       pointer   = address;
    static_assert(grin::method<pointer, float>::size > 0);
#endif
    using raw = grin::prepared<path, 'f'>;
    template <class T>
    constexpr bool accepts_bits = std::is_invocable_v<decltype(&raw::write), grin::storage, T, grin::bytes&>;
    static_assert(accepts_bits<grin::word> && accepts_bits<const grin::word&>);
    static_assert(!accepts_bits<float> && !accepts_bits<double> && !accepts_bits<long double>);
    static_assert(!accepts_bits<bool> && !accepts_bits<std::int32_t> && !accepts_bits<std::uint64_t>);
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
#ifdef GRIN_RAW_FLOAT
    return raw::write({p, 16}, 0.5F, out) ? 0 : 1;
#endif
    for (grin::word bits : {0U, 0x80000000U, 0x3f000000U, 0x7fc01234U, 0xffffffffU}) {
        grin::message  decoded{};
        grin::argument field{};
        if (!raw::write({p, sizeof p}, bits, out) || !grin::decode(out, decoded)
            || !grin::arguments{decoded}.next(field) || field.tag != 'f' || field.bits != bits) {
            return 10;
        }
    }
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
