/// @file calls_spectrum_word.cpp
/// @brief A link probe that calls the outside library's answer by a transform (CMakeLists.txt).
//
// Copyright 2026 Timothy Place
//
// Built with the build's FFT back ends or with every one left out, and linked with the outside
// library's object built with the build's. With the build's it links; with none the function is
// missing, its name carrying the probe's back ends, so an object built for one choice cannot
// answer for another in an image built for it.
// @relation(CAT-ABI-004, CAT-OUTSIDE-003, scope=line)

#include <cstddef>

#include "outside/spectrum.h"


int main(int argc, char**) {
    return outside::spectrum_scratch(static_cast<std::size_t>(argc) * 64U) <= 4096U ? 0 : 1;
}
