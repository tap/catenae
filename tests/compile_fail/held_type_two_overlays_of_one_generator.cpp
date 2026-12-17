// Copyright 2026 Timothy Place
//
// Two overlays with no name over one generator type that takes a control, of two chunks: two
// types, and the generator's type would find both. A name on one of them compiles.
// @relation(CAT-CONTROL-004, CAT-OVERLAY-005, scope=line)
// Expect: catenae: a stage with a control or a key has one type or name in its chain, and an emit.*a name of its own

#include "catenae/named.h"
#include "catenae/overlay.h"
#include "catenae_fixtures/controlled.h"

using generator_t = catenae_fixtures::leveled<1>;
struct second;
#ifdef CATENAE_CF_CONTROL
constexpr auto k_chain = catenae::overlay<1, generator_t, 32>{generator_t{}}
                         | catenae::name<second>(catenae::overlay<1, generator_t, 64>{generator_t{}});
#else
constexpr auto k_chain =
    catenae::overlay<1, generator_t, 32>{generator_t{}} | catenae::overlay<1, generator_t, 64>{generator_t{}};
#endif

static_assert(sizeof(k_chain) != 0, "the chain is formed");
