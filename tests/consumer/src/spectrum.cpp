/// @file spectrum.cpp
/// @brief The outside library's compiled code: the scratch catenae's float transform asks for.
//
// Copyright 2026 Timothy Place

#include "outside/spectrum.h"

#include "catenae/fft.h"

OUTSIDE_BEGIN_NAMESPACE
OUTSIDE_BEGIN_FFT_NAMESPACE


std::size_t spectrum_scratch(std::size_t frames) noexcept {
    return catenae::fft_scratch_size<float>(frames);
}


OUTSIDE_END_FFT_NAMESPACE
OUTSIDE_END_NAMESPACE
