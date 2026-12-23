// Copyright 2026 Timothy Place
#include "grin/lookup.h"

#include <cstdlib>
namespace {
    using namespace grin;
    constexpr byte       a[] = "/a", z[] = "/z", aa[] = "/aa", b[] = "/b", q[] = "/?", missing[] = "/ab", all[] = "/*";
    constexpr descriptor entry(bytes p) noexcept {
        return {p, {}, operation::invoke};
    }
    constexpr std::array                      nodes{entry({z, 2}), entry({aa, 3}), entry({b, 2}), entry({a, 2})};
    constexpr lookup<catalogue<nodes>::count> table{nodes.data()};
    void                                      check(bytes path) noexcept {
        std::size_t   a1[4]{}, a2[4]{};
        matches       x{a1, 4, 0}, y{a2, 4, 0};
        const message m{path, {}, {}};
        if (resolve(nodes.data(), 4, m, x) != table.find(m, y) || x.used != y.used) {
            std::abort();
        }
        for (std::size_t j = 0; j < x.used; ++j) {
            if (a1[j] != a2[j]) {
                std::abort();
            }
        }
    }
} // namespace
int main() {
    for (const auto& n : nodes) {
        check(n.path);
    }
    check({missing, 3});
    check({q, 2});
    check({all, 2});
    matches full{};
    if (table.find({{a, 2}, {}, {}}, full) != resolution::full) {
        return 1;
    }
    return 0;
}
