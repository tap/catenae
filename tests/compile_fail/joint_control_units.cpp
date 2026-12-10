// Copyright 2026 Timothy Place
//
// A control port of one unit joined to a control port of another.
// @relation(CAT-PORT-004, scope=line)
// Expect: catenae: a control joins its own unit, or a plain port of one channel in its format

#include "catenae/port.h"
#include "catenae/unit.h"

using out_t = catenae::control_port<float, catenae::unit::frequency>;
#ifdef CATENAE_CF_CONTROL
using in_t = catenae::control_port<float, catenae::unit::frequency>;
#else
using in_t = catenae::control_port<float, catenae::unit::octaves>;
#endif

static_assert(sizeof(catenae::joint<0, out_t, in_t>) != 0, "the joint is formed");
