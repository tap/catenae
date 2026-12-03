/// @file namespace.h
/// @brief How catenae's headers open its namespace, and the inline namespace that carries this
/// build's configuration (PLAN.md section 3.4).
///
/// @req{CAT-ABI-001} A file built at one level that calls the compiled core does not link
/// against a core built at the other; one whose checks are all evaluated while it compiles
/// links against either, or against nothing.
/// @req{CAT-ABI-002} The inline namespace is the level, then the FFT back end of float, double,
/// q15 and q31, joined by underscores (`boundary_own_own_own_own`), so a file that calls the
/// compiled core does not link against a core built with another FFT choice.
// Copyright 2026 Timothy Place and the catenae contributors
//
// Every declaration of catenae lives between CATENAE_BEGIN_NAMESPACE and CATENAE_END_NAMESPACE:
// in `catenae`, and inside it in an inline namespace spelled from catenae/config.h, the check
// level, `boundary` or `audit` (D27), and each sample type's FFT back end, `own`, `cmsis`, `vdsp`
// or `none` (D28). A name that differs by configuration has a different mangled name in each, so
// a file that calls the compiled core or holds a run-time check does not link against another
// configuration, and nothing is shared across them. A file whose checks are all compile-time
// references nothing and links anywhere.
//
// The macros are the library's own. A consumer reads every name as `catenae::name`, specialises a
// trait in plain `namespace catenae { ... }`, and forward-declares a catenae name only through
// catenae/fwd.h.
#ifndef CATENAE_NAMESPACE_H
#define CATENAE_NAMESPACE_H

#include "catenae/config.h"

#if !defined(CATENAE_CHECKS) || !defined(CATENAE_CHECKS_BOUNDARY) || !defined(CATENAE_CHECKS_AUDIT)
#error "catenae: catenae/config.h does not name a check level; it is written by the build"
#endif
#if !defined(CATENAE_FFT_F32) || !defined(CATENAE_FFT_F64) || !defined(CATENAE_FFT_Q15) || !defined(CATENAE_FFT_Q31)
#error "catenae: catenae/config.h does not name the FFT back ends; it is written by the build"
#endif

#if CATENAE_CHECKS == CATENAE_CHECKS_BOUNDARY
/// The check level as a word of the namespace: `boundary` or `audit`.
#define CATENAE_DETAIL_NAMESPACE_LEVEL boundary
#elif CATENAE_CHECKS == CATENAE_CHECKS_AUDIT
/// The check level as a word of the namespace: `boundary` or `audit`.
#define CATENAE_DETAIL_NAMESPACE_LEVEL audit
#else
#error "catenae: CATENAE_CHECKS is CATENAE_CHECKS_BOUNDARY or CATENAE_CHECKS_AUDIT"
#endif

// Each type's back end as a word of the namespace.
#if CATENAE_FFT_F32 == CATENAE_FFT_OWN
/// The FFT back end of `float` as a word of the namespace: `own`, `cmsis`, `vdsp` or `none`.
#define CATENAE_DETAIL_NAMESPACE_F32 own
#elif CATENAE_FFT_F32 == CATENAE_FFT_CMSIS
/// The FFT back end of `float` as a word of the namespace: `own`, `cmsis`, `vdsp` or `none`.
#define CATENAE_DETAIL_NAMESPACE_F32 cmsis
#elif CATENAE_FFT_F32 == CATENAE_FFT_VDSP
/// The FFT back end of `float` as a word of the namespace: `own`, `cmsis`, `vdsp` or `none`.
#define CATENAE_DETAIL_NAMESPACE_F32 vdsp
#elif CATENAE_FFT_F32 == CATENAE_FFT_NONE
/// The FFT back end of `float` as a word of the namespace: `own`, `cmsis`, `vdsp` or `none`.
#define CATENAE_DETAIL_NAMESPACE_F32 none
#else
#error "catenae: CATENAE_FFT_F32 is own, cmsis, vdsp or none"
#endif

#if CATENAE_FFT_F64 == CATENAE_FFT_OWN
/// The FFT back end of `double` as a word of the namespace: `own`, `vdsp` or `none`.
#define CATENAE_DETAIL_NAMESPACE_F64 own
#elif CATENAE_FFT_F64 == CATENAE_FFT_VDSP
/// The FFT back end of `double` as a word of the namespace: `own`, `vdsp` or `none`.
#define CATENAE_DETAIL_NAMESPACE_F64 vdsp
#elif CATENAE_FFT_F64 == CATENAE_FFT_NONE
/// The FFT back end of `double` as a word of the namespace: `own`, `vdsp` or `none`.
#define CATENAE_DETAIL_NAMESPACE_F64 none
#else
#error "catenae: CATENAE_FFT_F64 is own, vdsp or none"
#endif

#if CATENAE_FFT_Q15 == CATENAE_FFT_OWN
/// The FFT back end of q15 as a word of the namespace: `own`, `cmsis` or `none`.
#define CATENAE_DETAIL_NAMESPACE_Q15 own
#elif CATENAE_FFT_Q15 == CATENAE_FFT_CMSIS
/// The FFT back end of q15 as a word of the namespace: `own`, `cmsis` or `none`.
#define CATENAE_DETAIL_NAMESPACE_Q15 cmsis
#elif CATENAE_FFT_Q15 == CATENAE_FFT_NONE
/// The FFT back end of q15 as a word of the namespace: `own`, `cmsis` or `none`.
#define CATENAE_DETAIL_NAMESPACE_Q15 none
#else
#error "catenae: CATENAE_FFT_Q15 is own, cmsis or none"
#endif

#if CATENAE_FFT_Q31 == CATENAE_FFT_OWN
/// The FFT back end of q31 as a word of the namespace: `own`, `cmsis` or `none`.
#define CATENAE_DETAIL_NAMESPACE_Q31 own
#elif CATENAE_FFT_Q31 == CATENAE_FFT_CMSIS
/// The FFT back end of q31 as a word of the namespace: `own`, `cmsis` or `none`.
#define CATENAE_DETAIL_NAMESPACE_Q31 cmsis
#elif CATENAE_FFT_Q31 == CATENAE_FFT_NONE
/// The FFT back end of q31 as a word of the namespace: `own`, `cmsis` or `none`.
#define CATENAE_DETAIL_NAMESPACE_Q31 none
#else
#error "catenae: CATENAE_FFT_Q31 is own, cmsis or none"
#endif

/// Pastes the level and the four back ends with underscores between: `l_a_b_c_d`.
#define CATENAE_DETAIL_NAMESPACE_JOIN2(l, a, b, c, d) l##_##a##_##b##_##c##_##d
/// Expands its arguments, then pastes them with CATENAE_DETAIL_NAMESPACE_JOIN2.
#define CATENAE_DETAIL_NAMESPACE_JOIN(l, a, b, c, d) CATENAE_DETAIL_NAMESPACE_JOIN2(l, a, b, c, d)

/// This build's configuration as one word, the check level and the four FFT back ends
/// (`boundary_own_own_own_own`): the inline namespace's name, and what `catenae_c_build()` reports.
#define CATENAE_CONFIGURATION                                                                                          \
    CATENAE_DETAIL_NAMESPACE_JOIN(CATENAE_DETAIL_NAMESPACE_LEVEL, CATENAE_DETAIL_NAMESPACE_F32,                        \
                                  CATENAE_DETAIL_NAMESPACE_F64, CATENAE_DETAIL_NAMESPACE_Q15,                          \
                                  CATENAE_DETAIL_NAMESPACE_Q31)

/// @namespace catenae
/// @brief Everything catenae declares.

/// Opens catenae's namespace: `catenae`, and inside it the inline namespace of this build.
#define CATENAE_BEGIN_NAMESPACE                                                                                        \
    namespace catenae {                                                                                                \
        inline namespace CATENAE_CONFIGURATION {
/// Closes what CATENAE_BEGIN_NAMESPACE opened.
#define CATENAE_END_NAMESPACE                                                                                          \
    }                                                                                                                  \
    }

#endif // CATENAE_NAMESPACE_H
