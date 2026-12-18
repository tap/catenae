/// @file namespace.h
/// @brief How catenae's headers open its namespace, and the inline namespaces that carry the build.
///
/// Every declaration of catenae lives in an inline namespace named for the check level,
/// `catenae::boundary` or `catenae::audit`, opened by `CATENAE_BEGIN_NAMESPACE` and closed by
/// `CATENAE_END_NAMESPACE`. A name that differs by level has a different mangled name in each, so
/// a file that calls the compiled core or holds a run-time check does not link against the other
/// level, and nothing is shared across them; a file whose checks are all compile-time references
/// nothing and links anywhere. What differs by FFT back end is the transforms and the classes
/// that hold one: `catenae/fft.h`, `window.h`, `stft.h`, `fft_fir.h` and `fft_fir_design.h`.
/// Inside catenae's namespace those declare between `CATENAE_BEGIN_FFT_NAMESPACE` and
/// `CATENAE_END_FFT_NAMESPACE`, a second inline namespace named for the four back ends, `own`,
/// `cmsis`, `vdsp` or `none` each; what such a header keeps in `detail` opens it inside `detail`.
/// Nothing else of catenae's carries those words. The macros are the library's own; the two words
/// are anyone's, `CATENAE_CHECKS_NAMESPACE` and `CATENAE_FFT_NAMESPACE`, so a library written on
/// catenae opens inline namespaces of its own with them: its compiled functions, which take no
/// type of catenae's, are refused at the other level as catenae's are, and what of it holds a
/// transform, or answers by one, is refused at other back ends. A consumer reads every name as
/// `catenae::name`, specialises a trait in plain `namespace catenae { ... }`, and forward-declares
/// a catenae name only through `catenae/fwd.h`.
///
/// | Contract  |                                                                                               |
/// |-----------|-----------------------------------------------------------------------------------------------|
/// | Level     | `catenae::boundary` or `catenae::audit`, around every declaration                             |
/// | Its word  | `CATENAE_CHECKS_NAMESPACE`, `boundary` or `audit`: anyone's, to name a namespace              |
/// | FFT       | `fft_` and four words, each `own`, `cmsis`, `vdsp` or `none`: float's, double's, q15's, q31's |
/// | Its word  | `CATENAE_FFT_NAMESPACE`, `fft_own_own_own_own` and the like: anyone's, to name a namespace    |
/// | Inside it | the transforms, and the classes that hold one: `fft.h`, `window.h`, `stft.h`, `fft_fir*.h`    |
/// | Macros    | `CATENAE_BEGIN_NAMESPACE`, `CATENAE_END_NAMESPACE`, and the `_FFT_` pair inside them          |
/// | Build     | `CATENAE_CONFIGURATION`: the level and the four back ends, `boundary_own_own_own_own`         |
/// | Consumer  | every name as `catenae::name`; a trait specialised in plain `namespace catenae`               |
///
/// Its requirements, @reqref{CAT-ABI-001} to @reqref{CAT-ABI-004}, are in
/// `requirements/namespace.sdoc`.
//
// Copyright 2026 Timothy Place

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
/// The check level as a word of a namespace, `boundary` or `audit`: catenae's inline namespace,
/// and one a library written on catenae opens inside its own, so that its compiled code built at
/// one level does not link into an image built at the other.
#define CATENAE_CHECKS_NAMESPACE boundary
#elif CATENAE_CHECKS == CATENAE_CHECKS_AUDIT
/// The check level as a word of a namespace, `boundary` or `audit`: catenae's inline namespace,
/// and one a library written on catenae opens inside its own, so that its compiled code built at
/// one level does not link into an image built at the other.
#define CATENAE_CHECKS_NAMESPACE audit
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

/// Pastes four words with underscores after a first: `l_a_b_c_d`.
#define CATENAE_DETAIL_NAMESPACE_JOIN2(l, a, b, c, d) l##_##a##_##b##_##c##_##d
/// Expands its arguments, then pastes them with CATENAE_DETAIL_NAMESPACE_JOIN2.
#define CATENAE_DETAIL_NAMESPACE_JOIN(l, a, b, c, d) CATENAE_DETAIL_NAMESPACE_JOIN2(l, a, b, c, d)
/// The FFT back ends as a word of a namespace, `fft` and then float's, double's, q15's and q31's
/// (`fft_own_own_own_own`): the inline namespace of catenae's transforms, and one a library written
/// on catenae opens inside its own around what of it holds a transform or answers by one, so that
/// its code built for one choice of back ends does not link into an image built for another.
#define CATENAE_FFT_NAMESPACE                                                                                          \
    CATENAE_DETAIL_NAMESPACE_JOIN(fft, CATENAE_DETAIL_NAMESPACE_F32, CATENAE_DETAIL_NAMESPACE_F64,                     \
                                  CATENAE_DETAIL_NAMESPACE_Q15, CATENAE_DETAIL_NAMESPACE_Q31)

/// This build's configuration as one word, the check level and the four FFT back ends
/// (`boundary_own_own_own_own`): what `catenae_c_build()` reports.
#define CATENAE_CONFIGURATION                                                                                          \
    CATENAE_DETAIL_NAMESPACE_JOIN(CATENAE_CHECKS_NAMESPACE, CATENAE_DETAIL_NAMESPACE_F32,                              \
                                  CATENAE_DETAIL_NAMESPACE_F64, CATENAE_DETAIL_NAMESPACE_Q15,                          \
                                  CATENAE_DETAIL_NAMESPACE_Q31)

/// @namespace catenae
/// Everything catenae declares.

/// Opens catenae's namespace: `catenae`, and inside it the inline namespace of the check level.
#define CATENAE_BEGIN_NAMESPACE                                                                                        \
    namespace catenae {                                                                                                \
        inline namespace CATENAE_CHECKS_NAMESPACE {

/// Closes what CATENAE_BEGIN_NAMESPACE opened.
#define CATENAE_END_NAMESPACE                                                                                          \
    }                                                                                                                  \
    }

/// Inside catenae's namespace, or its `detail`, opens the inline namespace of the FFT back ends.
#define CATENAE_BEGIN_FFT_NAMESPACE inline namespace CATENAE_FFT_NAMESPACE {
/// Closes what CATENAE_BEGIN_FFT_NAMESPACE opened.
#define CATENAE_END_FFT_NAMESPACE }

#endif // CATENAE_NAMESPACE_H
