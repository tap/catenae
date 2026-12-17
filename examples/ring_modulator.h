/// @file ring_modulator.h
/// @brief A stage with a key, written outside the library (guide: A key): a ring modulator, its
/// input times its key, and the chains of the example around it.
//
// Copyright 2026 Timothy Place
//
// The input's low-pass is fir_tables.h's table, so nothing here runs a designer: an image of
// these chains links no software double. The times are in frames: at 48 kHz, 48 frames is 1 ms.

#ifndef CATENAE_EXAMPLES_RING_MODULATOR_H
#define CATENAE_EXAMPLES_RING_MODULATOR_H

#include "catenae/delay.h"
#include "catenae/fir.h"
#include "catenae/stage.h"
#include "fir_tables.h"

namespace example {

    // ANCHOR: card
    /// A ring modulator: y[n][c] = x[n][c] k[n], every channel of the input times a mono key.
    ///
    /// The key k is a second audio signal the stage reads and does not output, one value a frame,
    /// and its value at frame n multiplies every channel of frame n. The product of two tones at
    /// f1 and f2 holds the tones at f1 + f2 and |f1 - f2|, each at half the product of their
    /// amplitudes, and neither tone itself (Bode, "History of electronic sound modification",
    /// J. Audio Eng. Soc. 32(10), 1984): what the diode ring of an analogue modulator does. Where
    /// f1 + f2 passes Nyquist the sum folds back; band-limiting either signal ahead of the stage is
    /// its caller's. It has no state, and its held form, whose key is silence, writes silence. It
    /// asks nothing of its caller beyond the stage and key contracts.
    ///
    /// | Contract   |                                                                            |
    /// |------------|----------------------------------------------------------------------------|
    /// | Ports      | `port<float, Ch>` in and out; a key, `port<float, 1>`                      |
    /// | Ratio      | 1:1, in place, input group 1 (frame-synchronous: no trail, no lead)        |
    /// | Configured | by nothing                                                                 |
    /// | State      | none (`rests_at_zero`)                                                     |
    /// | Workspace  | none                                                                       |
    /// | Latency    | exactly 0: the key acts on the frame it is given for                       |
    /// | Tail       | 0 frames; no residue                                                       |
    /// | Key        | mono, every channel times it; `run_held` takes it silent, writing silence  |
    /// | Formats    | `float`                                                                    |
    /// | Limits     | sums past Nyquist fold back; a NaN or inf in either spoils its frame       |
    // ANCHOR_END: card
    // ANCHOR: stage
    template <std::size_t Ch>
    class ring_modulator : public catenae::one_to_one_immediate {
      public:
        // The ports, and the key: one value a frame, audio in the stage's own sample type. The
        // base declares how the output arrives, and no latency and no tail.
        using input_port  = catenae::port<float, Ch>;
        using output_port = catenae::port<float, Ch>;
        using key_port    = catenae::port<float, 1>;

        static constexpr bool is_in_place = true;

        // It remembers nothing, and all-zero storage is its rest.
        struct state {};

        static constexpr bool rests_at_zero = true;
        using workspace                     = catenae::no_workspace;

        // The work: each frame times its key's value, on every channel. The key comes after the
        // output, as a control does.
        std::size_t run(state&, workspace&, catenae::span<const float> in, catenae::span<float> out,
                        catenae::span<const float> key) const noexcept {
            const std::size_t frames = in.size() / Ch;
            for (std::size_t frame = 0; frame < frames; ++frame) {
                for (std::size_t c = 0; c < Ch; ++c) {
                    out[frame * Ch + c] = in[frame * Ch + c] * key[frame];
                }
            }
            return frames;
        }

        // The work with the key silent, as a flush runs it: every frame times zero.
        std::size_t run_held(state&, workspace&, catenae::span<const float> in,
                             catenae::span<float> out) const noexcept {
            const std::size_t frames = in.size() / Ch;
            for (std::size_t i = 0; i < frames * Ch; ++i) {
                out[i] = in[i] * 0.0f;
            }
            return frames;
        }
    };

    // ANCHOR_END: stage

} // namespace example


// ANCHOR: opt_in
namespace catenae {

    template <std::size_t Ch>
    struct is_stage<example::ring_modulator<Ch>> : std::true_type {};

} // namespace catenae


// ANCHOR_END: opt_in

namespace example {

    // ANCHOR: chains
    /// The input: band-limited by fir_tables.h's low-pass at a tenth of the rate, 60 dB down from
    /// 6.2 kHz, so that its sum with a key below 17.8 kHz stays under Nyquist; then times the key.
    using ring_t                    = ring_modulator<2>;
    inline constexpr auto modulated = catenae::fir<float, 2, 63>{fir_lowpass} | ring_t{};
    using modulated_t               = decltype(modulated);

    /// The key: delayed as the input is ahead of the ring modulator, the low-pass's 31 frames, so
    /// that each frame of the key meets the frame of the input it arrived beside.
    inline constexpr std::size_t key_delay = 31;
    inline constexpr auto        key_path  = catenae::chain(catenae::delay<float, 1, key_delay>{});
    using key_path_t                       = decltype(key_path);

    static_assert(modulated_t::rate_ratio == catenae::ratio{1, 1});
    static_assert(modulated_t::exact_latency == catenae::ratio{key_delay, 1});
    // ANCHOR_END: chains

} // namespace example


#endif // CATENAE_EXAMPLES_RING_MODULATOR_H
