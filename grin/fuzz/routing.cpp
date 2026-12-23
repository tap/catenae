// Copyright 2026 Timothy Place
#include "grin/interface.h"
#include "harness.h"
namespace {
    using namespace trial;
    constexpr byte f[] = "f";
    template <std::size_t N>
    constexpr descriptor node(const byte (&address)[N]) noexcept {
        return {{address, N - 1}, {f, 1}, operation::parameter};
    }
    constexpr byte a[] = "/a", b[] = "/b", gain[] = "/a/gain", pan[] = "/a/pan", other[] = "/b/gain",
                   reserved[] = "/grin/get";
    constexpr std::array space{node(a), node(b), node(gain), node(pan), node(other), node(reserved)};
    static_assert(catalogue<space>::count == 6);
    void exercise(bytes path) {
        const argument value{'f', 0, {}};
        byte           wire[80]{};
        bytes          packet{};
        if (!encode({wire, sizeof wire}, path, &value, 1, packet)) {
            return;
        }
        message m{};
        check(static_cast<bool>(decode(packet, m)));
        std::size_t ids[6]{};
        matches     routes{ids, 6, 99};
        const auto  status = resolve(space.data(), space.size(), m, routes);
        if (status != resolution::ok) {
            check(routes.used == 99);
            for (auto id : ids) {
                check(!id);
            }
            return;
        }
        check(routes.used && routes.used <= 6);
        std::size_t expected = 0;
        for (std::size_t i = 0; i < space.size(); ++i) {
            std::size_t index = 99;
            matches     one{&index, 1, 0};
            if (resolve(&space[i], 1, m, one) == resolution::ok) {
                check(index == 0 && one.used == 1 && expected < routes.used && ids[expected] == i);
                check(i + 1 != space.size() || same(m.path, space[i].path));
                ++expected;
            }
        }
        check(routes.used == expected);
        std::size_t short_ids[6] = {9, 9, 9, 9, 9, 9};
        matches     small{short_ids, expected - 1, 99};
        check(resolve(space.data(), space.size(), m, small) == resolution::full && small.used == 99);
        for (auto id : short_ids) {
            check(id == 9);
        }
    }
} // namespace
extern "C" int grin_fuzz_input(const std::uint8_t* data, std::size_t n) {
    using namespace trial;
    if (n > 64) {
        return 0;
    }
    exercise({data, n});
    constexpr byte alphabet[]  = "ab/ginp*?[]{},-!";
    byte           pattern[64] = {'/'};
    for (std::size_t i = 0; i < n && i < 63; ++i) {
        pattern[i + 1] = alphabet[data[i] % (sizeof(alphabet) - 1)];
    }
    exercise({pattern, n == 64 ? n : n + 1});
    return 0;
}
