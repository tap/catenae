/// @file test_designs.cpp
/// @brief The one surface a stage's parameters have, and the named setters of the specs and the
/// designs that are aggregates of numbers (docs/contracts/stage.md).
//
// Copyright 2026 Timothy Place

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/agc.h"
#include "catenae/async_bank.h"
#include "catenae/async_servo.h"
#include "catenae/biquad.h"
#include "catenae/biquad_design.h"
#include "catenae/canceller_design.h"
#include "catenae/compressor.h"
#include "catenae/dynamics_design.h"
#include "catenae/expander.h"
#include "catenae/fft.h"
#include "catenae/fft_fir.h"
#include "catenae/fir.h"
#include "catenae/fir_design.h"
#include "catenae/gain.h"
#include "catenae/impulse_train.h"
#include "catenae/limiter.h"
#include "catenae/loudness_design.h"
#include "catenae/made.h"
#include "catenae/mix.h"
#include "catenae/noise.h"
#include "catenae/pink_noise.h"
#include "catenae/ppm_design.h"
#include "catenae/ppm_meter.h"
#include "catenae/ramped_biquad.h"
#include "catenae/ratio.h"
#include "catenae/svf.h"
#include "catenae/tap.h"
#include "catenae/tone.h"
#include "catenae/with.h"

/// Controls for the trait below: no surface at all, and a `design()` with nothing to set it.
/// Named, not anonymous: their members are read by type and never called.
namespace designs_test {

    struct plain {};

    struct read_only {
        using design_type = int;

        explicit constexpr read_only(const int&) noexcept {}

        constexpr int design() const noexcept {
            return 0;
        }
    };

    /// An author's own spec, outside the library: its setters written as the library's are.
    struct echo_spec {
        double        delay_ms = 250.0;
        double        feedback = 0.5;
        std::uint32_t taps     = 1;

        constexpr echo_spec with_delay_ms(double value) const noexcept {
            return catenae::with(*this, &echo_spec::delay_ms, value);
        }

        constexpr echo_spec with_feedback(double value) const noexcept {
            return catenae::with(*this, &echo_spec::feedback, value);
        }

        constexpr echo_spec with_taps(std::uint32_t value) const noexcept {
            return catenae::with(*this, &echo_spec::taps, value);
        }
    };

    /// What its designer makes of it, at a rate, or refuses.
    struct echo_design {
        std::uint32_t delay_frames = 0;
        double        feedback     = 0.0;

        static constexpr catenae::expected<echo_design, catenae::status> from_spec(const echo_spec& spec,
                                                                                   double           rate) noexcept {
            if (!(spec.feedback >= 0.0 && spec.feedback < 1.0)) {
                return catenae::unexpected(catenae::status::out_of_range);
            }
            return echo_design{static_cast<std::uint32_t>(spec.delay_ms * rate / 1000.0), spec.feedback};
        }
    };

    /// A stage of the author's made from a design and a second argument, as an agc is from its
    /// design and its weighting; its `from_spec()` is a line of `made`.
    class echo {
      public:
        using design_type = echo_design;

        constexpr echo(const echo_design& design, std::uint32_t channels) noexcept
        : m_design(design)
        , m_channels(channels) {}

        static constexpr catenae::expected<echo, catenae::status> from_spec(const echo_spec& spec, double rate,
                                                                            std::uint32_t channels) noexcept {
            return catenae::made<echo>(echo_design::from_spec(spec, rate), channels);
        }

        constexpr echo_design design() const noexcept {
            return m_design;
        }

        constexpr std::uint32_t channels() const noexcept {
            return m_channels;
        }

      private:
        echo_design   m_design;
        std::uint32_t m_channels;
    };

} // namespace designs_test


namespace {

    using designs_test::plain;
    using designs_test::read_only;

    /// Whether T is made from its design: with the stage it holds where it holds one, an agc's
    /// weighting, and from no less.
    template <typename T, typename = void>
    struct made_from_its_design : std::is_constructible<T, const typename T::design_type&> {};

    template <typename T>
    struct made_from_its_design<T, std::enable_if_t<catenae::is_stage<typename T::weighting_type>::value>>
    : std::bool_constant<
          std::is_constructible<T, const typename T::design_type&, const typename T::weighting_type&>::value
          && !std::is_constructible<T, const typename T::design_type&>::value> {};

    /// Whether T names a `design_type`, is made from one, returns it from `design()` and takes
    /// it in `set_design()`, neither of which can fail.
    template <typename T, typename = void>
    struct has_design_surface : std::false_type {};

    template <typename T>
    struct has_design_surface<
        T, std::void_t<typename T::design_type, decltype(std::declval<const T&>().design()),
                       decltype(std::declval<T&>().set_design(std::declval<const typename T::design_type&>()))>>
    : std::bool_constant<
          std::is_same<std::decay_t<decltype(std::declval<const T&>().design())>, typename T::design_type>::value
          && std::is_void<decltype(std::declval<T&>().set_design(
              std::declval<const typename T::design_type&>()))>::value
          && noexcept(std::declval<const T&>().design())
          && noexcept(std::declval<T&>().set_design(std::declval<const typename T::design_type&>()))
          && made_from_its_design<T>::value> {};

    template <typename... Ts>
    constexpr bool all_have_the_surface = (has_design_surface<Ts>::value && ...);

    /// Whether two doubles are one value, without `==` (-Wfloat-equal).
    constexpr bool same(double a, double b) noexcept {
        return !(a < b) && !(a > b);
    }

    /// Whether two floats are one value, without promoting them (-Wdouble-promotion).
    constexpr bool same(float a, float b) noexcept {
        return !(a < b) && !(a > b);
    }

    // @relation(CAT-STAGE-014, scope=function)
    TEST(designs, AStageWithParametersHasTheOneSurface) {
        static_assert(!has_design_surface<plain>::value && !has_design_surface<read_only>::value, "the controls");
        // The stages whose design is a few numbers.
        static_assert(
            all_have_the_surface<catenae::gain<float, 2>, catenae::gain<double, 1>, catenae::gain<catenae::q15, 2>,
                                 catenae::gain<catenae::q31, 2>, catenae::gain<catenae::q4_27, 2>,
                                 catenae::mix<float, 2, 2>, catenae::mix<float, 16, 16>,
                                 catenae::mix<catenae::q15, 2, 1>, catenae::mix<catenae::q31, 1, 2>>,
            "gain and mix");
        // The generators.
        static_assert(all_have_the_surface<catenae::tone<float, 1>, catenae::tone<double, 2>, catenae::noise<float, 1>,
                                           catenae::noise<double, 2>, catenae::impulse_train<float, 1>,
                                           catenae::impulse_train<double, 2>, catenae::pink_noise<float, 1>>,
                      "the generators");
        // The stages whose design a designer makes.
        static_assert(all_have_the_surface<
                          catenae::biquad<float, 2>, catenae::biquad<double, 1, 4>, catenae::ramped_biquad<float, 2>,
                          catenae::ramped_biquad<double, 1, 4>, catenae::compressor<float, 2>,
                          catenae::expander<float, 2>, catenae::limiter<float, 2, 32>, catenae::fir<float, 2, 63>,
                          catenae::fft_fir<float, 1, 255>, catenae::ppm_meter<float, 2, 48>, catenae::svf<float, 2>,
                          catenae::svf<double, 1, 4>, catenae::svf<catenae::q31, 1>, catenae::agc<float, 2>,
                          catenae::agc<double, 1, catenae::biquad<double, 1, 2>>, catenae::agc<catenae::q31, 2>>,
                      "the designed stages");
        // One piece of generic code moves a parameter of any of them.
        catenae::gain<float, 2> fader{1.0f, 96};
        catenae::tone<float, 1> pilot{0.25, 0.5f};
        const auto              nudge = [](auto& stage, auto change) { stage.set_design(change(stage.design())); };
        nudge(fader, [](const auto& d) { return d.with_level(0.5f); });
        nudge(pilot, [](const auto& d) { return d.with_amplitude(0.125f); });
        EXPECT_EQ(fader.level(), 0.5f);
        EXPECT_EQ(fader.ramp_frames(), 96u);
        EXPECT_EQ(pilot.amplitude(), 0.125f);
        EXPECT_EQ(pilot.frequency(), 0.25);
    }

    // Each spec written by its setters is the spec written by position, as a constant, and a
    // setter leaves the spec it is called on alone.
    // @relation(CAT-STAGE-015, scope=function)
    TEST(designs, ASpecIsWrittenByName) {
        constexpr catenae::compressor_spec c = catenae::compressor_spec{}
                                                   .with_threshold_db(-18.0)
                                                   .with_ratio(4.0)
                                                   .with_knee_db(6.0)
                                                   .with_attack_frames(240.0)
                                                   .with_release_frames(4800.0)
                                                   .with_makeup_db(3.0);
        static_assert(same(c.threshold_db, -18.0) && same(c.ratio, 4.0) && same(c.knee_db, 6.0)
                          && same(c.attack_frames, 240.0) && same(c.release_frames, 4800.0) && same(c.makeup_db, 3.0),
                      "compressor_spec");
        constexpr catenae::compressor_spec louder = c.with_makeup_db(6.0);
        static_assert(same(louder.makeup_db, 6.0) && same(louder.ratio, 4.0) && same(c.makeup_db, 3.0),
                      "one member replaced, the rest and the original as they were");

        constexpr catenae::limiter_spec l = catenae::limiter_spec{}.with_threshold_db(-1.0).with_release_frames(2400.0);
        static_assert(same(l.threshold_db, -1.0) && same(l.release_frames, 2400.0), "limiter_spec");

        constexpr catenae::expander_spec e = catenae::expander_spec{}
                                                 .with_threshold_db(-50.0)
                                                 .with_ratio(2.0)
                                                 .with_knee_db(3.0)
                                                 .with_range_db(40.0)
                                                 .with_attack_frames(48.0)
                                                 .with_hold_frames(480)
                                                 .with_release_frames(9600.0);
        static_assert(same(e.threshold_db, -50.0) && same(e.ratio, 2.0) && same(e.knee_db, 3.0)
                          && same(e.range_db, 40.0) && same(e.attack_frames, 48.0) && e.hold_frames == 480
                          && same(e.release_frames, 9600.0),
                      "expander_spec");

        constexpr catenae::biquad_spec b = catenae::biquad_spec{}
                                               .with_response(catenae::biquad_response::peaking)
                                               .with_frequency(0.02)
                                               .with_q(1.5)
                                               .with_gain_db(-6.0);
        static_assert(b.response == catenae::biquad_response::peaking && same(b.frequency, 0.02) && same(b.q, 1.5)
                          && same(b.gain_db, -6.0),
                      "biquad_spec");

        constexpr catenae::svf_spec<float> v = catenae::svf_spec<float>{}
                                                   .with_response(catenae::svf_response::morph)
                                                   .with_frequency(0.25f)
                                                   .with_q(1.5f)
                                                   .with_resonance(0.5f)
                                                   .with_position(0.75f)
                                                   .with_gain_db(-6.0f)
                                                   .with_ramp_frames(96);
        static_assert(v.response == catenae::svf_response::morph && same(v.frequency, 0.25f) && same(v.q, 1.5f)
                          && same(v.resonance, 0.5f) && same(v.position, 0.75f) && same(v.gain_db, -6.0f)
                          && v.ramp_frames == 96,
                      "svf_spec");
        constexpr catenae::svf_design<float, 2> two = catenae::svf_design<float, 2>::from_table(
            {{{0.5f, 1.0f, 0.0f, 0.0f, 1.0f}, {0.5f, 0.5f, 0.0f, 0.0f, 1.0f}}}, {1.0f, 0.5f, 100, 20, 1e-30f});
        static_assert(two.ramp_frames() == 0 && two.with_ramp_frames(480).ramp_frames() == 480,
                      "svf_design, whose ramp is the one member a caller sets");

        constexpr catenae::agc_spec a = catenae::agc_spec{}
                                            .with_target_db(-20.0)
                                            .with_max_gain_db(24.0)
                                            .with_min_gain_db(-12.0)
                                            .with_gate_db(-50.0)
                                            .with_integration_frames(9600.0)
                                            .with_gate_frames(480.0)
                                            .with_attack_frames(12000.0)
                                            .with_release_frames(150000.0)
                                            .with_reference_db(-0.691);
        constexpr catenae::agc_spec by_position{-20.0, 24.0, -12.0, -50.0, 9600.0, 480.0, 12000.0, 150000.0, -0.691};
        static_assert(
            same(a.target_db, by_position.target_db) && same(a.max_gain_db, by_position.max_gain_db)
                && same(a.min_gain_db, by_position.min_gain_db) && same(a.gate_db, by_position.gate_db)
                && same(a.integration_frames, by_position.integration_frames)
                && same(a.gate_frames, by_position.gate_frames) && same(a.attack_frames, by_position.attack_frames)
                && same(a.release_frames, by_position.release_frames) && same(a.reference_db, by_position.reference_db)
                && same(a.with_gate_db(-40.0).gate_db, -40.0) && same(a.gate_db, -50.0)
                && std::is_aggregate<catenae::agc_spec>::value,
            "agc_spec");

        constexpr catenae::pink_noise_spec p = catenae::pink_noise_spec{}.with_rms(0.1).with_crest_db(6.0);
        static_assert(same(p.rms, 0.1) && same(p.crest_db, 6.0), "pink_noise_spec");

        constexpr catenae::ppm_spec m = catenae::ppm_spec{}
                                            .with_sample_rate_hz(48000.0)
                                            .with_integration_ms(10.0)
                                            .with_return_db(24.0)
                                            .with_return_ms(2800.0);
        static_assert(same(m.sample_rate_hz, 48000.0) && same(m.integration_ms, 10.0) && same(m.return_db, 24.0)
                          && same(m.return_ms, 2800.0),
                      "ppm_spec");

        constexpr catenae::fir_lowpass  low  = catenae::fir_lowpass{}.with_cutoff(0.1).with_attenuation_db(60.0);
        constexpr catenae::fir_highpass high = catenae::fir_highpass{}.with_cutoff(0.2).with_attenuation_db(70.0);
        constexpr catenae::fir_bandpass pass =
            catenae::fir_bandpass{}.with_low(0.1).with_high(0.2).with_attenuation_db(80.0);
        constexpr catenae::fir_bandstop stop =
            catenae::fir_bandstop{}.with_low(0.15).with_high(0.25).with_attenuation_db(90.0);
        static_assert(same(low.cutoff, 0.1) && same(low.attenuation_db, 60.0), "fir_lowpass");
        static_assert(same(high.cutoff, 0.2) && same(high.attenuation_db, 70.0), "fir_highpass");
        static_assert(same(pass.low, 0.1) && same(pass.high, 0.2) && same(pass.attenuation_db, 80.0), "fir_bandpass");
        static_assert(same(stop.low, 0.15) && same(stop.high, 0.25) && same(stop.attenuation_db, 90.0), "fir_bandstop");

        constexpr catenae::async_bank_spec bank = catenae::async_bank_spec{}
                                                      .with_passband(catenae::ratio{5, 12})
                                                      .with_stopband(catenae::ratio{7, 12})
                                                      .with_attenuation_db(100.0)
                                                      .with_image_zeros(true);
        static_assert(bank.passband.up == 5 && bank.passband.down == 12 && bank.stopband.up == 7
                          && same(bank.attenuation_db, 100.0) && bank.image_zeros,
                      "async_bank_spec");

        // The servo's spec has defaults: a setter moves its member and keeps the others'.
        constexpr catenae::async_servo_spec s = catenae::async_servo_spec{}
                                                    .with_rate_hz(44100.0)
                                                    .with_acquire_bandwidth_hz(20.0)
                                                    .with_track_bandwidth_hz(2.0)
                                                    .with_quiet_bandwidth_hz(0.1)
                                                    .with_damping(0.9)
                                                    .with_acquire_smoother_hz(100.0)
                                                    .with_track_smoother_hz(10.0)
                                                    .with_quiet_smoother_hz(1.0)
                                                    .with_lock_threshold_frames(2.0)
                                                    .with_lock_hold_seconds(0.25)
                                                    .with_quiet_hold_seconds(4.0)
                                                    .with_unlock_threshold_frames(48.0)
                                                    .with_max_deviation_ppm(500.0);
        static_assert(same(s.rate_hz, 44100.0) && same(s.acquire_bandwidth_hz, 20.0) && same(s.track_bandwidth_hz, 2.0)
                          && same(s.quiet_bandwidth_hz, 0.1) && same(s.damping, 0.9)
                          && same(s.acquire_smoother_hz, 100.0) && same(s.track_smoother_hz, 10.0)
                          && same(s.quiet_smoother_hz, 1.0) && same(s.lock_threshold_frames, 2.0)
                          && same(s.lock_hold_seconds, 0.25) && same(s.quiet_hold_seconds, 4.0)
                          && same(s.unlock_threshold_frames, 48.0) && same(s.max_deviation_ppm, 500.0),
                      "async_servo_spec");
        constexpr catenae::async_servo_spec damped = catenae::async_servo_spec{}.with_damping(0.7);
        static_assert(same(damped.damping, 0.7) && same(damped.track_bandwidth_hz, 1.0)
                          && same(damped.max_deviation_ppm, 1000.0),
                      "the defaults it did not name");

        // A spec of one member: the Butterworth's cutoff, the K-weighting's rate, the transform's length.
        constexpr catenae::butterworth_spec bw = catenae::butterworth_spec{}.with_cutoff(0.1);
        constexpr catenae::loudness_spec    lu = catenae::loudness_spec{}.with_sample_rate_hz(44100.0);
        constexpr catenae::fft_spec         ft = catenae::fft_spec{}.with_length(960);
        static_assert(same(bw.cutoff, 0.1) && same(lu.sample_rate_hz, 44100.0) && ft.length == 960,
                      "butterworth_spec, loudness_spec, fft_spec");

        // The designs that are aggregates of numbers, by name too.
        constexpr auto fader = catenae::gain_design<float>{}.with_level(0.5f).with_ramp_frames(96);
        constexpr auto fixed = catenae::gain_design<catenae::q31>{}.with_level(1 << 27).with_ramp_frames(48);
        constexpr auto pilot =
            catenae::tone_design<float>{}.with_frequency(0.25).with_amplitude(0.5f).with_phase(0.125);
        constexpr auto hiss  = catenae::noise_design<double>{}.with_amplitude(0.25);
        constexpr auto click = catenae::impulse_train_design<float>{}.with_period(48).with_amplitude(0.5f);
        constexpr auto swap =
            catenae::mix_design<float, 2, 2>{}.with_matrix({0.0f, 1.0f, 1.0f, 0.0f}).with_ramp_frames(8);
        static_assert(same(static_cast<double>(fader.level), 0.5) && fader.ramp_frames == 96, "gain_design");
        static_assert(fixed.level == (1 << 27) && fixed.ramp_frames == 48, "gain_design, Q4.27");
        static_assert(same(pilot.frequency, 0.25) && same(static_cast<double>(pilot.amplitude), 0.5)
                          && same(pilot.phase, 0.125),
                      "tone_design");
        static_assert(same(hiss.amplitude, 0.25), "noise_design");
        static_assert(click.period == 48 && same(static_cast<double>(click.amplitude), 0.5), "impulse_train_design");
        static_assert(same(static_cast<double>(swap.matrix[1]), 1.0) && same(static_cast<double>(swap.matrix[3]), 0.0)
                          && swap.ramp_frames == 8,
                      "mix_design");
        // A design that holds a designed filter has no default: it is written from one, and its
        // setters replace the filter or the length.
        constexpr auto section = catenae::biquad_design<float>::from_table({{{0.25f, 0.5f, 0.25f, -0.5f, 0.25f}}},
                                                                           {1.0f, 0.5f, 100, 50, 0.0f});
        constexpr catenae::ramped_biquad_design<float> band{section, 480};
        static_assert(band.with_ramp_frames(96).ramp_frames == 96 && band.ramp_frames == 480
                          && band.with_filter(section).ramp_frames == 480,
                      "ramped_biquad_design");
        // What is not named is the type's default: a tone of amplitude 1 at phase 0.
        static_assert(same(static_cast<double>(catenae::tone_design<float>{}.amplitude), 1.0), "tone_design's rest");
        EXPECT_TRUE(same(c.ratio, 4.0)); // the constants above are checked when this compiles
    }

    // A canceller's spec, of either core, is written by name as the others are.
    // @relation(CAT-STAGE-015, scope=function)
    TEST(designs, ACancellerSpecIsWrittenByName) {
        using canceller_spec       = catenae::canceller_spec<float, 1, 1>;
        constexpr canceller_spec k = canceller_spec{}
                                         .with_sample_rate(16000.0f)
                                         .with_calibration_hop(0.008f)
                                         .with_adapt(true)
                                         .with_constrained(true)
                                         .with_transition(0.9995f)
                                         .with_noise_smoothing(0.85f)
                                         .with_initial_uncertainty(4.0f)
                                         .with_uncertainty_decay(0.25f)
                                         .with_regularization(1e-9f)
                                         .with_transient_floor(2.0f)
                                         .with_novelty_smoothing(0.7f)
                                         .with_novelty_floor(0.2f)
                                         .with_prior_band_low(0.004f)
                                         .with_prior_band_high(0.016f)
                                         .with_narrowband_guard(0.75f)
                                         .with_narrowband_hold(100)
                                         .with_converge_ratio(0.8f)
                                         .with_converge_hold(30)
                                         .with_activity_ratio(8.0f)
                                         .with_rescue_drop_ratio(0.25f)
                                         .with_rescue_hold(12)
                                         .with_rescue_cooldown(200)
                                         .with_shadow_transition(0.99f)
                                         .with_shadow_ratio(3.0f)
                                         .with_shadow_hold(40);
        constexpr canceller_spec k_by_position{16000.0f, 0.008f, true, true,   0.9995f, 0.85f, 4.0f, 0.25f, 1e-9f,
                                               2.0f,     0.7f,   0.2f, 0.004f, 0.016f,  0.75f, 100u, 0.8f,  30u,
                                               8.0f,     0.25f,  12u,  200u,   0.99f,   3.0f,  40u,  {},    {}};
        static_assert(
            same(k.sample_rate, k_by_position.sample_rate) && same(k.calibration_hop, k_by_position.calibration_hop)
                && k.adapt == k_by_position.adapt && k.constrained == k_by_position.constrained
                && same(k.transition, k_by_position.transition)
                && same(k.noise_smoothing, k_by_position.noise_smoothing)
                && same(k.initial_uncertainty, k_by_position.initial_uncertainty)
                && same(k.uncertainty_decay, k_by_position.uncertainty_decay)
                && same(k.regularization, k_by_position.regularization)
                && same(k.transient_floor, k_by_position.transient_floor)
                && same(k.novelty_smoothing, k_by_position.novelty_smoothing)
                && same(k.novelty_floor, k_by_position.novelty_floor)
                && same(k.prior_band_low, k_by_position.prior_band_low)
                && same(k.prior_band_high, k_by_position.prior_band_high)
                && same(k.narrowband_guard, k_by_position.narrowband_guard)
                && k.narrowband_hold == k_by_position.narrowband_hold
                && same(k.converge_ratio, k_by_position.converge_ratio)
                && k.converge_hold == k_by_position.converge_hold
                && same(k.activity_ratio, k_by_position.activity_ratio)
                && same(k.rescue_drop_ratio, k_by_position.rescue_drop_ratio)
                && k.rescue_hold == k_by_position.rescue_hold && k.rescue_cooldown == k_by_position.rescue_cooldown
                && same(k.shadow_transition, k_by_position.shadow_transition)
                && same(k.shadow_ratio, k_by_position.shadow_ratio) && k.shadow_hold == k_by_position.shadow_hold
                && k.with_adapt(false).adapt == false && k.adapt && std::is_aggregate<canceller_spec>::value,
            "canceller_spec");

        using nlms_spec         = catenae::canceller_spec<float, 1, 1, catenae::nlms>;
        constexpr nlms_spec nlm = nlms_spec{}
                                      .with_sample_rate(16000.0f)
                                      .with_calibration_hop(0.008f)
                                      .with_adapt(true)
                                      .with_constrained(false)
                                      .with_step_size(0.3f)
                                      .with_regularization(1e-9f)
                                      .with_power_smoothing(0.9f)
                                      .with_relative_regularization(0.05f)
                                      .with_ipc_smoothing(0.8f)
                                      .with_ipc_step_scaling(true)
                                      .with_ipc_freeze_threshold(0.1f)
                                      .with_transient_freeze_ratio(4.0f);
        constexpr nlms_spec nlm_by_position{16000.0f, 0.008f, true, false, 0.3f, 1e-9f, 0.9f,
                                            0.05f,    0.8f,   true, 0.1f,  4.0f, {}};
        static_assert(same(nlm.sample_rate, nlm_by_position.sample_rate)
                          && same(nlm.calibration_hop, nlm_by_position.calibration_hop)
                          && nlm.adapt == nlm_by_position.adapt && nlm.constrained == nlm_by_position.constrained
                          && same(nlm.step_size, nlm_by_position.step_size)
                          && same(nlm.regularization, nlm_by_position.regularization)
                          && same(nlm.power_smoothing, nlm_by_position.power_smoothing)
                          && same(nlm.relative_regularization, nlm_by_position.relative_regularization)
                          && same(nlm.ipc_smoothing, nlm_by_position.ipc_smoothing)
                          && nlm.ipc_step_scaling == nlm_by_position.ipc_step_scaling
                          && same(nlm.ipc_freeze_threshold, nlm_by_position.ipc_freeze_threshold)
                          && same(nlm.transient_freeze_ratio, nlm_by_position.transient_freeze_ratio)
                          && std::is_aggregate<nlms_spec>::value,
                      "canceller_spec for NLMS");
    }

    /// Whether two stages of one type write the same bits for the same 96 frames from rest.
    template <typename Stage>
    bool same_output(const Stage& a, const Stage& b) {
        using in_value                 = typename Stage::input_port::value_type;
        using out_value                = typename Stage::output_port::value_type;
        constexpr std::size_t k_frames = 96;
        const std::size_t     channels = Stage::input_port::channels;
        std::vector<in_value> in(k_frames * channels);
        std::uint32_t         word = 0x2545F491u;
        for (in_value& x : in) {
            word ^= word << 13;
            word ^= word >> 17;
            word ^= word << 5;
            const std::int32_t step = static_cast<std::int32_t>(word % 2001u) - 1000; // -1000 to 1000
            x = std::is_floating_point<in_value>::value ? static_cast<in_value>(step) / in_value{1024}
                                                        : static_cast<in_value>(step * 8);
        }
        std::vector<out_value> out_a(in.size());
        std::vector<out_value> out_b(in.size());
        auto                   memory_a = std::make_unique<catenae::memory_of<Stage>>();
        auto                   memory_b = std::make_unique<catenae::memory_of<Stage>>();
        catenae::stage_traits<Stage>::reset(a, memory_a->state);
        catenae::stage_traits<Stage>::reset(b, memory_b->state);
        static_cast<void>(a.run(memory_a->state, memory_a->workspace, catenae::span<const in_value>(in),
                                catenae::span<out_value>(out_a)));
        static_cast<void>(b.run(memory_b->state, memory_b->workspace, catenae::span<const in_value>(in),
                                catenae::span<out_value>(out_b)));
        return std::memcmp(out_a.data(), out_b.data(), out_a.size() * sizeof(out_value)) == 0;
    }

    /// A stage's from_spec() against its designer's: the stage of the designer's design for a spec it
    /// accepts, and the designer's status for one it refuses.
    template <typename Stage, typename Spec>
    void make_is_the_designers(const Spec& good, const Spec& bad) {
        const auto design = Stage::design_type::from_spec(good);
        const auto stage  = Stage::from_spec(good);
        static_assert(std::is_same<decltype(Stage::from_spec(good)), catenae::expected<Stage, catenae::status>>::value,
                      "the stage, or a status");
        ASSERT_TRUE(design.has_value());
        ASSERT_TRUE(stage.has_value());
        EXPECT_TRUE(same_output(*stage, Stage{*design}));
        const auto refused = Stage::design_type::from_spec(bad);
        ASSERT_FALSE(refused.has_value());
        const auto none = Stage::from_spec(bad);
        ASSERT_FALSE(none.has_value());
        EXPECT_EQ(none.error(), refused.error());
    }

    // A canceller's prewhitening spec is written by name as the others are, and a canceller's spec
    // takes it whole.
    // @relation(CAT-STAGE-015, scope=function)
    TEST(designs, APrewhiteningSpecIsWrittenByName) {
        using speech_policy      = catenae::speech_prewhitening<float, 16, 400, 1024>;
        using speech_spec        = catenae::prewhitening_spec<speech_policy>;
        constexpr speech_spec sp = speech_spec{}
                                       .with_order(12)
                                       .with_ridge(1e-3f)
                                       .with_window(0.02f)
                                       .with_lowest_pitch(100.0f)
                                       .with_highest_pitch(1000.0f)
                                       .with_largest_gain(0.8f)
                                       .with_voicing(0.4f);
        constexpr speech_spec sp_by_position{12u, 1e-3f, 0.02f, 100.0f, 1000.0f, 0.8f, 0.4f};
        static_assert(sp.order == sp_by_position.order && same(sp.ridge, sp_by_position.ridge)
                          && same(sp.window, sp_by_position.window)
                          && same(sp.lowest_pitch, sp_by_position.lowest_pitch)
                          && same(sp.highest_pitch, sp_by_position.highest_pitch)
                          && same(sp.largest_gain, sp_by_position.largest_gain)
                          && same(sp.voicing, sp_by_position.voicing) && std::is_aggregate<speech_spec>::value,
                      "prewhitening_spec for the speech cascade");
        using lpc_spec        = catenae::prewhitening_spec<catenae::lpc_prewhitening<float, 16, 1024>>;
        constexpr lpc_spec lp = lpc_spec{}.with_order(8).with_ridge(1e-2f).with_window(0.01f);
        constexpr lpc_spec lp_by_position{8u, 1e-2f, 0.01f};
        static_assert(lp.order == lp_by_position.order && same(lp.ridge, lp_by_position.ridge)
                          && same(lp.window, lp_by_position.window) && std::is_aggregate<lpc_spec>::value,
                      "prewhitening_spec for the plain predictor");
        using warped_spec        = catenae::prewhitening_spec<catenae::warped_prewhitening<float, 16, 1024>>;
        constexpr warped_spec wp = warped_spec{}.with_order(10).with_ridge(1e-5f).with_window(0.03f).with_warping(0.7f);
        constexpr warped_spec wp_by_position{10u, 1e-5f, 0.03f, 0.7f};
        static_assert(wp.order == wp_by_position.order && same(wp.ridge, wp_by_position.ridge)
                          && same(wp.window, wp_by_position.window) && same(wp.warping, wp_by_position.warping)
                          && std::is_aggregate<warped_spec>::value,
                      "prewhitening_spec for the warped predictor");
        using pem_spec        = catenae::canceller_spec<float, 1, 1, catenae::nlms, speech_policy>;
        using pem_kalman_spec = catenae::canceller_spec<float, 1, 1, catenae::kalman, speech_policy>;
        static_assert(pem_spec{}.with_prewhitening(sp).prewhitening.order == 12u
                          && same(pem_kalman_spec{}.with_prewhitening(sp).prewhitening.voicing, 0.4f),
                      "canceller_spec's prewhitening");
    }

    // @relation(CAT-STAGE-017, scope=function)
    TEST(designs, AStageIsMadeAsItsDesignIs) {
        const double               nan = std::numeric_limits<double>::quiet_NaN();
        const catenae::biquad_spec peak{catenae::biquad_response::peaking, 0.05, 0.9, 6.0};
        make_is_the_designers<catenae::biquad<float, 2, 1>>(peak, peak.with_frequency(nan));
        make_is_the_designers<catenae::biquad<catenae::q31, 1, 1>>(peak, peak.with_q(-1.0));
        const catenae::svf_spec<float> swept{catenae::svf_response::lowpass, 0.05f, 0.9f, 0.0f, 0.0f, 0.0f, 96};
        make_is_the_designers<catenae::svf<float, 2, 1>>(swept,
                                                         swept.with_frequency(std::numeric_limits<float>::quiet_NaN()));
        const catenae::compressor_spec squeeze{-18.0, 4.0, 6.0, 48.0, 4800.0, 0.0};
        make_is_the_designers<catenae::compressor<float, 2>>(squeeze, squeeze.with_ratio(nan));
        make_is_the_designers<catenae::compressor<catenae::q15, 1>>(squeeze, squeeze.with_ratio(nan));
        const catenae::expander_spec open{-40.0, 2.0, 6.0, 40.0, 48.0, 480u, 4800.0};
        make_is_the_designers<catenae::expander<float, 2>>(open, open.with_ratio(nan));
        const catenae::limiter_spec ceiling{-1.0, 4800.0};
        make_is_the_designers<catenae::limiter<float, 2, 48>>(ceiling, ceiling.with_threshold_db(nan));
        const catenae::fir_lowpass low = catenae::fir_lowpass{}.with_cutoff(0.1).with_attenuation_db(60.0);
        make_is_the_designers<catenae::fir<float, 1, 31>>(low, low.with_cutoff(nan));
        make_is_the_designers<catenae::fir<catenae::q15, 2, 31>>(low, low.with_cutoff(0.75));

        // A longer FIR's taps are a table of the caller's, and so is an FFT FIR's spectrum.
        using long_fir = catenae::fir<float, 1, 255>;
        static std::array<long_fir::design_type::coefficient_type, 255> s_taps_a{};
        static std::array<long_fir::design_type::coefficient_type, 255> s_taps_b{};
        std::array<double, long_fir::design_type::workspace_size>       half{};
        const catenae::fir_lowpass steep       = catenae::fir_lowpass{}.with_cutoff(0.1).with_attenuation_db(80.0);
        const auto                 long_stage  = long_fir::from_spec(steep, s_taps_a, half);
        const auto                 long_design = long_fir::design_type::from_spec(steep, s_taps_b, half);
        ASSERT_TRUE(long_stage.has_value() && long_design.has_value());
        EXPECT_TRUE(same_output(*long_stage, long_fir{*long_design}));
        EXPECT_EQ(long_fir::from_spec(steep.with_cutoff(nan), s_taps_a, half).error(),
                  long_fir::design_type::from_spec(steep.with_cutoff(nan), s_taps_b, half).error());

        // A generator and an analyzer are made the same way; the generator's seed is its own.
        using pink                           = catenae::pink_noise<float, 2>;
        const catenae::pink_noise_spec quiet = catenae::pink_noise_spec{}.with_rms(0.05).with_crest_db(9.0);
        const auto                     made  = pink::from_spec(quiet, 7u);
        ASSERT_TRUE(made.has_value());
        const pink             direct{*pink::design_type::from_spec(quiet), 7u};
        pink::state            st_a{};
        pink::state            st_b{};
        std::array<float, 128> out_a{};
        std::array<float, 128> out_b{};
        made->reset(st_a);
        direct.reset(st_b);
        made->generate(st_a, catenae::span<float>(out_a));
        direct.generate(st_b, catenae::span<float>(out_b));
        EXPECT_EQ(std::memcmp(out_a.data(), out_b.data(), sizeof out_a), 0);
        EXPECT_EQ(made->seed(), 7u);
        EXPECT_EQ(pink::from_spec(quiet.with_rms(nan)).error(),
                  pink::design_type::from_spec(quiet.with_rms(nan)).error());

        using ppm                     = catenae::ppm_meter<float, 2, 48>;
        const catenae::ppm_spec ebu   = catenae::ebu_ppm(48000.0);
        const auto              meter = ppm::from_spec(ebu);
        ASSERT_TRUE(meter.has_value());
        EXPECT_TRUE(same_output(catenae::tap{*meter}, catenae::tap{ppm{*ppm::design_type::from_spec(ebu)}}));
        EXPECT_EQ(ppm::from_spec(ebu.with_sample_rate_hz(nan)).error(),
                  ppm::design_type::from_spec(ebu.with_sample_rate_hz(nan)).error());
    }

    // An author outside the library writes a spec's setters through the public `with`: each is the
    // spec with that member replaced, as a constant, and leaves the spec it is called on alone.
    // @relation(CAT-WITH-001, scope=function)
    TEST(designs, AnAuthorsSpecIsWrittenByNameThroughWith) {
        using designs_test::echo_spec;
        constexpr echo_spec slap = echo_spec{}.with_delay_ms(80.0).with_taps(2u);
        static_assert(same(slap.delay_ms, 80.0) && same(slap.feedback, 0.5) && slap.taps == 2u, "two replaced");
        constexpr echo_spec held = slap.with_feedback(0.9);
        static_assert(same(held.feedback, 0.9) && same(slap.feedback, 0.5) && same(held.delay_ms, 80.0),
                      "one member replaced, the rest and the original as they were");
        static_assert(same(catenae::with(slap, &echo_spec::delay_ms, 1.0).delay_ms, 1.0), "with alone");

        echo_spec       run    = echo_spec{};
        const echo_spec longer = run.with_delay_ms(500.0);
        EXPECT_EQ(longer.delay_ms, 500.0);
        EXPECT_EQ(run.delay_ms, 250.0);
        run = catenae::with(run, &echo_spec::taps, std::uint32_t{3});
        EXPECT_EQ(run.taps, 3u);
        EXPECT_EQ(run.feedback, 0.5);
    }

    // The member alone names the value's type, so `with` takes what the setter it backs takes: an
    // unsigned literal for a std::uint32_t, whatever that type is on the target, and an int for a
    // double, each converted as a setter's argument is.
    // @relation(CAT-WITH-002, scope=function)
    TEST(designs, WithTakesWhatItsSetterTakes) {
        using designs_test::echo_spec;
        constexpr echo_spec counted = catenae::with(echo_spec{}, &echo_spec::taps, 3u);
        static_assert(counted.taps == 3u && counted.taps == echo_spec{}.with_taps(3u).taps, "3u on every target");
        constexpr echo_spec whole = catenae::with(echo_spec{}, &echo_spec::delay_ms, 1);
        static_assert(same(whole.delay_ms, 1.0) && same(whole.delay_ms, echo_spec{}.with_delay_ms(1).delay_ms),
                      "an int for a double");

        echo_spec run = echo_spec{};
        run           = catenae::with(run, &echo_spec::taps, 5u);
        run           = catenae::with(run, &echo_spec::delay_ms, 2);
        EXPECT_EQ(run.taps, 5u);
        EXPECT_EQ(run.delay_ms, 2.0);
        EXPECT_EQ(run.feedback, 0.5);
    }

    // An author outside the library writes a stage's from_spec() through the public `made`: the stage
    // of the design its designer made, with what follows the design, or the designer's status.
    // @relation(CAT-MADE-001, scope=function)
    TEST(designs, AnAuthorsStageIsMadeThroughMade) {
        using designs_test::echo;
        using designs_test::echo_design;
        using designs_test::echo_spec;
        constexpr auto made = echo::from_spec(echo_spec{}.with_delay_ms(10.0), 48000.0, 2u);
        static_assert(made.has_value() && made->design().delay_frames == 480u && made->channels() == 2u,
                      "the stage of the design, with the argument after it");
        constexpr auto refused = echo::from_spec(echo_spec{}.with_feedback(1.0), 48000.0, 2u);
        static_assert(!refused.has_value() && refused.error() == catenae::status::out_of_range, "the status");

        const auto direct = catenae::made<echo>(echo_design::from_spec(echo_spec{}, 44100.0), 1u);
        ASSERT_TRUE(direct.has_value());
        EXPECT_EQ(direct->design().delay_frames, 11025u);
        EXPECT_EQ(direct->channels(), 1u);
        const auto none = catenae::made<echo>(echo_design::from_spec(echo_spec{}.with_feedback(-0.5), 44100.0), 1u);
        ASSERT_FALSE(none.has_value());
        EXPECT_EQ(none.error(), catenae::status::out_of_range);
    }

} // namespace
