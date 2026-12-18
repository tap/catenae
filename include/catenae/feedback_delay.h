/// @file feedback_delay.h
/// @brief `feedback_delay`: a delay whose repeats return through a stage the caller names, its line
/// in storage the caller supplies, and whose read point glides to a new time, so that the pitch of
/// its repeats bends as a tape loop's does.
///
/// A call runs a chunk of at most `Chunk` frames at a time: each frame reads the line at its read
/// point into the workspace, as `delay_line` reads (truncated, linear or Hermite, by its weights);
/// the loop stage runs over the chunk's reads; then each frame writes its input plus the feedback
/// times the loop's output into the line, and outputs c(x) times its input plus c(1 - x) times its
/// read, x the mix and c an equal-power gain, (1 - u)(1 + u r(u)), u = x^2, r the committed fit of
/// `detail/feedback_delay_tables.h`, so that c(0) = 1 and c(1) = 0 exactly. The line is read before
/// it is written, so the least time is `Chunk` frames, `Chunk + 1` for Hermite, and the line holds
/// `longest_frames` and the read's span (0, 1 or 2) frames of `Ch`. A new time is glided to: the
/// read point P and its speed v step as P' = P + v, v' = (1 - 2a) v - a^2 (P - T), a double pole
/// at 1 - a, a = 1 - exp(-6.6384 / `glide_frames`), its words rounded so the poles stay real; P is
/// a signed Q32.32 word, each step rounded away from zero, and a glide ends on the frame where its
/// error and its speed are both under 2^-20 frames. A glide reaches 1 % of its jump on frame
/// `glide_frames + 1`; one of 0 jumps, a glide running included; a new time set while a glide runs
/// is glided to from where P is, at the speed it has. A new feedback or mix ramps linearly over
/// `ramp_frames`, its goal exact on the last frame. With `feedback_delay_control::frames` the time
/// is a control of `unit::frames` a frame, every channel's, the read point itself: no glide, held
/// to the least time and the longest, a value not a number the least; `run_held` reads at the last
/// value given, or the design's time before any. Its latency is nominal 0, the input's; its tail a
/// bound for any loop stage of gain at most 1, `(longest + 1 + loop's tail)(repeats + 1) + span`,
/// the repeats those that take 1/(1 - |feedback|) to 1e-6, and its practical tail the same without
/// the loop's tail; its residue is 1e-6.
///
/// Reading toward a shorter time bends the pitch up and toward a longer one down, a glide's speed
/// at most K jump / `glide_frames`, K 2.4421 from 4,800 frames; a lengthening glide of at least 100
/// frames and 2.443 times its jump never reads backward. A read moving at speed s folds what the
/// line holds above 0.5/s cycles a sample. The practical tail is outlasted by a loop stage's
/// latency and memory, and by a negative or a small feedback below 1,000 frames over the default
/// loop; a loop stage whose gain passes 1 has no tail the card states. A loop stage's latency adds
/// to each repeat's period. A value that is not finite stays in the line until a reset, at any mix
/// and any feedback. Without flush-to-zero the default loop's state settles on a subnormal. A
/// `float` time resolves to its ulp, 2^-7 frames from 2^16 frames; a `float` glide's settling time
/// moves by up to `glide_frames` times 2.3e-9 of itself. Fixed point is a later part.
///
/// | Contract   |                                                                                       |
/// |------------|---------------------------------------------------------------------------------------|
/// | Ports      | `port<S, Ch>` in and out; `frames`: a control of `unit::frames` after `out`           |
/// | Ratio      | 1:1, in place, input group 1                                                          |
/// | Configured | a `feedback_delay_design<S, Read, Chunk>` and the loop stage, by value                |
/// | Loop       | `port<S, Ch>` in and out, 1:1, frame-synchronous; no control, key or backing          |
/// | Backing    | `(longest_frames + span) x Ch` values, frame-interleaved, circular; reset to zeros    |
/// | State      | the line's view, the read point and its glide, the ramps, the last control, the loop's |
/// | Workspace  | a chunk's reads and the loop's output over them, and the loop's own                   |
/// | Least      | `Chunk` frames, `Chunk + 1` for Hermite                                               |
/// | Glide      | critically damped, 1 % on frame `glide_frames + 1`; Q32.32, ending under 2^-20 frames |
/// | Mix        | c(x) in and c(1 - x) repeats, at equal power within 3.6e-7 in `float`                 |
/// | Latency    | nominal 0, not exact                                                                  |
/// | Tail       | a bound over any loop stage of gain at most 1; practical without the loop's; 1e-6     |
/// | Formats    | float, double                                                                         |
/// | Limits     | the pitch, the fold, the tails, non-finite input, subnormals, a float time and glide  |
///
/// It assumes that `in` and `out` are one buffer or do not overlap, that `set_design()` is called
/// between calls of `run`, that a design's `longest_frames` is the one its states were bound with,
/// and that the loop stage's gain is at most 1 where its tail is read. Its requirements,
/// @reqref{CAT-FEEDBACK-DELAY-001} to @reqref{CAT-FEEDBACK-DELAY-024}, are in
/// `requirements/feedback_delay.sdoc`, its limits @reqref{CAT-FEEDBACK-DELAY-017} to
/// @reqref{CAT-FEEDBACK-DELAY-024}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_FEEDBACK_DELAY_H
#define CATENAE_FEEDBACK_DELAY_H

#include "catenae/compiler.h"
#include "catenae/dc_blocker.h"
#include "catenae/delay_line.h"
#include "catenae/detail/bits.h"
#include "catenae/detail/feedback_delay_tables.h"
#include "catenae/generator_traits.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


/// Whether a feedback delay's time is its design's, glided to, or a control's every frame.
enum class feedback_delay_control : std::uint8_t {
    none,   ///< the design's time, glided to
    frames, ///< a control of `unit::frames` a frame, the read point itself
};


namespace detail {

    /// The frames a read takes past its whole time toward the past: the line holds the longest time
    /// and this.
    template <delay_read Read>
    inline constexpr std::uint32_t k_feedback_span = Read == delay_read::truncated ? 0u
                                                     : Read == delay_read::linear  ? 1u
                                                                                   : 2u;

    /// The least whole time: a chunk's reads are taken before any of its frames is written.
    template <delay_read Read, std::size_t Chunk>
    inline constexpr std::uint32_t k_feedback_least =
        static_cast<std::uint32_t>(Chunk) + (Read == delay_read::hermite ? 1u : 0u);

    /// A glide's two words: its decay, 1 - 2a, and its pull, a^2, rounded so the poles stay real.
    template <typename S>
    struct feedback_delay_glide {
        S decay; ///< 1 - 2a
        S pull;  ///< a^2, at most (1 - decay)^2 / 4
    };

    /// The glide of `glide_frames` in `float` or `double`, its exponential the format's: a = 1 -
    /// exp(-6.6384 / `glide_frames`), the decay rounded once and the pull rounded toward zero until
    /// (1 - decay)^2 - 4 pull, taken exactly, is not negative; zeros for 0, which jumps.
    feedback_delay_glide<float>  feedback_delay_glide_of(std::uint32_t glide_frames, float) noexcept;
    feedback_delay_glide<double> feedback_delay_glide_of(std::uint32_t glide_frames, double) noexcept;

    /// ceil(log(1e-6 (1 - |feedback|)) / log |feedback|), in the format, 0 for a feedback of 0, the
    /// largest count where it passes one.
    std::uint64_t feedback_delay_repeats(float feedback) noexcept;
    std::uint64_t feedback_delay_repeats(double feedback) noexcept;

    /// The fit's rows in the format.
    template <typename S>
    constexpr const auto& feedback_mix_rows() noexcept {
        if constexpr (std::is_same<S, float>::value) {
            return k_mix_quotient_f32;
        }
        else {
            return k_mix_quotient_f64;
        }
    }

    /// The equal-power gain c(x) = (1 - u)(1 + u r(u)), u = x^2: 1 at 0 and 0 at 1 exactly.
    template <typename S>
    CATENAE_ALWAYS_INLINE constexpr S feedback_mix_gain(S x) noexcept {
        const auto&    r = feedback_mix_rows<S>();
        constexpr auto n = std::tuple_size<std::remove_reference_t<decltype(r)>>::value;
        const S        u = x * x;
        S              q = r[n - 1];
        for (std::size_t k = n - 1; k-- > 0;) {
            q = (q * u) + r[k];
        }
        return (S{1} - u) * ((u * q) + S{1});
    }

    /// `a * b + c` of sizes, or the largest `std::size_t` where it passes it.
    constexpr std::size_t feedback_saturated(std::uint64_t a, std::uint64_t b, std::uint64_t c) noexcept {
        constexpr std::uint64_t most = SIZE_MAX;
        if (a != 0u && b > (most - c) / a) {
            return SIZE_MAX;
        }
        return narrow<std::size_t>((a * b) + c);
    }

    /// What a loop stage is: a stage, a generator, or neither (which the feedback delay refuses).
    enum class feedback_loop_kind : std::uint8_t {
        stage,
        generator,
        neither,
    };

    template <typename L>
    inline constexpr feedback_loop_kind k_feedback_loop_kind =
        is_generator<L>::value ? feedback_loop_kind::generator
                               : (is_stage<L>::value ? feedback_loop_kind::stage : feedback_loop_kind::neither);

    /// The checks of a loop stage, each its own message; only a stage's traits are read.
    template <typename S, std::size_t Ch, typename L, feedback_loop_kind = k_feedback_loop_kind<L>>
    struct feedback_loop_check {
        static_assert(k_feedback_loop_kind<L> != feedback_loop_kind::generator,
                      "catenae: a feedback delay's loop stage is a stage, not a generator: it runs over what the "
                      "line reads");
        static_assert(k_feedback_loop_kind<L> != feedback_loop_kind::neither,
                      "catenae: a feedback delay's loop stage is a stage over port<S, Ch>");
        using type = void;
    };

    template <typename S, std::size_t Ch, typename L>
    struct feedback_loop_check<S, Ch, L, feedback_loop_kind::stage> {
        using traits = stage_traits<L>;
        static_assert(std::is_same<typename traits::input_port, port<S, Ch>>::value,
                      "catenae: a feedback delay's loop stage reads the feedback delay's port, port<S, Ch>");
        static_assert(std::is_same<typename traits::output_port, port<S, Ch>>::value,
                      "catenae: a feedback delay's loop stage writes the feedback delay's port, port<S, Ch>");
        static_assert(traits::rate_ratio.up == 1 && traits::rate_ratio.down == 1,
                      "catenae: a feedback delay's loop stage is 1:1, so that every frame read is written back");
        static_assert(traits::is_frame_synchronous,
                      "catenae: a feedback delay's loop stage is frame-synchronous, so that a chunk's reads come "
                      "back in the same chunk");
        static_assert(!traits::has_key, "catenae: a feedback delay's loop stage takes no key");
        static_assert(!traits::has_backing, "catenae: a feedback delay's loop stage takes no backing");
        static_assert(!traits::has_controls, "catenae: a feedback delay's loop stage takes no control");
        using type = void;
    };

    /// The state and workspace a loop stage adds: none where it is not a stage, which the check
    /// refuses, so that its message prints alone.
    template <typename L, bool = k_feedback_loop_kind<L> == feedback_loop_kind::stage>
    struct feedback_loop_parts {
        struct state {};                ///< nothing
        using workspace = no_workspace; ///< nothing

        static constexpr std::size_t tail(const L&) noexcept {
            return 0;
        }
    };

    template <typename L>
    struct feedback_loop_parts<L, true> {
        using state     = typename stage_traits<L>::state;     ///< the loop stage's
        using workspace = typename stage_traits<L>::workspace; ///< the loop stage's

        static std::size_t tail(const L& loop) noexcept {
            return loop.tail_frames();
        }
    };

    /// The time control's entries, or none.
    template <typename S, feedback_delay_control Control>
    struct feedback_delay_base : one_to_one {};

    template <typename S>
    struct feedback_delay_base<S, feedback_delay_control::frames> : one_to_one {
        using controls = control_list<control_port_for<S, unit::frames>>; ///< its time, in frames
    };

} // namespace detail


/// What a feedback delay is designed from, in frames and in the stage's type.
/// `feedback_delay_spec<S>{}` is an echo of 250 ms in a line of one second at a rate of 48 kHz, its
/// repeats at a half and its mix equal, a new time or value reached at once.
template <typename S>
struct feedback_delay_spec {
    std::uint32_t frames         = 12000;               ///< the time's whole frames
    S             fraction       = S{0};                ///< its fraction of a frame, on [0, 1); 0 at the longest
    std::uint32_t longest_frames = 48000;               ///< the longest whole time its states are bound for
    std::uint32_t glide_frames   = 0;                   ///< frames to come within 1 % of a new time; 0 jumps
    S             feedback       = static_cast<S>(0.5); ///< the repeats' gain, on (-1, 1)
    S             mix            = static_cast<S>(0.5); ///< 0, the input, to 1, the repeats, at equal power
    std::uint32_t ramp_frames    = 0;                   ///< frames the feedback and mix take to a new value; 0 jumps

    /// A copy with these `frames`.
    constexpr feedback_delay_spec with_frames(std::uint32_t value) const noexcept {
        return with(*this, &feedback_delay_spec::frames, value);
    }

    /// A copy with this `fraction`.
    constexpr feedback_delay_spec with_fraction(S value) const noexcept {
        return with(*this, &feedback_delay_spec::fraction, value);
    }

    /// A copy with these `longest_frames`.
    constexpr feedback_delay_spec with_longest_frames(std::uint32_t value) const noexcept {
        return with(*this, &feedback_delay_spec::longest_frames, value);
    }

    /// A copy with these `glide_frames`.
    constexpr feedback_delay_spec with_glide_frames(std::uint32_t value) const noexcept {
        return with(*this, &feedback_delay_spec::glide_frames, value);
    }

    /// A copy with this `feedback`.
    constexpr feedback_delay_spec with_feedback(S value) const noexcept {
        return with(*this, &feedback_delay_spec::feedback, value);
    }

    /// A copy with this `mix`.
    constexpr feedback_delay_spec with_mix(S value) const noexcept {
        return with(*this, &feedback_delay_spec::mix, value);
    }

    /// A copy with these `ramp_frames`.
    constexpr feedback_delay_spec with_ramp_frames(std::uint32_t value) const noexcept {
        return with(*this, &feedback_delay_spec::ramp_frames, value);
    }
};


/// A feedback delay's design: its read, its glide, its feedback and mix and their ramp, and its
/// repeats, made by `from_spec()` in the stage's own type.
template <typename S, delay_read Read, std::size_t Chunk>
class feedback_delay_design {
    static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value,
                  "catenae: a feedback delay is in float or double");
    static_assert(Chunk >= 1, "catenae: a feedback delay's chunk is at least one frame");

  public:
    using read_type = delay_line_read<S, Read>; ///< a read's frames and weights

    /// The read's span: the frames it takes past its whole time toward the past.
    static constexpr std::uint32_t span = detail::k_feedback_span<Read>;

    /// The least whole time.
    static constexpr std::uint32_t least_frames = detail::k_feedback_least<Read, Chunk>;

    /// The longest a glide or a ramp may be.
    static constexpr std::uint32_t most_ramp_frames = std::uint32_t{1} << 24u;

    /// The design of `spec`, or `invalid_argument` for a fraction outside [0, 1), a feedback outside
    /// (-1, 1) or a mix outside [0, 1], or one not a number, and `out_of_range` for a glide or ramp
    /// past 2^24 frames, a `longest_frames` past 2^31 - 1 less the span, or a time below the least
    /// or past `longest_frames`, its fraction counted (a truncated read drops it). Outside the
    /// audio path.
    static expected<feedback_delay_design, status> from_spec(const feedback_delay_spec<S>& spec) noexcept {
        if (!(spec.fraction >= S{0} && spec.fraction < S{1}) || !(spec.feedback > S{-1} && spec.feedback < S{1})
            || !(spec.mix >= S{0} && spec.mix <= S{1})) {
            return unexpected(status::invalid_argument);
        }
        if (spec.glide_frames > most_ramp_frames || spec.ramp_frames > most_ramp_frames
            || spec.longest_frames > 0x7FFFFFFFu - span) {
            return unexpected(status::out_of_range);
        }
        const S f = Read == delay_read::truncated ? S{0} : spec.fraction;
        if (spec.frames < least_frames || spec.frames > spec.longest_frames
            || (spec.frames == spec.longest_frames && f > S{0})) {
            return unexpected(status::out_of_range);
        }
        const std::uint64_t repeats = detail::feedback_delay_repeats(spec.feedback);
        return feedback_delay_design(spec, detail::delay_float_weights<S, Read>(spec.frames, f),
                                     detail::feedback_delay_glide_of(spec.glide_frames, S{}), repeats);
    }

    /// The spec it was made from.
    constexpr const feedback_delay_spec<S>& spec() const noexcept {
        return m_spec;
    }

    /// Its read: the time's frames, its fraction (0 for a truncated read) and the weights.
    constexpr const read_type& read() const noexcept {
        return m_read;
    }

    /// The time, its whole frames and fraction, in the format: a controlled stage's rest.
    constexpr S time() const noexcept {
        return static_cast<S>(m_read.frames) + m_read.fraction;
    }

    /// The longest whole time its states are bound for.
    constexpr std::uint32_t longest_frames() const noexcept {
        return m_spec.longest_frames;
    }

    /// The frames a glide takes to come within 1 % of a jump.
    constexpr std::uint32_t glide_frames() const noexcept {
        return m_spec.glide_frames;
    }

    /// The glide's decay, 1 - 2a.
    constexpr S decay() const noexcept {
        return m_glide.decay;
    }

    /// The glide's pull, a^2, rounded so the poles stay real.
    constexpr S pull() const noexcept {
        return m_glide.pull;
    }

    /// The repeats' gain.
    constexpr S feedback() const noexcept {
        return m_spec.feedback;
    }

    /// The mix, 0 the input to 1 the repeats.
    constexpr S mix() const noexcept {
        return m_spec.mix;
    }

    /// The input's gain at rest, c(mix).
    constexpr S dry() const noexcept {
        return m_dry;
    }

    /// The repeats' gain at rest, c(1 - mix).
    constexpr S wet() const noexcept {
        return m_wet;
    }

    /// The frames the feedback and the mix take to a new value.
    constexpr std::uint32_t ramp_frames() const noexcept {
        return m_spec.ramp_frames;
    }

    /// 1 / `ramp_frames()`, or 0 where it is 0.
    constexpr S inverse_ramp() const noexcept {
        return m_inverse;
    }

    /// The periods a repeat takes from the line's largest level, 1/(1 - |feedback|), to 1e-6.
    constexpr std::uint64_t repeats() const noexcept {
        return m_repeats;
    }

    /// `(longest + 1)(repeats + 1) + span`, or the largest `std::size_t` where it passes it.
    constexpr std::size_t practical_tail_frames() const noexcept {
        return detail::feedback_saturated(std::uint64_t{m_spec.longest_frames} + 1u, periods(), span);
    }

    /// The repeats and one, or the largest count.
    constexpr std::uint64_t periods() const noexcept {
        return m_repeats == UINT64_MAX ? UINT64_MAX : m_repeats + 1u;
    }

  private:
    feedback_delay_design(const feedback_delay_spec<S>& spec, const read_type& read,
                          const detail::feedback_delay_glide<S>& glide, std::uint64_t repeats) noexcept
    : m_spec(spec)
    , m_read(read)
    , m_glide(glide)
    , m_dry(detail::feedback_mix_gain(spec.mix))
    , m_wet(detail::feedback_mix_gain(S{1} - spec.mix))
    , m_inverse(spec.ramp_frames == 0u ? S{0} : S{1} / static_cast<S>(spec.ramp_frames))
    , m_repeats(repeats) {}

    feedback_delay_spec<S>          m_spec{};
    read_type                       m_read{};
    detail::feedback_delay_glide<S> m_glide{};
    S                               m_dry{};
    S                               m_wet{};
    S                               m_inverse{};
    std::uint64_t                   m_repeats{};
};


/// A `port<S, Ch>` whose read of its line returns through `Loop` into it, its line in a backing the
/// caller supplies, its time glided to or, with `feedback_delay_control::frames`, a control's.
template <typename S, std::size_t Ch, delay_read Read = delay_read::hermite, typename Loop = dc_blocker<S, Ch>,
          std::size_t Chunk = 32, feedback_delay_control Control = feedback_delay_control::none>
class feedback_delay : public detail::feedback_delay_base<S, Control> {
    static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value,
                  "catenae: a feedback delay is in float or double");
    static_assert(Ch >= 1, "catenae: a feedback delay has at least one channel");
    static_assert(Chunk >= 1, "catenae: a feedback delay's chunk is at least one frame");
    using checked    = typename detail::feedback_loop_check<S, Ch, Loop>::type;
    using loop_parts = detail::feedback_loop_parts<Loop>;

    static constexpr bool          k_controlled = Control == feedback_delay_control::frames;
    static constexpr std::uint32_t k_span       = detail::k_feedback_span<Read>;
    static constexpr std::uint32_t k_least      = detail::k_feedback_least<Read, Chunk>;
    static constexpr std::size_t   k_taps       = detail::k_delay_taps<Read>;

  public:
    using input_port    = port<S, Ch>;                                  ///< what it reads
    using output_port   = port<S, Ch>;                                  ///< what it writes
    using design_type   = feedback_delay_design<S, Read, Chunk>;        ///< what configures it
    using loop_type     = Loop;                                         ///< what its repeats pass through
    using backing_value = S;                                            ///< the line's values
    using read_type     = delay_line_read<S, Read>;                     ///< a read's frames and weights
    using control_type  = storage_t<control_format_t<S, unit::frames>>; ///< a control's values

    static constexpr bool  is_in_place       = true;
    static constexpr bool  has_exact_latency = false; ///< the input's 0, nominal: the repeats are the effect
    static constexpr ratio exact_latency{0, 1};

    /// A chunk's reads, the loop's output over them, and the loop stage's own workspace.
    struct workspace {
        std::array<S, Chunk * Ch>      read;   ///< what the chunk's frames read
        std::array<S, Chunk * Ch>      shaped; ///< the loop stage's output over them
        typename loop_parts::workspace loop;   ///< the loop stage's own
    };

    /// The line's view, the read point and its glide, the ramps, the last control and the loop's.
    struct state {
        S*                         line;      ///< the backing, frame-interleaved; null until reset
        std::uint32_t              length;    ///< the frames it was bound with
        std::uint32_t              write;     ///< the frame the next input is written to
        std::int64_t               position;  ///< the read point, Q32.32
        std::int64_t               goal;      ///< the time it glides to, Q32.32
        S                          speed;     ///< frames a frame
        std::uint32_t              gliding;   ///< 1 while the read point moves
        read_type                  target;    ///< the time it glides to, and its weights
        S                          fb_goal;   ///< the feedback a ramp ends at
        S                          fb_step;   ///< what a frame of the ramp adds
        S                          mix_goal;  ///< the mix a ramp ends at
        S                          mix_step;  ///< what a frame of the ramp adds
        std::uint32_t              ramp_left; ///< the ramp's frames still to run
        S                          fb;        ///< the feedback at rest
        S                          dry;       ///< the input's gain at rest
        S                          wet;       ///< the repeats' gain at rest
        S                          held;      ///< the last control, or the design's time
        typename loop_parts::state loop;      ///< the loop stage's
    };

    /// A feedback delay of `design` over a default loop stage.
    template <typename L = Loop, std::enable_if_t<std::is_default_constructible<L>::value, int> = 0>
    explicit constexpr feedback_delay(const design_type& design) noexcept
    : m_design(design)
    , m_loop() {}

    /// A feedback delay of `design` whose repeats pass through `loop`.
    constexpr feedback_delay(const design_type& design, const Loop& loop) noexcept
    : m_design(design)
    , m_loop(loop) {}

    /// The stage of the design `design_type::from_spec(spec)` makes over a default loop stage, or the
    /// designer's status. Outside the audio path.
    template <typename L = Loop, std::enable_if_t<std::is_default_constructible<L>::value, int> = 0>
    static expected<feedback_delay, status> from_spec(const feedback_delay_spec<S>& spec) noexcept {
        return made<feedback_delay>(design_type::from_spec(spec));
    }

    /// The stage of the design `design_type::from_spec(spec)` makes over `loop`, or the designer's
    /// status. Outside the audio path.
    static expected<feedback_delay, status> from_spec(const feedback_delay_spec<S>& spec, const Loop& loop) noexcept {
        return made<feedback_delay>(design_type::from_spec(spec), loop);
    }

    /// Its design.
    constexpr const design_type& design() const noexcept {
        return m_design;
    }

    /// Replaces its design: a new time is glided to, and a new feedback or mix ramped to, from the
    /// next call.
    constexpr void set_design(const design_type& design) noexcept {
        m_design = design;
    }

    /// Its loop stage.
    constexpr const Loop& loop() const noexcept {
        return m_loop;
    }

    /// The input's, nominal: 0.
    stage_latency latency() const noexcept {
        return {0.0f, 0.0f};
    }

    /// A bound for any loop stage of gain at most 1: each period the longest time, a frame and the
    /// loop stage's tail, `(longest + 1 + loop tail)(repeats + 1) + span`, saturated.
    std::size_t tail_frames() const noexcept {
        const std::uint64_t period = std::uint64_t{m_design.longest_frames()} + 1u + loop_parts::tail(m_loop);
        return detail::feedback_saturated(period, m_design.periods(), k_span);
    }

    /// The same periods without the loop stage's tail.
    std::size_t practical_tail_frames() const noexcept {
        return m_design.practical_tail_frames();
    }

    /// What a repeat leaves past the tail, at most.
    float flush_residue() const noexcept {
        return 1.0e-6f;
    }

    /// The values one state's line holds, or the largest `std::size_t` where that passes it.
    constexpr std::size_t backing_size() const noexcept {
        const std::size_t frames = static_cast<std::size_t>(m_design.longest_frames()) + k_span;
        return frames > SIZE_MAX / Ch ? SIZE_MAX : frames * Ch;
    }

    /// Binds `line`, empties it, resets the loop stage, and brings the state to rest at the
    /// design's time, feedback and mix.
    void reset(state& st, span<S> line) const noexcept {
        const std::size_t size = backing_size();
        for (std::size_t i = 0; i < size; ++i) {
            line[i] = S{};
        }
        st          = state{};
        st.line     = line.data();
        st.length   = m_design.longest_frames() + k_span;
        st.target   = m_design.read();
        st.position = position_of(st.target);
        st.goal     = st.position;
        st.held     = m_design.time();
        st.fb_goal  = m_design.feedback();
        st.fb       = m_design.feedback();
        st.mix_goal = m_design.mix();
        st.dry      = m_design.dry();
        st.wet      = m_design.wet();
        reset_loop(st);
    }

    /// Each frame out is its input and its read, mixed; each frame written is its input and the
    /// loop stage's output over its read, fed back.
    template <bool C = k_controlled, std::enable_if_t<!C, int> = 0>
    std::size_t run(state& st, workspace& ws, span<const S> in, span<S> out) const noexcept {
        return run_all(st, ws, in, out, nullptr);
    }

    /// The same, each frame read at its control's time.
    template <bool C = k_controlled, std::enable_if_t<C, int> = 0>
    std::size_t run(state& st, workspace& ws, span<const S> in, span<S> out,
                    span<const control_type> time) const noexcept {
        const std::size_t frames = run_all(st, ws, in, out, time.data());
        if (frames != 0u) {
            st.held = time[frames - 1u];
        }
        return frames;
    }

    /// The same, each frame read at the last control given, or the design's time before any.
    template <bool C = k_controlled, std::enable_if_t<C, int> = 0>
    std::size_t run_held(state& st, workspace& ws, span<const S> in, span<S> out) const noexcept {
        return run_all(st, ws, in, out, nullptr);
    }

  private:
    static constexpr S k_two_32  = S(4294967296.0);
    static constexpr S k_two_m32 = S(1.0 / 4294967296.0);
    static constexpr S k_end     = S(1.0 / 1048576.0); // 2^-20 frames
    static constexpr S k_fastest = S(2147483648.0);    // 2^31 frames a frame

    void reset_loop(state& st) const noexcept {
        if constexpr (detail::k_feedback_loop_kind<Loop> == detail::feedback_loop_kind::stage) {
            stage_traits<Loop>::reset(m_loop, st.loop);
        }
        else {
            static_cast<void>(st);
        }
    }

    /// A time as Q32.32: its fraction, of the format, times 2^32 is exact and below 2^32.
    static std::int64_t position_of(const read_type& r) noexcept {
        const auto q = static_cast<std::uint32_t>(r.fraction * k_two_32);
        return static_cast<std::int64_t>((std::uint64_t{r.frames} << 32u) | q);
    }

    std::size_t run_all(state& st, workspace& ws, span<const S> in, span<S> out,
                        const control_type* time) const noexcept {
        if constexpr (detail::k_audit_level) {
            check_audit(out.size() >= in.size(), check::index_out_of_range);
            check_audit(detail::flush_to_zero_as_stated<S>(), check::flush_to_zero);
        }
        take_design(st);
        const std::size_t frames = in.size() / Ch;
        for (std::size_t done = 0; done < frames; done += Chunk) {
            const std::size_t n = frames - done < Chunk ? frames - done : Chunk;
            if constexpr (k_controlled) {
                read_controlled(st, ws, time != nullptr ? time + done : nullptr, n);
            }
            else if (st.gliding != 0u) {
                read_gliding(st, ws, n);
            }
            else {
                read_rest(st, ws, n);
            }
            run_loop(st, ws, n);
            if (st.ramp_left == 0u) {
                write_rest(st, ws, in.data() + (done * Ch), out.data() + (done * Ch), n);
            }
            else {
                write_ramp(st, ws, in.data() + (done * Ch), out.data() + (done * Ch), n);
            }
        }
        return frames;
    }

    void run_loop(state& st, workspace& ws, std::size_t n) const noexcept {
        if constexpr (detail::k_feedback_loop_kind<Loop> == detail::feedback_loop_kind::stage) {
            const std::size_t written =
                m_loop.run(st.loop, ws.loop, span<const S>(ws.read.data(), n * Ch), span<S>(ws.shaped.data(), n * Ch));
            check_audit(written == n, check::invariant);
        }
        else {
            static_cast<void>(st);
            static_cast<void>(ws);
            static_cast<void>(n);
        }
    }

    /// At the top of a call: a new time starts a glide from where the read point is, a new
    /// feedback or mix a ramp from where each is.
    void take_design(state& st) const noexcept {
        if constexpr (!k_controlled) {
            read_type           next = m_design.read();
            const std::uint32_t most = st.length - k_span;
            if (next.frames > most) {
                next = detail::delay_float_weights<S, Read>(most, S{0});
            }
            if (next.frames != st.target.frames || !detail::same_bits(next.fraction, st.target.fraction)) {
                st.target  = next;
                st.goal    = position_of(next);
                st.gliding = 1u;
            }
            if (m_design.glide_frames() == 0u && st.gliding != 0u) {
                st.position = st.goal; // a glide of 0 jumps, one running included
                st.speed    = S{0};
                st.gliding  = 0u;
            }
        }
        if (!detail::same_bits(m_design.feedback(), st.fb_goal) || !detail::same_bits(m_design.mix(), st.mix_goal)) {
            const S left    = static_cast<S>(st.ramp_left);
            const S fb_now  = st.ramp_left == 0u ? st.fb_goal : st.fb_goal - (left * st.fb_step);
            const S mix_now = st.ramp_left == 0u ? st.mix_goal : st.mix_goal - (left * st.mix_step);
            st.fb_goal      = m_design.feedback();
            st.mix_goal     = m_design.mix();
            st.fb           = m_design.feedback();
            st.dry          = m_design.dry();
            st.wet          = m_design.wet();
            st.ramp_left    = m_design.ramp_frames();
            st.fb_step      = (st.fb_goal - fb_now) * m_design.inverse_ramp();
            st.mix_step     = (st.mix_goal - mix_now) * m_design.inverse_ramp();
        }
    }

    /// Read `r` of channel `c` on the frame whose write index is `w`, not yet written.
    static CATENAE_ALWAYS_INLINE S read_at(const state& st, const read_type& r, std::uint32_t w,
                                           std::size_t c) noexcept {
        const std::uint32_t length = st.length;
        const std::uint32_t back   = r.frames + k_span;
        std::uint32_t       b      = w >= back ? w - back : w + (length - back); // the oldest frame read
        const S*            x      = st.line;
        if constexpr (k_taps == 1u) {
            return x[(b * Ch) + c];
        }
        else {
            S y = S{0};
            if (b + k_taps <= length) {
                for (std::size_t j = 0; j < k_taps; ++j) {
                    y += r.weights[j] * x[((b + j) * Ch) + c];
                }
            }
            else {
                for (std::size_t j = 0; j < k_taps; ++j) {
                    y += r.weights[j] * x[(b * Ch) + c];
                    b = b + 1u == length ? 0u : b + 1u;
                }
            }
            return y;
        }
    }

    static void read_rest(const state& st, workspace& ws, std::size_t n) noexcept {
        const read_type r = st.target;
        std::uint32_t   w = st.write;
        for (std::size_t f = 0; f < n; ++f) {
            for (std::size_t c = 0; c < Ch; ++c) {
                ws.read[(f * Ch) + c] = read_at(st, r, w, c);
            }
            w = w + 1u == st.length ? 0u : w + 1u;
        }
    }

    /// The read at `whole` frames and a fraction, held to the least time and the longest.
    static CATENAE_ALWAYS_INLINE read_type held_read(std::int64_t whole, S fraction, std::uint32_t most) noexcept {
        if (whole < std::int64_t{k_least}) {
            return detail::delay_float_weights<S, Read>(k_least, S{0});
        }
        if (whole >= std::int64_t{most}) {
            return detail::delay_float_weights<S, Read>(most, S{0});
        }
        return detail::delay_float_weights<S, Read>(static_cast<std::uint32_t>(whole), fraction);
    }

    void read_gliding(state& st, workspace& ws, std::size_t n) const noexcept {
        const std::uint32_t most  = st.length - k_span;
        const S             decay = m_design.decay();
        const S             pull  = m_design.pull();
        const S             goal_fraction =
            static_cast<S>(static_cast<std::uint32_t>(static_cast<std::uint64_t>(st.goal) & 0xFFFFFFFFu));
        const std::int64_t goal_whole = shift_right(st.goal, 32);
        std::uint32_t      w          = st.write;
        for (std::size_t f = 0; f < n; ++f) {
            const std::int64_t whole = shift_right(st.position, 32);
            const S            q =
                static_cast<S>(static_cast<std::uint32_t>(static_cast<std::uint64_t>(st.position) & 0xFFFFFFFFu));
            const read_type r = st.gliding != 0u ? held_read(whole, q * k_two_m32, most) : st.target;
            for (std::size_t c = 0; c < Ch; ++c) {
                ws.read[(f * Ch) + c] = read_at(st, r, w, c);
            }
            w = w + 1u == st.length ? 0u : w + 1u;
            if (st.gliding != 0u) {
                step(st, static_cast<S>(whole - goal_whole) + ((q - goal_fraction) * k_two_m32), decay, pull);
            }
        }
    }

    /// One step of the glide from its error `e`: the position by the speed, as Q32.32 rounded away
    /// from zero, then the speed; the end where both are under 2^-20 frames.
    static CATENAE_ALWAYS_INLINE void step(state& st, S e, S decay, S pull) noexcept {
        const S    v             = st.speed;
        const bool down          = v < S{0};
        S          m             = down ? -v : v;
        m                        = m < k_fastest ? m : k_fastest;
        const auto          k    = static_cast<std::uint32_t>(m);
        const S             s    = (m - static_cast<S>(k)) * k_two_32; // exact: m - k, and a power of two
        const auto          u    = static_cast<std::uint32_t>(s);
        const std::uint64_t size = (std::uint64_t{k} << 32u) + u + (static_cast<S>(u) < s ? 1u : 0u);
        st.position =
            down ? st.position - static_cast<std::int64_t>(size) : st.position + static_cast<std::int64_t>(size);
        st.speed = (decay * v) - (pull * e);
        if (e < k_end && e > -k_end && v < k_end && v > -k_end) {
            st.position = st.goal;
            st.speed    = S{0};
            st.gliding  = 0u;
        }
    }

    /// Each frame at its control, or at the held value where `time` is null: held to the least
    /// time and the longest in the format, a value not a number the least, then its whole frames
    /// again in integers, since in `float` the longest can round past the line.
    static void read_controlled(const state& st, workspace& ws, const control_type* time, std::size_t n) noexcept {
        const std::uint32_t most_frames = st.length - k_span;
        const S             least       = static_cast<S>(k_least);
        const S             most        = static_cast<S>(most_frames);
        std::uint32_t       w           = st.write;
        for (std::size_t f = 0; f < n; ++f) {
            S t        = time != nullptr ? time[f] : st.held;
            t          = t > least ? t : least;
            t          = t < most ? t : most;
            auto whole = static_cast<std::uint32_t>(t);
            S    frac  = t - static_cast<S>(whole);
            if (whole >= most_frames) {
                whole = most_frames;
                frac  = S{0};
            }
            const read_type r = detail::delay_float_weights<S, Read>(whole, frac);
            for (std::size_t c = 0; c < Ch; ++c) {
                ws.read[(f * Ch) + c] = read_at(st, r, w, c);
            }
            w = w + 1u == st.length ? 0u : w + 1u;
        }
    }

    static void write_rest(state& st, const workspace& ws, const S* in, S* out, std::size_t n) noexcept {
        const S       fb  = st.fb;
        const S       dry = st.dry;
        const S       wet = st.wet;
        std::uint32_t w   = st.write;
        for (std::size_t f = 0; f < n; ++f) {
            for (std::size_t c = 0; c < Ch; ++c) {
                const S x             = in[(f * Ch) + c];
                st.line[(w * Ch) + c] = x + (fb * ws.shaped[(f * Ch) + c]);
                out[(f * Ch) + c]     = (dry * x) + (wet * ws.read[(f * Ch) + c]);
            }
            w = w + 1u == st.length ? 0u : w + 1u;
        }
        st.write = w;
    }

    static void write_ramp(state& st, const workspace& ws, const S* in, S* out, std::size_t n) noexcept {
        std::uint32_t w = st.write;
        for (std::size_t f = 0; f < n; ++f) {
            S fb  = st.fb;
            S dry = st.dry;
            S wet = st.wet;
            if (st.ramp_left != 0u) {
                st.ramp_left -= 1u;
                const S left = static_cast<S>(st.ramp_left);
                fb           = st.fb_goal - (left * st.fb_step);
                const S x    = st.mix_goal - (left * st.mix_step);
                dry          = detail::feedback_mix_gain(x);
                wet          = detail::feedback_mix_gain(S{1} - x);
            }
            for (std::size_t c = 0; c < Ch; ++c) {
                const S x             = in[(f * Ch) + c];
                st.line[(w * Ch) + c] = x + (fb * ws.shaped[(f * Ch) + c]);
                out[(f * Ch) + c]     = (dry * x) + (wet * ws.read[(f * Ch) + c]);
            }
            w = w + 1u == st.length ? 0u : w + 1u;
        }
        st.write = w;
    }

    design_type  m_design;
    held_t<Loop> m_loop;
};


template <typename S, std::size_t Ch, delay_read Read, typename Loop, std::size_t Chunk, feedback_delay_control Control>
struct is_stage<feedback_delay<S, Ch, Read, Loop, Chunk, Control>> : std::true_type {};

template <typename S, std::size_t Ch, delay_read Read, typename Loop, std::size_t Chunk, feedback_delay_control Control>
struct holds_view<feedback_delay<S, Ch, Read, Loop, Chunk, Control>> : holds_view<Loop> {};

template <typename S, std::size_t Ch, delay_read Read, typename Loop, std::size_t Chunk, feedback_delay_control Control>
struct is_chain<feedback_delay<S, Ch, Read, Loop, Chunk, Control>> : is_chain<Loop> {};


CATENAE_END_NAMESPACE

#endif // CATENAE_FEEDBACK_DELAY_H
