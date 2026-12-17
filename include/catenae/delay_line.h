/// @file delay_line.h
/// @brief `delay_line`: a delay whose time is a number of its design, its line in storage the
/// caller supplies, its read truncated, linear or Hermite, and a change of time a crossfade.
///
/// A read at `d` whole frames and a fraction `f` is the input `d + f` frames ago, a fixed filter
/// of 1, 2 or 4 weights that the designer computes once, applied oldest frame first: truncated,
/// `x[n - d]`; linear, `(1 - f) x[n - d] + f x[n - d - 1]`; Hermite, Keys' cubic convolution at
/// a = -1/2 over `x[n - d + 1]` to `x[n - d - 2]`. Each frame is written before it is read, so a
/// truncated or linear read reaches 0 frames and Hermite's 1. The line is a backing: the caller
/// supplies `backing_size()` values, `longest_frames` plus the read's reach (1, 2 or 3) frames of
/// `Ch`, through the chain's reset, and the state views them. A design set between calls whose time
/// differs is faded to: frame `k` of a fade of `L` writes `a + g (b - a)`, `g = k (1/L)` from the
/// count, and `b` itself on the last; one set while a fade runs is faded in against the blend held
/// where it stands; one set while three reads run waits for the third fade to end and is taken on
/// that frame, so the output does not depend on how the calls are split; and one whose time is
/// the one fading in starts nothing. A fade of 0 frames jumps at the next call.
///
/// A crossfade between two times of one signal is a comb filter while it lasts, and at its middle
/// two uncorrelated reads are 3.01 dB down. A fade of 0 clicks, and past 2^24 frames its gain
/// steps in `float`. An interpolated read is a low-pass at most fractions, and Hermite's overshoots
/// by up to 5/4. A value that is not finite spoils each frame that reads it, up to three times the
/// read's weights in three reads. Hermite at a fraction of 0 is the truncated read for finite input
/// other than -0. The latency's deviation is stated to half of Nyquist and is larger above it. A
/// design whose longest is not the one a state was bound with is the caller's error, caught at the
/// audit level; at the boundary level each read is clamped to the line, and the latency and the
/// tails stay the design's. A copy of a state views the same line and is not a second delay. It
/// has no feedback.
///
/// | Contract   |                                                                                         |
/// |------------|-----------------------------------------------------------------------------------------|
/// | Ports      | `port<S, Ch>` in and out                                                                |
/// | Ratio      | 1:1, in place, input group 1                                                            |
/// | Configured | a `delay_line_design<S, Read>`, held by value; `set_design()` between calls             |
/// | Backing    | `(longest_frames + reach) x Ch` values, frame-interleaved, circular; reset to zeros     |
/// | State      | the line's view and length, the frame written next, up to three reads and the fade's    |
/// | Workspace  | none                                                                                    |
/// | Fade       | linear, `a + k (1/L) (b - a)`, `b` on its last frame; a third read against the blend    |
/// | Latency    | not exact: `frames + fraction`, with the read's deviation to half of Nyquist            |
/// | Tail       | `longest_frames + reach` frames, exact and practical; no residue                        |
/// | Formats    | float, double                                                                           |
/// | Limits     | the comb, the click, the low-pass, the overshoot, non-finite input, the clamp           |
///
/// It assumes that `in` and `out` are one buffer or do not overlap, that `set_design()` is called
/// between calls of `run`, and that a design's `longest_frames` is the one its states were bound
/// with. Its requirements, @reqref{CAT-DELAY-LINE-001} to @reqref{CAT-DELAY-LINE-023}, are in
/// `requirements/delay_line.sdoc`, its limits @reqref{CAT-DELAY-LINE-014} to
/// @reqref{CAT-DELAY-LINE-023}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_DELAY_LINE_H
#define CATENAE_DELAY_LINE_H

#include "catenae/compiler.h"
#include "catenae/detail/bits.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


/// How a delay line reads between frames.
enum class delay_read : std::uint8_t { truncated, linear, hermite };


namespace detail {

    /// The frames past the longest time a line holds: the read's reach.
    template <delay_read Read>
    inline constexpr std::uint32_t k_delay_reach = Read == delay_read::truncated ? 1u
                                                   : Read == delay_read::linear  ? 2u
                                                                                 : 3u;

    /// The least whole time a read takes: Hermite's first point is a frame later than its time.
    template <delay_read Read>
    inline constexpr std::uint32_t k_delay_least = Read == delay_read::hermite ? 1u : 0u;

    /// The weights a read applies.
    template <delay_read Read>
    inline constexpr std::size_t k_delay_taps = Read == delay_read::truncated ? 1u
                                                : Read == delay_read::linear  ? 2u
                                                                              : 4u;

    /// cos(pi i / 16) for i = 0 to 24: the read's group delay is stated at pi i / 16, i = 0 to 8,
    /// over the weights' offsets 0 to 3.
    template <typename S>
    inline constexpr S k_delay_cosine[25] = {S(1.0),
                                             S(0.98078528040323043),
                                             S(0.92387953251128674),
                                             S(0.83146961230254524),
                                             S(0.70710678118654752),
                                             S(0.55557023301960218),
                                             S(0.38268343236508977),
                                             S(0.19509032201612826),
                                             S(0.0),
                                             S(-0.19509032201612826),
                                             S(-0.38268343236508977),
                                             S(-0.55557023301960218),
                                             S(-0.70710678118654752),
                                             S(-0.83146961230254524),
                                             S(-0.92387953251128674),
                                             S(-0.98078528040323043),
                                             S(-1.0),
                                             S(-0.98078528040323043),
                                             S(-0.92387953251128674),
                                             S(-0.83146961230254524),
                                             S(-0.70710678118654752),
                                             S(-0.55557023301960218),
                                             S(-0.38268343236508977),
                                             S(-0.19509032201612826),
                                             S(0.0)};

    /// sin(pi i / 16) for i = 0 to 24.
    template <typename S>
    inline constexpr S k_delay_sine[25] = {S(0.0),
                                           S(0.19509032201612826),
                                           S(0.38268343236508977),
                                           S(0.55557023301960218),
                                           S(0.70710678118654752),
                                           S(0.83146961230254524),
                                           S(0.92387953251128674),
                                           S(0.98078528040323043),
                                           S(1.0),
                                           S(0.98078528040323043),
                                           S(0.92387953251128674),
                                           S(0.83146961230254524),
                                           S(0.70710678118654752),
                                           S(0.55557023301960218),
                                           S(0.38268343236508977),
                                           S(0.19509032201612826),
                                           S(0.0),
                                           S(-0.19509032201612826),
                                           S(-0.38268343236508977),
                                           S(-0.55557023301960218),
                                           S(-0.70710678118654752),
                                           S(-0.83146961230254524),
                                           S(-0.92387953251128674),
                                           S(-0.98078528040323043),
                                           S(-1.0)};

} // namespace detail


/// What a delay line is designed from, in frames and in the stage's type.
template <typename S>
struct delay_line_spec {
    std::uint32_t frames         = 0;    ///< the time's whole frames
    S             fraction       = S{0}; ///< its fraction of a frame, on [0, 1); 0 for a truncated read
    std::uint32_t longest_frames = 0;    ///< the longest whole time its states are bound for
    std::uint32_t fade_frames    = 0;    ///< how long a fade to a new time lasts; 0 jumps

    /// A copy with these `frames`.
    constexpr delay_line_spec with_frames(std::uint32_t value) const noexcept {
        return with(*this, &delay_line_spec::frames, value);
    }

    /// A copy with this `fraction`.
    constexpr delay_line_spec with_fraction(S value) const noexcept {
        return with(*this, &delay_line_spec::fraction, value);
    }

    /// A copy with these `longest_frames`.
    constexpr delay_line_spec with_longest_frames(std::uint32_t value) const noexcept {
        return with(*this, &delay_line_spec::longest_frames, value);
    }

    /// A copy with these `fade_frames`.
    constexpr delay_line_spec with_fade_frames(std::uint32_t value) const noexcept {
        return with(*this, &delay_line_spec::fade_frames, value);
    }
};


/// One read: its whole frames, its fraction and its weights, oldest frame first.
template <typename S, delay_read Read>
struct delay_line_read {
    std::uint32_t                             frames;   ///< the whole frames
    S                                         fraction; ///< the fraction of a frame
    std::array<S, detail::k_delay_taps<Read>> weights;  ///< over the oldest frame read and those after it
};


/// A delay line's design: its read, its longest time and its fade, made by `from_spec()`.
template <typename S, delay_read Read>
class delay_line_design {
    static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value,
                  "catenae: a delay line is in float or double");

  public:
    using read_type = delay_line_read<S, Read>; ///< a read's frames and weights

    /// The design of `spec`, or `invalid_argument` for a fraction outside [0, 1), not a number or,
    /// for a truncated read, other than 0, and `out_of_range` for a time below the read's least or
    /// past `longest_frames`, or a `longest_frames` past 2^32 - 1 less the read's reach.
    static constexpr expected<delay_line_design, status> from_spec(const delay_line_spec<S>& spec) noexcept {
        const S f = spec.fraction;
        if (!(f >= S{0} && f < S{1}) || (Read == delay_read::truncated && f > S{0})) {
            return unexpected(status::invalid_argument);
        }
        if (spec.frames < detail::k_delay_least<Read> || spec.frames > spec.longest_frames
            || spec.longest_frames > 0xFFFFFFFFu - detail::k_delay_reach<Read>) {
            return unexpected(status::out_of_range);
        }
        const read_type read = weights_of(spec.frames, f);
        return delay_line_design(spec, read, spec.fade_frames == 0u ? S{0} : S{1} / static_cast<S>(spec.fade_frames),
                                 deviation_of(read));
    }

    /// The spec it was made from.
    constexpr const delay_line_spec<S>& spec() const noexcept {
        return m_spec;
    }

    /// Its read: the time's frames, its fraction and the weights.
    constexpr const read_type& read() const noexcept {
        return m_read;
    }

    /// The longest whole time its states are bound for.
    constexpr std::uint32_t longest_frames() const noexcept {
        return m_spec.longest_frames;
    }

    /// A fade's length.
    constexpr std::uint32_t fade_frames() const noexcept {
        return m_spec.fade_frames;
    }

    /// 1 / `fade_frames()`, or 0 where it is 0.
    constexpr S inverse_fade() const noexcept {
        return m_inverse;
    }

    /// The largest departure of the read's group delay from its time, in frames, at pi i / 16 for
    /// i = 0 to 8, to half of Nyquist; 0 for a truncated read.
    constexpr S deviation() const noexcept {
        return m_deviation;
    }

  private:
    constexpr delay_line_design(const delay_line_spec<S>& spec, const read_type& read, S inverse, S deviation) noexcept
    : m_spec(spec)
    , m_read(read)
    , m_inverse(inverse)
    , m_deviation(deviation) {}

    /// The weights of a read at `f`, oldest frame first; Hermite's over x[n-d-2] to x[n-d+1].
    static constexpr read_type weights_of(std::uint32_t frames, S f) noexcept {
        read_type r{frames, f > S{0} ? f : S{0}, {}}; // -0 is the fraction 0, so it starts no fade
        if constexpr (Read == delay_read::truncated) {
            r.weights[0] = S{1};
        }
        else if constexpr (Read == delay_read::linear) {
            r.weights[0] = f;        // x[n-d-1]
            r.weights[1] = S{1} - f; // x[n-d]
        }
        else {
            const S f2   = f * f;
            const S f3   = f2 * f;
            r.weights[0] = (S(-0.5) * f2) + (S(0.5) * f3);             // x[n-d-2]
            r.weights[1] = (S(0.5) * f) + (S(2) * f2) - (S(1.5) * f3); // x[n-d-1]
            r.weights[2] = S{1} - (S(2.5) * f2) + (S(1.5) * f3);       // x[n-d]
            r.weights[3] = (S(-0.5) * f) + f2 - (S(0.5) * f3);         // x[n-d+1]
        }
        return r;
    }

    /// The group delay at each stated point is Re(sum m w e^(-i w m) / sum w e^(-i w m)), m the
    /// weight's offset after the oldest frame read, less Hermite's offset of 1 and the fraction.
    static constexpr S deviation_of(const read_type& r) noexcept {
        if constexpr (Read == delay_read::truncated) {
            return S{0};
        }
        else {
            constexpr std::size_t p     = detail::k_delay_taps<Read>;
            constexpr S           shift = Read == delay_read::hermite ? S{1} : S{0};
            S                     most  = S{0};
            for (std::size_t i = 0; i <= 8u; ++i) {
                S nr = S{0};
                S ni = S{0};
                S dr = S{0};
                S di = S{0};
                for (std::size_t j = 0; j < p; ++j) {
                    const std::size_t m = p - 1u - j;
                    const S           c = detail::k_delay_cosine<S>[i * m];
                    const S           s = detail::k_delay_sine<S>[i * m];
                    dr += r.weights[j] * c;
                    di -= r.weights[j] * s;
                    nr += static_cast<S>(m) * r.weights[j] * c;
                    ni -= static_cast<S>(m) * r.weights[j] * s;
                }
                const S tau  = ((nr * dr) + (ni * di)) / ((dr * dr) + (di * di));
                const S away = tau - shift - r.fraction;
                const S size = away < S{0} ? -away : away;
                most         = size > most ? size : most;
            }
            return most;
        }
    }

    delay_line_spec<S> m_spec{};
    read_type          m_read{};
    S                  m_inverse{};
    S                  m_deviation{};
};


/// A `port<S, Ch>` delayed by its design's time, its line in a backing the caller supplies.
template <typename S, std::size_t Ch, delay_read Read = delay_read::hermite>
class delay_line : public one_to_one {
    static_assert(Ch >= 1, "catenae: a delay line has at least one channel");

  public:
    using input_port  = port<S, Ch>;                ///< what it reads
    using output_port = port<S, Ch>;                ///< what it writes
    using design_type = delay_line_design<S, Read>; ///< what configures it

  private:
    using value_type = storage_t<S>;
    using read_type  = delay_line_read<S, Read>;

    static constexpr std::uint32_t k_reach = detail::k_delay_reach<Read>;
    static constexpr std::size_t   k_taps  = detail::k_delay_taps<Read>;

    /// The frames from the oldest frame a read takes to its time.
    static constexpr std::uint32_t k_lead = k_taps == 4u ? 2u : static_cast<std::uint32_t>(k_taps - 1u);

  public:
    using backing_value = value_type;   ///< the line's values
    using workspace     = no_workspace; ///< nothing

    static constexpr bool  is_in_place       = true;
    static constexpr bool  has_exact_latency = false; ///< the design's time, not the type's
    static constexpr ratio exact_latency{0, 1};

    /// Where a state's fade stands.
    enum : std::uint32_t { at_rest = 0, two_reads = 1, three_reads = 2 };

    /// The line's view, where it is written, and the reads.
    struct state {
        value_type*   line;     ///< the backing, frame-interleaved; null until reset
        std::uint32_t length;   ///< the frames it was bound with
        std::uint32_t write;    ///< the frame the next input is written to
        std::uint32_t phase;    ///< `at_rest`, `two_reads` or `three_reads`
        std::uint32_t done;     ///< frames of the running fade written
        std::uint32_t fade;     ///< its length
        S             inverse;  ///< 1 / `fade`
        S             held;     ///< in three reads, the gain the second had when the third began
        read_type     reads[3]; ///< the first, the second and the third
    };

    /// A delay of `design`.
    explicit constexpr delay_line(const design_type& design) noexcept
    : m_design(design) {}

    /// The stage of the design `design_type::from_spec(spec)` makes, or the designer's status.
    static constexpr expected<delay_line, status> from_spec(const delay_line_spec<S>& spec) noexcept {
        return made<delay_line>(design_type::from_spec(spec));
    }

    /// Its design.
    constexpr const design_type& design() const noexcept {
        return m_design;
    }

    /// Replaces its design: a new time is faded to from the next call.
    constexpr void set_design(const design_type& design) noexcept {
        m_design = design;
    }

    /// The design's time, nominal, with its read's deviation to half of Nyquist.
    stage_latency latency() const noexcept {
        const read_type& r = m_design.read();
        return {static_cast<float>(r.frames) + static_cast<float>(r.fraction),
                static_cast<float>(m_design.deviation())};
    }

    /// Every read the line holds: the longest time and the read's reach.
    std::size_t tail_frames() const noexcept {
        return static_cast<std::size_t>(m_design.longest_frames()) + k_reach;
    }

    /// The exact tail: the configuration sees neither a fade its state runs nor a design that waits.
    std::size_t practical_tail_frames() const noexcept {
        return tail_frames();
    }

    /// None: a delay adds nothing to a silence.
    float flush_residue() const noexcept {
        return 0.0f;
    }

    /// The values one state's line holds, or the largest `std::size_t` where that passes it.
    constexpr std::size_t backing_size() const noexcept {
        const std::size_t frames = static_cast<std::size_t>(m_design.longest_frames()) + k_reach;
        return frames > SIZE_MAX / Ch ? SIZE_MAX : frames * Ch;
    }

    /// Binds `line`, empties the values it holds and brings the state to rest at the design's time.
    void reset(state& st, span<value_type> line) const noexcept {
        const std::size_t size = backing_size();
        for (std::size_t i = 0; i < size; ++i) {
            line[i] = value_type{};
        }
        st          = state{};
        st.line     = line.data();
        st.length   = m_design.longest_frames() + k_reach;
        st.reads[0] = clamped(st, m_design.read());
    }

    /// Each frame out is the read, or the fade, of the line the frame was just written to.
    std::size_t run(state& st, workspace&, span<const value_type> in, span<value_type> out) const noexcept {
        take_design(st);
        const std::size_t frames = in.size() / Ch;
        std::size_t       at     = 0;
        while (at < frames) {
            const std::size_t left = frames - at;
            if (st.phase == at_rest) {
                rest(st, in.data() + (at * Ch), out.data() + (at * Ch), left);
                at = frames;
            }
            else {
                const std::size_t to_end = st.fade - st.done;
                const std::size_t n      = left < to_end ? left : to_end;
                if (st.phase == two_reads) {
                    fade_two(st, in.data() + (at * Ch), out.data() + (at * Ch), n);
                }
                else {
                    fade_three(st, in.data() + (at * Ch), out.data() + (at * Ch), n);
                }
                at += n;
                if (st.done == st.fade) {
                    st.reads[0] = st.reads[st.phase == two_reads ? 1 : 2];
                    st.phase    = at_rest;
                    take_design(st); // a design that waited starts on this frame
                }
            }
        }
        return frames;
    }

  private:
    /// A read whose time passes the line the state holds reads at its longest.
    static read_type clamped(const state& st, read_type r) noexcept {
        if (r.frames > st.length - k_reach) {
            r.frames = st.length - k_reach;
        }
        return r;
    }

    static bool same(const read_type& a, const read_type& b) noexcept {
        return a.frames == b.frames && detail::same_bits(a.fraction, b.fraction);
    }

    /// At the top of a call and where a fade ends: a design whose time is not the newest read's
    /// starts a fade, or, while three reads run, waits.
    void take_design(state& st) const noexcept {
        const read_type     next = clamped(st, m_design.read());
        const std::uint32_t fade = m_design.fade_frames();
        if (st.phase == at_rest) {
            if (same(st.reads[0], next)) {
                return;
            }
            if (fade == 0u) {
                st.reads[0] = next;
                return;
            }
            st.reads[1] = next;
            st.phase    = two_reads;
        }
        else if (st.phase == two_reads) {
            if (same(st.reads[1], next)) {
                return;
            }
            if (fade == 0u) {
                st.reads[0] = next;
                st.phase    = at_rest;
                return;
            }
            st.held     = static_cast<S>(st.done) * st.inverse;
            st.reads[2] = next;
            st.phase    = three_reads;
        }
        else {
            return; // it waits for the third fade to end
        }
        st.done    = 0;
        st.fade    = fade;
        st.inverse = m_design.inverse_fade();
    }

    /// Read `r` of channel `c` with the frame just written at `w`.
    static CATENAE_ALWAYS_INLINE S read_at(const state& st, const read_type& r, std::uint32_t w,
                                           std::size_t c) noexcept {
        const std::uint32_t length = st.length;
        const std::uint32_t back   = r.frames + k_lead;
        std::uint32_t       b      = w >= back ? w - back : w + (length - back); // the oldest frame read
        const value_type*   x      = st.line;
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

    /// Writes one frame and returns where.
    static CATENAE_ALWAYS_INLINE std::uint32_t write_frame(state& st, const value_type* in) noexcept {
        const std::uint32_t w = st.write;
        for (std::size_t c = 0; c < Ch; ++c) {
            st.line[(w * Ch) + c] = in[c];
        }
        st.write = w + 1u == st.length ? 0u : w + 1u;
        return w;
    }

    static void rest(state& st, const value_type* in, value_type* out, std::size_t n) noexcept {
        const read_type r = st.reads[0];
        for (std::size_t f = 0; f < n; ++f) {
            const std::uint32_t w = write_frame(st, in + (f * Ch));
            for (std::size_t c = 0; c < Ch; ++c) {
                out[(f * Ch) + c] = read_at(st, r, w, c);
            }
        }
    }

    /// Two reads: `a + g (b - a)`, `g = k (1/L)`, and `b` itself on the fade's last frame.
    static void fade_two(state& st, const value_type* in, value_type* out, std::size_t n) noexcept {
        const read_type   a     = st.reads[0];
        const read_type   b     = st.reads[1];
        const std::size_t inner = st.done + n == st.fade ? n - 1u : n;
        for (std::size_t f = 0; f < inner; ++f) {
            const std::uint32_t w = write_frame(st, in + (f * Ch));
            st.done += 1u;
            const S g = static_cast<S>(st.done) * st.inverse;
            for (std::size_t c = 0; c < Ch; ++c) {
                const S ya        = read_at(st, a, w, c);
                const S yb        = read_at(st, b, w, c);
                out[(f * Ch) + c] = ya + (g * (yb - ya));
            }
        }
        if (inner < n) {
            const std::uint32_t w = write_frame(st, in + (inner * Ch));
            st.done += 1u;
            for (std::size_t c = 0; c < Ch; ++c) {
                out[(inner * Ch) + c] = read_at(st, b, w, c);
            }
        }
    }

    /// Three reads: the blend held at `h`, `a + h (b - a)`, faded to the third the same way.
    static void fade_three(state& st, const value_type* in, value_type* out, std::size_t n) noexcept {
        const read_type   a     = st.reads[0];
        const read_type   b     = st.reads[1];
        const read_type   z     = st.reads[2];
        const S           h     = st.held;
        const std::size_t inner = st.done + n == st.fade ? n - 1u : n;
        for (std::size_t f = 0; f < inner; ++f) {
            const std::uint32_t w = write_frame(st, in + (f * Ch));
            st.done += 1u;
            const S g = static_cast<S>(st.done) * st.inverse;
            for (std::size_t c = 0; c < Ch; ++c) {
                const S ya        = read_at(st, a, w, c);
                const S yb        = read_at(st, b, w, c);
                const S yz        = read_at(st, z, w, c);
                const S blend     = ya + (h * (yb - ya));
                out[(f * Ch) + c] = blend + (g * (yz - blend));
            }
        }
        if (inner < n) {
            const std::uint32_t w = write_frame(st, in + (inner * Ch));
            st.done += 1u;
            for (std::size_t c = 0; c < Ch; ++c) {
                out[(inner * Ch) + c] = read_at(st, z, w, c);
            }
        }
    }

    design_type m_design;
};


template <typename S, std::size_t Ch, delay_read Read>
struct is_stage<delay_line<S, Ch, Read>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_DELAY_LINE_H
