// Copyright 2026 Timothy Place
//
// A stage of an author's own that holds another by the const type decltype gives a constant:
// held_t refuses it, as a chain, a parallel and a steady do.
// @relation(CAT-STAGE-024, scope=line)
// Expect: catenae: a stage that another holds is named by its own type

#include <type_traits>

#include "catenae/delay.h"
#include "catenae/stage.h"

namespace cf {

    /// What an author's holder is: the stage it holds, by value.
    template <typename Inner>
    struct holder {
        catenae::held_t<Inner> inner;
    };

    constexpr catenae::delay<float, 1, 4> k_late{};
#ifdef CATENAE_CF_CONTROL
    using inner = std::remove_const_t<decltype(k_late)>;
#else
    using inner = decltype(k_late);
#endif
    using holder_t = holder<inner>;

} // namespace cf


static_assert(sizeof(cf::holder_t) != 0, "a holder");
static_assert(std::is_same<catenae::held_t<catenae::delay<float, 1, 4>>, catenae::delay<float, 1, 4>>::value,
              "held_t of a stage's own type is the type");
