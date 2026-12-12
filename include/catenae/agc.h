/// @file agc.h
/// @brief `agc`: a leveler, which brings a signal's level toward a target slowly, and holds its
/// gain while there is no signal.
///
/// Each frame's power is the sum over the channels, each weighed, of its square, taken of the input
/// or of a weighting's copy of it (a stage the `agc` holds and runs over the input, such as
/// K-weighting; what it writes is the level's alone, never the audio's), or with `detect::key<K>`
/// of a key, K channels of a second signal it reads and does not output, and with
/// `detect::key<K, W>` of a weighting's copy of the key; a key is silence where it runs held, in a
/// flush, and the gain holds. Two one-pole means follow the power: an envelope over `gate_frames` and a mean over
/// `integration_frames`. While both are at or above the gate the gain moves toward the target less
/// the mean's level, held within the design's limits, by the attack's step when it falls and the
/// release's when it rises, its rounding carried so that a slow gain arrives; on every other frame
/// it keeps its bits. One gain, `exp` of it, multiplies every channel. A frame whose power is a NaN
/// or infinite moves nothing. In q15, q31 and Q4.27 the level is taken of a Q4.27 copy of the
/// input, `convert`'s bits, which the weighting runs over in place; the power is exact in units of
/// 2^-P of full scale squared, floored once; each mean and the gain carry what a step's floor took;
/// the level and the gain are bits of amplitude in Q7.24, through the log domain's `log2` and
/// `exp2`; and the output is the input times the gain in Q4.27, rounded once and saturated. It
/// assumes that `in` and `out` are one buffer or do not overlap, that the host's flush-to-zero
/// setting is the one the build states, and that the compiler does not reassociate floating-point
/// arithmetic.
///
/// | Contract    |                                                                                         |
/// |-------------|-----------------------------------------------------------------------------------------|
/// | Ports       | `port<S, Ch>` in and out; the weighting's are `detector_port`; a key `port<S, K>`       |
/// | Ratio       | 1:1, in place, input group 1                                                            |
/// | Configured  | an `agc_design<S, Ch>` and the weighting, by value; `set_design()` and `weighting()`    |
/// |             | between calls. The weighting may be written `detect::input<W>`, `detect::input<>` for   |
/// |             | none: a second type with the same bits. Over a key, an `agc_design<S, K>`, its weights  |
/// |             | the key's                                                                               |
/// | State       | the envelope, the mean, the gain, its carry and the gain as applied, and the            |
/// |             | weighting's; at rest the first four 0 and the last 1, by `reset`; in fixed point the    |
/// |             | means' carries too, 40 bytes, and the gain applied 2^27                                  |
/// | Workspace   | `Chunk` frames of the weighting's copy and the weighting's own; none when unweighted.   |
/// |             | In q15 and q31 the weighting runs in place over the copy, or the stage does not compile |
/// | Arithmetic  | in S, with the runtime's `log` and `exp` for S, one of each on a frame on which the     |
/// |             | gain moves and neither on any other; in fixed point integers alone, 32 by 32-bit        |
/// |             | products, the log domain's `log2_q7_24` and `exp2_q4_27`, no FPU and no libm            |
/// | Held        | a key of zeros, a weighting fed them: the gate is unmet and the gain holds              |
/// | Latency     | exactly 0: a frame's gain includes that frame's power                                   |
/// | Tail        | 0 frames: silence in is silence out                                                     |
/// | Formats     | float, double, q15, q31 and Q4.27                                                       |
/// | Contraction | pinned with it off, as the dynamics family is                                           |
/// | Limits      | the gate does not tell noise from signal; near it the level reads low; a fluctuating    |
/// |             | signal settles off the target, each material of a programme by its own amount; nothing  |
/// |             | looks ahead; the times count the frames on which the gain moves; the channels' powers   |
/// |             | add; a frame that is not finite moves nothing; in float the mean stops short of a       |
/// |             | constant power. In fixed point a time runs at its step in Q0.32; the gate is rounded to |
/// |             | the power's units and the level read near them; the gain applied is within half a unit  |
/// |             | of Q4.27; the output saturates at the word; a weight is held in Q2.14; a Q4.27 input    |
/// |             | above full scale has no headroom for its weighting. A mono key of a stereo programme    |
/// |             | reads 3.01 dB low                                                                       |
///
/// Its requirements, @reqref{CAT-AGC-001} to @reqref{CAT-AGC-070}, are in `requirements/agc.sdoc`,
/// its limits @reqref{CAT-AGC-033} to @reqref{CAT-AGC-041}, @reqref{CAT-AGC-058} to
/// @reqref{CAT-AGC-064} and @reqref{CAT-AGC-070}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_AGC_H
#define CATENAE_AGC_H

#include <cmath>

#include "catenae/agc_design.h"
#include "catenae/convert.h"
#include "catenae/detail/dynamics_kernel.h"
#include "catenae/detect.h"
#include "catenae/sanitize.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


/// No weighting: the level is the input's own, and no copy of it is made.
struct unweighted {};


namespace detail {

    /// What the level is taken of: the sample itself when floating, Q4.27 in every fixed format.
    template <typename S>
    using agc_detector_sample_t = detector_sample_t<S>;

    /// A detect form's filter as a weighting: itself, `unweighted` where the form has none.
    template <typename F>
    struct agc_weighting_from {
        using type = F;
    };

    template <>
    struct agc_weighting_from<detect::unfiltered> {
        using type = unweighted;
    };

    /// The weighting a third argument names: itself, or a detect form's filter. A form of the input
    /// is a second spelling of the weighting, and a type of its own; a form of a key names a key.
    template <typename W>
    struct agc_weighting_of {
        using type = W;
    };

    template <typename F>
    struct agc_weighting_of<detect::input<F>> {
        using type = typename agc_weighting_from<F>::type;
    };

    template <std::size_t K, typename F>
    struct agc_weighting_of<detect::key<K, F>> {
        using type = typename agc_weighting_from<F>::type;
    };

    template <typename W>
    using agc_weighting_t = typename agc_weighting_of<W>::type;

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
        static_assert(!format_traits<S>::is_fixed_point || std::is_same<S, q4_27>::value || traits::is_in_place,
                      "catenae: in q15 and q31 an agc's weighting runs in place over the detector's Q4.27 copy");
        static_assert(!traits::has_key, "catenae: agc<>'s weighting takes no key");
        static_assert(!traits::has_controls, "catenae: agc<>'s weighting takes no control");
        using type = void;
    };

    /// An agc's state and workspace over `Ch` detected channels: the detector's values, and the
    /// weighting's state and a chunk of its copy where there is a weighting, with a chunk of silence
    /// beside it where a keyed stage's weighting reads the detected signal and is not in place.
    template <typename S, std::size_t Ch, typename W, std::size_t Chunk, bool Keyed,
              agc_weighting_kind = k_agc_weighting_kind<W>, bool = format_traits<S>::is_fixed_point>
    struct agc_detector {
        /// What one instance remembers.
        struct state {
            storage_t<S> envelope; ///< q, a fast mean of the power
            storage_t<S> mean;     ///< m, a slow one
            storage_t<S> gain;     ///< g, nepers
            storage_t<S> carry;    ///< e, what the gain's last step could not add
            storage_t<S> applied;  ///< a, exp(g)
        };

        using workspace = no_workspace; ///< none: the level is the input's own
    };

    template <typename S, std::size_t Ch, typename W, std::size_t Chunk, bool Keyed>
    struct agc_detector<S, Ch, W, Chunk, Keyed, agc_weighting_kind::stage, false> {
        /// What one instance remembers.
        struct state {
            storage_t<S>                    envelope;  ///< q, a fast mean of the power
            storage_t<S>                    mean;      ///< m, a slow one
            storage_t<S>                    gain;      ///< g, nepers
            storage_t<S>                    carry;     ///< e, what the gain's last step could not add
            storage_t<S>                    applied;   ///< a, exp(g)
            typename stage_traits<W>::state weighting; ///< the weighting's own
        };

        /// What a call needs.
        struct plain_workspace {
            std::array<storage_t<S>, Chunk * Ch> weighted; ///< the weighting's copy of a chunk
            typename stage_traits<W>::workspace  inner;    ///< the weighting's own
        };

        /// What a call needs, and a chunk of silence a flush feeds the weighting.
        struct silent_workspace {
            std::array<storage_t<S>, Chunk * Ch> weighted; ///< the weighting's copy of a chunk
            typename stage_traits<W>::workspace  inner;    ///< the weighting's own
            std::array<storage_t<S>, Chunk * Ch> silence;  ///< what a flush feeds it
        };

        using workspace = std::conditional_t<k_detect_needs_silence<S, W, Keyed>, silent_workspace, plain_workspace>;
    };

    template <typename S, std::size_t Ch, typename W, std::size_t Chunk, bool Keyed>
    struct agc_detector<S, Ch, W, Chunk, Keyed, agc_weighting_kind::none, true> {
        /// What one instance remembers: in the power's units, bits in Q7.24 and Q4.27.
        struct state {
            std::uint64_t envelope;       ///< q, a fast mean of the power
            std::uint64_t mean;           ///< m, a slow one
            std::uint32_t envelope_carry; ///< what the envelope's last step could not add
            std::uint32_t mean_carry;     ///< the mean's
            std::int32_t  gain;           ///< g, bits in Q7.24
            std::uint32_t carry;          ///< e, what the gain's last step could not add
            std::int32_t  applied;        ///< 2^g in Q4.27
        };

        using workspace = no_workspace; ///< none: the copy is made a sample at a time
    };

    template <typename S, std::size_t Ch, typename W, std::size_t Chunk, bool Keyed>
    struct agc_detector<S, Ch, W, Chunk, Keyed, agc_weighting_kind::stage, true> {
        /// What one instance remembers: in the power's units, bits in Q7.24 and Q4.27.
        struct state {
            std::uint64_t                   envelope;       ///< q, a fast mean of the power
            std::uint64_t                   mean;           ///< m, a slow one
            std::uint32_t                   envelope_carry; ///< what the envelope's last step could not add
            std::uint32_t                   mean_carry;     ///< the mean's
            std::int32_t                    gain;           ///< g, bits in Q7.24
            std::uint32_t                   carry;          ///< e, what the gain's last step could not add
            std::int32_t                    applied;        ///< 2^g in Q4.27
            typename stage_traits<W>::state weighting;      ///< the weighting's own
        };

        /// What a call needs.
        struct plain_workspace {
            std::array<std::int32_t, Chunk * Ch> weighted; ///< the Q4.27 copy of a chunk, weighted
            typename stage_traits<W>::workspace  inner;    ///< the weighting's own
        };

        /// What a call needs, and a chunk of silence a flush feeds the weighting.
        struct silent_workspace {
            std::array<std::int32_t, Chunk * Ch> weighted; ///< the Q4.27 copy of a chunk, weighted
            typename stage_traits<W>::workspace  inner;    ///< the weighting's own
            std::array<std::int32_t, Chunk * Ch> silence;  ///< what a flush feeds it
        };

        using workspace = std::conditional_t<k_detect_needs_silence<S, W, Keyed>, silent_workspace, plain_workspace>;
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

    /// The integer detector's values, as locals while a call runs.
    struct agc_fixed_values {
        std::uint64_t envelope;       ///< q
        std::uint64_t mean;           ///< m
        std::uint32_t envelope_carry; ///< the envelope's carry
        std::uint32_t mean_carry;     ///< the mean's
        std::int32_t  gain;           ///< g
        std::uint32_t carry;          ///< e
        std::int32_t  applied;        ///< 2^g
    };

    /// The low 32 bits of a uint64.
    inline constexpr std::uint64_t k_agc_low = 0xFFFFFFFFu;

    /// A sample's copy in Q4.27: `convert<S, q4_27>`'s bits.
    template <typename S>
    std::int32_t agc_copy(storage_t<S> x) noexcept {
        if constexpr (std::is_same<S, q4_27>::value) {
            return x;
        }
        else {
            return converter<S, q4_27>{}(x);
        }
    }

    /// A frame's power in units of 2^-P of full scale squared: the sum over the channels of each
    /// weight in Q2.14 times its copy squared, exact, floored once by 2^s. Each square's two
    /// halves are weighed and summed apart, so every product is 32 by 32 bits; below 2^62.
    template <typename S, std::size_t Ch>
    std::uint64_t agc_power_fixed(const storage_t<S>* frame, const std::array<std::uint16_t, Ch>& weights) noexcept {
        std::uint64_t high = 0;
        std::uint64_t low  = 0;
        for (std::size_t c = 0; c < Ch; ++c) {
            const std::int64_t  x      = agc_copy<S>(frame[c]);
            const auto          square = static_cast<std::uint64_t>(x * x);
            const std::uint64_t w      = weights[c];
            high += (square >> 32u) * w;
            low += (square & k_agc_low) * w;
        }
        constexpr auto s = static_cast<unsigned>(k_agc_power_shift<Ch>);
        return (high << (32u - s)) + (low >> s);
    }

    /// A one-pole of x with its carry r: y + floor((a (x - y) + r) / 2^32), a = 2^32 - k, taken as
    /// x + floor((r - k (x - y)) / 2^32) in 32 by 32-bit products, r becoming the remainder. x and
    /// y are below 2^62, and y lands between them.
    inline void agc_one_pole(std::uint64_t& y, std::uint32_t& r, std::uint64_t x, std::uint32_t k) noexcept {
        const std::int64_t  d     = static_cast<std::int64_t>(x) - static_cast<std::int64_t>(y);
        const std::int64_t  whole = shift_right(d, 32); // floor, in [-2^30, 2^30)
        const std::uint64_t part  = (static_cast<std::uint64_t>(d) & k_agc_low) * k;
        const std::int64_t  low   = static_cast<std::int64_t>(r) - static_cast<std::int64_t>(part & k_agc_low);
        y = static_cast<std::uint64_t>(static_cast<std::int64_t>(x) - whole * static_cast<std::int64_t>(k)
                                       - static_cast<std::int64_t>(part >> 32u) + shift_right(low, 32));
        r = static_cast<std::uint32_t>(static_cast<std::uint64_t>(low) & k_agc_low);
    }

    /// log2 of m, at least 1, in Q7.24: `log2_q7_24` of the 32 bits from m's leading one, plus
    /// their place.
    inline std::int32_t agc_log2(std::uint64_t m) noexcept {
        const auto high = static_cast<std::uint32_t>(m >> 32u);
        if (high != 0u) {
            const int z = leading_zeros(high);
            return log2_q7_24(static_cast<std::uint32_t>(m >> static_cast<unsigned>(32 - z))) + (32 - z) * k_log_one;
        }
        const auto low = static_cast<std::uint32_t>(m);
        const int  z   = leading_zeros(low);
        return log2_q7_24(low << static_cast<unsigned>(z)) - z * k_log_one;
    }

    /// The gain's step with its carry e: g + floor((a (d - g) + e) / 2^32), a = 2^32 - k, taken as
    /// d + floor((e - k (d - g)) / 2^32) with d - g widened to 64 bits, e becoming the remainder.
    /// g lands between itself and d.
    inline void agc_gain_step(std::int32_t& g, std::uint32_t& e, std::int32_t d, std::uint32_t k) noexcept {
        const std::int64_t t =
            static_cast<std::int64_t>(e) - static_cast<std::int64_t>(k) * (static_cast<std::int64_t>(d) - g);
        g = d + narrow<std::int32_t>(shift_right(t, 32));
        e = static_cast<std::uint32_t>(static_cast<std::uint64_t>(t) & k_agc_low);
    }

    /// One frame of the integer detector and the gain, from the frame's power: what the
    /// requirements' equations say, in their order.
    template <std::size_t Ch>
    void agc_step_fixed(std::uint64_t power, const agc_numbers<std::int32_t, Ch>& n, agc_fixed_values& v) noexcept {
        agc_one_pole(v.envelope, v.envelope_carry, power, n.gate_coefficient);
        agc_one_pole(v.mean, v.mean_carry, power, n.mean_coefficient);
        if (v.envelope < n.gate || v.mean < n.gate) {
            return;
        }
        // The level in bits of amplitude, (log2(m) - P) / 2, floored; the gain asked for within
        // the limits.
        const std::int32_t level = shift_right(agc_log2(v.mean) - k_agc_power_bits<Ch> * k_log_one, 1);
        const std::int32_t asked = smaller(larger(n.target - level, n.min_gain), n.max_gain);
        agc_gain_step(v.gain, v.carry, asked, asked < v.gain ? n.attack_coefficient : n.release_coefficient);
        v.applied = exp2_q4_27(v.gain);
    }

} // namespace detail


/// A leveler over `Ch` channels of S, its level taken of the input or of `Weighting`'s copy of it,
/// `Chunk` frames of that copy at a time. `Weighting` is written alone, or as a detect form,
/// `detect::input<W>` or `detect::input<>`, a second type with the bits of the first; or as
/// `detect::key<K>` or `detect::key<K, W>`, the level taken of a key of K channels or of its copy.
template <typename S, std::size_t Ch, typename Form = unweighted, std::size_t Chunk = 64>
class agc : public detail::detect_key<typename detail::detect_key_of<S, Ch, Form>::type> {
    using weighting_stage                   = detail::agc_weighting_t<Form>;         // what the form names
    static constexpr std::size_t k_detected = detail::k_detected_channels<Form, Ch>; // the detected channels
    static constexpr bool        k_is_keyed = detail::k_detect_is_keyed<Form>;
    static_assert(!detail::k_detect_key_is_empty<Form>, "catenae: a detector's key has at least one channel");
    static_assert(Chunk >= 1, "catenae: an agc's chunk is at least one frame");
    using checked    = typename detail::agc_weighting_check<S, k_detected, weighting_stage>::type;
    using detector   = detail::agc_detector<S, k_detected, weighting_stage, Chunk, k_is_keyed>;
    using value_type = storage_t<S>;
    using copy_type  = storage_t<detail::agc_detector_sample_t<S>>;

    static constexpr bool k_is_fixed    = format_traits<S>::is_fixed_point;
    static constexpr bool k_is_weighted = !std::is_same<weighting_stage, unweighted>::value;

  public:
    using input_port     = port<S, Ch>;                                        ///< what it reads
    using output_port    = port<S, Ch>;                                        ///< what it writes
    using detector_port  = port<detail::agc_detector_sample_t<S>, k_detected>; ///< what a weighting reads and writes
    using design_type    = agc_design<S, k_detected>;                          ///< what it is configured by
    using weighting_type = weighting_stage;                                    ///< what it takes the level of
    using state          = typename detector::state;                           ///< what an instance remembers
    using workspace      = typename detector::workspace;                       ///< what a call needs

    static constexpr bool is_in_place = true;

    /// An agc running `design`, with no weighting.
    template <typename W                                                                       = weighting_stage,
              std::enable_if_t<!k_is_weighted && std::is_same<W, weighting_stage>::value, int> = 0>
    explicit constexpr agc(const design_type& design) noexcept
    : m_held{design} {}

    /// An agc running `design`, its level taken of `weighting`'s copy of the input.
    template <typename W                                                                      = weighting_stage,
              std::enable_if_t<k_is_weighted && std::is_same<W, weighting_stage>::value, int> = 0>
    constexpr agc(const design_type& design, const weighting_stage& weighting) noexcept
    : m_held{design, weighting} {}

    /// The stage of the design `design_type::from_spec(spec)` makes, or the designer's status.
    /// Outside the audio path.
    template <typename W                                                                       = weighting_stage,
              std::enable_if_t<!k_is_weighted && std::is_same<W, weighting_stage>::value, int> = 0>
    static expected<agc, status> from_spec(const agc_spec& spec) noexcept {
        return made<agc>(design_type::from_spec(spec));
    }

    /// The stage of the design `design_type::from_spec(spec, weights)` makes, or the designer's status.
    /// Outside the audio path.
    template <typename W                                                                       = weighting_stage,
              std::enable_if_t<!k_is_weighted && std::is_same<W, weighting_stage>::value, int> = 0>
    static expected<agc, status> from_spec(const agc_spec&                           spec,
                                           const typename design_type::weights_type& weights) noexcept {
        return made<agc>(design_type::from_spec(spec, weights));
    }

    /// The stage of the design `design_type::from_spec(spec)` makes, over `weighting`, or the
    /// designer's status. Outside the audio path.
    template <typename W                                                                      = weighting_stage,
              std::enable_if_t<k_is_weighted && std::is_same<W, weighting_stage>::value, int> = 0>
    static expected<agc, status> from_spec(const agc_spec& spec, const weighting_stage& weighting) noexcept {
        return made<agc>(design_type::from_spec(spec), weighting);
    }

    /// The stage of the design `design_type::from_spec(spec, weights)` makes, over `weighting`, or
    /// the designer's status. Outside the audio path.
    template <typename W                                                                      = weighting_stage,
              std::enable_if_t<k_is_weighted && std::is_same<W, weighting_stage>::value, int> = 0>
    static expected<agc, status> from_spec(const agc_spec& spec, const typename design_type::weights_type& weights,
                                           const weighting_stage& weighting) noexcept {
        return made<agc>(design_type::from_spec(spec, weights), weighting);
    }

    /// Any other call: chosen only when none of the four fits, and refused.
    template <typename... A>
    static expected<agc, status> from_spec(const A&...) noexcept {
        static_assert(
            sizeof...(A) == 0 && sizeof...(A) != 0,
            "catenae: an agc with a weighting is made with it, from_spec(spec, weighting); one without is made "
            "without, from_spec(spec)");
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
    template <typename W                                                                      = weighting_stage,
              std::enable_if_t<k_is_weighted && std::is_same<W, weighting_stage>::value, int> = 0>
    constexpr const weighting_stage& weighting() const noexcept {
        return m_held.weighting;
    }

    /// The weighting, to change between calls with its own `set_design()`.
    template <typename W                                                                      = weighting_stage,
              std::enable_if_t<k_is_weighted && std::is_same<W, weighting_stage>::value, int> = 0>
    constexpr weighting_stage& weighting() noexcept {
        return m_held.weighting;
    }

    /// At rest: the envelope, the mean, the gain and its carry 0, the gain applied 1, and the
    /// weighting at its own rest.
    void reset(state& st) const noexcept {
        if constexpr (k_is_fixed) {
            st.envelope       = 0u;
            st.mean           = 0u;
            st.envelope_carry = 0u;
            st.mean_carry     = 0u;
            st.gain           = 0;
            st.carry          = 0u;
            st.applied        = detail::k_gain_one;
        }
        else {
            st.envelope = value_type{0};
            st.mean     = value_type{0};
            st.gain     = value_type{0};
            st.carry    = value_type{0};
            st.applied  = value_type{1};
        }
        if constexpr (k_is_weighted) {
            stage_traits<weighting_stage>::reset(m_held.weighting, st.weighting);
        }
    }

    /// Every frame times its gain, the gain moved by the frame's level.
    template <bool B = k_is_keyed, std::enable_if_t<!B, int> = 0>
    std::size_t run(state& st, workspace& ws, span<const value_type> in, span<value_type> out) const noexcept {
        // The loops index raw pointers, which span's audit check no longer sees: both are
        // checked here at audit.
        detail::check_audit(out.size() >= in.size(), check::index_out_of_range);
        detail::check_audit(one_or_apart(in.data(), out.data(), in.size()), check::buffers_overlap);
        return work(st, ws, in, out, in.data());
    }

    /// Every frame times its gain, the gain moved by the level of the key's frame, `k_detected` values.
    template <bool B = k_is_keyed, std::enable_if_t<B, int> = 0>
    std::size_t run(state& st, workspace& ws, span<const value_type> in, span<value_type> out,
                    span<const value_type> key) const noexcept {
        detail::check_audit(out.size() >= in.size(), check::index_out_of_range);
        detail::check_audit(one_or_apart(in.data(), out.data(), in.size()), check::buffers_overlap);
        detail::check_audit(key.size() >= in.size() / Ch * k_detected, check::index_out_of_range);
        return work(st, ws, in, out, key.data());
    }

    /// Every frame times its gain, the key silent: a flush.
    template <bool B = k_is_keyed, std::enable_if_t<B, int> = 0>
    std::size_t run_held(state& st, workspace& ws, span<const value_type> in, span<value_type> out) const noexcept {
        detail::check_audit(out.size() >= in.size(), check::index_out_of_range);
        detail::check_audit(one_or_apart(in.data(), out.data(), in.size()), check::buffers_overlap);
        return work(st, ws, in, out, nullptr);
    }

  private:
    /// The frames of a call, their level taken of `detected`, `k_detected` values a frame, or of silence
    /// where it is null.
    std::size_t work(state& st, workspace& ws, span<const value_type> in, span<value_type> out,
                     const value_type* detected) const noexcept {
        if constexpr (k_is_fixed) {
            return run_fixed(st, ws, in, out, detected);
        }
        else {
            return run_floating(st, ws, in, out, detected);
        }
    }

    /// What a weighting reads of a chunk of `samples` values at `done` frames: the detected
    /// signal, or silence in a flush, written where the weighting runs.
    static const copy_type* weighting_source(workspace& ws, const copy_type* detected, std::size_t done,
                                             std::size_t samples) noexcept {
        if (detected != nullptr) {
            return detected + done * k_detected;
        }
        copy_type* zeros = ws.weighted.data();
        if constexpr (detail::k_detect_needs_silence<S, weighting_stage, k_is_keyed>) {
            zeros = ws.silence.data();
        }
        for (std::size_t i = 0; i < samples; ++i) {
            zeros[i] = copy_type{};
        }
        return zeros;
    }

    /// `run` in a floating format.
    std::size_t run_floating(state& st, workspace& ws, span<const value_type> in, span<value_type> out,
                             const value_type* detected) const noexcept {
        const std::size_t                         frames = in.size() / Ch;
        const value_type* const                   from   = in.data();
        value_type* const                         to     = out.data();
        const typename design_type::numbers_type& n      = m_held.design.numbers();
        // Locals: a store through `out` may be a store to the state for all the compiler knows.
        detail::agc_values<value_type> v{st.envelope, st.mean, st.gain, st.carry, st.applied};
        if constexpr (k_is_weighted) {
            for (std::size_t done = 0; done < frames; done += Chunk) {
                const std::size_t piece  = std::min(Chunk, frames - done);
                const value_type* source = weighting_source(ws, detected, done, piece * k_detected);
                const std::size_t written =
                    m_held.weighting.run(st.weighting, ws.inner, span<const value_type>(source, piece * k_detected),
                                         span<value_type>(ws.weighted.data(), piece * k_detected));
                detail::check_audit(written == piece, check::invariant);
                // The piece's copy is whole before any of its frames is written, so in place the
                // weighting never reads a frame the gain has touched.
                for (std::size_t f = 0; f < piece; ++f) {
                    detail::agc_step_frame(detail::agc_power(ws.weighted.data() + f * k_detected, n.weights), n, v);
                    for (std::size_t c = 0; c < Ch; ++c) {
                        to[(done + f) * Ch + c] = from[(done + f) * Ch + c] * v.applied;
                    }
                }
            }
        }
        else if (k_is_keyed && detected == nullptr) {
            static_cast<void>(ws);
            for (std::size_t f = 0; f < frames; ++f) {
                detail::agc_step_frame(value_type{0}, n, v);
                for (std::size_t c = 0; c < Ch; ++c) {
                    to[f * Ch + c] = from[f * Ch + c] * v.applied;
                }
            }
        }
        else {
            static_cast<void>(ws);
            for (std::size_t f = 0; f < frames; ++f) {
                detail::agc_step_frame(detail::agc_power(detected + f * k_detected, n.weights), n, v);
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

    /// The weighting over the `piece` frames of the detected signal from frame `done`, or over
    /// silence in a flush, its output in the workspace's copy; what it wrote.
    std::size_t weigh_fixed(state& st, workspace& ws, const value_type* detected, std::size_t done,
                            std::size_t piece) const noexcept {
        std::int32_t* const copy    = ws.weighted.data();
        const std::size_t   samples = piece * k_detected;
        if constexpr (std::is_same<S, q4_27>::value) {
            // The detected signal is the copy: the weighting reads it, or silence, and writes the workspace.
            return m_held.weighting.run(
                st.weighting, ws.inner,
                span<const std::int32_t>(weighting_source(ws, detected, done, samples), samples),
                span<std::int32_t>(copy, samples));
        }
        else {
            // The copy is made first, silence in a flush, and the weighting runs over it in place.
            for (std::size_t i = 0; i < samples; ++i) {
                copy[i] = detected == nullptr ? std::int32_t{0} : detail::agc_copy<S>(detected[done * k_detected + i]);
            }
            return m_held.weighting.run(st.weighting, ws.inner, span<const std::int32_t>(copy, samples),
                                        span<std::int32_t>(copy, samples));
        }
    }

    /// Frame `f` of `from` times the gain `applied`, into `to`.
    static void apply_fixed(const value_type* from, value_type* to, std::size_t f, std::int32_t applied) noexcept {
        for (std::size_t c = 0; c < Ch; ++c) {
            to[f * Ch + c] = detail::apply_q4_27(from[f * Ch + c], applied);
        }
    }

    /// `run` in fixed point: the level of the Q4.27 copy, the output `apply_q4_27` of the gain.
    std::size_t run_fixed(state& st, workspace& ws, span<const value_type> in, span<value_type> out,
                          const value_type* detected) const noexcept {
        const std::size_t                         frames = in.size() / Ch;
        const value_type* const                   from   = in.data();
        value_type* const                         to     = out.data();
        const typename design_type::numbers_type& n      = m_held.design.numbers();
        // Locals: a store through `out` may be a store to the state for all the compiler knows.
        detail::agc_fixed_values v{st.envelope, st.mean,  st.envelope_carry, st.mean_carry,
                                   st.gain,     st.carry, st.applied};
        if constexpr (k_is_weighted) {
            std::int32_t* const copy = ws.weighted.data();
            for (std::size_t done = 0; done < frames; done += Chunk) {
                const std::size_t piece = std::min(Chunk, frames - done);
                detail::check_audit(weigh_fixed(st, ws, detected, done, piece) == piece, check::invariant);
                for (std::size_t f = 0; f < piece; ++f) {
                    detail::agc_step_fixed(detail::agc_power_fixed<q4_27, k_detected>(copy + f * k_detected, n.weights),
                                           n, v);
                    apply_fixed(from, to, done + f, v.applied);
                }
            }
        }
        else if (k_is_keyed && detected == nullptr) {
            static_cast<void>(ws);
            for (std::size_t f = 0; f < frames; ++f) {
                detail::agc_step_fixed(std::uint64_t{0}, n, v);
                apply_fixed(from, to, f, v.applied);
            }
        }
        else {
            static_cast<void>(ws);
            for (std::size_t f = 0; f < frames; ++f) {
                detail::agc_step_fixed(detail::agc_power_fixed<S, k_detected>(detected + f * k_detected, n.weights), n,
                                       v);
                apply_fixed(from, to, f, v.applied);
            }
        }
        st.envelope       = v.envelope;
        st.mean           = v.mean;
        st.envelope_carry = v.envelope_carry;
        st.mean_carry     = v.mean_carry;
        st.gain           = v.gain;
        st.carry          = v.carry;
        st.applied        = v.applied;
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

    detail::agc_held<S, k_detected, weighting_stage> m_held; // the design, then the weighting: all this holds
};


template <typename S, std::size_t Ch, typename Form, std::size_t Chunk>
struct is_stage<agc<S, Ch, Form, Chunk>> : std::true_type {};

/// A view the weighting holds is the stage's.
template <typename S, std::size_t Ch, typename Form, std::size_t Chunk>
struct holds_view<agc<S, Ch, Form, Chunk>> : holds_view<detail::agc_weighting_t<Form>> {};

/// Around a chain the stage is held as a chain is: its configuration is not bounded.
template <typename S, std::size_t Ch, typename Form, std::size_t Chunk>
struct is_chain<agc<S, Ch, Form, Chunk>> : is_chain<detail::agc_weighting_t<Form>> {};


CATENAE_END_NAMESPACE

#endif // CATENAE_AGC_H
