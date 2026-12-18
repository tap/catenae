/// @file namespace.h
/// @brief How the outside library opens its namespace: `outside`, and inside it the check level's.
//
// Copyright 2026 Timothy Place
//
// A library written on catenae as one outside it would be (tests/consumer/CMakeLists.txt). Its
// names are in an inline namespace named for catenae's check level, so an object of it built at
// one level does not link into an image built at the other, as catenae's own do not; and what of
// it answers by a transform is in a second, named for catenae's FFT back ends, so it does not link
// into an image built for others. catenae's macros that open its namespaces are catenae's, and
// the two words are anyone's.

#ifndef CATENAE_TESTS_CONSUMER_INCLUDE_OUTSIDE_NAMESPACE_H
#define CATENAE_TESTS_CONSUMER_INCLUDE_OUTSIDE_NAMESPACE_H

#include "catenae/chain.h"
#include "catenae/namespace.h"

/// Opens the outside library's namespace: `outside`, and inside it the check level's.
#define OUTSIDE_BEGIN_NAMESPACE                                                                                        \
    namespace outside {                                                                                                \
        inline namespace CATENAE_CHECKS_NAMESPACE {

/// Closes what OUTSIDE_BEGIN_NAMESPACE opened.
#define OUTSIDE_END_NAMESPACE                                                                                          \
    }                                                                                                                  \
    }

/// Inside the outside library's namespace, opens the inline namespace of catenae's FFT back ends.
#define OUTSIDE_BEGIN_FFT_NAMESPACE inline namespace CATENAE_FFT_NAMESPACE {
/// Closes what OUTSIDE_BEGIN_FFT_NAMESPACE opened.
#define OUTSIDE_END_FFT_NAMESPACE }

namespace outside {

    // catenae's | is found by argument-dependent lookup only for a type with a catenae type among
    // its bases or arguments; with this, two stages of this library join whatever their bases.
    using catenae::operator|;

} // namespace outside

#endif // CATENAE_TESTS_CONSUMER_INCLUDE_OUTSIDE_NAMESPACE_H
