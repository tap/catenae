// Copyright 2026 Timothy Place and the catenae contributors
// A generator that declares an input port: nothing arrives for it, emit<> is its clock in a chain.
// Verifies CAT-GENERATOR-001.
// Expect: catenae: a generator has no input port
#ifndef CATENAE_CF_CONTROL
#define CF_MEMBERS using input_port = catenae::port<float, 1>;
#endif
#include "cf_generator.h"
