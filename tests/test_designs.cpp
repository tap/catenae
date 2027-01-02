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

#include "catenae/async_bank.h"
#include "catenae/async_servo.h"
#include "catenae/biquad.h"
#include "catenae/biquad_design.h"
#include "catenae/delay.h"
#include "catenae/delay_line.h"
#include "catenae/emit.h"
#include "catenae/feedback_delay.h"
#include "catenae/fft.h"
#include "catenae/fft_fir.h"
#include "catenae/fir.h"
#include "catenae/fir_design.h"
#include "catenae/frame_clock.h"
#include "catenae/gain.h"
#include "catenae/impulse_train.h"
#include "catenae/loudness_design.h"
#include "catenae/loudness_meter.h"
#include "catenae/made.h"
#include "catenae/mix.h"
#include "catenae/multitap.h"
#include "catenae/noise.h"
#include "catenae/overlay.h"
#include "catenae/peak_meter.h"
#include "catenae/pink_noise.h"
#include "catenae/ppm_design.h"
#include "catenae/ppm_meter.h"
#include "catenae/ramped_biquad.h"
#include "catenae/ratio.h"
#include "catenae/steady.h"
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

    /// A stage of the author's made from a design and a second argument; its `from_spec()` is a
    /// line of `made`.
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

    /// A stage of the author's that holds another by value, the stage it weighs its input with:
    /// made from its design together with that stage, and from no less.
    template <typename Weighting>
    class weighted {
      public:
        using design_type    = echo_design;
        using weighting_type = Weighting;

        constexpr weighted(const echo_design& design, const Weighting& weighting) noexcept
        : m_design(design)
        , m_weighting(weighting) {}

        constexpr echo_design design() const noexcept {
            return m_design;
        }

        constexpr void set_design(const echo_design& design) noexcept {
            m_design = design;
        }

        constexpr const Weighting& weighting() const noexcept {
            return m_weighting;
        }

      private:
        echo_design                m_design;
        catenae::held_t<Weighting> m_weighting;
    };

} // namespace designs_test


namespace {

    using designs_test::plain;
    using designs_test::read_only;

    /// Whether T is made from its design: with the stage it holds where it holds one, its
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
        static_assert(all_have_the_surface<catenae::biquad<float, 2>, catenae::biquad<double, 1, 4>,
                                           catenae::ramped_biquad<float, 2>, catenae::ramped_biquad<double, 1, 4>,
                                           catenae::fir<float, 2, 63>, catenae::fft_fir<float, 1, 255>,
                                           catenae::ppm_meter<float, 2, 48>, catenae::svf<float, 2>,
                                           catenae::svf<double, 1, 4>, catenae::svf<catenae::q31, 1>>,
                      "the designed stages");
        // A stage that holds another by value is made from its design and that stage.
        static_assert(has_design_surface<designs_test::weighted<catenae::biquad<double, 1, 2>>>::value,
                      "a stage that holds its weighting");
        // What holds a generator or an analyzer that has the surface has it too, and with part of
        // one or none, none.
        static_assert(
            all_have_the_surface<catenae::emit<1, catenae::tone<float, 1>>, catenae::emit<2, catenae::noise<double, 2>>,
                                 catenae::overlay<1, catenae::impulse_train<float, 1>>,
                                 catenae::overlay<1, catenae::pink_noise<float, 1>, 32>,
                                 catenae::tap<2, catenae::ppm_meter<float, 2, 48>>,
                                 catenae::steady<catenae::fft_fir<float, 1, 255>>,
                                 catenae::steady<catenae::feedback_delay<float, 2>>,
                                 catenae::steady<catenae::steady<catenae::gain<float, 2>>>>,
            "the holders");
        static_assert(!has_design_surface<catenae::tap<2, catenae::peak_meter<float, 2, 48>>>::value
                          && !has_design_surface<catenae::tap<2, catenae::loudness_meter<float, 2, 480, 10>>>::value,
                      "a tap of a meter with no design of its own to change");
        // The feedback delay over a loop stage with no default constructor has a design() and a
        // set_design(), and its design alone does not make it: its steady has none.
        using echo = catenae::feedback_delay<float, 2, catenae::delay_read::hermite, catenae::svf<float, 2, 1>>;
        static_assert(!std::is_constructible<echo, const echo::design_type&>::value, "not made from its design");
        static_assert(!has_design_surface<catenae::steady<echo>>::value
                          && !has_design_surface<catenae::steady<catenae::delay<float, 2, 8>>>::value,
                      "a steady of a stage no design makes, and of one with no design");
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
                                                   .with_ramp_frames(96)
                                                   .with_order(3);
        static_assert(v.response == catenae::svf_response::morph && same(v.frequency, 0.25f) && same(v.q, 1.5f)
                          && same(v.resonance, 0.5f) && same(v.position, 0.75f) && same(v.gain_db, -6.0f)
                          && v.ramp_frames == 96 && v.order == 3,
                      "svf_spec");
        constexpr catenae::svf_design<float, 2> two = catenae::svf_design<float, 2>::from_table(
            {{{0.5f, 1.0f, 0.0f, 0.0f, 1.0f}, {0.5f, 0.5f, 0.0f, 0.0f, 1.0f}}}, {1.0f, 0.5f, 100, 20, 1e-30f});
        static_assert(two.ramp_frames() == 0 && two.with_ramp_frames(480).ramp_frames() == 480,
                      "svf_design, whose ramp is the one member a caller sets");

        constexpr catenae::biquad_rows<2> r = catenae::biquad_rows<2>{}
                                                  .with_rows({{{0.5, 0.25, 0.0, 0.0, 0.0}, {1.0, 0.0, 0.0, 0.0, 0.25}}})
                                                  .with_reference_frequency(0.25)
                                                  .with_band(catenae::latency_band::passband);
        static_assert(same(r.rows[0][1], 0.25) && same(r.rows[1][4], 0.25) && same(r.reference_frequency, 0.25)
                          && r.band == catenae::latency_band::passband,
                      "biquad_rows");
        constexpr catenae::svf_rows<float, 2> w =
            catenae::svf_rows<float, 2>{}
                .with_rows({{{0.5f, 1.0f, 0.0f, 0.0f, 1.0f}, {0.5f, 0.5f, 0.0f, 0.0f, 1.0f}}})
                .with_reference_frequency(0.25f)
                .with_band(catenae::latency_band::passband)
                .with_ramp_frames(96);
        static_assert(same(w.rows[0][0], 0.5f) && same(w.rows[1][1], 0.5f) && same(w.reference_frequency, 0.25f)
                          && w.band == catenae::latency_band::passband && w.ramp_frames == 96,
                      "svf_rows");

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

        constexpr catenae::butterworth_spec bw = catenae::butterworth_spec{}
                                                     .with_cutoff(0.1)
                                                     .with_response(catenae::butterworth_response::highpass)
                                                     .with_order(3);
        static_assert(same(bw.cutoff, 0.1) && bw.response == catenae::butterworth_response::highpass && bw.order == 3,
                      "butterworth_spec");

        // A spec of one member: the K-weighting's rate, the transform's length.
        constexpr catenae::loudness_spec lu = catenae::loudness_spec{}.with_sample_rate_hz(44100.0);
        constexpr catenae::fft_spec      ft = catenae::fft_spec{}.with_length(960);
        static_assert(same(lu.sample_rate_hz, 44100.0) && ft.length == 960, "loudness_spec, fft_spec");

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
        EXPECT_TRUE(swap.ramp_frames == 8); // the constants above are checked when this compiles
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

    /// Each spec that every format has, with no member given, through its designer in `S`.
    template <typename S>
    void default_specs_are_made() {
        EXPECT_TRUE((catenae::svf<S, 1, 1>::from_spec(catenae::svf_spec<S>{}).has_value()));
        EXPECT_TRUE((catenae::svf<S, 1, 2>::from_spec(catenae::svf_spec<S>{}).has_value()));
        EXPECT_TRUE((catenae::svf<S, 1, 3>::from_spec(catenae::svf_spec<S>{}).has_value()));
        EXPECT_TRUE((catenae::svf<S, 1, 4>::from_spec(catenae::svf_spec<S>{}).has_value()));
        EXPECT_TRUE((catenae::biquad<S, 1, 1>::from_spec(catenae::biquad_spec{}).has_value()));
        EXPECT_TRUE((catenae::biquad<S, 1, 1>::from_rows(catenae::biquad_rows<1>{}).has_value()));
        EXPECT_TRUE((catenae::biquad<S, 1, 8>::from_rows(catenae::biquad_rows<8>{}).has_value()));
        EXPECT_TRUE((catenae::svf<S, 1, 1>::from_rows(catenae::svf_rows<S, 1>{}).has_value()));
        EXPECT_TRUE((catenae::svf<S, 1, 4>::from_rows(catenae::svf_rows<S, 4>{}).has_value()));
        EXPECT_TRUE((catenae::butterworth_design<S, 2>::from_spec(catenae::butterworth_spec{}).has_value()));
        EXPECT_TRUE((catenae::butterworth_design<S, 8>::from_spec(catenae::butterworth_spec{}).has_value()));
        EXPECT_TRUE((catenae::butterworth_design<S, 1>::from_spec(catenae::butterworth_spec{}).has_value()));
        EXPECT_TRUE((catenae::butterworth_design<S, 16>::from_spec(catenae::butterworth_spec{}).has_value()));
        EXPECT_TRUE((catenae::fir<S, 1, 31>::from_spec(catenae::fir_lowpass{}).has_value()));
        EXPECT_TRUE((catenae::fir<S, 1, 31>::from_spec(catenae::fir_highpass{}).has_value()));
        EXPECT_TRUE((catenae::fir<S, 1, 31>::from_spec(catenae::fir_bandpass{}).has_value()));
        EXPECT_TRUE((catenae::fir<S, 1, 31>::from_spec(catenae::fir_bandstop{}).has_value()));
        EXPECT_TRUE((catenae::ppm_meter<S, 1, 48>::from_spec(catenae::ppm_spec{}).has_value()));
        using catenae::delay_read;
        EXPECT_TRUE(
            (catenae::delay_line<S, 1, delay_read::truncated>::from_spec(catenae::delay_line_spec<S>{}).has_value()));
        EXPECT_TRUE(
            (catenae::delay_line<S, 1, delay_read::linear>::from_spec(catenae::delay_line_spec<S>{}).has_value()));
        EXPECT_TRUE(
            (catenae::delay_line<S, 1, delay_read::hermite>::from_spec(catenae::delay_line_spec<S>{}).has_value()));
        EXPECT_TRUE(
            (catenae::multitap<S, 2, 4, delay_read::truncated>::from_spec(catenae::multitap_spec<S, 4>{}).has_value()));
        EXPECT_TRUE(
            (catenae::multitap<S, 1, 30, delay_read::hermite>::from_spec(catenae::multitap_spec<S, 30>{}).has_value()));
    }

    /// `fft_spec{}` through a plan made at run time in `S`.
    template <typename S>
    void default_fft_spec_is_made() {
        std::vector<typename catenae::fft_plan<S>::value_type> workspace(catenae::fft_workspace_size<S>(1024));
        EXPECT_TRUE((catenae::fft_plan<S>::from_spec(
                         catenae::fft_spec{}, catenae::span<typename catenae::fft_plan<S>::value_type>(workspace))
                         .has_value()));
    }

    // A spec with no member given has the values its header states, and its designer makes a design
    // from it in every format the stage has; with some given by name, the rest are those values.
    // @relation(CAT-STAGE-027, scope=function)
    TEST(designs, ASpecHasUsableDefaults) {
        constexpr catenae::svf_spec<float> s{};
        static_assert(s.response == catenae::svf_response::lowpass && same(s.frequency, 1.0f / 48.0f)
                          && same(s.q, 0.7071067811865476f) && same(s.resonance, 0.0f) && same(s.position, 0.0f)
                          && same(s.gain_db, 0.0f) && s.ramp_frames == 0 && s.order == 0,
                      "svf_spec: a Butterworth low-pass at 1 kHz, of its type's order");
        constexpr catenae::svf_spec<double> sd{};
        static_assert(same(sd.frequency, 1.0 / 48.0) && same(sd.q, 0.7071067811865476), "in the designer's type");
        constexpr catenae::biquad_spec b{};
        static_assert(b.response == catenae::biquad_response::lowpass && same(b.frequency, 1.0 / 48.0)
                          && same(b.q, 0.7071067811865476) && same(b.gain_db, 0.0),
                      "biquad_spec: the same");
        constexpr catenae::butterworth_spec w{};
        static_assert(same(w.cutoff, 1.0 / 48.0) && w.response == catenae::butterworth_response::lowpass
                          && w.order == 0,
                      "butterworth_spec: a low-pass at 1 kHz, of its type's order");
        constexpr catenae::biquad_rows<2>            br{};
        constexpr catenae::svf_rows<catenae::q31, 2> sr{};
        static_assert(same(br.rows[1][0], 1.0) && same(br.rows[1][1], 0.0) && same(br.rows[1][2], 0.0)
                          && same(br.rows[1][3], 0.0) && same(br.rows[1][4], 0.0) && same(br.reference_frequency, 0.0)
                          && br.band == catenae::latency_band::everywhere,
                      "biquad_rows: each section passes its input");
        static_assert(same(sr.rows[1][0], 1.0f) && same(sr.rows[1][1], 2.0f) && same(sr.rows[1][2], 1.0f)
                          && same(sr.rows[1][3], 0.0f) && same(sr.rows[1][4], 0.0f)
                          && same(sr.reference_frequency, 0.0f) && sr.band == catenae::latency_band::everywhere
                          && sr.ramp_frames == 0,
                      "svf_rows: the same");
        constexpr catenae::fir_lowpass  fl{};
        constexpr catenae::fir_highpass fh{};
        constexpr catenae::fir_bandpass fp{};
        constexpr catenae::fir_bandstop fs{};
        static_assert(same(fl.cutoff, 1.0 / 48.0) && same(fl.attenuation_db, 60.0) && same(fh.cutoff, 1.0 / 48.0)
                          && same(fh.attenuation_db, 60.0),
                      "fir_lowpass and fir_highpass");
        static_assert(same(fp.low, 1.0 / 48.0) && same(fp.high, 1.0 / 12.0) && same(fp.attenuation_db, 60.0)
                          && same(fs.low, 1.0 / 48.0) && same(fs.high, 1.0 / 12.0) && same(fs.attenuation_db, 60.0),
                      "fir_bandpass and fir_bandstop: 1 kHz to 4 kHz");
        constexpr catenae::async_bank_spec bank{};
        static_assert(bank.passband == catenae::ratio{5, 12} && bank.stopband == catenae::ratio{7, 12}
                          && same(bank.attenuation_db, 120.0) && bank.image_zeros,
                      "async_bank_spec: the balanced bank's");
        static_assert(same(bank.attenuation_db, catenae::async_balanced::spec.attenuation_db)
                          && bank.passband == catenae::async_balanced::spec.passband
                          && bank.stopband == catenae::async_balanced::spec.stopband
                          && bank.image_zeros == catenae::async_balanced::spec.image_zeros,
                      "which the ROM bank states");
        constexpr catenae::delay_line_spec<float> line{};
        static_assert(line.frames == 4800 && same(line.fraction, 0.0f) && line.longest_frames == 48000
                          && line.fade_frames == 0,
                      "delay_line_spec: 100 ms in one second");
        constexpr catenae::feedback_delay_spec<float> echo{};
        static_assert(echo.frames == 12000 && same(echo.fraction, 0.0f) && echo.longest_frames == 48000
                          && echo.glide_frames == 0 && same(echo.feedback, 0.8f) && same(echo.mix, 0.5f)
                          && echo.ramp_frames == 0,
                      "feedback_delay_spec: an echo of 250 ms");
        constexpr catenae::feedback_delay_spec<catenae::q31> echo_fixed{};
        static_assert(echo_fixed.frames == 12000 && echo_fixed.fraction == 0u && echo_fixed.longest_frames == 48000
                          && echo_fixed.feedback == 858993459 && echo_fixed.mix == 0x20000000,
                      "in fixed point 0.8 and a half in Q1.30, 0.8 the nearest word");
        constexpr catenae::multitap_spec<float, 4> taps{};
        static_assert(taps.taps[0].frames == 4800 && taps.taps[3].frames == 19200 && same(taps.taps[2].fraction, 0.0f)
                          && taps.longest_frames == 19200 && taps.glide_frames == 0,
                      "multitap_spec: taps 100 ms apart, the longest the last");
        constexpr catenae::multitap_spec<catenae::q31, 4> taps_fixed{};
        static_assert(taps_fixed.taps[3].frames == 19200 && taps_fixed.taps[3].fraction == 0u
                          && taps_fixed.longest_frames == 19200,
                      "in fixed point the same, its fraction in Q0.32");
        static_assert(catenae::fft_spec{}.length == 1024, "fft_spec");
        constexpr catenae::frame_clock_spec clock{};
        static_assert(clock.ticks_numerator == 125 && clock.ticks_denominator == 6 && clock.latency_frames == 1024,
                      "frame_clock_spec: microseconds at 48 kHz");
        static_assert(same(catenae::loudness_spec{}.sample_rate_hz, 48000.0), "loudness_spec");
        constexpr catenae::pink_noise_spec pink{};
        static_assert(same(pink.rms, 0.1) && same(pink.crest_db, 12.0), "pink_noise_spec: the default generator's");
        constexpr catenae::ppm_spec ppm{};
        constexpr catenae::ppm_spec ebu = catenae::ebu_ppm(48000.0);
        static_assert(same(ppm.sample_rate_hz, ebu.sample_rate_hz) && same(ppm.integration_ms, ebu.integration_ms)
                          && same(ppm.return_db, ebu.return_db) && same(ppm.return_ms, ebu.return_ms),
                      "ppm_spec: the EBU's meter at 48 kHz");

        default_specs_are_made<float>();
        default_specs_are_made<double>();
        default_specs_are_made<catenae::q15>();
        default_specs_are_made<catenae::q31>();
        default_specs_are_made<catenae::q4_27>();
        default_fft_spec_is_made<float>();
        default_fft_spec_is_made<double>();
        default_fft_spec_is_made<catenae::q15>();
        default_fft_spec_is_made<catenae::q31>();

        using catenae::delay_read;
        EXPECT_TRUE((catenae::feedback_delay<float, 2>::from_spec(catenae::feedback_delay_spec<float>{}).has_value()));
        EXPECT_TRUE(
            (catenae::feedback_delay<double, 1, delay_read::linear>::from_spec(catenae::feedback_delay_spec<double>{})
                 .has_value()));
        EXPECT_TRUE((catenae::feedback_delay<catenae::q15, 2>::from_spec(catenae::feedback_delay_spec<catenae::q15>{})
                         .has_value()));
        EXPECT_TRUE((catenae::feedback_delay<catenae::q31, 2>::from_spec(catenae::feedback_delay_spec<catenae::q31>{})
                         .has_value()));
        EXPECT_TRUE((catenae::feedback_delay<catenae::q4_27, 1, delay_read::linear>::from_spec(
                         catenae::feedback_delay_spec<catenae::q4_27>{})
                         .has_value()));
        EXPECT_TRUE((catenae::multitap<float, 2, 4>::from_spec(catenae::multitap_spec<float, 4>{}).has_value()));
        EXPECT_TRUE(
            (catenae::multitap<double, 1, 30, delay_read::truncated>::from_spec(catenae::multitap_spec<double, 30>{})
                 .has_value()));
        EXPECT_TRUE((catenae::multitap<float, 1, 62, delay_read::linear>::from_spec(catenae::multitap_spec<float, 62>{})
                         .has_value()));
        EXPECT_TRUE((catenae::pink_noise<float, 1>::from_spec(catenae::pink_noise_spec{}).has_value()));
        EXPECT_TRUE((catenae::pink_noise<double, 1>::from_spec(catenae::pink_noise_spec{}).has_value()));
        EXPECT_TRUE(catenae::k_weighting_design<float>::from_spec(catenae::loudness_spec{}).has_value());
        EXPECT_TRUE(catenae::k_weighting_design<double>::from_spec(catenae::loudness_spec{}).has_value());
        EXPECT_TRUE(catenae::k_weighting_design<catenae::q31>::from_spec(catenae::loudness_spec{}).has_value());
        EXPECT_TRUE(catenae::k_weighting_design<catenae::q4_27>::from_spec(catenae::loudness_spec{}).has_value());
        EXPECT_FALSE(catenae::k_weighting_design<catenae::q15>::from_spec(catenae::loudness_spec{}).has_value())
            << "the one exception: the K-weighting in q15 refuses 48 kHz, as its card says";
        EXPECT_TRUE((catenae::loudness_meter<float, 2, 480, 10>::from_spec(catenae::loudness_spec{}).has_value()));
        EXPECT_TRUE(
            (catenae::loudness_meter<catenae::q15, 2, 480, 10>::from_spec(catenae::loudness_spec{}).has_value()))
            << "whose meter filters as q31";
        EXPECT_TRUE(catenae::frame_clock::from_spec(catenae::frame_clock_spec{}).has_value());
        EXPECT_TRUE(catenae::async_servo::from_spec(catenae::async_servo_spec{}, 64u).has_value());

        // The bank's spec through its designer at the balanced bank's own size.
        using bank_design =
            catenae::async_bank_design<float, catenae::async_balanced::phases, catenae::async_balanced::taps>;
        std::vector<bank_design::coefficient_type> table((catenae::async_balanced::phases + 1)
                                                         * catenae::async_balanced::taps);
        std::vector<double>                        workspace(bank_design::workspace_size);
        EXPECT_TRUE(bank_design::from_spec(
                        catenae::async_bank_spec{},
                        catenae::span<bank_design::coefficient_type, (catenae::async_balanced::phases + 1)
                                                                         * catenae::async_balanced::taps>(table.data(),
                                                                                                          table.size()),
                        catenae::span<double, bank_design::workspace_size>(workspace.data(), workspace.size()))
                        .has_value());

        // What the defaults are for: a spec that names only what differs.
        EXPECT_TRUE((catenae::svf<float, 2, 1>::from_spec(catenae::svf_spec<float>{}.with_frequency(700.0f / 48000.0f))
                         .has_value()))
            << "a corner and no Q";
        EXPECT_TRUE((catenae::delay_line<float, 2, delay_read::linear>::from_spec(
                         catenae::delay_line_spec<float>{}.with_frames(12000))
                         .has_value()))
            << "a time and no longest time";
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
