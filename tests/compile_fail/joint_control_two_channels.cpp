// Copyright 2026 Timothy Place
//
// A control port joined to a plain port of two channels: a control is one.
// @relation(CAT-PORT-004, scope=line)
// Expect: catenae: a control joins its own unit, or a plain port of one channel in its format

#include "catenae/port.h"
#include "catenae/unit.h"

using out_t = catenae::control_port<float, catenae::unit::level>;
#ifdef CATENAE_CF_CONTROL
using in_t = catenae::port<float, 1>;
#else
using in_t = catenae::port<float, 2>;
#endif

static_assert(sizeof(catenae::joint<0, out_t, in_t>) != 0, "the joint is formed");
