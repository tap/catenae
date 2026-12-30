/// @file check.h
/// @brief The checks: their codes, the one handler, and the two levels.
///
/// A check is of one of two levels. A boundary check stands where a caller's buffers enter the
/// library and runs in every build; an audit check, of a library's own promises and the
/// host's, is tested only when the build's level is audit (`CATENAE_CHECKS`): in a boundary
/// build its test is not compiled, and what is left is its condition, an argument evaluated
/// like any other, so a condition with an effect has it at either level. A failed check calls
/// `check_failed` with its code, one byte of `enum class check`, so no strings are kept in ROM.
/// The handler is the integrator's to define: it is where their system enters its safe state,
/// and the library defines none, so an image without one does not link. It assumes the handler
/// does not return; every check traps behind its call all the same, so a handler that does is
/// stopped there. The handler's name carries the check level, so a file built at one level does
/// not link against a handler built at the other. A trapping handler ships apart, as
/// `catenae::trap_handler`. Every check is one of two functions, `check_always(ok, code)` and
/// `check_audit(ok, code)`, which a stage outside the library writes its own in.
///
/// | Contract |                                                                             |
/// |----------|-----------------------------------------------------------------------------|
/// | Levels   | `boundary` (every build), `audit` (a build option, `CATENAE_CHECKS`)        |
/// | Handler  | `check_failed(check)`, the integrator's, not here; it must not return       |
/// | Trap     | every check traps behind the handler, so one that returns stops there       |
/// | Codes    | `enum class check`, one byte: no strings in ROM                             |
/// | Writing  | `check_always(ok, code)` in every build, `check_audit(ok, code)` at audit   |
/// | Default  | a trapping handler ships apart, as `catenae::trap_handler` (`src/handler/`) |
///
/// Its requirements, @reqref{CAT-CHECK-001} to @reqref{CAT-CHECK-007}, are in
/// `requirements/check.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_CHECK_H
#define CATENAE_CHECK_H

#include <cstdint>

#include "catenae/compiler.h"
#include "catenae/fwd.h"
#include "catenae/namespace.h"

CATENAE_BEGIN_NAMESPACE


/// What failed. Boundary codes are below 64, audit codes from 64.
enum class check : std::uint8_t {
    // Boundary: where a caller's buffers enter, in every build.
    input_not_whole_frames = 1,  ///< an input that is not a whole number of frames
    output_too_small       = 2,  ///< an output that cannot hold outputs_for(n) frames
    flush_output_too_small = 3,  ///< a flush output that cannot hold one burst
    push_too_large         = 4,  ///< a push above the junction's largest push
    pull_too_large         = 5,  ///< a pull above the junction's target
    request_too_large      = 6,  ///< a fed_by request above its MaxRequest
    fft_frame_size         = 7,  ///< an FFT frame that is not N/2 + 1 bins
    fft_scratch_size       = 8,  ///< an FFT's scratch that is not fft_scratch_size<S>(N) entries
    fft_backend_setup      = 9,  ///< an FFT back end that could not make its setup (vDSP's, at load)
    control_length         = 10, ///< a control that is not one value for each frame of the input
    key_length             = 11, ///< a key that is not its channels' values for each frame of the input
    backing_length         = 12, ///< a backing shorter than its stage's backing_size()
    call_above_latency     = 13, ///< a call played from queues longer than its frame clock's latency
    argument_out_of_range  = 14, ///< an argument to a stage's own function, or a slot's number, that it does not hold
    // Preconditions of the vocabulary, in every build.
    expected_empty     = 32, ///< value(), operator* or operator-> of an expected with none
    expected_not_error = 33, ///< error() of an expected that holds a value
    table_rejected     = 34, ///< a table met at run time that its design's check refuses
    // Audit: a library's own promises, catenae's or one written on it, and the host's.
    index_out_of_range = 64, ///< an index or a subrange outside its span
    invariant          = 65, ///< an invariant of a library's own state
    outputs_exceeded   = 66, ///< a stage wrote more than its max_outputs_for
    state_not_reset    = 67, ///< a chain's state used before its reset
    fifo_short         = 68, ///< steady<>'s FIFO ran short
    fifo_over          = 69, ///< steady<>'s FIFO ran over
    pull_above_staging = 70, ///< a pull larger than fed_by's staging
    flush_to_zero      = 71, ///< the host's flush-to-zero setting is not the build's
    buffers_overlap    = 72, ///< buffers that overlap where they must be apart, or a stage's in and out not one buffer
    backing_changed    = 73, ///< a design whose backing_size() is not what its state was bound with
};


/// Where every failed check goes. Defined by the integrator: it is where their system
/// enters its safe state, and it must not return. It is not declared `[[noreturn]]`, whose
/// promise a compiler builds on: the checks trap behind it, so a handler that returns stops
/// there instead of running on. (Clang's `-Wmissing-noreturn` suggests the attribute at a
/// handler's definition, where it cannot be added: DEV-019.)
void check_failed(check code) noexcept;


namespace detail {

    /// Whether this build runs the audit checks.
    inline constexpr bool k_audit_level = CATENAE_CHECKS == CATENAE_CHECKS_AUDIT;

    /// A failed check's path, out of line: the handler, and the trap behind it.
    [[noreturn]] CATENAE_NOINLINE inline void check_failed_then_trap(check code) noexcept {
        check_failed(code);
        CATENAE_TRAP();
    }

} // namespace detail


/// A check in every build: where `ok` is false, the handler with `code`, and the trap behind it.
CATENAE_ALWAYS_INLINE constexpr void check_always(bool ok, check code) noexcept {
    if (!ok) {
        detail::check_failed_then_trap(code);
    }
}


/// A check at the audit level only: `check_always` there, and no test in a boundary build. `ok`
/// is an argument, so its expression is evaluated in either.
CATENAE_ALWAYS_INLINE constexpr void check_audit(bool ok, check code) noexcept {
    if constexpr (detail::k_audit_level) {
        if (!ok) {
            detail::check_failed_then_trap(code);
        }
    }
    else {
        static_cast<void>(ok);
        static_cast<void>(code);
    }
}


CATENAE_END_NAMESPACE

#endif // CATENAE_CHECK_H
