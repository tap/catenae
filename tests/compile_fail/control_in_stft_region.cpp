// Copyright 2026 Timothy Place
//
// A stage with a control between an STFT and its inverse: the STFT is not frame-synchronous.
// Ahead of the STFT it compiles.
// @relation(CAT-CONTROL-005, scope=line)
// Expect: catenae: a stage that takes a control or a key follows only frame-synchronous stages of ratio 1

#include "catenae/stft.h"
#include "cf_control.h"

using spectral_t = cf::controlled_on<catenae::spectrum<float, 1, 257>>;
#ifdef CATENAE_CF_CONTROL
constexpr auto k_chain = cf::controlled{} | catenae::stft<float, 512, 128, 1>{catenae::window::hann}
                         | catenae::istft<float, 512, 128, 1>{catenae::window::hann};
#else
constexpr auto k_chain = catenae::stft<float, 512, 128, 1>{catenae::window::hann} | spectral_t{}
                         | catenae::istft<float, 512, 128, 1>{catenae::window::hann};
#endif

static_assert(sizeof(k_chain) != 0, "the chain is formed");
