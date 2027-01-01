// Copyright 2026 Timothy Place
//
// constant.cpp: the reader in constant expressions. It compiles or it does not; it prints nothing.
#include "catenae/response.h"
using namespace catenae;

constexpr auto k_table = biquad_design<float, 1>::from_table({{{1.01f, -1.97f, 0.965f, -1.97f, 0.975f}}}, {1.0f, 1.0f, 100, 50, 0.0f});
constexpr auto k_h     = response_at(k_table, 0.1f);
constexpr auto k_d     = group_delay_at(k_table, 0.1);
constexpr auto k_far   = response_at(k_table, 7.1f); // folded onto 0.1
static_assert(k_h.re * k_h.re + k_h.im * k_h.im > 0.0f && (k_d > 0.0 || k_d < 0.0));
static_assert(k_far.re - k_h.re < 1e-4f && k_h.re - k_far.re < 1e-4f);
constexpr gain_design<q31> k_gain{1 << 27, 0};
static_assert(response_at(k_gain, 0.3f).re == 1.0f);

int main() {}
