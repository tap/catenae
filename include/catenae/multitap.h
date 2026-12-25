/// @file multitap.h
/// @brief `multitap`: `Taps` reads of one line, each at a time of its design and each gliding to a
/// new one, its taps as channels.
///
/// The stage writes its input into one line, a backing the caller supplies, and reads it at `Taps`
/// times: a frame out is the frame each tap reads, tap by tap, so channel `t Ch + c` is tap t's
/// channel c, and a tap's gain and pan are a `mix` after it. Each tap's output is its input, late;
/// a tap at rest is `delay_line`'s read at its time, bit for bit. A design is the taps' times, the
/// longest time its states are bound for and a glide's length; a tap whose time in a new design is
/// not the one it rests at or glides to glides there from where its read point is, at the speed it
/// has, by the feedback delay's glide (a critically damped step on a signed Q32.32 point, its words
/// the design's of that change, ending under 2^-20 frames), and no other tap is touched; a glide of
/// 0 frames jumps the taps whose time is new. Every frame is in the line before a tap reads it, so a
/// truncated or linear tap's least time is 0 frames and a Hermite tap's 1. The stage reads frame by
/// frame, or for Hermite's in `float` and `double` tap by tap, `Chunk` frames at a time; the two
/// orders write the same values and the order is not contract, so the line is `Chunk - 1` frames
/// longer whatever the read. Every time is held to the line the state holds. In q15, q31 and Q4.27
/// a time's fraction counts 2^-32 frames, a read is summed exactly, rounded once and saturated, and
/// the designer and the glide work in integers alone.
///
/// A gliding tap bends its own pitch, down as its time grows and up as it shrinks, and a read
/// moving at speed s folds what the line holds above 0.5/s cycles a frame; one that lengthens a
/// time by more than `glide_frames` / 2.44 reads backward for part of it, and a glide stays
/// running, and costs as such, for 3.6 to 3.9 times `glide_frames`. A moving read's error is the
/// feedback delay's: 28.8, 68.9 and 110.9 dB on a tone of 0.01 cycles a frame for the three reads.
/// A new `glide_frames` in the middle of a tap's own glide can carry its point past the line, where
/// the tap reads at its least time until the point returns; in fixed point two such glides measured
/// come to rest 1.3 and 4.8 % sooner than in `double`. A fixed-point glide from rest is within 2e-6
/// frames, 2^-33 of `glide_frames` and 2^-32 of its jump of `double`'s. A time past the line the
/// state holds is read at its most. `mix` ramps coefficients, not a pan: a pan across two channels
/// through it dips 3.01 dB at its middle, and a host's new matrix on the equal-power path every 64
/// frames holds the dip to 0.012 dB. After 8 taps a `mix` to 2 channels adds 35.1 to 38.1
/// instructions a frame on a Cortex-M with `float` in hardware, where a sum inside would add 45.0
/// to 67.5, and 55.8 packets on Hexagon, against 13.0 to 16.1; its joint is the chain's workspace,
/// 2,308 bytes at 8 taps of one channel and 16,132 at 62, and its state 196 and 1,492. Every tap is
/// read every frame. A value that is not finite leaves the line after the tail, and two orders may
/// spell a NaN with different bits. The reads' limits at rest are `delay_line`'s.
///
/// | Contract   |                                                                                      |
/// |------------|--------------------------------------------------------------------------------------|
/// | Ports      | `port<S, Ch>` in, `port<S, Taps x Ch>` out, tap by tap                               |
/// | Ratio      | 1:1, not in place, input group 1                                                     |
/// | Configured | a `multitap_design<S, Taps, Read>`, by value: its spec and the glide's words         |
/// | Backing    | `line_frames_for<Read>(longest_frames + Chunk - 1) x Ch` values, one `line<S, Ch>`   |
/// | State      | the line, and each tap's read point, goal, speed, glide words and read               |
/// | Workspace  | none                                                                                 |
/// | Taps       | at most 62 in `float`, 30 in `double`, 61 in fixed point: 512 bytes of design        |
/// | Least      | 0 frames, 1 for Hermite; every time held to the line                                 |
/// | Glide      | the feedback delay's, each tap on the words of its own change; 0 jumps               |
/// | Latency    | nominal 0, not exact: each tap is late by its own time                               |
/// | Tail       | `longest_frames + delay_read_before<Read> + 1` frames, exact and practical; no residue |
/// | Formats    | float, double, q15, q31, Q4.27 (Q0.32 fractions, Q1.30 weights)                      |
/// | Limits     | a moving read's error, the fold, reading backward, the settling, the corner, `mix`'s |
/// |            | dip, non-finite input; in fixed point the glide against `double`'s                   |
///
/// It assumes that `in` and `out` do not overlap and that `set_design()` is called between calls of
/// `run`. Its requirements, @reqref{CAT-MULTITAP-001} to @reqref{CAT-MULTITAP-024}, are in
/// `requirements/multitap.sdoc`, its limits @reqref{CAT-MULTITAP-012} to @reqref{CAT-MULTITAP-018}
/// and @reqref{CAT-MULTITAP-022} to @reqref{CAT-MULTITAP-024}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_MULTITAP_H
#define CATENAE_MULTITAP_H

#include "catenae/compiler.h"
#include "catenae/detail/bits.h"
#include "catenae/detail/glide.h"
#include "catenae/line.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


/// A tap's time: whole frames and a fraction of a frame, in the stage's type; in q15, q31 and Q4.27
/// the fraction counts 2^-32 frames.
template <typename S>
struct tap_time {
    using fraction_type = detail::delay_fraction_t<S>; ///< the format, or Q0.32 in fixed point

    std::uint32_t frames   = 4800;             ///< its whole frames
    fraction_type fraction = fraction_type{0}; ///< its fraction of a frame, on [0, 1)
};


namespace detail {

    /// Taps 100 ms apart at a rate of 48 kHz, the first at 100 ms.
    template <typename S, std::size_t Taps>
    constexpr std::array<tap_time<S>, Taps> multitap_default_taps() noexcept {
        std::array<tap_time<S>, Taps> taps{};
        for (std::size_t t = 0; t < Taps; ++t) {
            taps[t].frames = static_cast<std::uint32_t>(4800u * (t + 1u));
        }
        return taps;
    }

    /// The most taps a design of the format holds in 512 bytes.
    template <typename S>
    inline constexpr std::size_t k_multitap_most = std::is_same<S, double>::value ? 30u
                                                   : k_glide_fixed<S>             ? 61u
                                                                                  : 62u;

    /// Whether a multitap is in the format.
    template <typename S>
    inline constexpr bool k_multitap_format =
        std::is_same<S, float>::value || std::is_same<S, double>::value || std::is_same<S, q15>::value
        || std::is_same<S, q31>::value || std::is_same<S, q4_27>::value;

} // namespace detail


/// What a multitap is designed from, in frames and in the stage's type. `multitap_spec<S, Taps>{}`
/// is `Taps` taps 100 ms apart at a rate of 48 kHz, its longest time the last, a new time reached at
/// once. A tap of a spec is set by assigning `spec.taps[t]`.
template <typename S, std::size_t Taps>
struct multitap_spec {
    std::array<tap_time<S>, Taps> taps = detail::multitap_default_taps<S, Taps>(); ///< each tap's time
    std::uint32_t longest_frames = static_cast<std::uint32_t>(4800u * Taps); ///< the longest its states are bound for
    std::uint32_t glide_frames   = 0;                                        ///< frames to come within 1 %; 0 jumps

    /// A copy with these `taps`.
    constexpr multitap_spec with_taps(const std::array<tap_time<S>, Taps>& value) const noexcept {
        return with(*this, &multitap_spec::taps, value);
    }

    /// A copy with these `longest_frames`.
    constexpr multitap_spec with_longest_frames(std::uint32_t value) const noexcept {
        return with(*this, &multitap_spec::longest_frames, value);
    }

    /// A copy with these `glide_frames`.
    constexpr multitap_spec with_glide_frames(std::uint32_t value) const noexcept {
        return with(*this, &multitap_spec::glide_frames, value);
    }
};


/// A multitap's design: its spec, a truncated read's fractions dropped, and the glide's words, made
/// by `from_spec()` in the stage's own type, in fixed point in integers alone. It holds nothing else,
/// so that it is at most 512 bytes at 62 taps in `float`, 30 in `double` and 61 in fixed point.
template <typename S, std::size_t Taps, delay_read Read>
class multitap_design {
    static_assert(detail::k_multitap_format<S>, "catenae: a multitap is in float, double, q15, q31 or Q4.27");
    static_assert(Taps >= 1, "catenae: a multitap has at least one tap");
    static_assert(Taps <= detail::k_multitap_most<S>,
                  "catenae: a multitap's design holds at most 62 taps in float, 30 in double and 61 in fixed point, so "
                  "that it is a configuration of at most 512 bytes");

    static constexpr bool k_fixed = detail::k_glide_fixed<S>;

  public:
    using spec_type     = multitap_spec<S, Taps>;      ///< what it is made from
    using fraction_type = detail::delay_fraction_t<S>; ///< the format, or Q0.32 in fixed point
    using glide_type    = detail::glide_t<S>;          ///< the glide's two words, or its one in fixed point

    /// The least whole time: every frame is in the line before a tap reads it.
    static constexpr std::uint32_t least_frames = line_least_frames<Read>(0);

    /// The longest a glide may be.
    static constexpr std::uint32_t most_glide_frames = std::uint32_t{1} << 24u;

    /// The longest `longest_frames`: what the Q32.32 read point holds, 2^31 - 1, less the read's
    /// `delay_read_before<Read>`.
    static constexpr std::uint32_t most_frames = 0x7FFFFFFFu - delay_read_before<Read>;

    /// The design of `spec`, or `invalid_argument` for a fraction outside [0, 1) or not a number,
    /// which no fixed-point fraction is, and `out_of_range` for a glide past 2^24 frames, a
    /// `longest_frames` past `most_frames`, or a time below the read's least or past `longest_frames`,
    /// a fraction at the longest among them; a truncated read's fraction is accepted and dropped.
    /// Outside the audio path.
    static expected<multitap_design, status> from_spec(const spec_type& spec) noexcept {
        if constexpr (!k_fixed) {
            for (const tap_time<S>& t : spec.taps) {
                if (!(t.fraction >= S{0} && t.fraction < S{1})) {
                    return unexpected(status::invalid_argument);
                }
            }
        }
        if (spec.glide_frames > most_glide_frames || spec.longest_frames > most_frames) {
            return unexpected(status::out_of_range);
        }
        spec_type kept = spec;
        for (tap_time<S>& t : kept.taps) {
            if constexpr (Read == delay_read::truncated) {
                t.fraction = fraction_type{0};
            }
            if (t.frames < least_frames || t.frames > spec.longest_frames
                || (t.frames == spec.longest_frames && t.fraction > fraction_type{0})) {
                return unexpected(status::out_of_range);
            }
        }
        return multitap_design(kept, detail::glide_for<S>(spec.glide_frames));
    }

    /// The spec it was made from, a truncated read's fractions dropped.
    constexpr const spec_type& spec() const noexcept {
        return m_spec;
    }

    /// Tap `t`'s time.
    constexpr const tap_time<S>& time(std::size_t t) const noexcept {
        return m_spec.taps[t];
    }

    /// The longest whole time its states are bound for.
    constexpr std::uint32_t longest_frames() const noexcept {
        return m_spec.longest_frames;
    }

    /// The frames a glide to one of its times takes to come within 1 % of the jump.
    constexpr std::uint32_t glide_frames() const noexcept {
        return m_spec.glide_frames;
    }

    /// The glide's words: its decay, 1 - 2a, and its pull, a^2; in fixed point a and the speed's scale.
    constexpr const glide_type& glide() const noexcept {
        return m_glide;
    }

  private:
    constexpr multitap_design(const spec_type& spec, const glide_type& glide) noexcept
    : m_spec(spec)
    , m_glide(glide) {}

    spec_type  m_spec{};
    glide_type m_glide{};
};


/// `Taps` reads of one `port<S, Ch>` line, each at a time of its design and each gliding to a new
/// one, its line in a backing the caller supplies; a frame out is the taps' frames, tap by tap.
template <typename S, std::size_t Ch, std::size_t Taps, delay_read Read = delay_read::hermite, std::size_t Chunk = 64>
class multitap : public one_to_one {
    static_assert(detail::k_multitap_format<S>, "catenae: a multitap is in float, double, q15, q31 or Q4.27");
    static_assert(Ch >= 1, "catenae: a multitap has at least one channel");
    static_assert(Taps >= 1, "catenae: a multitap has at least one tap");
    static_assert(Chunk >= 1 && Chunk <= 65536, "catenae: a multitap's chunk is 1 to 65536 frames");

  public:
    using input_port    = port<S, Ch>;                    ///< what it reads
    using output_port   = port<S, Taps * Ch>;             ///< what it writes: tap by tap
    using design_type   = multitap_design<S, Taps, Read>; ///< what configures it
    using value_type    = storage_t<S>;                   ///< a sample's word
    using backing_value = value_type;                     ///< the line's values
    using read_type     = delay_line_read<S, Read>;       ///< a read's frames and weights
    using workspace     = no_workspace;                   ///< nothing
    using line_type     = line<S, Ch>;                    ///< the line it keeps
    using fraction_type = detail::delay_fraction_t<S>;    ///< the format, or Q0.32 in fixed point
    using speed_type    = detail::glide_speed_t<S>;       ///< a glide's speed: the format, or a scaled word
    using glide_type    = detail::glide_t<S>;             ///< a glide's words

    static constexpr bool  is_in_place       = false;
    static constexpr bool  has_exact_latency = false; ///< each tap is late by its own time
    static constexpr ratio exact_latency{0, 1};

    /// The frames a tap's read stands behind the newest frame held, at most: a chunk's first
    /// frame, read when its last has been written.
    static constexpr std::int32_t behind = -static_cast<std::int32_t>(Chunk - 1u);

    /// One tap's read point and its glide.
    struct tap_state {
        std::int64_t  position; ///< the read point, Q32.32
        std::int64_t  goal;     ///< the time it glides to, Q32.32
        speed_type    speed;    ///< frames a frame; in fixed point with 32 + `glide.sigma` bits of fraction
        glide_type    glide;    ///< its glide's words: the design's that gave it its time
        std::uint32_t gliding;  ///< 1 while the read point moves
        read_type     target;   ///< the time it rests at or glides to, and its weights
    };

    /// The line, each tap's, and the count of taps gliding.
    struct state {
        line_type                   line;    ///< the backing's view and the frame written next; null until reset
        std::array<tap_state, Taps> taps;    ///< each tap's
        std::uint32_t               gliding; ///< the taps gliding
    };

    /// A multitap of `design`.
    explicit constexpr multitap(const design_type& design) noexcept
    : m_design(design) {}

    /// The stage of the design `design_type::from_spec(spec)` makes, or the designer's status.
    /// Outside the audio path.
    static expected<multitap, status> from_spec(const multitap_spec<S, Taps>& spec) noexcept {
        return made<multitap>(design_type::from_spec(spec));
    }

    /// Its design.
    constexpr const design_type& design() const noexcept {
        return m_design;
    }

    /// Replaces its design: a tap whose time is new glides to it from the next call.
    constexpr void set_design(const design_type& design) noexcept {
        m_design = design;
    }

    /// Nominal: 0. Each tap's channels are late by that tap's time.
    stage_latency latency() const noexcept {
        return {0.0f, 0.0f};
    }

    /// Every read the line holds: the longest time, `delay_read_before<Read>` and the frame written.
    std::size_t tail_frames() const noexcept {
        return static_cast<std::size_t>(m_design.longest_frames()) + delay_read_before<Read> + 1u;
    }

    /// The exact tail.
    std::size_t practical_tail_frames() const noexcept {
        return tail_frames();
    }

    /// None: it has no feedback.
    float flush_residue() const noexcept {
        return 0.0f;
    }

    /// The frames one state's line holds: the longest time's and a chunk's less one.
    constexpr std::uint32_t line_frames() const noexcept {
        return line_frames_for<Read>(m_design.longest_frames() + static_cast<std::uint32_t>(Chunk - 1u));
    }

    /// The values one state's line holds.
    constexpr std::size_t backing_size() const noexcept {
        return line_type::values_for(line_frames());
    }

    /// The longest whole time a tap of `st` is held to: its line's, not a design's.
    static std::uint32_t most(const state& st) noexcept {
        return line_most_frames<Read>(st.line.length, behind);
    }

    /// Binds `backing`, empties it, and brings every tap to rest at the design's time.
    void reset(state& st, span<value_type> backing) const noexcept {
        st = state{};
        st.line.bind(backing, line_frames());
        const std::uint32_t top = most(st);
        for (std::size_t t = 0; t < Taps; ++t) {
            const tap_time<S> at = held_time(m_design.time(t), top);
            st.taps[t].target    = delay_weights<S, Read>(at.frames, at.fraction);
            st.taps[t].position  = detail::glide_point_of<S>(at.frames, at.fraction);
            st.taps[t].goal      = st.taps[t].position;
        }
    }

    /// Each frame is written into the line, and each tap reads it at its time.
    std::size_t run(state& st, workspace&, span<const value_type> in, span<value_type> out) const noexcept {
        const std::size_t frames = in.size() / Ch;
        check_audit(out.size() >= frames * k_out, check::index_out_of_range);
        take_design(st);
        const std::uint32_t top = most(st);
        if constexpr (k_by_tap) {
            // One copy of the line for the call: a second for each chunk, which the sketch kept,
            // counts no less here on any key (docs/design/taps.md 3.6).
            line_type ln = st.line;
            for (std::size_t at = 0; at < frames; at += Chunk) {
                const std::size_t n = frames - at < Chunk ? frames - at : Chunk;
                run_chunk(st, ln, in.data() + (at * Ch), out.data() + (at * k_out), n, top);
            }
            st.line.write = ln.write;
        }
        else if (st.gliding == 0u) {
            run_rest(st, in.data(), out.data(), frames);
        }
        else {
            run_gliding(st, in.data(), out.data(), frames, top);
        }
        return frames;
    }

  private:
    static constexpr std::size_t   k_out    = Taps * Ch;
    static constexpr bool          k_fixed  = detail::k_glide_fixed<S>;
    static constexpr bool          k_by_tap = Read == delay_read::hermite && !k_fixed;
    static constexpr std::uint32_t k_least  = line_least_frames<Read>(0);

    /// The read at `whole` frames and a fraction, held to the least time and the line's most.
    static CATENAE_ALWAYS_INLINE read_type held(std::int64_t whole, fraction_type fraction,
                                                std::uint32_t top) noexcept {
        if (whole < std::int64_t{k_least}) {
            return delay_weights<S, Read>(k_least, fraction_type{0});
        }
        if (whole >= std::int64_t{top}) {
            return delay_weights<S, Read>(top, fraction_type{0});
        }
        return delay_weights<S, Read>(static_cast<std::uint32_t>(whole), fraction);
    }

    /// A design's time held to the least time and the line's most, where a fraction is dropped.
    static tap_time<S> held_time(const tap_time<S>& t, std::uint32_t top) noexcept {
        if (t.frames < k_least) {
            return {k_least, fraction_type{0}};
        }
        if (t.frames >= top) {
            return {top, fraction_type{0}};
        }
        return {t.frames, t.fraction > fraction_type{0} ? t.fraction : fraction_type{0}};
    }

    /// The design's glide words to a tap, in fixed point its speed first taken from its own words' scale
    /// to theirs. The two of a float glide a member at a time: copied as a struct they cost the
    /// truncated read's loop, inlined beside this, an instruction a tap on the Cortex-M4F and M33.
    void take_glide(tap_state& tap) const noexcept {
        const glide_type& g = m_design.glide();
        if constexpr (k_fixed) {
            tap.speed = detail::glide_speed_at(tap.speed, tap.glide.sigma, g.sigma);
            tap.glide = g;
        }
        else {
            tap.glide.decay = g.decay;
            tap.glide.pull  = g.pull;
        }
    }

    /// At the top of a call: a tap whose time is new takes the design's glide and starts from where
    /// it is at the speed it has, which in fixed point it takes to the design's scale, or jumps where
    /// the design's glide is 0; no other tap is touched.
    void take_design(state& st) const noexcept {
        const std::uint32_t top     = most(st);
        std::uint32_t       gliding = 0u;
        for (std::size_t t = 0; t < Taps; ++t) {
            tap_state&        tap  = st.taps[t];
            const tap_time<S> next = held_time(m_design.time(t), top);
            if (next.frames != tap.target.frames || !detail::same_bits(next.fraction, tap.target.fraction)) {
                tap.target = delay_weights<S, Read>(next.frames, next.fraction);
                tap.goal   = detail::glide_point_of<S>(next.frames, next.fraction);
                if (m_design.glide_frames() == 0u) {
                    tap.position = tap.goal;
                    tap.speed    = speed_type{0};
                    tap.gliding  = 0u;
                }
                else {
                    take_glide(tap);
                    tap.gliding = 1u;
                }
            }
            gliding += tap.gliding;
        }
        st.gliding = gliding;
    }

    /// What tap `t` reads, its time counted back from frame `w`, into the frame at `y`.
    static CATENAE_ALWAYS_INLINE void emit(const line_type& ln, const read_type& r, std::uint32_t w, std::size_t t,
                                           value_type* y) noexcept {
        for (std::size_t c = 0; c < Ch; ++c) {
            y[(t * Ch) + c] = ln.read(r, w, c);
        }
    }

    /// A gliding tap's frame: its read at its point, held to the line, then its step.
    static CATENAE_ALWAYS_INLINE void glide_frame(const line_type& ln, tap_state& tap, std::uint32_t w, std::size_t t,
                                                  value_type* y, std::uint32_t top) noexcept {
        const std::int64_t whole = shift_right(tap.position, 32);
        if constexpr (k_fixed) {
            emit(ln, held(whole, detail::glide_low(tap.position), top), w, t, y);
            detail::glide_step_fixed(tap.position, tap.speed, tap.gliding, tap.goal,
                                     detail::glide_error(tap.position, tap.goal), tap.glide);
        }
        else {
            const S q = static_cast<S>(detail::glide_low(tap.position));
            emit(ln, held(whole, q * detail::k_glide_two_m32<S>, top), w, t, y);
            const std::int64_t goal_whole    = shift_right(tap.goal, 32);
            const S            goal_fraction = static_cast<S>(detail::glide_low(tap.goal));
            detail::glide_step(tap.position, tap.speed, tap.gliding, tap.goal,
                               static_cast<S>(whole - goal_whole) + ((q - goal_fraction) * detail::k_glide_two_m32<S>),
                               tap.glide.decay, tap.glide.pull);
        }
    }

    // Each kernel works on a copy of the line and `write` is stored back, so a value it writes
    // cannot then be the line's length or its pointer. The two frame by frame make their own; the
    // one tap by tap is given `run`'s.

    /// Frame by frame, every tap at rest.
    static void run_rest(state& st, const value_type* in, value_type* out, std::size_t frames) noexcept {
        line_type ln = st.line;
        for (std::size_t f = 0; f < frames; ++f) {
            const std::uint32_t w = ln.push(in + (f * Ch));
            value_type*         y = out + (f * k_out);
            for (std::size_t t = 0; t < Taps; ++t) {
                emit(ln, st.taps[t].target, w, t, y);
            }
        }
        st.line.write = ln.write;
    }

    /// Frame by frame, some tap gliding.
    static void run_gliding(state& st, const value_type* in, value_type* out, std::size_t frames,
                            std::uint32_t top) noexcept {
        line_type ln = st.line;
        for (std::size_t f = 0; f < frames; ++f) {
            const std::uint32_t w = ln.push(in + (f * Ch));
            value_type*         y = out + (f * k_out);
            for (std::size_t t = 0; t < Taps; ++t) {
                tap_state& tap = st.taps[t];
                if (tap.gliding == 0u) {
                    emit(ln, tap.target, w, t, y);
                }
                else {
                    glide_frame(ln, tap, w, t, y, top);
                }
            }
        }
        st.line.write = ln.write;
    }

    /// Up to `Chunk` frames written, then each tap's reads of them, tap by tap.
    static void run_chunk(state& st, line_type& ln, const value_type* in, value_type* out, std::size_t n,
                          std::uint32_t top) noexcept {
        const std::uint32_t first = ln.write;
        for (std::size_t f = 0; f < n; ++f) {
            ln.push(in + (f * Ch));
        }
        for (std::size_t t = 0; t < Taps; ++t) {
            tap_state&    tap = st.taps[t];
            std::uint32_t w   = first;
            if (tap.gliding == 0u) {
                const read_type r = tap.target;
                for (std::size_t f = 0; f < n; ++f) {
                    emit(ln, r, w, t, out + (f * k_out));
                    w = ln.after(w);
                }
            }
            else {
                for (std::size_t f = 0; f < n; ++f) {
                    if (tap.gliding == 0u) {
                        emit(ln, tap.target, w, t, out + (f * k_out));
                    }
                    else {
                        glide_frame(ln, tap, w, t, out + (f * k_out), top);
                    }
                    w = ln.after(w);
                }
            }
        }
    }

    design_type m_design;
};


template <typename S, std::size_t Ch, std::size_t Taps, delay_read Read, std::size_t Chunk>
struct is_stage<multitap<S, Ch, Taps, Read, Chunk>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_MULTITAP_H
