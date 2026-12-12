/// @file expander.h
/// @brief `expander`: a downward expander, at a ratio of infinity a gate, with a range and a hold.
///
/// An `expander_design<S>` holds a gain computer and a detector in nepers, after Reiss and
/// McPherson ("Audio Effects", 2014, ch. 6) and Giannoulis, Massberg and Reiss (JAES 60(6), 2012).
/// Each frame's level x is the log of the largest magnitude of its channels, at least 2^-32
/// (-192.7 dB), so every channel takes the same gain. `Detect` says what the level is taken of
/// (`detect.h`): the input, by default, or with `detect::input<F>` a copy of it that `F` has
/// filtered, `Chunk` frames at a time; the audio never passes through the filter. The gain
/// computer takes x to a reduction r,
/// at most the range: 0 above the knee, (R - 1) (T - x) below it and the quadratic across it; at a
/// ratio of infinity, the range wherever x is below the knee's top. The detector is the mirror of
/// the compressor's smooth decoupled peak detector: a fall in r sets y1 = r and restarts the hold;
/// a rise waits out the hold, then y1 = aR y1 + (1 - aR) r; y = aA y + (1 - aA) y1; each value
/// below 2^-64 nepers is taken as 0; and the frame is multiplied by exp(-y). From reset it is
/// closed, y1 and y at the range. Floating, it works in S with the runtime's `log` and `exp` for S:
/// the stage's own float sums stay in float, and so do newlib's `logf` and `expf` where the FPU has
/// single precision only (the M4F, the M33); where it has double (the M55) they take the double
/// path in hardware, and no image links a software double.
///
/// In q15, q31 and Q4.27 the same equations run in integers, as in `compressor`: levels in bits as
/// Q7.24, one-poles floored toward less reduction, and the gain 2^-y the integer log domain's
/// Q4.27; open and at rest, the output is the input bit for bit. It assumes a finite input: a
/// caller who cannot vouch for its input puts `sanitize` before it.
///
/// | Contract    |                                                                                                |
/// |-------------|------------------------------------------------------------------------------------------------|
/// | Ports       | `port<S, Ch>` in and out                                                                       |
/// | Ratio       | 1:1, in place, input group 1 (frame-synchronous)                                               |
/// | Configured  | an `expander_design<S>` by value (40 bytes in float), and a filter; `set_design()`, `filter()`  |
/// | Level       | the log of a frame's largest magnitude, at least 2^-32, of the input or its filtered copy       |
/// | State       | the detector's y1 and y, nepers of reduction, the frames of hold left, then a filter's          |
/// | Rest        | closed: y1 and y at the design's range, no hold, a filter at its rest (`reset`, not zero)       |
/// | Workspace   | none; with a filter `Chunk` frames of its output and its own                                   |
/// | Latency     | exactly 0: the gain acts on the frame its level is taken from; a filter's delays the detection |
/// | Tail        | 0 frames: silence in is silence out; residue 0                                                 |
/// | Formats     | float, double, q15, q31 and Q4.27                                                              |
/// | Contraction | pinned with it off; under a caller's flags a fused multiply-add moves the detector's last bits |
/// | Limits      | a NaN sample; open, the input bit for bit only once at rest; a gate's step, within rounding;   |
/// |             | a filter's latency; q31's copy below -100 dBFS; Q4.27's copy held at its rail                  |
///
/// Its requirements, @reqref{CAT-EXPANDER-001} to @reqref{CAT-EXPANDER-012}, are in
/// `requirements/expander.sdoc`, its limits @reqref{CAT-EXPANDER-006} to @reqref{CAT-EXPANDER-008}
/// and @reqref{CAT-EXPANDER-010} to @reqref{CAT-EXPANDER-012}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_EXPANDER_H
#define CATENAE_EXPANDER_H

#include <cmath>

#include "catenae/detail/dynamics_kernel.h"
#include "catenae/detect.h"
#include "catenae/dynamics_design.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


/// A downward expander over a `port<S, Ch>`, from a design, its level taken of what `Detect` names,
/// `Chunk` frames of a filter's output at a time.
template <typename S, std::size_t Ch, typename Detect = detect::input<>, std::size_t Chunk = 64>
class expander : public one_to_one_immediate {
    static_assert(Ch >= 1, "catenae: an expander has at least one channel");
    using checked = typename detail::detect_check<S, Ch, Detect, Chunk>::type;

  public:
    using input_port  = port<S, Ch>;                                       ///< what it reads
    using output_port = port<S, Ch>;                                       ///< what it writes
    using design_type = expander_design<S>;                                ///< what it runs
    using filter_type = typename detail::detect_form<Detect>::filter_type; ///< what the level passes through

  private:
    using value_type                    = storage_t<S>;
    using level_type                    = typename design_type::value_type;
    using parts                         = detail::detect_parts<S, Ch, filter_type, Chunk>;
    static constexpr bool k_is_fixed    = format_traits<S>::is_fixed_point;
    static constexpr bool k_is_filtered = detail::k_detect_is_filtered<Detect>;

    /// The detector and its hold.
    struct plain_state {
        level_type    held;    ///< y1, the release stage
        level_type    reduced; ///< y, the reduction applied, nepers
        std::uint32_t hold;    ///< frames before a rise in y1 may begin
    };

    /// The detector and its hold, then the filter's.
    struct filtered_state {
        level_type            held;    ///< y1, the release stage
        level_type            reduced; ///< y, the reduction applied, nepers
        std::uint32_t         hold;    ///< frames before a rise in y1 may begin
        typename parts::state filter;  ///< the filter's own
    };

  public:
    static constexpr bool is_in_place = true;

    using state     = std::conditional_t<k_is_filtered, filtered_state, plain_state>; ///< what it remembers
    using workspace = typename parts::workspace; ///< nothing, or a filter's chunk and its own

    /// An expander running `design`.
    template <bool B = k_is_filtered, std::enable_if_t<!B, int> = 0>
    explicit constexpr expander(const design_type& design) noexcept
    : m_held{design} {}

    /// An expander running `design`, its level taken of `filter`'s copy of the input.
    template <bool B = k_is_filtered, std::enable_if_t<B, int> = 0>
    constexpr expander(const design_type& design, const filter_type& filter) noexcept
    : m_held{design, filter} {}

    /// The stage of the design `design_type::from_spec(spec)` makes, or the designer's status.
    /// Outside the audio path.
    template <bool B = k_is_filtered, std::enable_if_t<!B, int> = 0>
    static expected<expander, status> from_spec(const expander_spec& spec) noexcept {
        return made<expander>(design_type::from_spec(spec));
    }

    /// The stage of the design `design_type::from_spec(spec)` makes, over `filter`, or the
    /// designer's status. Outside the audio path.
    template <bool B = k_is_filtered, std::enable_if_t<B, int> = 0>
    static expected<expander, status> from_spec(const expander_spec& spec, const filter_type& filter) noexcept {
        return made<expander>(design_type::from_spec(spec), filter);
    }

    /// Any other call: chosen only when neither of the two fits, and refused.
    template <typename... A>
    static expected<expander, status> from_spec(const A&...) noexcept {
        static_assert(sizeof...(A) == 0 && sizeof...(A) != 0,
                      "catenae: a dynamics stage with a filter is made with it, from_spec(spec, filter); one without "
                      "is made without, from_spec(spec)");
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

    /// The filter the level passes through.
    template <bool B = k_is_filtered, std::enable_if_t<B, int> = 0>
    constexpr const filter_type& filter() const noexcept {
        return m_held.filter;
    }

    /// The filter, to change between calls with its own `set_design()`.
    template <bool B = k_is_filtered, std::enable_if_t<B, int> = 0>
    constexpr filter_type& filter() noexcept {
        return m_held.filter;
    }

    /// Closed: the reduction at the range, no hold running, and a filter at its own rest.
    void reset(state& st) const noexcept {
        st.held    = m_held.design.numbers().range;
        st.reduced = m_held.design.numbers().range;
        st.hold    = 0;
        if constexpr (k_is_filtered) {
            stage_traits<filter_type>::reset(m_held.filter, st.filter);
        }
    }

    /// Every frame times its gain.
    std::size_t run(state& st, workspace& ws, span<const value_type> in, span<value_type> out) const noexcept {
        detail::check_audit(out.size() >= in.size(), check::index_out_of_range);
        if constexpr (k_is_filtered) {
            return run_filtered(st, ws, in, out);
        }
        else {
            static_cast<void>(ws);
            return run_unfiltered(st, in, out);
        }
    }

  private:
    /// run() where a filter makes the detected signal.
    std::size_t run_filtered(state& st, workspace& ws, span<const value_type> in, span<value_type> out) const noexcept {
        const typename design_type::numbers_type& n      = m_held.design.numbers();
        const std::size_t                         frames = in.size() / Ch;
        level_type                                held   = st.held;    // locals: a store through
        level_type                                y      = st.reduced; // `out` may alias the state
        std::uint32_t                             hold   = st.hold;
        const value_type* const                   from   = in.data();
        value_type* const                         to     = out.data();
        detail::detect_filtered<S, Ch, filter_type, Chunk>(
            m_held.filter, st.filter, ws, from, frames, [&](std::size_t f, const auto* detected) noexcept {
                if constexpr (k_is_fixed) {
                    const std::int32_t x = detail::frame_level_fixed<std::int32_t, Ch, 27>(detected);
                    detail::detect_fall(detail::expander_reduction(x, n), held, y, hold, n);
                    const std::int32_t g = detail::exp2_q4_27(-y);
                    for (std::size_t c = 0; c < Ch; ++c) {
                        to[f * Ch + c] = detail::apply_q4_27(from[f * Ch + c], g);
                    }
                }
                else {
                    const level_type x = detail::frame_level<value_type, Ch>(detected);
                    detail::detect_fall(detail::expander_reduction(x, n), held, y, hold, n);
                    const level_type g = std::exp(-y);
                    for (std::size_t c = 0; c < Ch; ++c) {
                        to[f * Ch + c] = from[f * Ch + c] * g;
                    }
                }
            });
        st.held    = held;
        st.reduced = y;
        st.hold    = hold;
        return frames;
    }

    /// run() where the input is the detected signal.
    std::size_t run_unfiltered(state& st, span<const value_type> in, span<value_type> out) const noexcept {
        const typename design_type::numbers_type& n      = m_held.design.numbers();
        const std::size_t                         frames = in.size() / Ch;
        level_type                                held   = st.held;    // locals: a store through
        level_type                                y      = st.reduced; // `out` may alias the state
        std::uint32_t                             hold   = st.hold;
        const value_type* const                   from   = in.data();
        value_type* const                         to     = out.data();
        for (std::size_t f = 0; f < frames; ++f) {
            if constexpr (k_is_fixed) {
                const std::int32_t x =
                    detail::frame_level_fixed<value_type, Ch, format_traits<S>::fraction_bits>(from + f * Ch);
                detail::detect_fall(detail::expander_reduction(x, n), held, y, hold, n);
                const std::int32_t g = detail::exp2_q4_27(-y);
                for (std::size_t c = 0; c < Ch; ++c) {
                    to[f * Ch + c] = detail::apply_q4_27(from[f * Ch + c], g);
                }
            }
            else {
                const level_type x = detail::frame_level<value_type, Ch>(from + f * Ch);
                detail::detect_fall(detail::expander_reduction(x, n), held, y, hold, n);
                const level_type g = std::exp(-y);
                for (std::size_t c = 0; c < Ch; ++c) {
                    to[f * Ch + c] = from[f * Ch + c] * g;
                }
            }
        }
        st.held    = held;
        st.reduced = y;
        st.hold    = hold;
        return frames;
    }

    detail::detect_held<design_type, filter_type> m_held; // the design, then the filter: all this holds
};


template <typename S, std::size_t Ch, typename Detect, std::size_t Chunk>
struct is_stage<expander<S, Ch, Detect, Chunk>> : std::true_type {};

/// A view the filter holds is the stage's.
template <typename S, std::size_t Ch, typename Detect, std::size_t Chunk>
struct holds_view<expander<S, Ch, Detect, Chunk>> : holds_view<typename detail::detect_form<Detect>::filter_type> {};

/// Around a chain the stage is held as a chain is: its configuration is not bounded.
template <typename S, std::size_t Ch, typename Detect, std::size_t Chunk>
struct is_chain<expander<S, Ch, Detect, Chunk>> : is_chain<typename detail::detect_form<Detect>::filter_type> {};


CATENAE_END_NAMESPACE

#endif // CATENAE_EXPANDER_H
