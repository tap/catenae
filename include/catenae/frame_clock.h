/// @file frame_clock.h
/// @brief `frame_clock`: the frame a counter's reading falls in, for a producer on another thread.
///
/// A packet that arrives on another thread, in a UART's receive interrupt or a host's MIDI
/// thread, is stamped with the frame it arrived in. The audio side publishes each buffer's first
/// frame and the reading of a counter the caller names when that buffer began (`begin`, then
/// `end` with its frames); a producer reads the same counter and `stamp` turns its reading into a
/// frame by the ratio of ticks to frames its spec states as two integers, 25 MHz at 48 kHz being
/// 3125 ticks in 6 frames. A packet is applied `latency_frames` after its stamp, at least the
/// largest call's frames and below 2^31: where a buffer is that many frames, one stamped during it
/// and pushed before the next begins falls in the next at the same offset. The audio thread tells
/// a packet that is due from one whose frame has passed where its stamp and the latency together
/// stand less than 2^31 frames after the first frame of the call that takes it, or at most 2^31
/// before it.
/// It is the queue's companion and, as a queue is, a configuration and a state: the state is two
/// slots, a count of buffers published that names the latest and the audio side's next frame, all
/// zero before any buffer, when a stamp is 0. The audio side alone writes it and any number of
/// producers read it; a producer reads the count, the slot and the count again, and reads again if
/// the count moved, so it never waits on a lock and reads again only while the audio side
/// publishes. The conversion is whole frames and a fraction, the fraction by a multiply and a
/// comparison of two products, exact over 2^32 ticks with no division. Its sides and its
/// conversion are compiled once (`src/frame_clock.cpp`).
///
/// | Contract  |                                                                                                 |
/// |-----------|-------------------------------------------------------------------------------------------------|
/// | Spec      | ticks in frames as `ticks_numerator` / `ticks_denominator`, and `latency_frames`                |
/// | Refuses   | a numerator, a denominator or a latency of 0, a latency of 2^31 or more (`invalid_argument`)    |
/// | Sides     | the audio side writes (`begin`, `end`); any number of producers read (`stamp`)                  |
/// | State     | 24 bytes, all zero before any buffer; its count of buffers skips 0 when it wraps                |
/// | Stamp     | floor(since d / n) frames after the buffer's first, `since` the ticks since it began            |
/// | Behind    | a reading before the latest start, `since` 2^31 or more: ceil(behind d / n) frames before       |
/// | Counter   | the caller's, 32 bits; a reading under 2^31 ticks after the latest start or to 2^31 before      |
/// | Waits     | never on a lock; a producer reads again while a buffer is published under it                    |
/// | Limits    | the wire, the interrupt's latency, the buffer's start, a stall and the ratio: the stamp's error |
///
/// Its requirements, @reqref{CAT-FRAME-CLOCK-001} to @reqref{CAT-FRAME-CLOCK-008}, are in
/// `requirements/frame_clock.sdoc`, its limit @reqref{CAT-FRAME-CLOCK-008}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_FRAME_CLOCK_H
#define CATENAE_FRAME_CLOCK_H

#include <cstdint>

#include "catenae/expected.h"
#include "catenae/made.h"
#include "catenae/namespace.h"
#include "catenae/with.h"

CATENAE_BEGIN_NAMESPACE


/// What a frame clock is asked for: the counter's ticks in `ticks_denominator` frames, and the
/// frames a packet is applied after its stamp, 1 to 2^31 - 1. `frame_clock_spec{}` is a counter of
/// microseconds at a rate of 48 kHz, 125 ticks in 6 frames, and calls of at most 1024 frames.
struct frame_clock_spec {
    std::uint32_t ticks_numerator   = 125;  ///< ticks in `ticks_denominator` frames: 3125 for 25 MHz at 48 kHz
    std::uint32_t ticks_denominator = 6;    ///< frames in `ticks_numerator` ticks: 6 for 25 MHz at 48 kHz
    std::uint32_t latency_frames    = 1024; ///< the frames after its stamp a packet is applied, the largest call's

    /// A copy with this `ticks_numerator`.
    constexpr frame_clock_spec with_ticks_numerator(std::uint32_t value) const noexcept {
        return with(*this, &frame_clock_spec::ticks_numerator, value);
    }

    /// A copy with this `ticks_denominator`.
    constexpr frame_clock_spec with_ticks_denominator(std::uint32_t value) const noexcept {
        return with(*this, &frame_clock_spec::ticks_denominator, value);
    }

    /// A copy with this `latency_frames`.
    constexpr frame_clock_spec with_latency_frames(std::uint32_t value) const noexcept {
        return with(*this, &frame_clock_spec::latency_frames, value);
    }
};


/// The spec and what a producer converts by. With the denominator d = q n + r, n the numerator, a
/// tick is q whole frames and r / n of one: 0 and d for a counter faster than the frames, 48 and 0
/// for a millisecond's counter at 48 kHz.
struct frame_clock_design {
    std::uint32_t ticks_numerator;       ///< the spec's
    std::uint32_t ticks_denominator;     ///< the spec's
    std::uint32_t latency_frames;        ///< the spec's
    std::uint32_t whole_frames_per_tick; ///< q, floor(d / n)
    std::uint32_t fraction_numerator;    ///< r, d mod n
    std::uint32_t frames_per_tick_q32;   ///< ceil(2^32 r / n), the fraction's multiplier

    /// The design of `spec`, or `invalid_argument` for a numerator, a denominator or a latency
    /// of 0, or a latency of 2^31 frames or more, which no signed distance of 32 bits between a
    /// stamp and a call's frames could tell from a frame that has passed. A constant expression
    /// where `spec` is one.
    static constexpr expected<frame_clock_design, status> from_spec(const frame_clock_spec& spec) noexcept {
        if (spec.ticks_numerator == 0u || spec.ticks_denominator == 0u || spec.latency_frames == 0u
            || spec.latency_frames >= 0x80000000u) {
            return unexpected(status::invalid_argument);
        }
        const std::uint32_t r         = spec.ticks_denominator % spec.ticks_numerator;
        const std::uint64_t scaled    = static_cast<std::uint64_t>(r) << 32u;
        const std::uint64_t numerator = spec.ticks_numerator;
        return frame_clock_design{spec.ticks_numerator,
                                  spec.ticks_denominator,
                                  spec.latency_frames,
                                  spec.ticks_denominator / spec.ticks_numerator,
                                  r,
                                  static_cast<std::uint32_t>((scaled + numerator - 1u) / numerator)};
    }
};


/// The words the clock's two sides share: plain storage, all zero before any buffer.
struct frame_clock_state {
    std::uint32_t frame[2];   ///< a buffer's first frame, wrapping, in the slot its count names
    std::uint32_t ticks[2];   ///< the counter's reading when that buffer began
    std::uint32_t published;  ///< buffers published, skipping 0; its low bit names the latest's slot
    std::uint32_t next_frame; ///< the audio side's own: the next buffer's first frame
};


/// The frame a counter's reading falls in: the audio side publishes each buffer's start, and any
/// number of producers on other threads stamp their readings.
class frame_clock {
  public:
    using design_type = frame_clock_design; ///< what configures it

    /// The clock of `d`, a design `frame_clock_design::from_spec` made.
    explicit constexpr frame_clock(const frame_clock_design& d) noexcept
    : m_design(d) {}

    /// The clock of `spec`, or its designer's status.
    static constexpr expected<frame_clock, status> from_spec(const frame_clock_spec& spec) noexcept {
        return made<frame_clock>(frame_clock_design::from_spec(spec));
    }

    /// Its design.
    constexpr const frame_clock_design& design() const noexcept {
        return m_design;
    }

    /// The frames after its stamp a packet is applied.
    constexpr std::uint32_t latency_frames() const noexcept {
        return m_design.latency_frames;
    }

    /// The audio side, and only it, as a buffer begins: `ticks` is the counter's reading then.
    /// Publishes the buffer and returns its first frame.
    std::uint32_t begin(frame_clock_state& st, std::uint32_t ticks) const noexcept;

    /// The audio side, and only it, after the buffer `begin` published: its `frames` counted, so
    /// the next buffer's first frame follows them. Frames the audio side missed, a stall's, are
    /// counted by a second call before the next `begin`; uncounted, the stamps taken during the
    /// stall run ahead of the frames by as far into it as they were taken.
    void end(frame_clock_state& st, std::uint32_t frames) const noexcept;

    /// A producer, on any thread: the frame its counter's reading `ticks` falls in, the reading
    /// less than 2^31 ticks after the latest buffer's start or at most 2^31 before it. Before any
    /// buffer, 0.
    std::uint32_t stamp(frame_clock_state& st, std::uint32_t ticks) const noexcept;

    /// floor(ticks d / n) modulo 2^32: the frames that end within `ticks` ticks of a frame's start.
    std::uint32_t frames_since(std::uint32_t ticks) const noexcept;

    /// ceil(ticks d / n) modulo 2^32: the frames a reading `ticks` ticks before a buffer's start
    /// lies behind its first frame, counting the frame it falls in.
    std::uint32_t frames_until(std::uint32_t ticks) const noexcept;

  private:
    frame_clock_design m_design;
};


CATENAE_END_NAMESPACE

#endif // CATENAE_FRAME_CLOCK_H
