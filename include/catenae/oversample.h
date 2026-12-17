/// @file oversample.h
/// @brief `oversample<Factor, Stage>`: a stage run at 2 or 4 times its port's rate, its latency whole.
///
/// An `oversample<Factor, Stage>` is a chain, in chunks of 64: by 2, `up2<S, Ch>`, the stage and
/// `down2<S, Ch>`; by 4, `up2<S, Ch>`, `up2<S, Ch, economy, 2>`, the stage,
/// `down2<S, Ch, economy, 2>` and `down2<S, Ch>`, the inner pair at divisor 2. To its parts it adds
/// a `delay` of the fewest frames at an inner rate that make the latency a whole number of frames,
/// from the parts' exact latencies, the stage's taken as 0 when it has none: none at 2 times around
/// a stage whose latency is even, one frame at the doubled rate at 4 times around one of none,
/// where the bare chain is 47/2 frames. Around a stage with an exact latency, its own is exact and
/// whole, so a dry arm beside it in a `parallel` aligns by type; around one without, the rate
/// changers' part is made whole and the latency is the parts' nominal. The stage is 1:1 and
/// frame-synchronous, reads and writes one interleaved port, and is in a format `resample` runs in.
///
/// | Contract   |                                                                                             |
/// |------------|---------------------------------------------------------------------------------------------|
/// | Ports      | the stage's `port<S, Ch>`, in and out                                                       |
/// | Ratio      | 1:1, frame-synchronous: the composition of its parts                                        |
/// | Configured | by its stage, which `inner()` reaches; `Factor` names the parts                             |
/// | State      | the chain's: each part's own                                                                |
/// | Workspace  | the chain's                                                                                 |
/// | Latency    | exact and whole when the stage's is exact: 19 frames at 2 times, 24 at 4 around one of none |
/// | Tail       | the chain's: its parts' tails composed                                                      |
/// | Formats    | the stage's                                                                                 |
///
/// Its requirements, @reqref{CAT-OVERSAMPLE-001} to @reqref{CAT-OVERSAMPLE-004}, are in
/// `requirements/oversample.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_OVERSAMPLE_H
#define CATENAE_OVERSAMPLE_H

#include "catenae/delay.h"
#include "catenae/resample.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// The fewest frames, at the lowest inner rate that can express it, that bring a
    /// latency `t` (base-rate frames) up to a whole number: {frames, rate}; {0, 1} when it
    /// is whole, {0, 0} when no rate from 2 to Factor can.
    struct oversample_delay {
        std::size_t frames;
        std::size_t rate;
    };

    constexpr oversample_delay whole_by(ratio t, std::size_t factor) noexcept {
        const ratio r = reduce(t);
        if (r.down == 1) {
            return {0, 1};
        }
        const ratio missing = reduce(ratio{(r.up / r.down + 1) * r.down - r.up, r.down});
        for (std::size_t rate = 2; rate <= factor; rate *= 2) {
            if (rate % missing.down == 0) {
                return {missing.up * (rate / missing.down), rate};
            }
        }
        return {0, 0};
    }

    /// An oversampler's parts and its delay.
    template <std::size_t Factor, typename Stage>
    struct oversample_plan {
        static_assert(Factor == 2 || Factor == 4, "catenae: oversample is by 2 or by 4");
        using traits = stage_traits<Stage>;
        static_assert(traits::opted_in, "catenae: oversample runs a stage");
        static_assert(!traits::has_backing, "catenae: oversample runs no stage with a backing");
        static_assert(traits::rate_ratio == (ratio{1, 1}) && traits::is_frame_synchronous,
                      "catenae: oversample's stage is 1:1 and frame-synchronous");
        static_assert(std::is_same<typename traits::input_port, typename traits::output_port>::value,
                      "catenae: oversample's stage reads and writes one port");
        using port_t                      = typename traits::input_port;
        using s_t                         = typename port_t::format;
        static constexpr std::size_t k_ch = port_t::channels;
        static_assert(port_t::arrangement == layout::interleaved, "catenae: oversample is interleaved");

        using up_outer   = up2<s_t, k_ch, economy, 1>;
        using up_inner   = up2<s_t, k_ch, economy, 2>;
        using down_inner = down2<s_t, k_ch, economy, 2>;
        using down_outer = down2<s_t, k_ch, economy, 1>;

        /// Part P's exact latency in base-rate frames, P writing at `rate` times the base.
        template <typename P>
        static constexpr ratio at_base(std::uint32_t rate) noexcept {
            return stage_traits<P>::exact_latency * ratio{1, rate};
        }

        /// The stage's, at the inner rate: 0 when it has none.
        static constexpr ratio k_stage =
            traits::has_exact_latency ? at_base<Stage>(static_cast<std::uint32_t>(Factor)) : ratio{0, 1};

        /// The bare chain's latency, base-rate frames.
        static constexpr ratio            k_bare = Factor == 2 ? at_base<up_outer>(2) + k_stage + at_base<down_outer>(1)
                                                               : at_base<up_outer>(2) + at_base<up_inner>(4) + k_stage
                                                          + at_base<down_inner>(2) + at_base<down_outer>(1);
        static constexpr oversample_delay k_delay = whole_by(k_bare, Factor);
        static_assert(k_delay.rate != 0,
                      "catenae: no delay at an inner rate makes this oversampler's latency whole: the stage's "
                      "own latency is a fraction of an inner frame");

        /// The delay at an inner rate, when there is one.
        using delay_t                    = delay<s_t, k_ch, (k_delay.frames == 0 ? 1 : k_delay.frames)>;
        static constexpr bool k_at_inner = k_delay.frames != 0 && k_delay.rate == Factor;
        static constexpr bool k_at_two   = k_delay.frames != 0 && k_delay.rate == 2 && Factor == 4;

        /// The chain: the parts in order, the delay after the stage at the full inner
        /// rate, or after the inner down2 at the doubled rate.
        template <bool AtInner, bool AtTwo, std::size_t F = Factor>
        struct chain_of;

        template <bool AtInner, bool AtTwo>
        struct chain_of<AtInner, AtTwo, 2> {
            using type = std::conditional_t<AtInner, chain_body<default_chunk, up_outer, Stage, delay_t, down_outer>,
                                            chain_body<default_chunk, up_outer, Stage, down_outer>>;
        };

        template <bool AtInner, bool AtTwo>
        struct chain_of<AtInner, AtTwo, 4> {
            using type = std::conditional_t<
                AtInner, chain_body<default_chunk, up_outer, up_inner, Stage, delay_t, down_inner, down_outer>,
                std::conditional_t<
                    AtTwo, chain_body<default_chunk, up_outer, up_inner, Stage, down_inner, delay_t, down_outer>,
                    chain_body<default_chunk, up_outer, up_inner, Stage, down_inner, down_outer>>>;
        };

        using body = typename chain_of<k_at_inner, k_at_two>::type;

        /// The chain of the parts around `stage`.
        static constexpr body build(const Stage& stage) noexcept {
            if constexpr (Factor == 2) {
                if constexpr (k_at_inner) {
                    return body(up_outer{}, stage, delay_t{}, down_outer{});
                }
                else {
                    return body(up_outer{}, stage, down_outer{});
                }
            }
            else if constexpr (k_at_inner) {
                return body(up_outer{}, up_inner{}, stage, delay_t{}, down_inner{}, down_outer{});
            }
            else if constexpr (k_at_two) {
                return body(up_outer{}, up_inner{}, stage, down_inner{}, delay_t{}, down_outer{});
            }
            else {
                return body(up_outer{}, up_inner{}, stage, down_inner{}, down_outer{});
            }
        }
    };

} // namespace detail


/// `Stage` at `Factor` times its port's rate, between half-bands, its latency
/// made whole.
template <std::size_t Factor, typename Stage>
class oversample : public detail::oversample_plan<Factor, Stage>::body {
    using plan                                 = detail::oversample_plan<Factor, Stage>;
    using body                                 = typename plan::body;
    static constexpr std::size_t k_inner_index = Factor == 2 ? 1 : 2; ///< where the stage is

  public:
    using inner_stage                   = Stage;  ///< the stage it runs at the inner rate
    static constexpr std::size_t factor = Factor; ///< 2 or 4

    /// The frames of delay it adds at `delay_rate` times its port's rate, 0 for none.
    static constexpr std::size_t delay_frames = plan::k_delay.frames;

    /// Where the delay runs, as a multiple of the port's rate.
    static constexpr std::size_t delay_rate = plan::k_delay.rate;

    /// The parts' latency without the delay, base-rate frames.
    static constexpr ratio bare_latency = plan::k_bare;

    /// The oversampler around `stage`.
    explicit constexpr oversample(const Stage& stage) noexcept
    : body(plan::build(stage)) {}

    /// The stage it runs.
    constexpr const Stage& inner() const noexcept {
        return catenae::stage<k_inner_index>(*this);
    }

    /// The stage it runs, to change a parameter between calls.
    constexpr Stage& inner() noexcept {
        return catenae::stage<k_inner_index>(*this);
    }
};


template <std::size_t Factor, typename Stage>
struct is_stage<oversample<Factor, Stage>> : std::true_type {};

template <std::size_t Factor, typename Stage>
struct is_chain<oversample<Factor, Stage>> : std::true_type {};

/// An oversampler holds a view when its stage does.
template <std::size_t Factor, typename Stage>
struct holds_view<oversample<Factor, Stage>> : holds_view<Stage> {};


CATENAE_END_NAMESPACE

#endif // CATENAE_OVERSAMPLE_H
