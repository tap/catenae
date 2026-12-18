/// @file catenae_c.cpp
/// @brief The C ABI's own functions (PLAN.md section 7.5): the manifest's description and count,
/// the build, and the host's flush-to-zero.
//
// Copyright 2026 Timothy Place

#include "catenae_c.h"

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

    /// One line for each row of the manifest.
    constexpr const char* k_manifest = "" CATENAE_C_MANIFEST(
        CATENAE_C_DESCRIBE_CHAIN, CATENAE_C_DESCRIBE_JUNCTION, CATENAE_C_DESCRIBE_MAKER, CATENAE_C_DESCRIBE_DESIGN,
        CATENAE_C_DESCRIBE_SETTER, CATENAE_C_DESCRIBE_READER, CATENAE_C_DESCRIBE_CONTROLLED, CATENAE_C_DESCRIBE_KEYED,
        CATENAE_C_DESCRIBE_BACKED, CATENAE_C_DESCRIBE_BACKED_CONTROLLED, CATENAE_C_DESCRIBE_PLAYED);

    constexpr const char* k_build = "catenae " CATENAE_C_STRINGIFY(CATENAE_VERSION_MAJOR) "." CATENAE_C_STRINGIFY(
        CATENAE_VERSION_MINOR) "." CATENAE_C_STRINGIFY(CATENAE_VERSION_PATCH) " " CATENAE_C_STRINGIFY(CATENAE_CONFIGURATION)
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
        0 CATENAE_C_MANIFEST(CATENAE_C_COUNT_ENTRY, CATENAE_C_COUNT_ENTRY, CATENAE_C_SKIP, CATENAE_C_SKIP,
                             CATENAE_C_SKIP, CATENAE_C_SKIP, CATENAE_C_COUNT_ENTRY, CATENAE_C_COUNT_ENTRY,
                             CATENAE_C_COUNT_ENTRY, CATENAE_C_COUNT_ENTRY, CATENAE_C_COUNT_ENTRY);

    /// Every exported function: each row's, and this file's five.
    constexpr std::size_t k_functions = 5 CATENAE_C_MANIFEST(
        CATENAE_C_COUNT_CHAIN, CATENAE_C_COUNT_JUNCTION, CATENAE_C_COUNT_ONE, CATENAE_C_COUNT_DESIGN,
        CATENAE_C_COUNT_ONE, CATENAE_C_COUNT_ONE, CATENAE_C_COUNT_CHAIN, CATENAE_C_COUNT_CHAIN, CATENAE_C_COUNT_BACKED,
        CATENAE_C_COUNT_BACKED, CATENAE_C_COUNT_PLAYED);

} // namespace


const char* catenae_c_manifest(void) {
    return k_manifest;
}


const char* catenae_c_build(void) {
    return k_build;
}


size_t catenae_c_entries(void) {
    return k_entries;
}


size_t catenae_c_functions(void) {
    return k_functions;
}


int catenae_c_set_flush_to_zero(int on) {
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
