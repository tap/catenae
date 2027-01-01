/* catenae/config.h: this build's configuration (PLAN.md section 3.4), written by the build.
 * Copyright 2026 Timothy Place
 *
 * Generated from tools/config/config.h.in by CMake (cmake/catenae_testing.cmake). Do not edit: choose the
 * level with the build's CATENAE_CHECKS option (CMake, waf) or scripts/amalgamate.py --checks,
 * and the host's flush-to-zero setting with CATENAE_FLUSH_TO_ZERO (--flush-to-zero), and each
 * sample type's FFT back end with CATENAE_FFT_F32, _F64, _Q15 and _Q31 (or --fft-f32 and the
 * like). catenae/namespace.h reads it and spells the level and the four FFT choices into
 * catenae's inline namespace, so a file built under one configuration cannot link against code
 * built under another.
 */
#ifndef CATENAE_CONFIG_H
#define CATENAE_CONFIG_H

/* The two check levels (D27). */
#define CATENAE_CHECKS_BOUNDARY 1
#define CATENAE_CHECKS_AUDIT 2

/* This build's level. */
#define CATENAE_CHECKS CATENAE_CHECKS_BOUNDARY

/* Whether the host flushes subnormal results to zero on the threads that run catenae's
 * recursive stages: 1 (on, the default) or 0 (off). The library never writes the control
 * register; at the audit level a recursive stage reads it and checks it against this
 * (AOU-008, check::flush_to_zero). */
#define CATENAE_FLUSH_TO_ZERO 1

/* The FFT back ends (D28, PLAN.md section 7.2): none leaves that type's FFT out of the build. */
#define CATENAE_FFT_NONE 1
#define CATENAE_FFT_OWN 2
#define CATENAE_FFT_CMSIS 3
#define CATENAE_FFT_VDSP 4

/* This build's back end for each sample type. */
#define CATENAE_FFT_F32 CATENAE_FFT_OWN
#define CATENAE_FFT_F64 CATENAE_FFT_OWN
#define CATENAE_FFT_Q15 CATENAE_FFT_OWN
#define CATENAE_FFT_Q31 CATENAE_FFT_OWN

#endif /* CATENAE_CONFIG_H */
