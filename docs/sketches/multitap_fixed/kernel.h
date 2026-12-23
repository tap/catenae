// A sketch of the multitap in q15, q31 and Q4.27, composed from the library's own pieces: throwaway
// evidence for docs/design/taps.md section 5 (H17), not library code.
//
// Copyright 2026 Timothy Place
//
// It is include/catenae/multitap.h transposed. Where that file's arithmetic is format-free it is
// followed line for line: which taps a design touches (take_design), the hold of every time to the
// line (held, held_time, most), the two orders (run_rest and run_gliding frame by frame, run_chunk
// tap by tap) and the jump at a glide of 0. Where it is the format's, it is the fixed-point stages':
//
//   a read       catenae::line<S, Ch>::read over catenae::delay_weights<S, Read>, which is
//                delay_line's fixed read: Q1.30 weights that sum to 1, an exact int64 sum, rounded
//                once half up and saturated (CAT-DELAY-LINE-024, 025, 027, 028);
//   a glide      feedback_delay.h's fixed read_gliding: the point a signed Q32.32 int64, the weights
//                made each frame from its whole frames and its Q0.32 fraction, then the step, either
//                detail::glide_step_fixed as the library has it or the held one (held_step.h);
//   the words    detail::glide_for<S>, which is detail::glide_fixed: 12 bytes, kept by each tap (H10);
//   a new time   a tap whose time is new takes the design's words, and where their sigma is not its
//                own its speed is taken to their scale by detail::glide_speed_at(speed, its sigma, the
//                design's) (H11), as feedback_delay.h's take_design does. At an equal sigma the speed
//                is left as it is: glide_speed_at called there would hold a speed past 2^61, which
//                feedback_delay does not do. No run of either program has such a speed at such a
//                design (README.md, "Where the two programs differed").
//
// Three things this sketch decides that section 5 does not say, each a question for the lead:
//
//   - A jump (a design whose glide is 0 frames) leaves the tap's words as they were, as the float
//     stage leaves its decay and pull. The speed is 0 after it, so the scale it is held at reads
//     nothing until the next glide takes that design's words.
//   - A tap not yet glided has the words of all-zero state: sigma 0, speed 0.
//   - The error handed to the step is the step policy's: `position - goal` as feedback_delay
//     computes it (library_step), or held to the word (held_step).
//
// The arithmetic is in `kernel`, over a count of taps and a chunk given at run time, so that the
// scenario reader runs any scenario; `fixed_multitap` is the same code in the stage's shape, its
// taps and chunk in its type and its design by value, as multitap.h's.

#ifndef MTF_KERNEL_H
#define MTF_KERNEL_H

#include <array>
#include <cstddef>
#include <cstdint>

#include "catenae/detail/bits.h"
#include "catenae/detail/glide.h"
#include "catenae/line.h"
#include "catenae/multitap.h"
#include "catenae/sample_format.h"
#include "held_step.h"

namespace mtf {

namespace cat = catenae;


/// One tap's read point and its glide: multitap.h's tap_state, its speed the glide's scaled word
/// and its decay and pull the glide's one fixed word, which holds the speed's sigma (H10).
template <typename S, cat::delay_read Read>
struct tap_state {
    std::int64_t                   position; ///< the read point, Q32.32
    std::int64_t                   goal;     ///< the time it glides to, Q32.32
    std::int64_t                   speed;    ///< frames a frame, 32 + glide.sigma bits of fraction
    cat::detail::glide_fixed_words glide;    ///< its glide's word: the design's that gave it its time
    std::uint32_t                  gliding;  ///< 1 while the read point moves
    cat::delay_line_read<S, Read>  target;   ///< the time it rests at or glides to, and its weights
};


/// What a debugging run is told of each tap on each frame; null in every measured run.
struct sink {
    virtual void read(std::size_t frame, std::size_t tap, std::uint32_t frames, std::uint32_t fraction) = 0;
    virtual void after(std::size_t frame, std::size_t tap, std::int64_t position, std::int64_t speed,
                       std::uint32_t gliding, std::int32_t sigma) = 0;

  protected:
    ~sink() = default;
};

inline sink*       g_sink = nullptr; ///< where a frame's reads and states are told
inline std::size_t g_base = 0;       ///< the frame a kernel's call starts at, for the sink


/// The fixed-point multitap's arithmetic over `Ch` channels, a read and a step.
template <typename S, std::size_t Ch, cat::delay_read Read, typename Step>
struct kernel {
    static_assert(cat::detail::k_glide_fixed<S>, "the sketch is the fixed-point multitap");

    using value_type = cat::storage_t<S>;
    using read_type  = cat::delay_line_read<S, Read>;
    using line_type  = cat::line<S, Ch>;
    using tap_type   = tap_state<S, Read>;
    using time_type  = cat::tap_time<S>;
    using words_type = cat::detail::glide_fixed_words;

    static constexpr std::uint32_t k_least = cat::line_least_frames<Read>(0);

    /// The longest whole time a tap is held to: the line's, for a chunk of `chunk` frames.
    static std::uint32_t most(const line_type& ln, std::size_t chunk) noexcept {
        return cat::line_most_frames<Read>(ln.length, -static_cast<std::int32_t>(chunk - 1u));
    }

    /// The read at `whole` frames and a fraction, held to the least time and the line's most.
    static CATENAE_ALWAYS_INLINE read_type held(std::int64_t whole, std::uint32_t fraction, std::uint32_t top) noexcept {
        if (whole < std::int64_t{k_least}) {
            return cat::delay_weights<S, Read>(k_least, 0u);
        }
        if (whole >= std::int64_t{top}) {
            return cat::delay_weights<S, Read>(top, 0u);
        }
        return cat::delay_weights<S, Read>(static_cast<std::uint32_t>(whole), fraction);
    }

    /// A design's time held to the least time and the line's most, where a fraction is dropped.
    static time_type held_time(const time_type& t, std::uint32_t top) noexcept {
        if (t.frames < k_least) {
            return {k_least, 0u};
        }
        if (t.frames >= top) {
            return {top, 0u};
        }
        return {t.frames, t.fraction};
    }

    /// At a reset: every tap at rest at its design's time.
    static void rest(tap_type* taps, std::size_t count, const time_type* times, std::uint32_t top) noexcept {
        for (std::size_t t = 0; t < count; ++t) {
            const time_type at = held_time(times[t], top);
            taps[t]            = tap_type{};
            taps[t].target     = cat::delay_weights<S, Read>(at.frames, at.fraction);
            taps[t].position   = cat::detail::glide_point_of<S>(at.frames, at.fraction);
            taps[t].goal       = taps[t].position;
        }
    }

    /// At the top of a call: a tap whose time is new takes the design's words, its speed taken to
    /// their scale, and starts from where it is, or jumps where the design's glide is 0; no other
    /// tap is touched. Returns the taps gliding.
    static std::uint32_t take_design(tap_type* taps, std::size_t count, const time_type* times,
                                     std::uint32_t glide_frames, const words_type& glide, std::uint32_t top) noexcept {
        std::uint32_t gliding = 0u;
        for (std::size_t t = 0; t < count; ++t) {
            tap_type&       tap  = taps[t];
            const time_type next = held_time(times[t], top);
            if (next.frames != tap.target.frames || !cat::detail::same_bits(next.fraction, tap.target.fraction)) {
                tap.target = cat::delay_weights<S, Read>(next.frames, next.fraction);
                tap.goal   = cat::detail::glide_point_of<S>(next.frames, next.fraction);
                if (glide_frames == 0u) {
                    tap.position = tap.goal;
                    tap.speed    = 0;
                    tap.gliding  = 0u;
                }
                else {
                    if (glide.sigma != tap.glide.sigma) { // as feedback_delay.h's take_design: only where it differs
                        tap.speed = cat::detail::glide_speed_at(tap.speed, tap.glide.sigma, glide.sigma); // H11
                    }
                    tap.glide   = glide; // H10
                    tap.gliding = 1u;
                }
            }
            gliding += tap.gliding;
        }
        return gliding;
    }

    /// What tap `t` reads, its time counted back from frame `w`, into the frame at `y`.
    static CATENAE_ALWAYS_INLINE void emit(const line_type& ln, const read_type& r, std::uint32_t w, std::size_t t,
                                           value_type* y) noexcept {
        for (std::size_t c = 0; c < Ch; ++c) {
            y[(t * Ch) + c] = ln.read(r, w, c);
        }
    }

    /// A gliding tap's step alone: the error and the step are the policy's.
    static CATENAE_ALWAYS_INLINE void point_frame(tap_type& tap) noexcept {
        Step::step(tap.position, tap.speed, tap.gliding, tap.goal, tap.glide);
    }

    /// A gliding tap's frame: its read at its point, held to the line, then its step. It is
    /// feedback_delay.h's fixed read_gliding, the words the tap's own.
    static CATENAE_ALWAYS_INLINE void glide_frame(const line_type& ln, tap_type& tap, std::uint32_t w, std::size_t t,
                                                  value_type* y, std::uint32_t top, std::size_t f) noexcept {
        const std::int64_t  whole = cat::shift_right(tap.position, 32);
        const std::uint32_t low   = cat::detail::glide_low(tap.position);
        const read_type     r     = held(whole, low, top);
        emit(ln, r, w, t, y);
        point_frame(tap);
        if (g_sink != nullptr) {
            g_sink->read(g_base + f, t, r.frames, r.fraction);
            g_sink->after(g_base + f, t, tap.position, tap.speed, tap.gliding, tap.glide.sigma);
        }
    }

    /// A resting tap's frame.
    static CATENAE_ALWAYS_INLINE void rest_frame(const line_type& ln, const tap_type& tap, std::uint32_t w,
                                                 std::size_t t, value_type* y, std::size_t f) noexcept {
        emit(ln, tap.target, w, t, y);
        if (g_sink != nullptr) {
            g_sink->read(g_base + f, t, tap.target.frames, tap.target.fraction);
            g_sink->after(g_base + f, t, tap.position, tap.speed, tap.gliding, tap.glide.sigma);
        }
    }

    /// Frame by frame, every tap at rest.
    static void run_rest(line_type& line, tap_type* taps, std::size_t count, const value_type* in, value_type* out,
                         std::size_t frames) noexcept {
        const std::size_t k_out = count * Ch;
        line_type         ln    = line;
        for (std::size_t f = 0; f < frames; ++f) {
            const std::uint32_t w = ln.push(in + (f * Ch));
            value_type*         y = out + (f * k_out);
            for (std::size_t t = 0; t < count; ++t) {
                rest_frame(ln, taps[t], w, t, y, f);
            }
        }
        line.write = ln.write;
    }

    /// Frame by frame, some tap gliding.
    static void run_gliding(line_type& line, tap_type* taps, std::size_t count, const value_type* in, value_type* out,
                            std::size_t frames, std::uint32_t top) noexcept {
        const std::size_t k_out = count * Ch;
        line_type         ln    = line;
        for (std::size_t f = 0; f < frames; ++f) {
            const std::uint32_t w = ln.push(in + (f * Ch));
            value_type*         y = out + (f * k_out);
            for (std::size_t t = 0; t < count; ++t) {
                tap_type& tap = taps[t];
                if (tap.gliding == 0u) {
                    rest_frame(ln, tap, w, t, y, f);
                }
                else {
                    glide_frame(ln, tap, w, t, y, top, f);
                }
            }
        }
        line.write = ln.write;
    }

    /// Up to a chunk of frames written, then each tap's reads of them, tap by tap.
    static void run_chunk(line_type& ln, tap_type* taps, std::size_t count, const value_type* in, value_type* out,
                          std::size_t n, std::uint32_t top) noexcept {
        const std::size_t   k_out = count * Ch;
        const std::uint32_t first = ln.write;
        for (std::size_t f = 0; f < n; ++f) {
            ln.push(in + (f * Ch));
        }
        for (std::size_t t = 0; t < count; ++t) {
            tap_type&     tap = taps[t];
            std::uint32_t w   = first;
            for (std::size_t f = 0; f < n; ++f) {
                if (tap.gliding == 0u) {
                    rest_frame(ln, tap, w, t, out + (f * k_out), f);
                }
                else {
                    glide_frame(ln, tap, w, t, out + (f * k_out), top, f);
                }
                w = ln.after(w);
            }
        }
    }

    /// One call, as multitap.h's run: `by_tap` reads a chunk at a time, tap by tap, and else frame
    /// by frame. The design is taken up first, and `gliding` is the state's count of taps gliding.
    static void run(line_type& line, tap_type* taps, std::size_t count, std::uint32_t& gliding, const time_type* times,
                    std::uint32_t glide_frames, const words_type& glide, std::size_t chunk, bool by_tap,
                    const value_type* in, value_type* out, std::size_t frames) noexcept {
        const std::uint32_t top   = most(line, chunk);
        const std::size_t   k_out = count * Ch;
        const std::size_t   base  = g_base;
        gliding                   = take_design(taps, count, times, glide_frames, glide, top);
        if (by_tap) {
            line_type ln = line;
            for (std::size_t at = 0; at < frames; at += chunk) {
                const std::size_t n = frames - at < chunk ? frames - at : chunk;
                g_base              = base + at;
                run_chunk(ln, taps, count, in + (at * Ch), out + (at * k_out), n, top);
            }
            line.write = ln.write;
        }
        else if (gliding == 0u) {
            run_rest(line, taps, count, in, out, frames);
        }
        else {
            run_gliding(line, taps, count, in, out, frames, top);
        }
        g_base = base + frames;
    }
};


/// A multitap's design in fixed point: its spec, a truncated read's fractions dropped, and the
/// glide's one word. multitap_design's layout, the words 12 bytes: at most 61 taps in 512 bytes.
template <typename S, std::size_t Taps, cat::delay_read Read>
class fixed_multitap_design {
  public:
    using spec_type  = cat::multitap_spec<S, Taps>;
    using glide_type = cat::detail::glide_fixed_words;

    static constexpr std::uint32_t least_frames      = cat::line_least_frames<Read>(0);
    static constexpr std::uint32_t most_glide_frames = std::uint32_t{1} << 24u;
    static constexpr std::uint32_t most_frames       = 0x7FFFFFFFu - cat::delay_read_before<Read>; // H13

    /// multitap_design::from_spec in integers: a Q0.32 fraction is always on [0, 1).
    static cat::expected<fixed_multitap_design, cat::status> from_spec(const spec_type& spec) noexcept {
        if (spec.glide_frames > most_glide_frames || spec.longest_frames > most_frames) {
            return cat::unexpected(cat::status::out_of_range);
        }
        spec_type kept = spec;
        for (cat::tap_time<S>& t : kept.taps) {
            if constexpr (Read == cat::delay_read::truncated) {
                t.fraction = 0u;
            }
            if (t.frames < least_frames || t.frames > spec.longest_frames
                || (t.frames == spec.longest_frames && t.fraction > 0u)) {
                return cat::unexpected(cat::status::out_of_range);
            }
        }
        return fixed_multitap_design(kept, cat::detail::glide_for<S>(spec.glide_frames));
    }

    constexpr const spec_type& spec() const noexcept {
        return m_spec;
    }

    constexpr const glide_type& glide() const noexcept {
        return m_glide;
    }

  private:
    constexpr fixed_multitap_design(const spec_type& spec, const glide_type& glide) noexcept
    : m_spec(spec)
    , m_glide(glide) {}

    spec_type  m_spec{};
    glide_type m_glide{};
};


/// The sketch in the stage's shape: multitap<S, Ch, Taps, Read, Chunk> with the step as a policy
/// and the order a member, so that each read runs in both.
template <typename S, std::size_t Ch, std::size_t Taps, cat::delay_read Read, std::size_t Chunk, typename Step>
class fixed_multitap {
    using core = kernel<S, Ch, Read, Step>;

  public:
    using design_type = fixed_multitap_design<S, Taps, Read>;
    using value_type  = cat::storage_t<S>;
    using line_type   = cat::line<S, Ch>;
    using tap_type    = tap_state<S, Read>;

    struct state {
        line_type                  line;    ///< the backing's view and the frame written next
        std::array<tap_type, Taps> taps;    ///< each tap's
        std::uint32_t              gliding; ///< the taps gliding
    };

    explicit constexpr fixed_multitap(const design_type& design, bool by_tap) noexcept
    : m_design(design)
    , m_by_tap(by_tap) {}

    constexpr void set_design(const design_type& design) noexcept {
        m_design = design;
    }

    constexpr std::uint32_t line_frames() const noexcept {
        return cat::line_frames_for<Read>(m_design.spec().longest_frames + static_cast<std::uint32_t>(Chunk - 1u));
    }

    constexpr std::size_t backing_size() const noexcept {
        return line_type::values_for(line_frames());
    }

    void reset(state& st, cat::span<value_type> backing) const noexcept {
        st = state{};
        st.line.bind(backing, line_frames());
        core::rest(st.taps.data(), Taps, m_design.spec().taps.data(), core::most(st.line, Chunk));
    }

    std::size_t run(state& st, cat::span<const value_type> in, cat::span<value_type> out) const noexcept {
        const std::size_t frames = in.size() / Ch;
        core::run(st.line, st.taps.data(), Taps, st.gliding, m_design.spec().taps.data(), m_design.spec().glide_frames,
                  m_design.glide(), Chunk, m_by_tap, in.data(), out.data(), frames);
        return frames;
    }

  private:
    design_type m_design;
    bool        m_by_tap;
};


} // namespace mtf

#endif // MTF_KERNEL_H
