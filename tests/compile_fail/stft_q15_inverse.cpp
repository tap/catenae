// Copyright 2026 Timothy Place and the catenae contributors
// An inverse STFT in q15, against q31's: a Q15 spectrum is for analysis only (D38).
// Verifies CAT-STFT-004.
// Expect: catenae: a q15 spectrum is for analysis only: there is no istft in q15 \(D38\)
#include <cstddef>

#include "catenae/sample_format.h"
#include "catenae/stft.h"

#ifdef CATENAE_CF_CONTROL
using cf_format = catenae::q31;
#else
using cf_format = catenae::q15;
#endif

std::size_t cf_hop();
std::size_t cf_hop() {
    return catenae::basic_istft<cf_format, 64, 16, 1>::output_quantum;
}
