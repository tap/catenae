/// @file spectrum.h
/// @brief The scratch catenae's float transform asks for: the outside library's compiled answer.
//
// Copyright 2026 Timothy Place
//
// What a library written on catenae does where its code answers by a transform: it declares it in
// a second inline namespace, named for catenae's FFT back ends, so that code built for one choice
// of back ends does not link into an image built for another.

#ifndef CATENAE_TESTS_CONSUMER_INCLUDE_OUTSIDE_SPECTRUM_H
#define CATENAE_TESTS_CONSUMER_INCLUDE_OUTSIDE_SPECTRUM_H

#include <cstddef>

#include "outside/namespace.h"

OUTSIDE_BEGIN_NAMESPACE
OUTSIDE_BEGIN_FFT_NAMESPACE

/// The entries of scratch catenae's float transform of `frames` frames asks for under this build's
/// back ends. Compiled, and taking and returning no type of catenae's: its back ends are in its
/// name only by the namespace's.
std::size_t spectrum_scratch(std::size_t frames) noexcept;

OUTSIDE_END_FFT_NAMESPACE
OUTSIDE_END_NAMESPACE

#endif // CATENAE_TESTS_CONSUMER_INCLUDE_OUTSIDE_SPECTRUM_H
