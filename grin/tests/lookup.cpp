// Copyright 2026 Timothy Place
#include "grin/lookup.h"

#include <cstdlib>
namespace {
    using namespace grin;
    constexpr byte path_a[] = "/a", z[] = "/z", aa[] = "/aa", path_b[] = "/b", q[] = "/?", missing[] = "/ab",
                   all[] = "/*";
    constexpr descriptor entry(bytes p) noexcept {
        return {p, {}, operation::invoke};
    }
    constexpr std::array test_routes{entry({z, 2}), entry({aa, 3}), entry({path_b, 2}), entry({path_a, 2})};
    constexpr lookup<catalogue<test_routes>::count> table{test_routes.data()};
    void                                            check(bytes path) noexcept {
        std::size_t   a1[4]{}, a2[4]{};
        matches       x{a1, 4, 0}, y{a2, 4, 0};
        const message m{path, {}, {}};
        if (resolve(test_routes.data(), 4, m, x) != table.find(m, y) || x.used != y.used) {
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
    for (const auto& n : test_routes) {
        check(n.path);
    }
    check({missing, 3});
    check({q, 2});
    check({all, 2});
    matches full{};
    if (table.find({{path_a, 2}, {}, {}}, full) != resolution::full) {
        return 1;
    }
    return 0;
}
