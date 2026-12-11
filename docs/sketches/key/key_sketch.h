// Throwaway (docs/sketches/key): the keyed dynamics docs/design/key.md describes, over the
// library's own kernel (detail/dynamics_kernel.h, agc.h's detector) and the prototype of the
// key's port (key.patch). Not library code; nothing is copied from it unread.
//
// sketch::compressor<S, Ch, Detect, Block> and sketch::expander<S, Ch, Detect, Block> are the
// library's stages with a fourth word, what is detected: detect::input<> (the library's stage,
// bit for bit), detect::input<F> (a copy of the input through F, a de-esser), detect::key<K>
// (a key of K channels) and detect::key<K, F> (a key's copy through F). sketch::agc<S, Ch,
// Detect, Block> is the leveler the same way, its design agc_design<S, K> where it is keyed.
// A filter runs over a copy, Block frames at a time: in S where S floats, in Q4.27 in fixed
// point, as agc's weighting does. In a flush (run_held) a key is silence; a filter is fed it.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_SKETCH_KEY_SKETCH_H
#define CATENAE_SKETCH_KEY_SKETCH_H

#include <algorithm>
#include <cmath>

#include "catenae/agc.h"
#include "catenae/compressor.h"
#include "catenae/detail/dynamics_kernel.h"
#include "catenae/expander.h"
#include "catenae/stage.h"

namespace sketch {

using namespace catenae;

/// No filter: the level is taken of the detected signal itself.
struct unfiltered {};

namespace detect {

    /// The stage's own input, through `F` where it is a stage.
    template <typename F = unfiltered>
    struct input {
        static constexpr bool keyed = false;
        template <std::size_t Ch>
        static constexpr std::size_t channels = Ch;
        using filter = F;
    };

    /// A key of K channels, through `F` where it is a stage.
    template <std::size_t K, typename F = unfiltered>
    struct key {
        static constexpr bool keyed = true;
        template <std::size_t Ch>
        static constexpr std::size_t channels = K;
        using filter = F;
    };

} // namespace detect

/// What a filter runs over: S floating, Q4.27 in every fixed format (agc's detector sample).
template <typename S>
using detector_sample_t = std::conditional_t<format_traits<S>::is_fixed_point, q4_27, S>;

/// The parts a filter adds to a stage: its state, and its copy of Block frames in the workspace.
template <typename S, std::size_t Dc, typename F, std::size_t Block, bool = !std::is_same<F, unfiltered>::value>
struct filter_parts {
    struct state {};
    using workspace = no_workspace;
};

template <typename S, std::size_t Dc, typename F, std::size_t Block>
struct filter_parts<S, Dc, F, Block, true> {
    using port_type = port<detector_sample_t<S>, Dc>;
    static_assert(std::is_same<typename stage_traits<F>::input_port, port_type>::value,
                  "sketch: a detector's filter reads the detected signal's port, in Q4.27 in fixed point");
    static_assert(stage_traits<F>::is_frame_synchronous && stage_traits<F>::rate_ratio == ratio{1, 1},
                  "sketch: a detector's filter is frame-synchronous and 1:1");
    using state = typename stage_traits<F>::state;
    struct workspace {
        std::array<storage_t<detector_sample_t<S>>, Block * Dc> copy;
        typename stage_traits<F>::workspace                     inner;
    };
};


/// A copy of a sample in the detector's sample: itself floating, convert's bits in fixed point.
template <typename S>
storage_t<detector_sample_t<S>> detector_copy(storage_t<S> x) noexcept {
    if constexpr (format_traits<S>::is_fixed_point) {
        return detail::agc_copy<S>(x);
    }
    else {
        return x;
    }
}

enum class kind : std::uint8_t {
    compress,
    expand,
};

template <kind K, typename S>
struct kind_parts;

template <typename S>
struct kind_parts<kind::compress, S> {
    using design_type = compressor_design<S>;
    using spec_type   = compressor_spec;
};

template <typename S>
struct kind_parts<kind::expand, S> {
    using design_type = expander_design<S>;
    using spec_type   = expander_spec;
};

/// The keyed compressor or expander.
template <kind Kind, typename S, std::size_t Ch, typename Detect, std::size_t Block>
class dynamics : public one_to_one_immediate {
    static constexpr std::size_t Dc       = Detect::template channels<Ch>;
    using F                               = typename Detect::filter;
    static constexpr bool        k_keyed  = Detect::keyed;
    static constexpr bool        k_filter = !std::is_same<F, unfiltered>::value;
    static constexpr bool        k_fixed  = format_traits<S>::is_fixed_point;
    using value_type                      = storage_t<S>;
    using copy_type                       = storage_t<detector_sample_t<S>>;
    using parts                           = filter_parts<S, Dc, F, Block>;

    struct held_none {
        typename kind_parts<Kind, S>::design_type design;
    };
    struct held_filter {
        typename kind_parts<Kind, S>::design_type design;
        F                                         filter;
    };

  public:
    using input_port  = port<S, Ch>;
    using output_port = port<S, Ch>;
    using design_type = typename kind_parts<Kind, S>::design_type;
    using controls    = std::conditional_t<k_keyed, control_list<key_port<S, Dc>>, control_list<>>;
    static constexpr bool is_in_place = true;

  private:
    using level_type = typename design_type::value_type;

  public:
    struct state {
        level_type                     held;
        level_type                     reduced;
        std::uint32_t                  hold;
        typename parts::state          filter;
    };
    using workspace = typename parts::workspace;

    template <bool B = k_filter, std::enable_if_t<!B, int> = 0>
    explicit constexpr dynamics(const design_type& d) noexcept
    : m_held{d} {}

    template <bool B = k_filter, std::enable_if_t<B, int> = 0>
    constexpr dynamics(const design_type& d, const F& f) noexcept
    : m_held{d, f} {}

    constexpr const design_type& design() const noexcept {
        return m_held.design;
    }

    void reset(state& st) const noexcept {
        if constexpr (Kind == kind::expand) {
            st.held    = m_held.design.numbers().range;
            st.reduced = m_held.design.numbers().range;
        }
        else {
            st.held    = level_type{0};
            st.reduced = level_type{0};
        }
        st.hold = 0;
        if constexpr (k_filter) {
            stage_traits<F>::reset(m_held.filter, st.filter);
        }
    }

    /// Unkeyed: the level of the input, or of its filtered copy.
    template <bool B = k_keyed, std::enable_if_t<!B, int> = 0>
    std::size_t run(state& st, workspace& ws, span<const value_type> in, span<value_type> out) const noexcept {
        return work(st, ws, in, out, in.data());
    }

    /// Keyed: the level of the key, or of its filtered copy.
    template <bool B = k_keyed, std::enable_if_t<B, int> = 0>
    std::size_t run(state& st, workspace& ws, span<const value_type> in, span<value_type> out,
                    span<const value_type> key) const noexcept {
        return work(st, ws, in, out, key.data());
    }

    /// Keyed, in a flush: the key is silence.
    template <bool B = k_keyed, std::enable_if_t<B, int> = 0>
    std::size_t run_held(state& st, workspace& ws, span<const value_type> in, span<value_type> out) const noexcept {
        return work(st, ws, in, out, nullptr);
    }

  private:
    /// The reduction's step for a frame of level x.
    template <typename X>
    void step(X x, level_type& held, level_type& y, std::uint32_t& hold) const noexcept {
        const auto& n = m_held.design.numbers();
        if constexpr (Kind == kind::compress) {
            static_cast<void>(hold);
            detail::detect_rise(detail::compressor_reduction(x, n), held, y, n);
        }
        else {
            detail::detect_fall(detail::expander_reduction(x, n), held, y, hold, n);
        }
    }

    /// The gain of the reduction y.
    auto gain_of(level_type y) const noexcept {
        const auto& n = m_held.design.numbers();
        if constexpr (k_fixed) {
            if constexpr (Kind == kind::compress) {
                return detail::exp2_q4_27(n.makeup - y);
            }
            else {
                return detail::exp2_q4_27(-y);
            }
        }
        else {
            if constexpr (Kind == kind::compress) {
                return std::exp(n.makeup - y);
            }
            else {
                return std::exp(-y);
            }
        }
    }

    /// The level of one frame of `Dc` detected values of type V, F fraction bits in fixed point.
    template <typename V, int Bits>
    static auto level_of(const V* frame) noexcept {
        if constexpr (k_fixed) {
            return detail::frame_level_fixed<V, Dc, Bits>(frame);
        }
        else {
            return detail::frame_level<V, Dc>(frame);
        }
    }

    /// Silence's level.
    static auto silence() noexcept {
        if constexpr (k_fixed) {
            return detail::k_dynamics_fixed_floor;
        }
        else {
            return std::log(detail::k_dynamics_floor<level_type>);
        }
    }

    void apply(const value_type* from, value_type* to, level_type y) const noexcept {
        const auto g = gain_of(y);
        for (std::size_t c = 0; c < Ch; ++c) {
            if constexpr (k_fixed) {
                to[c] = detail::apply_q4_27(from[c], g);
            }
            else {
                to[c] = from[c] * g;
            }
        }
    }

    /// The work over `detected`, Dc values a frame, or silence where it is null.
    std::size_t work(state& st, workspace& ws, span<const value_type> in, span<value_type> out,
                     const value_type* detected) const noexcept {
        const std::size_t       frames = in.size() / Ch;
        const value_type* const from   = in.data();
        value_type* const       to     = out.data();
        level_type              held   = st.held;
        level_type              y      = st.reduced;
        std::uint32_t           hold   = st.hold;
        if constexpr (k_filter) {
            constexpr std::size_t W = Dc;
            for (std::size_t done = 0; done < frames; done += Block) {
                const std::size_t piece = std::min(Block, frames - done);
                copy_type* const  copy  = ws.copy.data();
                for (std::size_t i = 0; i < piece * W; ++i) {
                    copy[i] = detected == nullptr ? copy_type{} : detector_copy<S>(detected[done * W + i]);
                }
                m_held.filter.run(st.filter, ws.inner, span<const copy_type>(copy, piece * W),
                                  span<copy_type>(copy, piece * W));
                for (std::size_t f = 0; f < piece; ++f) {
                    step(level_of<copy_type, 27>(copy + f * W), held, y, hold);
                    apply(from + (done + f) * Ch, to + (done + f) * Ch, y);
                }
            }
        }
        else {
            static_cast<void>(ws);
            for (std::size_t f = 0; f < frames; ++f) {
                if (detected == nullptr) {
                    step(silence(), held, y, hold);
                }
                else {
                    step(level_of<value_type, format_traits<S>::fraction_bits>(detected + f * Dc), held, y, hold);
                }
                apply(from + f * Ch, to + f * Ch, y);
            }
        }
        st.held    = held;
        st.reduced = y;
        st.hold    = hold;
        return frames;
    }

    std::conditional_t<k_filter, held_filter, held_none> m_held;
};

template <typename S, std::size_t Ch, typename Detect = detect::input<>, std::size_t Block = 64>
using compressor = dynamics<kind::compress, S, Ch, Detect, Block>;

template <typename S, std::size_t Ch, typename Detect = detect::input<>, std::size_t Block = 64>
using expander = dynamics<kind::expand, S, Ch, Detect, Block>;


/// The keyed leveler: agc's detector over the key's K channels, its design agc_design<S, K>.
/// Unfiltered only here: a filtered key is the compressor's copy, measured there.
template <typename S, std::size_t Ch, typename Detect = detect::input<>>
class agc : public one_to_one_immediate {
    static constexpr std::size_t Dc      = Detect::template channels<Ch>;
    static constexpr bool        k_keyed = Detect::keyed;
    static constexpr bool        k_fixed = format_traits<S>::is_fixed_point;
    static_assert(std::is_same<typename Detect::filter, unfiltered>::value, "sketch: an unfiltered key alone");
    using value_type = storage_t<S>;

  public:
    using input_port  = port<S, Ch>;
    using output_port = port<S, Ch>;
    using design_type = agc_design<S, Dc>; // the weights are the detected channels'
    using controls    = std::conditional_t<k_keyed, control_list<key_port<S, Dc>>, control_list<>>;
    using state       = typename catenae::agc<S, Ch>::state;
    using workspace   = no_workspace;
    static constexpr bool is_in_place = true;

    explicit constexpr agc(const design_type& d) noexcept
    : m_design(d) {}

    void reset(state& st) const noexcept {
        if constexpr (k_fixed) {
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
    }

    template <bool B = k_keyed, std::enable_if_t<!B, int> = 0>
    std::size_t run(state& st, workspace&, span<const value_type> in, span<value_type> out) const noexcept {
        return work(st, in, out, in.data());
    }

    template <bool B = k_keyed, std::enable_if_t<B, int> = 0>
    std::size_t run(state& st, workspace&, span<const value_type> in, span<value_type> out,
                    span<const value_type> key) const noexcept {
        return work(st, in, out, key.data());
    }

    template <bool B = k_keyed, std::enable_if_t<B, int> = 0>
    std::size_t run_held(state& st, workspace&, span<const value_type> in, span<value_type> out) const noexcept {
        return work(st, in, out, nullptr);
    }

  private:
    std::size_t work(state& st, span<const value_type> in, span<value_type> out,
                     const value_type* detected) const noexcept {
        const std::size_t       frames = in.size() / Ch;
        const value_type* const from   = in.data();
        value_type* const       to     = out.data();
        const auto&             n      = m_design.numbers();
        if constexpr (k_fixed) {
            detail::agc_fixed_values v{st.envelope, st.mean, st.envelope_carry, st.mean_carry,
                                       st.gain,     st.carry, st.applied};
            for (std::size_t f = 0; f < frames; ++f) {
                const std::uint64_t p =
                    detected == nullptr ? 0u : detail::agc_power_fixed<S, Dc>(detected + f * Dc, n.weights);
                detail::agc_step_fixed(p, n, v);
                for (std::size_t c = 0; c < Ch; ++c) {
                    to[f * Ch + c] = detail::apply_q4_27(from[f * Ch + c], v.applied);
                }
            }
            st.envelope       = v.envelope;
            st.mean           = v.mean;
            st.envelope_carry = v.envelope_carry;
            st.mean_carry     = v.mean_carry;
            st.gain           = v.gain;
            st.carry          = v.carry;
            st.applied        = v.applied;
        }
        else {
            detail::agc_values<value_type> v{st.envelope, st.mean, st.gain, st.carry, st.applied};
            for (std::size_t f = 0; f < frames; ++f) {
                const value_type p =
                    detected == nullptr ? value_type{0} : detail::agc_power(detected + f * Dc, n.weights);
                detail::agc_step_frame(p, n, v);
                for (std::size_t c = 0; c < Ch; ++c) {
                    to[f * Ch + c] = from[f * Ch + c] * v.applied;
                }
            }
            st.envelope = v.envelope;
            st.mean     = v.mean;
            st.gain     = v.gain;
            st.carry    = v.carry;
            st.applied  = v.applied;
        }
        return frames;
    }

    design_type m_design;
};

} // namespace sketch

namespace catenae {
template <sketch::kind K, typename S, std::size_t Ch, typename D, std::size_t B>
struct is_stage<sketch::dynamics<K, S, Ch, D, B>> : std::true_type {};
template <typename S, std::size_t Ch, typename D>
struct is_stage<sketch::agc<S, Ch, D>> : std::true_type {};
} // namespace catenae

#endif
