// Copyright 2026 Timothy Place

/// @file host_thread.h
/// @brief What a host does once on the thread that runs a stage: flush subnormal results to zero.
///
/// Throwaway (docs/sketches/multiband). The bank's programs run a recursive stage, which at the
/// audit level checks that the thread's setting is the build's; the test image's is set by
/// catenae's test support, and a program's by this, as catenae's examples set theirs
/// (examples/flush_to_zero.h, whose lines for GCC and Clang these are).

#ifndef SKETCH_BANK_HOST_THREAD_H
#define SKETCH_BANK_HOST_THREAD_H

#if defined(__x86_64__)
#include <xmmintrin.h>
#endif

#include <cstdint>

namespace bank_host {

    /// The calling thread's floating point flushes subnormal results to zero from now on: FTZ and
    /// DAZ on x86-64, FZ on Arm; on a core with no such bit there is nothing to set.
    inline void flush_subnormals_on_this_thread() noexcept {
#if defined(__x86_64__)
        _mm_setcsr(_mm_getcsr() | 0x8040u);
#elif defined(__aarch64__)
        std::uint64_t fpcr = 0;
        __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr));
        __asm__ volatile("msr fpcr, %0" : : "r"(fpcr | (std::uint64_t{1} << 24u)));
#elif defined(__arm__) && defined(__ARM_FP)
        __builtin_arm_set_fpscr(__builtin_arm_get_fpscr() | (1u << 24u));
#endif
    }

} // namespace bank_host

#endif // SKETCH_BANK_HOST_THREAD_H
