// Copyright 2026 Timothy Place
#ifndef EQ_CURVE_H
#define EQ_CURVE_H
#include "catenae/biquad_design.h"
#include "catenae/response.h"
#include "eq/namespace.h"
EQ_BEGIN_NAMESPACE
inline float gain_at(const catenae::biquad_design<float>& d, float f) {
    const auto h = catenae::response_at(d, f);
    return h.re * h.re + h.im * h.im;
}
EQ_END_NAMESPACE
#endif
