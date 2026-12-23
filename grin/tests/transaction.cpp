// Copyright 2026 Timothy Place
#include "grin/transaction.h"

#include <cstdlib>
namespace {
    using namespace grin;
    void require(bool ok) noexcept {
        if (!ok) {
            std::abort();
        }
    }
    constexpr capability sender{{64, 32, 1, 0, 2, false, false}, 1, 2}, receiver{{}, 3, 8};
    static_assert(receiver.receives(sender) && !sender.receives(receiver));
    constexpr byte       a[] = "/a", b[] = "/b", all[] = "/*";
    constexpr std::array controls{parameter{{a, 2}, unit::linear, 0, 2, 0, range_policy::reject, true},
                                  parameter{{b, 2}, unit::linear, 0, 1, 0, range_policy::reject, true}};
    struct fixture {
        level         stack[3]{};
        workspace     scratch{stack, 3};
        dated_message data[4]{};
        traversal     list{data, 4, 0};
        byte          first[32]{}, second[32]{}, flat[128]{}, nested[300]{};
        bytes         pair[2]{}, direct{}, tree{};
        void          make() {
            const argument one{'f', 0x3f800000U, {}};
            require(encode({first, 32}, {all, 2}, &one, 1, pair[0]) && encode({second, 32}, {a, 2}, &one, 1, pair[1]));
            require(static_cast<bool>(bundle({flat, sizeof flat}, 4, pair, 2, scratch, direct)));
            const bytes siblings[] = {direct, direct};
            require(static_cast<bool>(bundle({nested, sizeof nested}, 3, siblings, 2, scratch, tree)));
        }
    };
} // namespace
int main() {
    fixture f{};
    f.make();
    require(inspect(f.tree, f.scratch, f.list) && f.list.used == 4 && f.data[0].group != f.data[2].group
            && f.data[0].depth == 2);
    transaction<2>                 owner{};
    proposal<2>                    result{};
    std::array<parameter_state, 2> live{};
    std::array                     grants{permission{1, true}, permission{1, true}};
    auto run = [&](std::size_t budget) { return owner.prepare(f.list, controls, grants, live, budget, result); };
    require(run(4) == admission::mixed_group);
    f.list.capacity = 1;
    require(inspect(f.direct, f.scratch, f.list).code == fault::no_space && f.list.used == 4 && f.data[0].depth == 2);
    f.list.capacity           = 4;
    f.flat[f.direct.size - 7] = 'q';
    require(!inspect(f.direct, f.scratch, f.list) && f.list.used == 4 && f.data[0].depth == 2);
    f.make();
    require(inspect(f.direct, f.scratch, f.list) && f.list.used == 2);
    require(run(2) == admission::capacity);
    grants[1].authority = 2;
    require(run(3) == admission::cross_authority);
    grants[1] = {1, false};
    require(run(3) == admission::denied && !result.changes);
    grants[1].authorized = true;
    require(run(3) == admission::ok && result.changes == 3 && result.date == 4 && result.authority == 1);
    require(result.targets[0].target.revision == 2 && result.targets[1].target.revision == 1
            && !live[0].target.revision);
    return 0;
}
