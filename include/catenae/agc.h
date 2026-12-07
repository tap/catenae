/// @file agc.h
/// @brief `agc`: a leveler, which brings a signal's level toward a target slowly, and holds its
/// gain while there is no signal.
///
/// Each frame's power is the sum over the channels, each weighed, of its square, taken of the
/// input or of a weighting's copy of it (a stage the `agc` holds and runs over the input, such
/// as K-weighting; what it writes is the level's alone, never the audio's). Two one-pole means
/// follow the power: an envelope over `gate_frames` and a mean over `integration_frames`. While
/// both are at or above the gate the gain moves toward the target less the mean's level, held
/// within the design's limits, by the attack's step when it falls and the release's when it
/// rises, its rounding carried so that a slow gain arrives; on every other frame it keeps its
/// bits. One gain, `exp` of it, multiplies every channel. A frame whose power is a NaN or
/// infinite moves nothing. It assumes that `in` and `out` are one buffer or do not overlap, that
/// the host's flush-to-zero setting is the one the build states, and that the compiler does not
/// reassociate floating-point arithmetic.
///
/// | Contract    |                                                                                         |
/// |-------------|-----------------------------------------------------------------------------------------|
/// | Ports       | `port<S, Ch>` in and out; the weighting's are `detector_port`                           |
/// | Ratio       | 1:1, in place, input group 1                                                            |
/// | Configured  | an `agc_design<S, Ch>` and the weighting, by value; `set_design()` and `weighting()`    |
/// |             | between calls                                                                           |
/// | State       | the envelope, the mean, the gain, its carry and the gain as applied, and the            |
/// |             | weighting's; at rest the first four 0 and the last 1, by `reset`                        |
/// | Workspace   | `Block` frames of the weighting's copy and the weighting's own; none when unweighted    |
/// | Arithmetic  | in S, with the runtime's `log` and `exp` for S, one of each on a frame on which the     |
/// |             | gain moves and neither on any other                                                     |
/// | Latency     | exactly 0: a frame's gain includes that frame's power                                   |
/// | Tail        | 0 frames: silence in is silence out                                                     |
/// | Formats     | float and double; q15, q31 and Q4.27 declare the contract and do not run yet            |
/// | Contraction | pinned with it off, as the dynamics family is                                           |
/// | Limits      | the gate does not tell noise from signal; near it the level reads low; a fluctuating    |
/// |             | signal settles off the target, each material of a programme by its own amount; nothing  |
/// |             | looks ahead; the times count the frames on which the gain moves; the channels' powers   |
/// |             | add; a frame that is not finite moves nothing; in float the mean stops short of a       |
/// |             | constant power                                                                          |
///
/// Its requirements, @reqref{CAT-AGC-001} to @reqref{CAT-AGC-041}, are in `requirements/agc.sdoc`,
/// its limits @reqref{CAT-AGC-033} to @reqref{CAT-AGC-041}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_AGC_H
#define CATENAE_AGC_H

#include <cmath>

#include "catenae/agc_design.h"
#include "catenae/detail/dynamics_kernel.h"
#include "catenae/detail/made.h"
#include "catenae/sanitize.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


/// No weighting: the level is the input's own, and no copy of it is made.
struct unweighted {};


namespace detail {

    /// What the level is taken of: the sample itself when floating, Q4.27 in every fixed format.
    template <typename S>
    using agc_detector_sample_t = std::conditional_t<format_traits<S>::is_fixed_point, q4_27, S>;

    /// What a weighting is: none, a stage, or neither (which the stage refuses).
    enum class agc_weighting_kind : std::uint8_t {
        none,
        stage,
        neither,
    };

    template <typename W>
    inline constexpr agc_weighting_kind k_agc_weighting_kind =
        std::is_same<W, unweighted>::value
            ? agc_weighting_kind::none
            : (is_stage<W>::value ? agc_weighting_kind::stage : agc_weighting_kind::neither);

    /// The checks of a weighting, each its own message; only a stage's traits are read.
    template <typename S, std::size_t Ch, typename W, agc_weighting_kind = k_agc_weighting_kind<W>>
    struct agc_weighting_check {
        using type = void;
    };

    template <typename S, std::size_t Ch, typename W>
    struct agc_weighting_check<S, Ch, W, agc_weighting_kind::neither> {
        static_assert(k_agc_weighting_kind<W> != agc_weighting_kind::neither,
                      "catenae: an agc's weighting is a stage over its detector_port, or unweighted");
        using type = void;
    };

    template <typename S, std::size_t Ch, typename W>
    struct agc_weighting_check<S, Ch, W, agc_weighting_kind::stage> {
        using traits   = stage_traits<W>;
        using detector = port<agc_detector_sample_t<S>, Ch>;
        static_assert(std::is_same<typename traits::input_port, detector>::value,
                      "catenae: an agc's weighting reads its detector_port, port<S, Ch> (port<q4_27, Ch> in fixed "
                      "point)");
        static_assert(std::is_same<typename traits::output_port, detector>::value,
                      "catenae: an agc's weighting writes its detector_port, port<S, Ch> (port<q4_27, Ch> in fixed "
                      "point)");
        static_assert(traits::rate_ratio.up == 1 && traits::rate_ratio.down == 1,
                      "catenae: an agc's weighting is 1:1, so that every frame in has a weighted frame");
        static_assert(traits::is_frame_synchronous,
                      "catenae: an agc's weighting is frame-synchronous, so that a weighted frame arrives in the "
                      "same call");
        using type = void;
    };

    /// What the gain's arithmetic is held in: S when floating; in fixed point a stand-in, until
    /// the integer arithmetic arrives.
    template <typename S>
    using agc_level_t = std::conditional_t<format_traits<S>::is_fixed_point, std::int32_t, storage_t<S>>;

    /// An agc's state and workspace: the detector's five values, and the weighting's state and
    /// a block of its copy where there is a weighting.
    template <typename S, std::size_t Ch, typename W, std::size_t Block, agc_weighting_kind = k_agc_weighting_kind<W>>
    struct agc_detector {
        /// What one instance remembers.
        struct state {
            agc_level_t<S> envelope; ///< q, a fast mean of the power
            agc_level_t<S> mean;     ///< m, a slow one
            agc_level_t<S> gain;     ///< g, nepers
            agc_level_t<S> carry;    ///< e, what the gain's last step could not add
            agc_level_t<S> applied;  ///< a, exp(g)
        };

        using workspace = no_workspace; ///< none: the level is the input's own
    };

    template <typename S, std::size_t Ch, typename W, std::size_t Block>
    struct agc_detector<S, Ch, W, Block, agc_weighting_kind::stage> {
        /// What one instance remembers.
        struct state {
            agc_level_t<S>                  envelope;  ///< q, a fast mean of the power
            agc_level_t<S>                  mean;      ///< m, a slow one
            agc_level_t<S>                  gain;      ///< g, nepers
            agc_level_t<S>                  carry;     ///< e, what the gain's last step could not add
            agc_level_t<S>                  applied;   ///< a, exp(g)
            typename stage_traits<W>::state weighting; ///< the weighting's own
        };

        /// What a call needs.
        struct workspace {
            std::array<agc_detector_sample_t<S>, Block * Ch> weighted; ///< the weighting's copy of a block
            typename stage_traits<W>::workspace              inner;    ///< the weighting's own
        };
    };

    /// What an agc holds: its design, then its weighting where it has one.
    template <typename S, std::size_t Ch, typename W>
    struct agc_held {
        agc_design<S, Ch> design;    ///< what it runs
        held_t<W>         weighting; ///< what it takes the level of
    };

    template <typename S, std::size_t Ch>
    struct agc_held<S, Ch, unweighted> {
        agc_design<S, Ch> design; ///< what it runs
    };

    /// Whether a power is finite, by its bits: a compiler told that no value is a NaN cannot
    /// remove the test.
    template <typename T>
    bool agc_finite(T x) noexcept {
        typename ieee_fields<T>::bits bits;
        std::memcpy(&bits, &x, sizeof bits); // a bit cast (DEV-006)
        return (bits & ieee_fields<T>::k_exponent) != ieee_fields<T>::k_exponent;
    }

    /// The detector's five values, as locals while a call runs.
    template <typename T>
    struct agc_values {
        T envelope; ///< q
        T mean;     ///< m
        T gain;     ///< g
        T carry;    ///< e
        T applied;  ///< a
    };

    /// One frame of the detector and the gain, from the frame's power: what the requirements'
    /// equations say, in their order.
    template <typename T, std::size_t Ch>
    void agc_step_frame(T power, const agc_numbers<T, Ch>& n, agc_values<T>& v) noexcept {
        if (!agc_finite(power)) {
            return;
        }
        v.envelope = to_rest(v.envelope + n.gate_step * (power - v.envelope));
        v.mean     = to_rest(v.mean + n.mean_step * (power - v.mean));
        if (!(v.envelope >= n.gate && v.mean >= n.gate)) {
            return;
        }
        const T level = T(0.5) * std::log(v.mean);
        const T asked = smaller(larger(n.target - level, n.min_gain), n.max_gain);
        // The gain and its carry as locals: `v.gain <` would read as the `gain` stage's template.
        T          g     = v.gain;
        T          e     = v.carry;
        const bool falls = asked < g;
        const T    step  = (falls ? n.attack_step : n.release_step) * (asked - g) - e;
        const T    t     = g + step;
        // The step is taken where it lands between the gain and the gain asked for; past that,
        // the gain is the gain asked for; the wrong way, it stays. Either way the carry is dropped.
        if (falls ? (t >= asked && t <= g) : (t >= g && t <= asked)) {
            e = (t - g) - step;
            g = t;
        }
        else {
            e = T{0};
            if (falls ? t < asked : t > asked) {
                g = asked;
            }
        }
        const T rest = k_dynamics_rest<T>;
        if (g < rest && g > -rest) {
            g = T{0};
            e = T{0};
        }
        v.gain    = g;
        v.carry   = e;
        v.applied = std::exp(g);
    }

    /// A frame's power: the weighted squares, the channels in ascending order.
    template <typename T, std::size_t Ch>
    T agc_power(const T* frame, const std::array<T, Ch>& weights) noexcept {
        T p = T{0};
        for (std::size_t c = 0; c < Ch; ++c) {
            p += weights[c] * (frame[c] * frame[c]);
        }
        return p;
    }

} // namespace detail


/// A leveler over `Ch` channels of S, its level taken of the input or of `Weighting`'s copy of it,
/// `Block` frames of that copy at a time.
template <typename S, std::size_t Ch, typename Weighting = unweighted, std::size_t Block = 64>
class agc : public one_to_one_immediate {
    static_assert(Block >= 1, "catenae: an agc's block is at least one frame");
    using checked    = typename detail::agc_weighting_check<S, Ch, Weighting>::type;
    using detector   = detail::agc_detector<S, Ch, Weighting, Block>;
    using value_type = storage_t<S>;
    using level_type = detail::agc_level_t<S>;

    static constexpr bool k_is_fixed    = format_traits<S>::is_fixed_point;
    static constexpr bool k_is_weighted = !std::is_same<Weighting, unweighted>::value;

  public:
    using input_port     = port<S, Ch>;                                ///< what it reads
    using output_port    = port<S, Ch>;                                ///< what it writes
    using detector_port  = port<detail::agc_detector_sample_t<S>, Ch>; ///< what a weighting reads and writes
    using design_type    = agc_design<S, Ch>;                          ///< what it is configured by
    using weighting_type = Weighting;                                  ///< what it takes the level of
    using state          = typename detector::state;                   ///< what an instance remembers
    using workspace      = typename detector::workspace;               ///< what a call needs

    static constexpr bool is_in_place = true;

    /// An agc running `design`, with no weighting.
    template <typename W = Weighting, std::enable_if_t<!k_is_weighted && std::is_same<W, Weighting>::value, int> = 0>
    explicit constexpr agc(const design_type& design) noexcept
    : m_held{design} {}

    /// An agc running `design`, its level taken of `weighting`'s copy of the input.
    template <typename W = Weighting, std::enable_if_t<k_is_weighted && std::is_same<W, Weighting>::value, int> = 0>
    constexpr agc(const design_type& design, const Weighting& weighting) noexcept
    : m_held{design, weighting} {}

    /// The stage of the design `design_type::make(spec)` makes, or the designer's status.
    /// Outside the audio path.
    template <typename W = Weighting, std::enable_if_t<!k_is_weighted && std::is_same<W, Weighting>::value, int> = 0>
    static expected<agc, status> make(const agc_spec& spec) noexcept {
        return detail::made<agc>(design_type::make(spec));
    }

    /// The stage of the design `design_type::make(spec, weights)` makes, or the designer's status.
    /// Outside the audio path.
    template <typename W = Weighting, std::enable_if_t<!k_is_weighted && std::is_same<W, Weighting>::value, int> = 0>
    static expected<agc, status> make(const agc_spec&                           spec,
                                      const typename design_type::weights_type& weights) noexcept {
        return detail::made<agc>(design_type::make(spec, weights));
    }

    /// The stage of the design `design_type::make(spec)` makes, over `weighting`, or the
    /// designer's status. Outside the audio path.
    template <typename W = Weighting, std::enable_if_t<k_is_weighted && std::is_same<W, Weighting>::value, int> = 0>
    static expected<agc, status> make(const agc_spec& spec, const Weighting& weighting) noexcept {
        return detail::made<agc>(design_type::make(spec), weighting);
    }

    /// The stage of the design `design_type::make(spec, weights)` makes, over `weighting`, or
    /// the designer's status. Outside the audio path.
    template <typename W = Weighting, std::enable_if_t<k_is_weighted && std::is_same<W, Weighting>::value, int> = 0>
    static expected<agc, status> make(const agc_spec& spec, const typename design_type::weights_type& weights,
                                      const Weighting& weighting) noexcept {
        return detail::made<agc>(design_type::make(spec, weights), weighting);
    }

    /// Any other call: chosen only when none of the four fits, and refused.
    template <typename... A>
    static expected<agc, status> make(const A&...) noexcept {
        static_assert(sizeof...(A) == 0 && sizeof...(A) != 0,
                      "catenae: an agc with a weighting is made with it, make(spec, weighting); one without is made "
                      "without, make(spec)");
        return unexpected(status::invalid_argument);
    }

    /// The design it runs.
    constexpr const design_type& design() const noexcept {
        return m_held.design;
    }

    /// A new design, applied from the next run() to the state as it stands. Between calls
    /// only; it cannot fail.
    constexpr void set_design(const design_type& design) noexcept {
        m_held.design = design;
    }

    /// The weighting it takes the level of.
    template <typename W = Weighting, std::enable_if_t<k_is_weighted && std::is_same<W, Weighting>::value, int> = 0>
    constexpr const Weighting& weighting() const noexcept {
        return m_held.weighting;
    }

    /// The weighting, to change between calls with its own `set_design()`.
    template <typename W = Weighting, std::enable_if_t<k_is_weighted && std::is_same<W, Weighting>::value, int> = 0>
    constexpr Weighting& weighting() noexcept {
        return m_held.weighting;
    }

    /// At rest: the envelope, the mean, the gain and its carry 0, the gain applied 1, and the
    /// weighting at its own rest.
    void reset(state& st) const noexcept {
        static_assert(!k_is_fixed, "catenae: a fixed-point agc arrives with its integer arithmetic: its contract is "
                                   "declared, and it does not run, make or take a table yet");
        if constexpr (!k_is_fixed) {
            st.envelope = level_type{0};
            st.mean     = level_type{0};
            st.gain     = level_type{0};
            st.carry    = level_type{0};
            st.applied  = level_type{1};
            if constexpr (k_is_weighted) {
                stage_traits<Weighting>::reset(m_held.weighting, st.weighting);
            }
        }
    }

    /// Every frame times its gain, the gain moved by the frame's level.
    std::size_t run(state& st, workspace& ws, span<const value_type> in, span<value_type> out) const noexcept {
        static_assert(!k_is_fixed, "catenae: a fixed-point agc arrives with its integer arithmetic: its contract is "
                                   "declared, and it does not run, make or take a table yet");
        if constexpr (!k_is_fixed) {
            return run_floating(st, ws, in, out);
        }
        else {
            return 0;
        }
    }

  private:
    /// `run` in a floating format.
    std::size_t run_floating(state& st, workspace& ws, span<const value_type> in, span<value_type> out) const noexcept {
        const std::size_t       frames = in.size() / Ch;
        const value_type* const from   = in.data();
        value_type* const       to     = out.data();
        // The loops index raw pointers, which span's audit check no longer sees: both are
        // checked here at audit.
        detail::check_audit(out.size() >= in.size(), check::index_out_of_range);
        detail::check_audit(one_or_apart(from, to, in.size()), check::buffers_overlap);
        const typename design_type::numbers_type& n = m_held.design.numbers();
        // Locals: a store through `out` may be a store to the state for all the compiler knows.
        detail::agc_values<level_type> v{st.envelope, st.mean, st.gain, st.carry, st.applied};
        if constexpr (k_is_weighted) {
            for (std::size_t done = 0; done < frames; done += Block) {
                const std::size_t piece = std::min(Block, frames - done);
                const std::size_t written =
                    m_held.weighting.run(st.weighting, ws.inner, span<const value_type>(from + done * Ch, piece * Ch),
                                         span<value_type>(ws.weighted.data(), piece * Ch));
                detail::check_audit(written == piece, check::invariant);
                // The piece's copy is whole before any of its frames is written, so in place the
                // weighting never reads a frame the gain has touched.
                for (std::size_t f = 0; f < piece; ++f) {
                    detail::agc_step_frame(detail::agc_power(ws.weighted.data() + f * Ch, n.weights), n, v);
                    for (std::size_t c = 0; c < Ch; ++c) {
                        to[(done + f) * Ch + c] = from[(done + f) * Ch + c] * v.applied;
                    }
                }
            }
        }
        else {
            static_cast<void>(ws);
            for (std::size_t f = 0; f < frames; ++f) {
                detail::agc_step_frame(detail::agc_power(from + f * Ch, n.weights), n, v);
                for (std::size_t c = 0; c < Ch; ++c) {
                    to[f * Ch + c] = from[f * Ch + c] * v.applied;
                }
            }
        }
        st.envelope = v.envelope;
        st.mean     = v.mean;
        st.gain     = v.gain;
        st.carry    = v.carry;
        st.applied  = v.applied;
        return frames;
    }

    /// Whether `count` samples at `a` and at `b` are one buffer or do not overlap, by
    /// address (relational operators on unrelated pointers are unspecified).
    static bool one_or_apart(const value_type* a, const value_type* b, std::size_t count) noexcept {
        const auto x     = reinterpret_cast<std::uintptr_t>(a);
        const auto y     = reinterpret_cast<std::uintptr_t>(b);
        const auto bytes = count * sizeof(value_type);
        return x == y || x + bytes <= y || y + bytes <= x;
    }

    detail::agc_held<S, Ch, Weighting> m_held; // the design, then the weighting: all this holds
};


template <typename S, std::size_t Ch, typename Weighting, std::size_t Block>
struct is_stage<agc<S, Ch, Weighting, Block>> : std::true_type {};

/// A view the weighting holds is the stage's.
template <typename S, std::size_t Ch, typename Weighting, std::size_t Block>
struct holds_view<agc<S, Ch, Weighting, Block>> : holds_view<Weighting> {};

/// Around a chain the stage is held as a chain is: its configuration is not bounded.
template <typename S, std::size_t Ch, typename Weighting, std::size_t Block>
struct is_chain<agc<S, Ch, Weighting, Block>> : is_chain<Weighting> {};


CATENAE_END_NAMESPACE

#endif // CATENAE_AGC_H
