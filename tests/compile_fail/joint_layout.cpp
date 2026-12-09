// Copyright 2026 Timothy Place
//
// Interleaved frames written into a stage that reads planes.
// @relation(CAT-CHAIN-001, CAT-PORT-003, CAT-LIB-015, CAT-LIB-016, scope=line)
// Expect: catenae: one stage's output and the next stage's input have different layouts

#include "cf_ports.h"
#ifdef CATENAE_CF_CONTROL
using out_port = catenae::port<float, 2, catenae::layout::planar>;
#else
using out_port = catenae::port<float, 2>;
#endif
using in_port = catenae::port<float, 2, catenae::layout::planar>;
static_assert(cf::joined<out_port, in_port>::input_group == 1, "the chain's type is formed");
