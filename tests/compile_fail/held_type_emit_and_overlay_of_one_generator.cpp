// Copyright 2026 Timothy Place
//
// An emit and an overlay with no name over one generator type that takes a control: the
// generator's type would find both, so one control argument would be two stages'. A name on one
// of them compiles.
// @relation(CAT-CONTROL-004, CAT-EMIT-005, CAT-OVERLAY-005, scope=line)
// Expect: catenae: a stage with a control or a key has one type or name in its chain, and an emit.*a name of its own

#include "catenae/emit.h"
#include "catenae/named.h"
#include "catenae/overlay.h"
#include "catenae_fixtures/controlled.h"

using generator_t = catenae_fixtures::leveled<1>;
struct under;
#ifdef CATENAE_CF_CONTROL
constexpr auto k_chain = catenae::emit{generator_t{}} | catenae::name<under>(catenae::overlay{generator_t{}});
#else
constexpr auto k_chain = catenae::emit{generator_t{}} | catenae::overlay{generator_t{}};
#endif

static_assert(sizeof(k_chain) != 0, "the chain is formed");
