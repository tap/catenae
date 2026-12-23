/// @file flush_to_zero.h
/// @brief Getting started's one line for the host: the thread that runs a chain flushes
/// subnormal results to zero, as the build of catenae says its host does.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_TUTORIAL_FLUSH_TO_ZERO_H
#define CATENAE_TUTORIAL_FLUSH_TO_ZERO_H

#include "catenae/config.h"

#if defined(__x86_64__) || defined(_M_X64)
#include <xmmintrin.h>
#elif (defined(__aarch64__) || defined(_M_ARM64)) && defined(_MSC_VER) && !defined(__clang__)
#include <intrin.h>
#endif

#include <cstdint>


// ANCHOR: all
/// The calling thread's floating point flushes subnormal results to zero from now on: the
/// control register's FTZ and DAZ bits on x86-64, FZ on Arm. catenae's build says whether its
/// host does (CATENAE_FLUSH_TO_ZERO, on by default) and never sets the bits itself, so a
/// program calls this once on each thread that runs a chain, before the first call. On a core
/// with no such bit, and in a build that says the host does not flush, it does nothing.
inline void flush_subnormals_on_this_thread() noexcept {
#if CATENAE_FLUSH_TO_ZERO
#if defined(__x86_64__) || defined(_M_X64)
    _mm_setcsr(_mm_getcsr() | 0x8040u);
#elif (defined(__aarch64__) || defined(_M_ARM64)) && defined(_MSC_VER) && !defined(__clang__)
    _WriteStatusReg(ARM64_FPCR, _ReadStatusReg(ARM64_FPCR) | (std::int64_t{1} << 24));
#elif defined(__aarch64__)
    std::uint64_t fpcr = 0;
    __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr));
    __asm__ volatile("msr fpcr, %0" : : "r"(fpcr | (std::uint64_t{1} << 24u)));
#elif defined(__arm__) && defined(__ARM_FP)
    __builtin_arm_set_fpscr(__builtin_arm_get_fpscr() | (1u << 24u));
#endif
#endif
}


// ANCHOR_END: all

#endif // CATENAE_TUTORIAL_FLUSH_TO_ZERO_H
