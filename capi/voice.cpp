/// @file voice.cpp
/// @brief The C ABI's section for notebooks/voice.ipynb: the chains of examples/voice.h, each made
/// from numbers too (the carrier under a frequency control and its modulator, the sync source and
/// the synced oscillator, the saw at twice the rate into each decimator), and a free oscillator.
//
// Copyright 2026 Timothy Place

#include "voice.h"

#include <cmath>
#include <cstddef>
#include <type_traits>

#include "catenae/catenae.h"
#include "catenae_c_definitions.h"

namespace catenae_c_types {

    namespace voice {

        /// A shape by its number, as oscillator_shape lists them: saw 0 to sine 3.
        inline bool shape_of(int number, catenae::oscillator_shape& out) noexcept {
            if (number < 0 || number > static_cast<int>(catenae::oscillator_shape::sine)) {
                return false;
            }
            out = static_cast<catenae::oscillator_shape>(number);
            return true;
        }

        /// A design from its numbers, or the reason there is none: a shape that is not one, or a
        /// number that is not finite.
        inline catenae::expected<catenae::oscillator_design<float>, catenae::status>
        design_of(int shape, double frequency, double amplitude, double phase, double width) noexcept {
            catenae::oscillator_shape which{};
            if (!shape_of(shape, which)) {
                return catenae::unexpected(catenae::status::invalid_argument);
            }
            if (!std::isfinite(frequency) || !std::isfinite(amplitude) || !std::isfinite(phase)
                || !std::isfinite(width)) {
                return catenae::unexpected(catenae::status::out_of_range);
            }
            return catenae::oscillator_design<float>{which, frequency, static_cast<float>(amplitude), phase, width};
        }

        /// A free oscillator, stereo, alone in a chain.
        using free_t = catenae::oscillator<float, 2>;

        inline constexpr auto free_voice = catenae::chain(catenae::emit{free_t{440.0 / 48000.0, 0.5f}});

        /// A call of a chain whose oscillator, found by `Name`, takes one control of `Unit`.
        template <typename Name, typename Unit, typename Chain>
        std::size_t run(const Chain& c, catenae::state_of<Chain>& st, catenae::workspace_of<Chain>& ws,
                        catenae::span<const float> in, catenae::span<float> out, const float* values,
                        std::size_t count) noexcept {
            return c.process(st, ws, in, out, catenae::control<Name, Unit>(catenae::span<const float>(values, count)));
        }

    } // namespace voice

    /// The example's modulator: a sine of 110 Hz, 220 Hz each way about 440 Hz, as fractions of
    /// Nyquist; made as a sine of `rate` cycles a frame, `deviation` each way about `centre`.
    struct modulator {
        using type = std::remove_const_t<decltype(example::modulator)>;

        static type shipped() noexcept {
            return example::modulator;
        }

        static catenae::expected<type, catenae::status> make(double rate, double deviation, double centre) noexcept {
            if (!(rate >= 0.0 && rate < 0.5) || !std::isfinite(deviation) || !std::isfinite(centre)) {
                return catenae::unexpected(catenae::status::out_of_range);
            }
            return catenae::emit{catenae::tone<float, 1>{rate, static_cast<float>(deviation)}}
                   | catenae::offset<float, 1>{static_cast<float>(centre)};
        }
    };

    /// The example's carrier: a saw at 440 Hz whose frequency is a control, a fraction of Nyquist
    /// a frame; made as any shape at any design.
    struct fm_voice {
        using type = std::remove_const_t<decltype(example::fm_voice)>;

        static type shipped() noexcept {
            return example::fm_voice;
        }

        static catenae::expected<type, catenae::status> make(int shape, double frequency, double amplitude,
                                                             double phase, double width) noexcept {
            const auto design = voice::design_of(shape, frequency, amplitude, phase, width);
            if (!design) {
                return catenae::unexpected(design.error());
            }
            return catenae::chain(catenae::name<example::carrier>(catenae::emit{example::carrier_t{*design}}));
        }

        static std::size_t call(const type& c, catenae::state_of<type>& st, catenae::workspace_of<type>& ws,
                                catenae::span<const float> in, catenae::span<float> out, const float* frequency,
                                std::size_t frequency_values) noexcept {
            return voice::run<example::carrier, catenae::unit::frequency>(c, st, ws, in, out, frequency,
                                                                          frequency_values);
        }
    };

    /// The example's sync source: a phasor at 440 Hz; made at any frequency and starting phase.
    struct sync_source {
        using type = std::remove_const_t<decltype(example::sync_source)>;

        static type shipped() noexcept {
            return example::sync_source;
        }

        static catenae::expected<type, catenae::status> make(double frequency, double phase) noexcept {
            if (!std::isfinite(frequency) || !std::isfinite(phase)) {
                return catenae::unexpected(catenae::status::out_of_range);
            }
            return catenae::chain(catenae::emit{catenae::phasor<float>{frequency, phase}});
        }
    };

    /// The example's synced oscillator: a saw at 1043 Hz restarted by the sync source's phase, a
    /// value a frame; made as any shape at any design.
    struct synced_voice {
        using type = std::remove_const_t<decltype(example::synced_voice)>;

        static type shipped() noexcept {
            return example::synced_voice;
        }

        static catenae::expected<type, catenae::status> make(int shape, double frequency, double amplitude,
                                                             double phase, double width) noexcept {
            const auto design = voice::design_of(shape, frequency, amplitude, phase, width);
            if (!design) {
                return catenae::unexpected(design.error());
            }
            return catenae::chain(catenae::name<example::synced>(catenae::emit{example::synced_t{*design}}));
        }

        static std::size_t call(const type& c, catenae::state_of<type>& st, catenae::workspace_of<type>& ws,
                                catenae::span<const float> in, catenae::span<float> out, const float* sync,
                                std::size_t sync_values) noexcept {
            return voice::run<example::synced, catenae::unit::phase>(c, st, ws, in, out, sync, sync_values);
        }
    };

    /// The example's saw at twice the rate into `down2`, two frames in for each out; made as any
    /// shape at any design of the higher rate.
    struct twice {
        using type = std::remove_const_t<decltype(example::twice)>;

        static type shipped() noexcept {
            return example::twice;
        }

        static catenae::expected<type, catenae::status> make(int shape, double frequency, double amplitude,
                                                             double phase, double width) noexcept {
            const auto design = voice::design_of(shape, frequency, amplitude, phase, width);
            if (!design) {
                return catenae::unexpected(design.error());
            }
            return catenae::emit{catenae::oscillator<float, 2>{*design}} | catenae::down2<float, 2>{};
        }
    };

    /// The same into `iir_down2`.
    struct twice_iir {
        using type = std::remove_const_t<decltype(example::twice_iir)>;

        static type shipped() noexcept {
            return example::twice_iir;
        }

        static catenae::expected<type, catenae::status> make(int shape, double frequency, double amplitude,
                                                             double phase, double width) noexcept {
            const auto design = voice::design_of(shape, frequency, amplitude, phase, width);
            if (!design) {
                return catenae::unexpected(design.error());
            }
            return catenae::emit{catenae::oscillator<float, 2>{*design}} | catenae::iir_down2<float, 2>{};
        }
    };

    /// A free oscillator at the base rate, stereo: a saw at 440 Hz until made as any shape at any
    /// design.
    struct free_voice {
        using type = std::remove_const_t<decltype(voice::free_voice)>;

        static type shipped() noexcept {
            return voice::free_voice;
        }

        static catenae::expected<type, catenae::status> make(int shape, double frequency, double amplitude,
                                                             double phase, double width) noexcept {
            const auto design = voice::design_of(shape, frequency, amplitude, phase, width);
            if (!design) {
                return catenae::unexpected(design.error());
            }
            return catenae::chain(catenae::emit{voice::free_t{*design}});
        }
    };

} // namespace catenae_c_types


CATENAE_C_DEFINE_SECTION(CATENAE_C_VOICE)
