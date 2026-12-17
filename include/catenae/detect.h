/// @file detect.h
/// @brief What a dynamics stage takes its level of: `detect::input<>`, the input itself;
/// `detect::input<F>`, a copy of the input that the stage `F` has filtered; `detect::key<K>`, a
/// key of K channels; or `detect::key<K, F>`, a copy of the key that `F` has filtered.
///
/// A compressor's or an expander's level is taken of the signal its `Detect` names. With
/// `detect::input<>`, the default, it is the input's own, as it always was: the stage's type, its
/// bits and its cost do not move. With `detect::input<F>` it is a copy of the input that `F`, a
/// stage the dynamics stage holds by value, has filtered: a high-pass makes a compressor a
/// de-esser. With `detect::key<K>` it is a key's, a second signal of K channels the stage reads
/// and does not output, given at the chain's call: the stage declares `key_port`, `port<S, K>`, and
/// its `run` takes the key after `out`; in a flush, its held run, the key is silence, and a
/// filter is fed silence. The audio never passes through the filter. The filter runs a chunk at a time, the
/// stage's `Chunk` frames, over the whole chunk before the gain writes any frame of it, so in
/// place the filter never reads a frame the gain has touched. Where the format floats, and in
/// Q4.27, the filter reads the input and writes the stage's workspace; in q15 and q31 it runs in
/// place over a Q4.27 copy, `convert`'s bits, or the stage does not compile. The filter's latency
/// delays the detection, not the audio: the stage's latency and tail stay 0. What the stage
/// publishes of what it holds follows the filter: `holds_view` and `is_chain` are the filter's.
///
/// | Contract    |                                                                                                  |
/// |-------------|--------------------------------------------------------------------------------------------------|
/// | Forms       | `detect::input<>` and `detect::input<F>`, the input and its copy through the stage `F`;          |
/// |             | `detect::key<K>` and `detect::key<K, F>`, a key of K channels and its copy                       |
/// | Filter      | a stage over `port<S, Dc>` in and out (`port<q4_27, Dc>` in fixed point), 1:1, frame-synchronous, |
/// |             | `Dc` the input's channels or the key's                                                           |
/// | Refused     | a filter that is not one, one that takes a control or a key, a chunk of 0, a key of no channel:  |
/// |             | each with its own message                                                                        |
/// | Copy        | none floating or in Q4.27; in q15 and q31 `convert<S, q4_27>`'s bits, the filter in place on it   |
/// | Flush       | a key is silence, and a filter is fed silence                                                    |
/// | State       | the filter's, after the stage's own                                                              |
/// | Workspace   | `Chunk` frames of the filter's output and the filter's own, and for a keyed filter not in place  |
/// |             | `Chunk` frames of silence; none unfiltered                                                       |
/// | Latency     | the stage's is 0 and its tail 0: the filter's latency is the detection's                         |
/// | Publishes   | `holds_view` and `is_chain` as the filter does                                                   |
///
/// Its requirements, @reqref{CAT-DETECT-001} to @reqref{CAT-DETECT-008}, are in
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

    /// A key of `K` channels, through the stage `F` where it is one.
    template <std::size_t K, typename F = unfiltered>
    struct key {
        static constexpr std::size_t channels = K; ///< the key's channels
        using filter_type                     = F; ///< what the detected signal passes through
    };

} // namespace detect


namespace detail {

    /// What a filter reads and writes: the sample itself where it floats, Q4.27 in every fixed format.
    template <typename S>
    using detector_sample_t = std::conditional_t<format_traits<S>::is_fixed_point, q4_27, S>;

    /// What a `Detect` is: a form, read by its parts, or not one, which the stage refuses.
    template <typename D>
    struct detect_form {
        static constexpr bool        k_is_form   = false; ///< not a form
        static constexpr bool        k_is_keyed  = false; ///< no key
        static constexpr std::size_t k_key_width = 0;     ///< no key's channels
        using filter_type                        = detect::unfiltered;
    };

    template <typename F>
    struct detect_form<detect::input<F>> {
        static constexpr bool        k_is_form   = true;  ///< a form
        static constexpr bool        k_is_keyed  = false; ///< of the input
        static constexpr std::size_t k_key_width = 0;     ///< no key's channels
        using filter_type                        = F;     ///< its filter, or `detect::unfiltered`
    };

    template <std::size_t K, typename F>
    struct detect_form<detect::key<K, F>> {
        static constexpr bool        k_is_form   = true; ///< a form
        static constexpr bool        k_is_keyed  = true; ///< of a key
        static constexpr std::size_t k_key_width = K;    ///< the key's channels
        using filter_type                        = F;    ///< its filter, or `detect::unfiltered`
    };

    /// Whether a form names a key.
    template <typename D>
    inline constexpr bool k_detect_is_keyed = detect_form<D>::k_is_keyed;

    /// The channels a form detects over `Ch` channels of input: the key's where it names one, at
    /// least 1 so that a key of none is refused by its own message alone.
    template <typename D, std::size_t Ch>
    inline constexpr std::size_t k_detected_channels =
        !detect_form<D>::k_is_keyed ? Ch : (detect_form<D>::k_key_width == 0 ? 1 : detect_form<D>::k_key_width);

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

    /// Whether a form names a key of no channel, which is refused before its filter is read.
    template <typename D>
    inline constexpr bool k_detect_key_is_empty = detect_form<D>::k_is_keyed && detect_form<D>::k_key_width == 0;

    /// The checks of a form over `Dc` detected channels, each its own message; only a stage's traits
    /// are read.
    template <typename S, std::size_t Dc, typename D, std::size_t Chunk,
              detect_filter_kind = k_detect_key_is_empty<D>
                                       ? detect_filter_kind::none
                                       : k_detect_filter_kind<typename detect_form<D>::filter_type>>
    struct detect_check {
        static_assert(detect_form<D>::k_is_form,
                      "catenae: a dynamics stage's Detect is a detect form, detect::input<>, detect::input<F>, "
                      "detect::key<K> or detect::key<K, F>");
        static_assert(!k_detect_key_is_empty<D>, "catenae: a detector's key has at least one channel");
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
        static_assert(!traits::has_backing, "catenae: a detector's filter takes no backing");
        static_assert(!traits::has_controls, "catenae: a detector's filter takes no control");
        using type = void;
    };

    /// Whether a filter reads the detected signal itself: where the format floats, and in Q4.27.
    template <typename S>
    inline constexpr bool k_detect_is_direct = !format_traits<S>::is_fixed_point || std::is_same<S, q4_27>::value;

    /// Whether a flush feeds a filter silence from a chunk of its own: a keyed stage's filter that
    /// reads the detected signal and is not in place. A filter's traits are read only where it is
    /// a stage.
    template <typename S, typename F, bool Keyed, bool = k_detect_filter_kind<F> == detect_filter_kind::stage>
    struct detect_silence {
        static constexpr bool k_needed = false; ///< no filter, or one the check refuses
    };

    template <typename S, typename F, bool Keyed>
    struct detect_silence<S, F, Keyed, true> {
        static constexpr bool k_needed =
            Keyed && k_detect_is_direct<S> && !stage_traits<F>::is_in_place; ///< whether it is
    };

    template <typename S, typename F, bool Keyed>
    inline constexpr bool k_detect_needs_silence = detect_silence<S, F, Keyed>::k_needed;

    /// The state and workspace a filter adds: none unfiltered, and none where the filter is not a
    /// stage, which the check refuses, so that its message prints alone.
    template <
        typename S, std::size_t Dc, typename F, std::size_t Chunk, bool Keyed,
        int = k_detect_filter_kind<F> != detect_filter_kind::stage ? 0 : (k_detect_needs_silence<S, F, Keyed> ? 2 : 1)>
    struct detect_parts {
        struct state {};                ///< nothing
        using workspace = no_workspace; ///< nothing
    };

    template <typename S, std::size_t Dc, typename F, std::size_t Chunk, bool Keyed>
    struct detect_parts<S, Dc, F, Chunk, Keyed, 1> {
        using state = typename stage_traits<F>::state; ///< the filter's

        /// What a call needs: a chunk of the filter's output, and the filter's own.
        struct workspace {
            std::array<storage_t<detector_sample_t<S>>, Chunk * Dc> detected; ///< the filter's output
            typename stage_traits<F>::workspace                     inner;    ///< the filter's own
        };
    };

    template <typename S, std::size_t Dc, typename F, std::size_t Chunk, bool Keyed>
    struct detect_parts<S, Dc, F, Chunk, Keyed, 2> {
        using state = typename stage_traits<F>::state; ///< the filter's

        /// What a call needs: a chunk of the filter's output, the filter's own, and a chunk of
        /// silence that a flush feeds it.
        struct workspace {
            std::array<storage_t<detector_sample_t<S>>, Chunk * Dc> detected; ///< the filter's output
            typename stage_traits<F>::workspace                     inner;    ///< the filter's own
            std::array<storage_t<detector_sample_t<S>>, Chunk * Dc> silence;  ///< what a flush feeds it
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
            return convert<S, q4_27, 1>::value(x);
        }
    }

    /// The filter's run over the `samples` values of a chunk of the detected signal at `from`,
    /// from frame `done`, or over silence where `from` is null, into the workspace; what it wrote.
    template <typename S, std::size_t Dc, typename F, std::size_t Chunk, bool Keyed>
    CATENAE_ALWAYS_INLINE std::size_t detect_chunk(const F& filter, typename stage_traits<F>::state& filter_state,
                                                   typename detect_parts<S, Dc, F, Chunk, Keyed>::workspace& ws,
                                                   const storage_t<S>* from, std::size_t done,
                                                   std::size_t samples) noexcept {
        using copy_type           = storage_t<detector_sample_t<S>>;
        copy_type* const detected = ws.detected.data();
        bool             silent   = false;
        if constexpr (Keyed) {
            silent = from == nullptr;
        }
        if constexpr (k_detect_is_direct<S>) {
            // The filter reads the detected signal and writes the workspace; in a flush it reads
            // silence, in place where it runs in place.
            const copy_type* source = nullptr;
            if (silent) {
                copy_type* zeros = detected;
                if constexpr (k_detect_needs_silence<S, F, Keyed>) {
                    zeros = ws.silence.data();
                }
                std::fill(zeros, zeros + samples, copy_type{});
                source = zeros;
            }
            else {
                source = from + done * Dc;
            }
            return filter.run(filter_state, ws.inner, span<const copy_type>(source, samples),
                              span<copy_type>(detected, samples));
        }
        else {
            // The copy is made first, silence in a flush, and the filter runs over it in place.
            if (silent) {
                std::fill(detected, detected + samples, copy_type{});
            }
            else {
                for (std::size_t i = 0; i < samples; ++i) {
                    detected[i] = detect_copy<S>(from[done * Dc + i]);
                }
            }
            return filter.run(filter_state, ws.inner, span<const copy_type>(detected, samples),
                              span<copy_type>(detected, samples));
        }
    }

    /// The filter's run over `frames` frames of `Dc` channels at `from`, or of silence where `from`
    /// is null, a chunk at a time: each chunk filtered whole into the workspace, then
    /// `frame(f, detected)` called for each of its frames in order, `f` counted from the call's
    /// first frame and `detected` the frame's `Dc` filtered values.
    template <typename S, std::size_t Dc, typename F, std::size_t Chunk, bool Keyed, typename Frame>
    CATENAE_ALWAYS_INLINE void detect_filtered(const F& filter, typename stage_traits<F>::state& filter_state,
                                               typename detect_parts<S, Dc, F, Chunk, Keyed>::workspace& ws,
                                               const storage_t<S>* from, std::size_t frames, Frame&& frame) noexcept {
        using copy_type = storage_t<detector_sample_t<S>>;
        for (std::size_t done = 0; done < frames; done += Chunk) {
            const std::size_t piece = std::min(Chunk, frames - done);
            const std::size_t written =
                detect_chunk<S, Dc, F, Chunk, Keyed>(filter, filter_state, ws, from, done, piece * Dc);
            check_audit(written == piece, check::invariant);
            for (std::size_t f = 0; f < piece; ++f) {
                frame(done + f, static_cast<const copy_type*>(ws.detected.data() + f * Dc));
            }
        }
    }

    /// The port a form's key is, `port<S, K>`, or none.
    template <typename S, std::size_t Ch, typename D, bool = k_detect_is_keyed<D>>
    struct detect_key_of {
        using type = void; ///< no key
    };

    template <typename S, std::size_t Ch, typename D>
    struct detect_key_of<S, Ch, D, true> {
        using type = port<S, k_detected_channels<D, Ch>>; ///< the key's port
    };

    /// What a keyed stage declares beside its ports: its `key_port`, or nothing.
    template <typename Key>
    struct detect_key : one_to_one_immediate {
        using key_port = Key; ///< the key it reads
    };

    template <>
    struct detect_key<void> : one_to_one_immediate {};

    /// A dynamics stage's base: frame by frame and immediate, its key's port where it has one, and
    /// at rest at zero where `AtZero` says its reset would write zeros, its own `reset` otherwise.
    /// One line of bases and not two beside each other, since MSVC gives a second empty base a byte
    /// of its own.
    template <bool AtZero, typename Key = void>
    struct detect_rest : detect_key<Key> {};

    template <typename Key>
    struct detect_rest<true, Key> : detect_key<Key> {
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
