/// @file version.h
/// @brief The version a translation unit was compiled against, and the one it linked.
///
/// The build states one version, in CMake's `project()` and in the `wscript`'s `VERSION`, and
/// this header gives it as three numbers and as one packed number. The compiled core returns
/// the packed number it was built with, so a translation unit can tell whether the headers it
/// was compiled against are those of the library it links.
///
/// | Contract |                                                                          |
/// |----------|--------------------------------------------------------------------------|
/// | Numbers  | `CATENAE_VERSION_MAJOR`, `_MINOR`, `_PATCH`: the build's own version     |
/// | Packed   | `CATENAE_VERSION`: major x 65536 + minor x 256 + patch, unsigned         |
/// | Compiled | `catenae::version()`: the packed number the compiled core was built with |
///
/// Its requirements, @reqref{CAT-VERSION-001} to @reqref{CAT-VERSION-003}, are in
/// `requirements/version.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_VERSION_H
#define CATENAE_VERSION_H

#include <cstdint>

#include "catenae/namespace.h"

/// The major version: the build's own.
#define CATENAE_VERSION_MAJOR 0
/// The minor version (see `CATENAE_VERSION_MAJOR`).
#define CATENAE_VERSION_MINOR 0
/// The patch version (see `CATENAE_VERSION_MAJOR`).
#define CATENAE_VERSION_PATCH 0
/// The three numbers in one (see `CATENAE_VERSION_MAJOR`).
#define CATENAE_VERSION (CATENAE_VERSION_MAJOR * 65536u + CATENAE_VERSION_MINOR * 256u + CATENAE_VERSION_PATCH)

CATENAE_BEGIN_NAMESPACE


/// The version of the compiled core this image linked.
/// @return `CATENAE_VERSION` as it was when the compiled core was built.
[[nodiscard]] std::uint32_t version() noexcept;


CATENAE_END_NAMESPACE

#endif // CATENAE_VERSION_H
