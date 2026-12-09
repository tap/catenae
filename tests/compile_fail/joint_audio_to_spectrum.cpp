// Copyright 2026 Timothy Place
//
// Audio written into a stage that reads a spectrum.
// @relation(CAT-CHAIN-001, CAT-PORT-003, CAT-LIB-015, CAT-LIB-016, scope=line)
// Expect: catenae: a time-domain port cannot feed a spectrum

#include "cf_ports.h"
#ifdef CATENAE_CF_CONTROL
using out_port = catenae::port<float, 2>;
using in_port  = catenae::port<float, 2>;
#else
using out_port = catenae::port<float, 2>;
using in_port  = catenae::spectrum<float, 1, 2>;
#endif
static_assert(cf::joined<out_port, in_port>::input_group == 1, "the chain's type is formed");
