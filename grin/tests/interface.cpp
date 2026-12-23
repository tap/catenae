// Copyright 2026 Timothy Place
#include "grin/interface.h"

namespace {
    using namespace grin;
    constexpr byte       a[] = "/channel/1/gain";
    constexpr byte       b[] = "/channel/2/gain";
    constexpr byte       c[] = "/grin/get";
    constexpr byte       f[] = "f";
    constexpr descriptor first{{a, 15}, {f, 1}, operation::parameter};
    constexpr descriptor second{{b, 15}, {f, 1}, operation::parameter};
    constexpr descriptor get{{c, 9}, {}, operation::invoke};
    constexpr std::array nodes{first, second, get};
    constexpr std::array ambiguous{first, first};
    static_assert(catalogue<nodes>::count == 3);
    static_assert(!valid_space(ambiguous.data(), ambiguous.size()));
#ifdef GRIN_NEGATIVE
    static_assert(catalogue<ambiguous>::count == 2);
#endif
    template <std::size_t N>
    resolution route(const byte (&pattern)[N], matches& out, bytes signature = {f, 1}) {
        return resolve(nodes.data(), nodes.size(), {{pattern, N - 1U}, signature, {}}, out);
    }
} // namespace

#define CHECK(test)                                                                                                    \
    do {                                                                                                               \
        if (!(test)) {                                                                                                 \
            return 1;                                                                                                  \
        }                                                                                                              \
    } while (false)
int main() {
    std::size_t    indices[] = {99, 99};
    matches        out{indices, 1, 0};
    constexpr byte all[]     = "/channel/*/gain";
    constexpr byte overlap[] = "/channel/{2,1,2}/g?in";
    constexpr byte range[]   = "/channel/[1-2]/gain";
    constexpr byte neg[]     = "/channel/[!1]/gain";
    constexpr byte invalid[] = "/channel/[!/gain";
    constexpr byte unknown[] = "/*/gain";
    constexpr byte hidden[]  = "/*/get";
    CHECK(route(all, out) == resolution::full && !out.used && indices[0] == 99);
    out.capacity = 2;
    CHECK(route(overlap, out) == resolution::ok && out.used == 2 && indices[0] == 0 && indices[1] == 1);
    CHECK(route(range, out) == resolution::ok && out.used == 2);
    CHECK(route(neg, out) == resolution::ok && out.used == 1 && indices[0] == 1);
    CHECK(route(a, out) == resolution::ok && indices[0] == 0);
    CHECK(route(b, out, {}) == resolution::incompatible && indices[0] == 0);
    CHECK(route(invalid, out) == resolution::invalid);
    CHECK(route(unknown, out) == resolution::unknown);
    CHECK(route(hidden, out, {}) == resolution::unknown);
    CHECK(route(c, out, {}) == resolution::ok && indices[0] == 2);
    return 0;
}
