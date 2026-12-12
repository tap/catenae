// Copyright 2026 Timothy Place
//
// A keyed stage between an STFT and its inverse: the STFT is not frame-synchronous. Ahead of
// the STFT it compiles.
// @relation(CAT-CONTROL-016, scope=line)
// Expect: catenae: a stage that takes a control or a key follows only frame-synchronous stages of ratio 1

#include "catenae/stft.h"
#include "cf_key.h"

using spectral_t = cf::keyed_on<catenae::spectrum<float, 1, 257>, catenae::port<float, 1>>;
#ifdef CATENAE_CF_CONTROL
constexpr auto k_chain = cf::keyed_stage{} | catenae::stft<float, 512, 128, 1>{catenae::window::hann}
                         | catenae::istft<float, 512, 128, 1>{catenae::window::hann};
#else
constexpr auto k_chain = catenae::stft<float, 512, 128, 1>{catenae::window::hann} | spectral_t{}
                         | catenae::istft<float, 512, 128, 1>{catenae::window::hann};
#endif

static_assert(sizeof(k_chain) != 0, "the chain is formed");
