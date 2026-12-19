/// @file catenae_c.cpp
/// @brief The C ABI's own functions (PLAN.md section 7.5): the manifest's description and count,
/// the build, and the host's flush-to-zero.
//
// Copyright 2026 Timothy Place
//
// catenae's by default. A second library written on catenae compiles this file over its own
// manifest, naming four macros: CATENAE_C_HEADER, its header (a string); CATENAE_C_LIBRARY_PREFIX,
// its prefix; CATENAE_C_LIBRARY_MANIFEST, its manifest's macro; and CATENAE_C_LIBRARY_NAME, its
// name (a string), which its build string gives before catenae's.

#ifdef CATENAE_C_HEADER
#include CATENAE_C_HEADER
#define CATENAE_C_PREFIX CATENAE_C_LIBRARY_PREFIX
#define CATENAE_C_THIS_MANIFEST CATENAE_C_LIBRARY_MANIFEST
#else
#include "catenae_c.h"
#define CATENAE_C_PREFIX catenae_c_
#define CATENAE_C_THIS_MANIFEST CATENAE_C_MANIFEST
#endif

#include <cstddef>
#include <cstdint>

#include "catenae/compiler.h"
#include "catenae/config.h"
#include "catenae/namespace.h"
#include "catenae/version.h"

#if defined(CATENAE_FP_CONTROL_AARCH64) && defined(_MSC_VER) && !defined(__clang__)
#include <intrin.h>
#endif

namespace {

#define CATENAE_C_STRINGIFY2(x) #x
#define CATENAE_C_STRINGIFY(x) CATENAE_C_STRINGIFY2(x)

#define CATENAE_C_DESCRIBE_CHAIN(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign,   \
                                 share)                                                                                \
    "chain " #name " " #in_type " " #in_vpf " " #out_type " " #out_vpf "\n"
#define CATENAE_C_DESCRIBE_JUNCTION(name, value_type, vpf, ccap, calign, scap, salign, rcap, ralign)                   \
    "junction " #name " " #value_type " " #vpf "\n"
#define CATENAE_C_DESCRIBE_MAKER(name, maker, params, args) "maker " #name " " #maker " " #params "\n"
#define CATENAE_C_DESCRIBE_DESIGN(name, maker, tcap, talign, wcap, walign, params, args)                               \
    "design " #name " " #maker " " #params "\n"
#define CATENAE_C_DESCRIBE_SETTER(name, parameter, value_type) "setter " #name " " #parameter " " #value_type "\n"
#define CATENAE_C_DESCRIBE_READER(name, reader, value_type, count)                                                     \
    "reader " #name " " #reader " " #value_type " " #count "\n"
#define CATENAE_C_DESCRIBE_CONTROLLED(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap,      \
                                      walign, share, controls, control_args)                                           \
    "controlled " #name " " #in_type " " #in_vpf " " #out_type " " #out_vpf " " #controls "\n"
#define CATENAE_C_DESCRIBE_KEYED(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign,   \
                                 share, key_type, key_vpf, inputs, input_args)                                         \
    "keyed " #name " " #in_type " " #in_vpf " " #out_type " " #out_vpf " " #key_type " " #key_vpf " " #inputs "\n"
#define CATENAE_C_DESCRIBE_BACKED(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign,  \
                                  share, backings, backing_args)                                                       \
    "backed " #name " " #in_type " " #in_vpf " " #out_type " " #out_vpf " " #backings "\n"
#define CATENAE_C_DESCRIBE_BACKED_CONTROLLED(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign,     \
                                             wcap, walign, share, backings, backing_args, controls, control_args)      \
    "backed_controlled " #name " " #in_type " " #in_vpf " " #out_type " " #out_vpf " " #backings " " #controls "\n"
#define CATENAE_C_DESCRIBE_PLAYED(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign,  \
                                  share, capacity, controls, control_args)                                             \
    "played " #name " " #in_type " " #in_vpf " " #out_type " " #out_vpf " " #capacity " " #controls "\n"
#define CATENAE_C_DESCRIBE_EVENT(name, event) "event " #name " " #event "\n"

    /// One line for each row of the manifest.
    constexpr const char* k_manifest = "" CATENAE_C_THIS_MANIFEST(
        CATENAE_C_DESCRIBE_CHAIN, CATENAE_C_DESCRIBE_JUNCTION, CATENAE_C_DESCRIBE_MAKER, CATENAE_C_DESCRIBE_DESIGN,
        CATENAE_C_DESCRIBE_SETTER, CATENAE_C_DESCRIBE_READER, CATENAE_C_DESCRIBE_CONTROLLED, CATENAE_C_DESCRIBE_KEYED,
        CATENAE_C_DESCRIBE_BACKED, CATENAE_C_DESCRIBE_BACKED_CONTROLLED, CATENAE_C_DESCRIBE_PLAYED,
        CATENAE_C_DESCRIBE_EVENT);

#ifdef CATENAE_C_LIBRARY_NAME
#define CATENAE_C_BUILD_NAME CATENAE_C_LIBRARY_NAME " on catenae "
#else
#define CATENAE_C_BUILD_NAME "catenae "
#endif

    constexpr const char* k_build = CATENAE_C_BUILD_NAME
        CATENAE_C_STRINGIFY(CATENAE_VERSION_MAJOR) "." CATENAE_C_STRINGIFY(CATENAE_VERSION_MINOR) "." CATENAE_C_STRINGIFY(
            CATENAE_VERSION_PATCH) " " CATENAE_C_STRINGIFY(CATENAE_CONFIGURATION)
#if CATENAE_FLUSH_TO_ZERO
            " ftz=1";
#else
            " ftz=0";
#endif

#define CATENAE_C_COUNT_ENTRY(...) +1
#define CATENAE_C_COUNT_CHAIN(...) +5
#define CATENAE_C_COUNT_JUNCTION(...) +6
#define CATENAE_C_COUNT_BACKED(...) +6
#define CATENAE_C_COUNT_PLAYED(...) +9
#define CATENAE_C_COUNT_ONE(...) +1
#define CATENAE_C_COUNT_DESIGN(...) +2

    /// The chains, with controls, a key, a backing, a backing and controls, played or none of them, and
    /// junctions.
    constexpr std::size_t k_entries =
        0 CATENAE_C_THIS_MANIFEST(CATENAE_C_COUNT_ENTRY, CATENAE_C_COUNT_ENTRY, CATENAE_C_SKIP, CATENAE_C_SKIP,
                                  CATENAE_C_SKIP, CATENAE_C_SKIP, CATENAE_C_COUNT_ENTRY, CATENAE_C_COUNT_ENTRY,
                                  CATENAE_C_COUNT_ENTRY, CATENAE_C_COUNT_ENTRY, CATENAE_C_COUNT_ENTRY, CATENAE_C_SKIP);

    /// Every exported function: each row's, and this file's five.
    constexpr std::size_t k_functions = 5 CATENAE_C_THIS_MANIFEST(
        CATENAE_C_COUNT_CHAIN, CATENAE_C_COUNT_JUNCTION, CATENAE_C_COUNT_ONE, CATENAE_C_COUNT_DESIGN,
        CATENAE_C_COUNT_ONE, CATENAE_C_COUNT_ONE, CATENAE_C_COUNT_CHAIN, CATENAE_C_COUNT_CHAIN, CATENAE_C_COUNT_BACKED,
        CATENAE_C_COUNT_BACKED, CATENAE_C_COUNT_PLAYED, CATENAE_C_COUNT_ONE);

// A manifest need not hold every kind of row: each kind's description and count is named here too,
// so a library whose manifest lacks a kind (the consumer's holds chains, a maker and an event alone)
// leaves none of these unused.
#if defined(CATENAE_C_DESCRIBE_CHAIN) && defined(CATENAE_C_DESCRIBE_JUNCTION) && defined(CATENAE_C_DESCRIBE_MAKER)     \
    && defined(CATENAE_C_DESCRIBE_DESIGN) && defined(CATENAE_C_DESCRIBE_SETTER) && defined(CATENAE_C_DESCRIBE_READER)  \
    && defined(CATENAE_C_DESCRIBE_CONTROLLED) && defined(CATENAE_C_DESCRIBE_KEYED)                                     \
    && defined(CATENAE_C_DESCRIBE_BACKED) && defined(CATENAE_C_DESCRIBE_BACKED_CONTROLLED)                             \
    && defined(CATENAE_C_DESCRIBE_PLAYED) && defined(CATENAE_C_DESCRIBE_EVENT) && defined(CATENAE_C_COUNT_ENTRY)       \
    && defined(CATENAE_C_COUNT_CHAIN) && defined(CATENAE_C_COUNT_JUNCTION) && defined(CATENAE_C_COUNT_BACKED)          \
    && defined(CATENAE_C_COUNT_PLAYED) && defined(CATENAE_C_COUNT_ONE) && defined(CATENAE_C_COUNT_DESIGN)
#endif

} // namespace


const char* CATENAE_C_CAT(CATENAE_C_PREFIX, manifest)(void) {
    return k_manifest;
}


const char* CATENAE_C_CAT(CATENAE_C_PREFIX, build)(void) {
    return k_build;
}


size_t CATENAE_C_CAT(CATENAE_C_PREFIX, entries)(void) {
    return k_entries;
}


size_t CATENAE_C_CAT(CATENAE_C_PREFIX, functions)(void) {
    return k_functions;
}


int CATENAE_C_CAT(CATENAE_C_PREFIX, set_flush_to_zero)(int on) {
    namespace d              = catenae::detail;
    const std::uint64_t bits = d::k_flush_to_zero_bits;
    const std::uint64_t was  = d::floating_point_control();
    const std::uint64_t now  = on != 0 ? (was | bits) : (was & ~bits);
#if defined(CATENAE_FP_CONTROL_X86_64)
    _mm_setcsr(static_cast<unsigned int>(now));
#elif defined(CATENAE_FP_CONTROL_AARCH64)
#if defined(_MSC_VER) && !defined(__clang__)
    _WriteStatusReg(ARM64_FPCR, static_cast<std::int64_t>(now));
#else
    __asm__ volatile("msr fpcr, %0" : : "r"(now));
#endif
#elif defined(CATENAE_FP_CONTROL_AARCH32)
    __builtin_arm_set_fpscr(static_cast<unsigned int>(now));
#else
    static_cast<void>(now);
#endif
    return bits != 0 && (was & bits) == bits ? 1 : 0;
}
