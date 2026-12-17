/// @file echo_sketch.h
/// Throwaway (docs/sketches/echo): the echo docs/design/feedback_delay.md designs, as a stage over the
/// library's public headers and the caller-storage sketch's reads (`delay_line_sketch.h`), its
/// line in a backing the caller supplies. The counted workloads and the host programs call it
/// directly; it declares no control port, `unit::frames` being the design's to add. Not library
/// code.
///
/// The line is read before it is written, a chunk at a time: every read of a chunk is taken
/// first, the loop stage runs over the chunk's reads, and then each frame writes its input plus
/// the feedback times the loop's output, and outputs the dry signal and the read mixed at equal
/// power. A read at d whole frames and a fraction f is the line d + f frames before the frame
/// it is read on, so the least time is the chunk plus the read's reach past a whole frame
/// (`least_time`), and the line holds the longest time and that reach (`line_reach`).
///
/// The time glides (E1): the read point P moves toward the design's time T by two one-poles in
/// cascade, a double pole at 1 - a, carried as the position and its speed,
///     e = P - T,  P' = P + v,  v' = (1 - 2a) v - a^2 e,
/// with P held as one signed Q32.32 word, so the step v is added at 2^-32 frames at any time (a
/// fraction held in the format stalls once v is under half its ulp), and e taken from the whole
/// frames' difference and the fractions', each fraction converted to the format. The step is
/// converted to Q32.32 by its magnitude, rounded away from zero, so a glide moves while its speed
/// is not zero and reaches its end in either direction (the audit's finding 1: truncating a
/// positive step's fraction stalled a lengthening glide over some 19,000 frames). A glide ends
/// where |e| and |v| are both under 2^-20 frames, P then set to T. A design's
/// `glide_frames` is the time to come within 1 % of a jump, a = 1 - exp(-6.6384 / glide_frames)
/// (the continuous critically damped step's (1 + w t) e^(-w t) = 0.01); P does not move on the
/// first frame, so 1 % is reached on frame `glide_frames + 1`. The read point is held to the
/// least and the longest time on every frame: a glide cannot leave its range but by a rounding,
/// and a control can.
///
/// The tail (E17) is a bound for any loop stage whose gain is at most 1: each repeat's period
/// counts the loop stage's own tail, and the repeats are counted from the line's largest level,
/// 1/(1 - |feedback|). The practical tail counts the period without the loop's tail.
///
/// The feedback and the mix ramp linearly over the design's `ramp_frames`, each frame's value
/// its goal less the frames left times the step, so the goal is exact on the last. The mix x
/// (0 dry, 1 wet) gives the dry gain c(x) and the wet c(1 - x), c(x) = (1 - u) (1 + u r(u)),
/// u = x^2, its rows fit_mix.py's: c(0) = 1 and c(1) = 0 exactly (E7).
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_SKETCH_ECHO_SKETCH_H
#define CATENAE_SKETCH_ECHO_SKETCH_H

#include <cmath>
#include <cstdint>

#include "catenae/expected.h"
#include "catenae/stage.h"
#include "delay_line_sketch.h"

namespace sketch {

    /// The frames a read reaches past its whole time, toward the past: the line is the longest
    /// time and this.
    template <delay_read Read>
    inline constexpr std::uint32_t line_reach = Read == delay_read::truncated ? 0u : Read == delay_read::linear ? 1u : 2u;

    /// The least whole time: a chunk's reads are taken before any of its frames is written.
    template <delay_read Read, std::size_t Chunk>
    inline constexpr std::uint32_t least_time = static_cast<std::uint32_t>(Chunk) + (Read == delay_read::hermite ? 1u : 0u);

    /// The equal-power gain c(x) ~ cos(pi x / 2): fit_mix.py's rows, 3 in float, 7 in double.
    template <typename S>
    struct mix_rows;

    template <>
    struct mix_rows<float> {
        static constexpr std::size_t count  = 3;
        static constexpr float       r[3] = {-0.233698696f, 0.0199532323f, -0.00085819955f};
    };

    template <>
    struct mix_rows<double> {
        static constexpr std::size_t count  = 7;
        static constexpr double      r[7] = {-0.2337005501361643,     0.019968957764755147, -0.0008945229975126387,
                                             2.4737272823612786e-05, -4.647592066975988e-07, 6.314630031368369e-09,
                                             -6.187037136312308e-11};
    };

    template <typename S>
    CATENAE_ALWAYS_INLINE S mix_gain(S x) noexcept {
        const S u = x * x;
        S       r = mix_rows<S>::r[mix_rows<S>::count - 1];
        for (std::size_t k = mix_rows<S>::count - 1; k-- > 0;) {
            r = r * u + mix_rows<S>::r[k];
        }
        return (S(1) - u) * (u * r + S(1));
    }

    /// The default loop stage: TapTools' DC blocker, y = (1 + R)/2 (x - x1) + R y1, R = 0.999.
    /// Its tail is the frames R^n takes to fall to 1e-6 from a step within full scale.
    template <typename S, std::size_t Ch>
    class dc_blocker : public catenae::one_to_one {
      public:
        static constexpr bool           has_exact_latency = true;
        static constexpr catenae::ratio exact_latency{0, 1};

        static constexpr catenae::stage_latency latency() noexcept { return {0.0f, 0.0f}; }
        static constexpr std::size_t tail_frames() noexcept { return 13809; } // ceil(log 1e-6 / log 0.999)
        static constexpr std::size_t practical_tail_frames() noexcept { return 13809; }
        static constexpr float flush_residue() noexcept { return 1.0e-6f; }

        using input_port  = catenae::port<S, Ch>;
        using output_port = catenae::port<S, Ch>;
        using workspace   = catenae::no_workspace;

        static constexpr bool is_in_place    = true;
        static constexpr bool rests_at_zero  = true;

        struct state {
            S x1[Ch];
            S y1[Ch];
        };

        std::size_t run(state& st, workspace&, span<const S> in, span<S> out) const noexcept {
            constexpr S r    = S(0.999);
            constexpr S norm = (S(1.0) + S(0.999)) * S(0.5);
            const std::size_t frames = in.size() / Ch;
            for (std::size_t f = 0; f < frames; ++f) {
                for (std::size_t c = 0; c < Ch; ++c) {
                    const S x       = in[f * Ch + c];
                    const S y       = norm * (x - st.x1[c]) + r * st.y1[c];
                    st.x1[c]        = x;
                    st.y1[c]        = y;
                    out[f * Ch + c] = y;
                }
            }
            return frames;
        }
    };

    /// No loop stage: the repeats fed back as they are read. For the counts alone.
    template <typename S, std::size_t Ch>
    class no_loop : public catenae::one_to_one_immediate {
      public:
        using input_port  = catenae::port<S, Ch>;
        using output_port = catenae::port<S, Ch>;
        using workspace   = catenae::no_workspace;

        static constexpr bool is_in_place   = true;
        static constexpr bool rests_at_zero = true;

        struct state {};

        std::size_t run(state&, workspace&, span<const S> in, span<S> out) const noexcept {
            for (std::size_t i = 0; i < in.size(); ++i) {
                out[i] = in[i];
            }
            return in.size() / Ch;
        }
    };

    /// What an echo is designed from, in frames and in the stage's type.
    template <typename S>
    struct echo_spec {
        std::uint32_t frames;         ///< the time's whole frames
        S             fraction;       ///< its fraction of a frame, [0, 1), 0 at the longest; a truncated read drops it
        std::uint32_t longest_frames; ///< the longest whole time its states are bound for
        std::uint32_t glide_frames;   ///< frames to come within 1 % of a new time; 0 jumps
        S             feedback;       ///< (-1, 1)
        S             mix;            ///< 0 dry to 1 wet, at equal power
        std::uint32_t ramp_frames;    ///< frames the feedback and the mix take to a new value
    };

    /// An echo's design.
    template <typename S, delay_read Read, std::size_t Chunk>
    class echo_design {
      public:
        using read_type = delay_read_weights<S, Read>;

        static catenae::expected<echo_design, catenae::status> from_spec(const echo_spec<S>& spec) noexcept {
            if (!(spec.fraction >= S(0) && spec.fraction < S(1)) || !(spec.feedback > S(-1) && spec.feedback < S(1))
                || !(spec.mix >= S(0) && spec.mix <= S(1))) {
                return catenae::unexpected(catenae::status::invalid_argument);
            }
            if (spec.glide_frames > (1u << 24) || spec.ramp_frames > (1u << 24)) {
                return catenae::unexpected(catenae::status::out_of_range);
            }
            const S f = Read == delay_read::truncated ? S(0) : spec.fraction;
            if (spec.frames < least_time<Read, Chunk> || spec.frames > spec.longest_frames
                || (spec.frames == spec.longest_frames && f > S(0)) || spec.longest_frames > 0x7FFFFFFFu - line_reach<Read>) {
                return catenae::unexpected(catenae::status::out_of_range);
            }
            echo_design d;
            d.m_read     = weights_of<S, Read>(spec.frames, f);
            d.m_longest  = spec.longest_frames;
            d.m_glide    = spec.glide_frames;
            const double a = spec.glide_frames == 0 ? 1.0 : 1.0 - std::exp(-6.638352067993813 / spec.glide_frames);
            // The double pole's two words, rounded so the poles stay real: decay d = 1 - 2a rounded
            // once, then pull p = (1 - d)^2 / 4 rounded toward zero, checked in the stored words:
            // 1 - d as a sum and its error (Fast2Sum, |1| >= |d|), (1 - d)^2 - 4p by fma and the
            // error's term, stepped down while it is negative (the audit's finding 14: in double
            // the rounding was never checked, and 8,153,462 glides to 2^24 had complex poles).
            d.m_a        = static_cast<S>(a);
            d.m_decay    = static_cast<S>(1.0 - 2.0 * a);
            const double dd   = static_cast<double>(d.m_decay);
            const double gap  = 1.0 - dd;
            const double gerr = (1.0 - gap) - dd;
            d.m_pull     = static_cast<S>(gap * gap * 0.25);
            while (d.m_pull > S(0)
                   && std::fma(gap, gap, -4.0 * static_cast<double>(d.m_pull)) + 2.0 * gap * gerr < 0.0) {
                d.m_pull = std::nextafter(d.m_pull, S(0));
            }
            d.m_feedback = spec.feedback;
            d.m_mix      = spec.mix;
            d.m_dry      = mix_gain(spec.mix);
            d.m_wet      = mix_gain(S(1) - spec.mix);
            d.m_ramp     = spec.ramp_frames;
            d.m_inverse  = spec.ramp_frames == 0 ? S(0) : S(1) / static_cast<S>(spec.ramp_frames);
            // E17: a repeat falls from the line's largest level, 1/(1 - |feedback|), to 1e-6 over
            // the longest time at the feedback, the loop's gain at most 1. The stage adds the loop
            // stage's tail to each period for its bound; the practical tail counts the period
            // alone. Both saturate at SIZE_MAX (finding 16).
            const double fb      = std::fabs(static_cast<double>(spec.feedback));
            const double repeats = fb > 0.0 ? std::ceil(std::log(1.0e-6 * (1.0 - fb)) / std::log(fb)) : 0.0;
            d.m_periods = repeats + 1.0;
            d.m_practical = saturate((static_cast<double>(spec.longest_frames) + 1.0) * d.m_periods + line_reach<Read>);
            return d;
        }

        const read_type& read() const noexcept { return m_read; }
        std::uint32_t longest_frames() const noexcept { return m_longest; }
        std::uint32_t glide_frames() const noexcept { return m_glide; }
        S a() const noexcept { return m_a; }
        S decay() const noexcept { return m_decay; }
        S pull() const noexcept { return m_pull; }
        S feedback() const noexcept { return m_feedback; }
        S mix() const noexcept { return m_mix; }
        S dry() const noexcept { return m_dry; }
        S wet() const noexcept { return m_wet; }
        std::uint32_t ramp_frames() const noexcept { return m_ramp; }
        S inverse_ramp() const noexcept { return m_inverse; }
        /// The repeats and one: the periods the tail counts.
        double periods() const noexcept { return m_periods; }
        std::size_t practical_tail_frames() const noexcept { return m_practical; }
        /// The time, whole frames and fraction, in the format: a controlled echo's rest value.
        S time() const noexcept { return static_cast<S>(m_read.frames) + m_read.fraction; }

        static std::size_t saturate(double frames) noexcept {
            return frames >= static_cast<double>(SIZE_MAX) ? SIZE_MAX : static_cast<std::size_t>(frames);
        }

      private:
        echo_design() noexcept = default;

        read_type     m_read{};
        std::uint32_t m_longest{};
        std::uint32_t m_glide{};
        S             m_a{};
        S             m_decay{};
        S             m_pull{};
        S             m_feedback{};
        S             m_mix{};
        S             m_dry{};
        S             m_wet{};
        std::uint32_t m_ramp{};
        S             m_inverse{};
        double        m_periods{};
        std::size_t   m_practical{};
    };

    /// The echo over `Ch` channels: a line in a backing, a glide, a loop stage run a chunk at a
    /// time, the feedback and the equal-power mix. `Controlled`: `run` takes the time in frames
    /// for each frame after `out`, the read point itself (E6), and the design's time is unread.
    template <typename S, std::size_t Ch, delay_read Read = delay_read::hermite, typename Loop = dc_blocker<S, Ch>,
              std::size_t Chunk = 32, bool Controlled = false>
    class echo : public catenae::one_to_one {
        static_assert(Chunk >= 1, "a chunk is a frame at least");
        using loop_traits = catenae::stage_traits<Loop>;

      public:
        static constexpr bool           has_exact_latency = false; ///< the dry path's 0, nominal (T6)
        static constexpr catenae::ratio exact_latency{0, 1};

        using input_port    = catenae::port<S, Ch>;
        using output_port   = catenae::port<S, Ch>;
        using design_type   = echo_design<S, Read, Chunk>;
        using read_type     = delay_read_weights<S, Read>;
        using backing_value = S;

        static constexpr bool is_in_place = true;

        /// A chunk's reads, the loop's output and the loop stage's own workspace: what a call
        /// needs (D50).
        struct workspace {
            S                             read[Chunk * Ch];
            S                             shaped[Chunk * Ch];
            typename Loop::workspace      loop;
        };

        struct state {
            S*            line;    ///< the backing, frame-interleaved; null until reset
            std::uint32_t length;  ///< the frames it was bound with
            std::uint32_t write;   ///< the frame the next input is written to
            std::int64_t  pos;     ///< the read point, Q32.32
            std::int64_t  target_pos; ///< the target, Q32.32
            S             speed;   ///< frames a frame
            std::uint32_t gliding; ///< 1 while the read point moves
            read_type     target;  ///< the time the read point glides to, and its weights
            S             fb_goal, fb_step, mix_goal, mix_step;
            std::uint32_t ramp_left;
            S             fb, dry, wet; ///< at rest
            S             held;    ///< the controlled form's last control, or the design's time
            typename loop_traits::state loop;
        };

        explicit echo(const design_type& design, const Loop& loop = Loop{}) noexcept
        : m_design(design), m_loop(loop) {}

        const design_type& design() const noexcept { return m_design; }
        void set_design(const design_type& design) noexcept { m_design = design; }

        catenae::stage_latency latency() const noexcept { return {0.0f, 0.0f}; }
        /// E17's bound: each period the longest, a frame and the loop stage's tail.
        std::size_t tail_frames() const noexcept {
            const double period = static_cast<double>(m_design.longest_frames()) + 1.0 + static_cast<double>(m_loop.tail_frames());
            return design_type::saturate(period * m_design.periods() + line_reach<Read>);
        }
        std::size_t practical_tail_frames() const noexcept { return m_design.practical_tail_frames(); }
        static constexpr float flush_residue() noexcept { return 1.0e-6f; }

        std::size_t backing_size() const noexcept {
            const std::size_t frames = static_cast<std::size_t>(m_design.longest_frames()) + line_reach<Read>;
            return frames > SIZE_MAX / Ch ? SIZE_MAX : frames * Ch;
        }

        void reset(state& st, span<S> backing) const noexcept {
            const std::size_t size = backing_size();
            for (std::size_t i = 0; i < size; ++i) {
                backing[i] = S{};
            }
            st        = state{};
            st.line   = backing.data();
            st.length = m_design.longest_frames() + line_reach<Read>;
            st.target = m_design.read();
            st.pos    = st.target_pos = to_pos(st.target);
            st.held   = m_design.time();
            st.fb_goal  = st.fb  = m_design.feedback();
            st.mix_goal = m_design.mix();
            st.dry      = m_design.dry();
            st.wet      = m_design.wet();
            loop_traits::reset(m_loop, st.loop);
        }

        template <bool C = Controlled, std::enable_if_t<!C, int> = 0>
        std::size_t run(state& st, workspace& ws, span<const S> in, span<S> out) const noexcept {
            return run_all(st, ws, in, out, nullptr);
        }

        template <bool C = Controlled, std::enable_if_t<C, int> = 0>
        std::size_t run(state& st, workspace& ws, span<const S> in, span<S> out, span<const S> time) const noexcept {
            const std::size_t frames = run_all(st, ws, in, out, time.data());
            if (frames != 0) {
                st.held = time[frames - 1];
            }
            return frames;
        }

        /// The held form (CAT-STAGE-021): the last control repeating, or the design's time.
        template <bool C = Controlled, std::enable_if_t<C, int> = 0>
        std::size_t run_held(state& st, workspace& ws, span<const S> in, span<S> out) const noexcept {
            return run_all(st, ws, in, out, nullptr);
        }

      private:
        static constexpr std::uint32_t k_least = least_time<Read, Chunk>;
        static constexpr S             k_two32  = S(4294967296.0);
        static constexpr S             k_two_32 = S(1.0 / 4294967296.0);

        /// A time as Q32.32, its fraction truncated: exact for a fraction of the format, whose
        /// largest below 1 times 2^32 is below 2^32 in either format.
        static std::int64_t to_pos(const read_type& r) noexcept {
            return static_cast<std::int64_t>((std::uint64_t{r.frames} << 32) | static_cast<std::uint32_t>(r.fraction * k_two32));
        }

        std::size_t run_all(state& st, workspace& ws, span<const S> in, span<S> out, const S* time) const noexcept {
            take_design(st);
            const std::size_t frames = in.size() / Ch;
            for (std::size_t done = 0; done < frames; done += Chunk) {
                const std::size_t n = frames - done < Chunk ? frames - done : Chunk;
                if constexpr (Controlled) {
                    read_controlled(st, ws, time != nullptr ? time + done : nullptr, n);
                }
                else if (st.gliding != 0) {
                    read_gliding(st, ws, n);
                }
                else {
                    read_rest(st, ws, n);
                }
                m_loop.run(st.loop, ws.loop, span<const S>(ws.read, n * Ch), span<S>(ws.shaped, n * Ch));
                if (st.ramp_left == 0) {
                    write_rest(st, ws, in.data() + done * Ch, out.data() + done * Ch, n);
                }
                else {
                    write_ramp(st, ws, in.data() + done * Ch, out.data() + done * Ch, n);
                }
            }
            return frames;
        }

        /// At the top of a call: a new time starts a glide from where the read point is, a new
        /// feedback or mix a ramp from where it is.
        void take_design(state& st) const noexcept {
            read_type next = m_design.read();
            const std::uint32_t most = st.length - line_reach<Read>;
            if (next.frames > most) {
                next = weights_of<S, Read>(most, S(0));
            }
            if (next.frames != st.target.frames || next.fraction != st.target.fraction) {
                st.target     = next;
                st.target_pos = to_pos(next);
                st.gliding    = 1;
            }
            if (m_design.glide_frames() == 0 && st.gliding != 0) {
                // A glide of 0 jumps, and a design of 0 set mid-glide ends it at once (finding 17).
                st.pos     = st.target_pos;
                st.speed   = S(0);
                st.gliding = 0;
            }
            if (m_design.feedback() != st.fb_goal || m_design.mix() != st.mix_goal) {
                const S left = static_cast<S>(st.ramp_left);
                const S fb   = st.ramp_left == 0 ? st.fb_goal : st.fb_goal - left * st.fb_step;
                const S mix  = st.ramp_left == 0 ? st.mix_goal : st.mix_goal - left * st.mix_step;
                st.fb_goal   = m_design.feedback();
                st.mix_goal  = m_design.mix();
                st.fb        = st.fb_goal;
                st.dry       = m_design.dry();
                st.wet       = m_design.wet();
                st.ramp_left = m_design.ramp_frames();
                st.fb_step   = (st.fb_goal - fb) * m_design.inverse_ramp();
                st.mix_step  = (st.mix_goal - mix) * m_design.inverse_ramp();
            }
        }

        /// The read r of channel c on the frame whose write index is w (not yet written).
        CATENAE_ALWAYS_INLINE static S read_at(const state& st, const read_type& r, std::uint32_t w, std::size_t c) noexcept {
            const std::uint32_t L    = st.length;
            const std::uint32_t back = r.frames + line_reach<Read>;
            std::uint32_t       b    = w >= back ? w - back : w + L - back; // the oldest frame read
            const S*            x    = st.line;
            if constexpr (taps<Read> == 1) {
                return x[b * Ch + c];
            }
            else {
                S y = S(0);
                if (b + taps<Read> <= L) {
                    for (std::size_t j = 0; j < taps<Read>; ++j) {
                        y += r.w[j] * x[(b + j) * Ch + c];
                    }
                }
                else {
                    for (std::size_t j = 0; j < taps<Read>; ++j) {
                        y += r.w[j] * x[b * Ch + c];
                        b = b + 1 == L ? 0 : b + 1;
                    }
                }
                return y;
            }
        }

        static void read_rest(const state& st, workspace& ws, std::size_t n) noexcept {
            const read_type& r = st.target;
            std::uint32_t    w = st.write;
            for (std::size_t f = 0; f < n; ++f) {
                for (std::size_t c = 0; c < Ch; ++c) {
                    ws.read[f * Ch + c] = read_at(st, r, w, c);
                }
                w = w + 1 == st.length ? 0 : w + 1;
            }
        }

        /// The read point held to the least and the longest time.
        CATENAE_ALWAYS_INLINE read_type held_read(std::int32_t whole, S frac, std::uint32_t most) const noexcept {
            if (whole < static_cast<std::int32_t>(k_least)) {
                return weights_of<S, Read>(k_least, S(0));
            }
            if (whole >= static_cast<std::int32_t>(most)) {
                return weights_of<S, Read>(most, S(0));
            }
            return weights_of<S, Read>(static_cast<std::uint32_t>(whole), frac);
        }

        void read_gliding(state& st, workspace& ws, std::size_t n) const noexcept {
            const std::uint32_t most  = st.length - line_reach<Read>;
            const S             decay = m_design.decay();
            const S             pull  = m_design.pull();
            constexpr S         eps   = S(1.0 / 1048576.0);
            const S             tq    = static_cast<S>(static_cast<std::uint32_t>(st.target_pos));
            const auto          tw    = static_cast<std::int32_t>(st.target.frames);
            std::uint32_t       w     = st.write;
            for (std::size_t f = 0; f < n; ++f) {
                const auto      whole = static_cast<std::int32_t>(st.pos >> 32);
                const S         qs    = static_cast<S>(static_cast<std::uint32_t>(st.pos));
                const read_type r     = st.gliding != 0 ? held_read(whole, qs * k_two_32, most) : st.target;
                for (std::size_t c = 0; c < Ch; ++c) {
                    ws.read[f * Ch + c] = read_at(st, r, w, c);
                }
                w = w + 1 == st.length ? 0 : w + 1;
                if (st.gliding != 0) {
                    const S e = static_cast<S>(whole - tw) + (qs - tq) * k_two_32;
                    const S v = st.speed;
                    // The step's magnitude as Q32.32, rounded away from zero: whole frames by a
                    // truncating conversion, the fraction (exact: m - k, k <= m) scaled and
                    // rounded up.
                    const bool          down = v < S(0);
                    const S             m    = down ? -v : v;
                    const auto          k    = static_cast<std::uint32_t>(m);
                    const S             s    = (m - static_cast<S>(k)) * k_two32;
                    const auto          u    = static_cast<std::uint32_t>(s);
                    const std::uint64_t mag  = (std::uint64_t{k} << 32) + u + (static_cast<S>(u) < s ? 1u : 0u);
                    st.pos   = down ? st.pos - static_cast<std::int64_t>(mag) : st.pos + static_cast<std::int64_t>(mag);
                    st.speed = decay * v - pull * e;
                    if (e < eps && e > -eps && v < eps && v > -eps) {
                        st.pos     = st.target_pos;
                        st.speed   = S(0);
                        st.gliding = 0;
                    }
                }
            }
        }

        /// A control held to the range in the format, then its whole frames again in integers:
        /// above 2^24 a `float` longest can round up past the line (finding 2). A null `time` is
        /// the held form.
        void read_controlled(const state& st, workspace& ws, const S* time, std::size_t n) const noexcept {
            const std::uint32_t most_frames = st.length - line_reach<Read>;
            const S             least       = static_cast<S>(k_least);
            const S             most        = static_cast<S>(most_frames);
            std::uint32_t       w           = st.write;
            for (std::size_t f = 0; f < n; ++f) {
                S t = time != nullptr ? time[f] : st.held;
                t   = t > least ? t : least; // and a NaN the least
                t   = t < most ? t : most;
                auto whole = static_cast<std::uint32_t>(t);
                S    frac  = t - static_cast<S>(whole);
                if (whole >= most_frames) {
                    whole = most_frames;
                    frac  = S(0);
                }
                const read_type r = weights_of<S, Read>(whole, frac);
                for (std::size_t c = 0; c < Ch; ++c) {
                    ws.read[f * Ch + c] = read_at(st, r, w, c);
                }
                w = w + 1 == st.length ? 0 : w + 1;
            }
        }

        static void write_rest(state& st, const workspace& ws, const S* in, S* out, std::size_t n) noexcept {
            const S       fb  = st.fb;
            const S       dry = st.dry;
            const S       wet = st.wet;
            std::uint32_t w   = st.write;
            for (std::size_t f = 0; f < n; ++f) {
                for (std::size_t c = 0; c < Ch; ++c) {
                    const S x           = in[f * Ch + c];
                    st.line[w * Ch + c] = x + fb * ws.shaped[f * Ch + c];
                    out[f * Ch + c]     = dry * x + wet * ws.read[f * Ch + c];
                }
                w = w + 1 == st.length ? 0 : w + 1;
            }
            st.write = w;
        }

        static void write_ramp(state& st, const workspace& ws, const S* in, S* out, std::size_t n) noexcept {
            std::uint32_t w = st.write;
            for (std::size_t f = 0; f < n; ++f) {
                S fb = st.fb, dry = st.dry, wet = st.wet;
                if (st.ramp_left != 0) {
                    st.ramp_left -= 1;
                    const S left = static_cast<S>(st.ramp_left);
                    fb           = st.fb_goal - left * st.fb_step;
                    const S x    = st.mix_goal - left * st.mix_step;
                    dry          = mix_gain(x);
                    wet          = mix_gain(S(1) - x);
                }
                for (std::size_t c = 0; c < Ch; ++c) {
                    const S x           = in[f * Ch + c];
                    st.line[w * Ch + c] = x + fb * ws.shaped[f * Ch + c];
                    out[f * Ch + c]     = dry * x + wet * ws.read[f * Ch + c];
                }
                w = w + 1 == st.length ? 0 : w + 1;
            }
            st.write = w;
        }

        design_type m_design;
        Loop        m_loop;
    };

} // namespace sketch


namespace catenae {

    template <typename S, std::size_t Ch>
    struct is_stage<sketch::dc_blocker<S, Ch>> : std::true_type {};

    template <typename S, std::size_t Ch>
    struct is_stage<sketch::no_loop<S, Ch>> : std::true_type {};

    template <typename S, std::size_t Ch, sketch::delay_read Read, typename Loop, std::size_t Chunk, bool Controlled>
    struct is_stage<sketch::echo<S, Ch, Read, Loop, Chunk, Controlled>> : std::true_type {};

} // namespace catenae

#endif // CATENAE_SKETCH_ECHO_SKETCH_H
