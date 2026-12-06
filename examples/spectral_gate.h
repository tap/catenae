/// @file spectral_gate.h
/// @brief A spectral gate, a stage written outside the library over the STFT's spectra, and
/// PLAN.md 9.5's region around it: bare at its hop and inside `steady` (guide: The transform
/// domain).
//
// Copyright 2026 Timothy Place
//
// The gate is the noise gate applied bin by bin, as in the denoising of Zolzer (ed.), DAFX:
// Digital Audio Effects, 2nd ed., Wiley, 2011, chapter 7 (time-frequency processing): a bin
// whose power reaches a threshold passes, one below it is attenuated to a floor. Its gain moves
// between the two at a fixed rate per frame of the spectrum, the attack and release of a gate's
// ballistics, so that a bin near the threshold does not switch on and off from frame to frame.

#ifndef CATENAE_EXAMPLES_SPECTRAL_GATE_H
#define CATENAE_EXAMPLES_SPECTRAL_GATE_H

#include "catenae/stage.h"
#include "catenae/steady.h"
#include "catenae/stft.h"
#include "catenae/window.h"

namespace example {

    /// 10^(db / 20) for a whole number of dB, as a constant: ten to a whole power times one of
    /// the twentieths of a decade, each the double nearest; within a few ulps of the exact value.
    constexpr double amplitude_of_db(int db) noexcept {
        constexpr std::array<double, 20> twentieths = {1.0,
                                                       1.1220184543019633,
                                                       1.2589254117941673,
                                                       1.4125375446227544,
                                                       1.5848931924611134,
                                                       1.7782794100389228,
                                                       1.9952623149688795,
                                                       2.2387211385683394,
                                                       2.51188643150958,
                                                       2.8183829312644537,
                                                       3.1622776601683795,
                                                       3.5481338923357546,
                                                       3.9810717055349727,
                                                       4.466835921509631,
                                                       5.011872336272723,
                                                       5.623413251903491,
                                                       6.3095734448019325,
                                                       7.0794578438413795,
                                                       7.943282347242815,
                                                       8.912509381337456};
        int                              decades    = db / 20;
        int                              rest       = db % 20;
        if (rest < 0) {
            rest += 20;
            --decades;
        }
        double a = twentieths[catenae::narrow<std::size_t>(rest)];
        for (; decades > 0; --decades) {
            a *= 10.0;
        }
        for (; decades < 0; ++decades) {
            a /= 10.0;
        }
        return a;
    }

    // ANCHOR: design
    /// A spectral gate's numbers, which its configuration holds.
    struct gate_design {
        float open_power;   ///< a bin whose |X|^2 is at least this opens
        float floor;        ///< a closed bin's gain, from 0 to 1
        float attack_step;  ///< per frame a bin is open, its openness rises by this: 1 / attack frames
        float release_step; ///< per frame it is closed, its openness falls by this: 1 / release frames
    };

    /// What a caller asks of the gate, in a caller's units, each member with a setter that
    /// names it: `gate_spec{}.with_threshold_db(-40).with_release_frames(8)`.
    struct gate_spec {
        int           threshold_db   = -40; ///< a bin opens this far below a full-scale sine's
        int           floor_db       = -20; ///< what a closed bin passes
        std::uint32_t attack_frames  = 1;   ///< the frames a bin takes to open, at least 1
        std::uint32_t release_frames = 1;   ///< the frames it takes to close, at least 1

        constexpr gate_spec with_threshold_db(int v) const noexcept {
            gate_spec s    = *this;
            s.threshold_db = v;
            return s;
        }

        constexpr gate_spec with_floor_db(int v) const noexcept {
            gate_spec s = *this;
            s.floor_db  = v;
            return s;
        }

        constexpr gate_spec with_attack_frames(std::uint32_t v) const noexcept {
            gate_spec s     = *this;
            s.attack_frames = v;
            return s;
        }

        constexpr gate_spec with_release_frames(std::uint32_t v) const noexcept {
            gate_spec s      = *this;
            s.release_frames = v;
            return s;
        }
    };

    /// The designer, for a periodic Hann STFT of length `n`: a full-scale sine's bin is n/4 at
    /// its centre (the forward unscaled, the window's sum n/2), and the threshold is below that.
    constexpr gate_design hann_gate(std::size_t n, const gate_spec& spec) noexcept {
        const double threshold = static_cast<double>(n) / 4.0 * amplitude_of_db(spec.threshold_db);
        return {static_cast<float>(threshold * threshold), static_cast<float>(amplitude_of_db(spec.floor_db)),
                1.0f / static_cast<float>(spec.attack_frames < 1u ? 1u : spec.attack_frames),
                1.0f / static_cast<float>(spec.release_frames < 1u ? 1u : spec.release_frames)};
    }

    // ANCHOR_END: design

    // ANCHOR: card
    /// Each bin of each channel passed when its power reaches a threshold and attenuated to
    /// a floor when it does not, the gain moving between the two over frames: the noise gate
    /// per bin (Zolzer, DAFX, 2nd ed., chapter 7). Each frame a bin's openness o rises by the
    /// attack step where |X|^2 reaches the threshold and falls by the release step where it does
    /// not, clamped to 0 and 1, and the bin comes out X (floor + (1 - floor) o) at o's new value.
    /// A NaN bin comes out NaN and counts as below the threshold; channels and bins are gated
    /// each alone, so a tone's bins near the threshold may part.
    ///
    /// | Contract   |                                                                                       |
    /// |------------|---------------------------------------------------------------------------------------|
    /// | Ports      | `spectrum<float, Ch, Bins>` in and out                                                |
    /// | Ratio      | 1:1, in place, input group 1 (frame-synchronous: no trail, no lead)                   |
    /// | Configured | by a `gate_design`, made by `hann_gate`; `set_design()` between calls                 |
    /// | State      | each bin's openness o, 0 to 1; at rest all zero, every bin closed                     |
    /// | Workspace  | none                                                                                  |
    /// | Gain       | X (floor + (1 - floor) o), o stepping toward 1 at the threshold and toward 0 below    |
    /// | Latency    | exactly 0 frames                                                                      |
    /// | Tail       | none: a zero bin comes out zero at any gain                                           |
    /// | Formats    | `float`                                                                               |
    /// | Limits     | a NaN bin comes out NaN, below the threshold; bins near it may part, each gated alone |
    // ANCHOR_END: card
    // ANCHOR: stage
    template <std::size_t Bins, std::size_t Ch>
    class spectral_gate : public catenae::one_to_one_immediate {
      public:
        // A spectrum in and the same out, each frame Ch channels of Bins bins. The base declares
        // the rest of how it arrives: frame by frame, with no latency and no tail.
        using input_port  = catenae::spectrum<float, Ch, Bins>;
        using output_port = catenae::spectrum<float, Ch, Bins>;
        using bin         = catenae::complex<float>; // what the ports' spans hold
        using design_type = gate_design;

        // One buffer may be both its input and its output.
        static constexpr bool is_in_place = true;

        // What one instance remembers: how open each bin is. All zero is every bin closed.
        struct state {
            std::array<float, Ch * Bins> openness;
        };

        static constexpr bool rests_at_zero = true;
        using workspace                     = catenae::no_workspace;

        explicit constexpr spectral_gate(const gate_design& design) noexcept
        : m_design(design) {}

        constexpr const gate_design& design() const noexcept {
            return m_design;
        }

        // Between calls: the openness is kept, so a new threshold or floor does not click.
        void set_design(const gate_design& design) noexcept {
            m_design = design;
        }

        std::size_t run(state& st, workspace&, catenae::span<const bin> in, catenae::span<bin> out) const noexcept {
            constexpr std::size_t width  = input_port::values_per_frame; // Ch * Bins
            const std::size_t     frames = in.size() / width;
            const float           range  = 1.0f - m_design.floor;
            for (std::size_t frame = 0; frame < frames; ++frame) {
                for (std::size_t b = 0; b < width; ++b) {
                    const bin x = in[frame * width + b]; // read first: out may be in
                    float&    o = st.openness[b];
                    o = x.re * x.re + x.im * x.im >= m_design.open_power ? std::min(1.0f, o + m_design.attack_step)
                                                                         : std::max(0.0f, o - m_design.release_step);
                    const float gain       = m_design.floor + range * o;
                    out[frame * width + b] = {x.re * gain, x.im * gain};
                }
            }
            return frames;
        }

      private:
        gate_design m_design;
    };

    // ANCHOR_END: stage

} // namespace example


namespace catenae {

    template <std::size_t Bins, std::size_t Ch>
    struct is_stage<example::spectral_gate<Bins, Ch>> : std::true_type {};

} // namespace catenae


namespace example {

    // ANCHOR: region
    /// A bin opens 40 dB below a full-scale sine's and is 20 dB down closed; it opens over 2
    /// frames of the spectrum and closes over 8.
    inline constexpr gate_design gate_512 = hann_gate(
        512, gate_spec{}.with_threshold_db(-40).with_floor_db(-20).with_attack_frames(2).with_release_frames(8));

    /// Mono. Segments of 512 frames under the Hann window, one every 128: 257 bins of
    /// complex<float> per frame of the spectrum.
    inline constexpr auto gate = catenae::stft<float, 512, 128, 1>{catenae::window::hann}
                                 | spectral_gate<257, 1>{gate_512}
                                 | catenae::istft<float, 512, 128, 1>{catenae::window::hann};
    using gate_t = decltype(gate);

    //   stft:          port<float, 1>           ->  spectrum<float, 1, 257>
    //   spectral_gate: spectrum<float, 1, 257>  ->  spectrum<float, 1, 257>
    //   istft:         spectrum<float, 1, 257>  ->  port<float, 1>
    static_assert(gate_t::rate_ratio == catenae::ratio{1, 1}); // 1/128 then 128/1
    static_assert(gate_t::input_group == 128);                 // exact in whole hops
    static_assert(!gate_t::is_frame_synchronous);              // 64 frames in give 0 or 128 out
    static_assert(gate_t::exact_latency == catenae::ratio{384, 1});

    /// For an audio callback, which must return n frames for n: the same region inside steady.
    inline constexpr auto denoise = catenae::chain(catenae::steady{gate}); // 127 frames later, and it says so
    using denoise_t               = decltype(denoise);
    static_assert(denoise_t::is_frame_synchronous);
    static_assert(denoise_t::exact_latency == catenae::ratio{511, 1});
    // ANCHOR_END: region

} // namespace example

#endif // CATENAE_EXAMPLES_SPECTRAL_GATE_H
