/// @file detect.h
/// @brief What a dynamics stage takes its level of: `detect::input<>`, the input itself, or
/// `detect::input<F>`, a copy of the input that the stage `F` has filtered.
///
/// A compressor's or an expander's level is taken of the signal its `Detect` names. With
/// `detect::input<>`, the default, it is the input's own, as it always was: the stage's type, its
/// bits and its cost do not move. With `detect::input<F>` it is a copy of the input that `F`, a
/// stage the dynamics stage holds by value, has filtered: a high-pass makes a compressor a
/// de-esser. The audio never passes through the filter. The filter runs a chunk at a time, the
/// stage's `Chunk` frames, over the whole chunk before the gain writes any frame of it, so in
/// place the filter never reads a frame the gain has touched. Where the format floats, and in
/// Q4.27, the filter reads the input and writes the stage's workspace; in q15 and q31 it runs in
/// place over a Q4.27 copy, `convert`'s bits, or the stage does not compile. The filter's latency
/// delays the detection, not the audio: the stage's latency and tail stay 0. What the stage
/// publishes of what it holds follows the filter: `holds_view` and `is_chain` are the filter's.
///
/// | Contract    |                                                                                                  |
/// |-------------|--------------------------------------------------------------------------------------------------|
/// | Forms       | `detect::input<>`, the input; `detect::input<F>`, its copy through the stage `F`                 |
/// | Filter      | a stage over `port<S, Ch>` in and out (`port<q4_27, Ch>` in fixed point), 1:1, frame-synchronous |
/// | Refused     | a filter that is not one, one that takes a control, a chunk of 0: each with its own message      |
/// | Copy        | none floating or in Q4.27; in q15 and q31 `convert<S, q4_27>`'s bits, the filter in place on it   |
/// | State       | the filter's, after the stage's own                                                              |
/// | Workspace   | `Chunk` frames of the filter's output and the filter's own; none unfiltered                      |
/// | Latency     | the stage's is 0 and its tail 0: the filter's latency is the detection's                         |
/// | Publishes   | `holds_view` and `is_chain` as the filter does                                                   |
///
/// Its requirements, @reqref{CAT-DETECT-001} to @reqref{CAT-DETECT-006}, are in
/// `requirements/detect.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_DETECT_H
#define CATENAE_DETECT_H

#include "catenae/convert.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


namespace detect {

    /// No filter: the level is taken of the detected signal itself.
    struct unfiltered {};

    /// The stage's own input, through the stage `F` where it is one.
    template <typename F = unfiltered>
    struct input {
        using filter_type = F; ///< what the detected signal passes through
    };

} // namespace detect


namespace detail {

    /// What a filter reads and writes: the sample itself where it floats, Q4.27 in every fixed format.
    template <typename S>
    using detector_sample_t = std::conditional_t<format_traits<S>::is_fixed_point, q4_27, S>;

    /// What a `Detect` is: a form, read by its parts, or not one, which the stage refuses.
    template <typename D>
    struct detect_form {
        static constexpr bool k_is_form = false; ///< not a form
        using filter_type               = detect::unfiltered;
    };

    template <typename F>
    struct detect_form<detect::input<F>> {
        static constexpr bool k_is_form = true; ///< a form
        using filter_type               = F;    ///< its filter, or `detect::unfiltered`
    };

    /// Whether a form has a filter.
    template <typename D>
    inline constexpr bool k_detect_is_filtered =
        !std::is_same<typename detect_form<D>::filter_type, detect::unfiltered>::value;

    /// What a filter is: none, a stage, or neither (which the stage refuses).
    enum class detect_filter_kind : std::uint8_t {
        none,
        stage,
        neither,
    };

    template <typename F>
    inline constexpr detect_filter_kind k_detect_filter_kind =
        std::is_same<F, detect::unfiltered>::value
            ? detect_filter_kind::none
            : (is_stage<F>::value ? detect_filter_kind::stage : detect_filter_kind::neither);

    /// The checks of a form over `Dc` detected channels, each its own message; only a stage's traits
    /// are read.
    template <typename S, std::size_t Dc, typename D, std::size_t Chunk,
              detect_filter_kind = k_detect_filter_kind<typename detect_form<D>::filter_type>>
    struct detect_check {
        static_assert(detect_form<D>::k_is_form,
                      "catenae: a dynamics stage's Detect is a detect form, detect::input<> or detect::input<F>");
        static_assert(Chunk >= 1, "catenae: a detector's chunk is at least one frame");
        using type = void;
    };

    template <typename S, std::size_t Dc, typename D, std::size_t Chunk>
    struct detect_check<S, Dc, D, Chunk, detect_filter_kind::neither> {
        static_assert(k_detect_filter_kind<typename detect_form<D>::filter_type> != detect_filter_kind::neither,
                      "catenae: a detector's filter is a stage over the detected signal");
        using type = void;
    };

    template <typename S, std::size_t Dc, typename D, std::size_t Chunk>
    struct detect_check<S, Dc, D, Chunk, detect_filter_kind::stage> {
        using traits   = stage_traits<typename detect_form<D>::filter_type>;
        using detected = port<detector_sample_t<S>, Dc>;
        static_assert(Chunk >= 1, "catenae: a detector's chunk is at least one frame");
        static_assert(std::is_same<typename traits::input_port, detected>::value,
                      "catenae: a detector's filter reads the detected signal's port, port<S, Ch> (port<q4_27, Ch> "
                      "in fixed point)");
        static_assert(std::is_same<typename traits::output_port, detected>::value,
                      "catenae: a detector's filter writes the detected signal's port, port<S, Ch> (port<q4_27, Ch> "
                      "in fixed point)");
        static_assert(traits::rate_ratio.up == 1 && traits::rate_ratio.down == 1,
                      "catenae: a detector's filter is 1:1, so that every frame in has a detected frame");
        static_assert(traits::is_frame_synchronous,
                      "catenae: a detector's filter is frame-synchronous, so that a detected frame arrives in the "
                      "same call");
        static_assert(!format_traits<S>::is_fixed_point || std::is_same<S, q4_27>::value || traits::is_in_place,
                      "catenae: in q15 and q31 a detector's filter runs in place over the detector's Q4.27 copy");
        static_assert(!traits::has_key, "catenae: a detector's filter takes no key");
        static_assert(!traits::has_controls, "catenae: a detector's filter takes no control");
        using type = void;
    };

    /// The state and workspace a filter adds: none unfiltered, and none where the filter is not a
    /// stage, which the check refuses, so that its message prints alone.
    template <typename S, std::size_t Dc, typename F, std::size_t Chunk,
              bool = k_detect_filter_kind<F> == detect_filter_kind::stage>
    struct detect_parts {
        struct state {};                ///< nothing
        using workspace = no_workspace; ///< nothing
    };

    template <typename S, std::size_t Dc, typename F, std::size_t Chunk>
    struct detect_parts<S, Dc, F, Chunk, true> {
        using state = typename stage_traits<F>::state; ///< the filter's

        /// What a call needs: a chunk of the filter's output, and the filter's own.
        struct workspace {
            std::array<storage_t<detector_sample_t<S>>, Chunk * Dc> detected; ///< the filter's output
            typename stage_traits<F>::workspace                     inner;    ///< the filter's own
        };
    };

    /// A sample's copy in the detector's sample: itself where it floats and in Q4.27, `convert`'s
    /// bits in q15 and q31.
    template <typename S>
    storage_t<detector_sample_t<S>> detect_copy(storage_t<S> x) noexcept {
        if constexpr (!format_traits<S>::is_fixed_point || std::is_same<S, q4_27>::value) {
            return x;
        }
        else {
            return converter<S, q4_27>{}(x);
        }
    }

    /// The filter's run over `frames` frames of `Dc` channels at `from`, a chunk at a time: each
    /// chunk filtered whole into the workspace, then `frame(f, detected)` called for each of its
    /// frames in order, `f` counted from `from` and `detected` the frame's `Dc` filtered values.
    template <typename S, std::size_t Dc, typename F, std::size_t Chunk, typename Frame>
    void detect_filtered(const F& filter, typename stage_traits<F>::state& filter_state,
                         typename detect_parts<S, Dc, F, Chunk>::workspace& ws, const storage_t<S>* from,
                         std::size_t frames, Frame&& frame) noexcept {
        using copy_type           = storage_t<detector_sample_t<S>>;
        constexpr bool   k_direct = !format_traits<S>::is_fixed_point || std::is_same<S, q4_27>::value;
        copy_type* const detected = ws.detected.data();
        for (std::size_t done = 0; done < frames; done += Chunk) {
            const std::size_t piece   = std::min(Chunk, frames - done);
            const std::size_t samples = piece * Dc;
            std::size_t       written = 0;
            if constexpr (k_direct) {
                // The filter reads the input and writes the workspace.
                written = filter.run(filter_state, ws.inner, span<const copy_type>(from + done * Dc, samples),
                                     span<copy_type>(detected, samples));
            }
            else {
                // The copy is made first, and the filter runs over it in place.
                for (std::size_t i = 0; i < samples; ++i) {
                    detected[i] = detect_copy<S>(from[done * Dc + i]);
                }
                written = filter.run(filter_state, ws.inner, span<const copy_type>(detected, samples),
                                     span<copy_type>(detected, samples));
            }
            check_audit(written == piece, check::invariant);
            for (std::size_t f = 0; f < piece; ++f) {
                frame(done + f, static_cast<const copy_type*>(detected + f * Dc));
            }
        }
    }

    /// A dynamics stage's base: frame by frame and immediate, and at rest at zero where it has
    /// no filter and its reset writes zeros, its own `reset` otherwise. One base and not two,
    /// since MSVC gives a second empty base a byte of its own.
    template <bool AtZero>
    struct detect_rest : one_to_one_immediate {};

    template <>
    struct detect_rest<true> : one_to_one_immediate {
        static constexpr bool rests_at_zero = true; ///< its rest is zero
    };

    /// What a dynamics stage holds: its design, then its filter where it has one.
    template <typename Design, typename F>
    struct detect_held {
        Design    design; ///< what it runs
        held_t<F> filter; ///< what the detected signal passes through
    };

    template <typename Design>
    struct detect_held<Design, detect::unfiltered> {
        Design design; ///< what it runs
    };

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_DETECT_H
