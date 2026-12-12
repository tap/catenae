/// @file type_names.cpp
/// How a compiler prints an oscillator's type in a message: each line converts one to an int,
/// which no compiler accepts, so the error names the type. Throwaway, and meant not to compile.
//
// Copyright 2026 Timothy Place
//
//   g++ -std=c++17 -fsyntax-only -I include -I build-oscillator/catenae/generated/include \
//       docs/sketches/oscillator/type_names.cpp
//   clang++-18 -std=c++17 -fsyntax-only ...          # the same arguments

#include "oscillator_sketch.h"

using control = sketch::oscillator_control;

int main() {
    sketch::oscillator<float, 2, control::frequency | control::sync> both{sketch::oscillator_design<float>{}};
    sketch::oscillator<float, 2, control::frequency>                 frequency{sketch::oscillator_design<float>{}};
    sketch::oscillator<float, 2, control::sync>                      sync{sketch::oscillator_design<float>{}};
    int                                                              a = both;
    int                                                              b = frequency;
    int                                                              c = sync;
    return a + b + c;
}
