/// @file test_taptools.cpp
/// @brief The trial's battery: three of TapTools' kernels as catenae stages and a generator,
/// through the generic harness, by their own numbers, and inside a host shaped like a Max
/// external (a run-time rate, vector size and channel count; a design through a mailbox).
// Copyright 2026 Timothy Place and the catenae contributors
//
// That the stages are TapTools' kernels, sample for sample, is compare_with_taptools.cpp's to
// show, where a TapTools checkout is given. These tests need none.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/emit.h"
#include "catenae/gain.h"
#include "catenae/mailbox.h"
#include "catenae_test/harness.h"
#include "trial/taptools/delay_line.h"
#include "trial/taptools/svf.h"
#include "trial/taptools/vco.h"

namespace {

    using namespace catenae_trial;

    constexpr double k_pi = 3.14159265358979323846;

    // T1: every kernel meets the stage contract as the harness reads it.
    TEST(trial_taptools, TheStagesMeetTheContract) {
        const svf<2> filter{*svf_design<float>::make(svf_defaults, 48000.0)};
        EXPECT_TRUE(catenae_test::reset_ignores_storage(filter));
        EXPECT_TRUE(catenae_test::counts_are_exact(filter));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(filter, true));
        EXPECT_TRUE(catenae_test::chunking_is_bit_exact(filter));
        const svf_modulated<1> swept{*svf_design<float>::make(svf_defaults, 48000.0)};
        EXPECT_TRUE(catenae_test::reset_ignores_storage(swept));
        EXPECT_TRUE(catenae_test::counts_are_exact(swept));
        EXPECT_TRUE(catenae_test::chunking_is_bit_exact(swept));
        delay_params echo = delay_defaults;
        echo.time_ms      = 10.0;
        echo.feedback     = 0.5;
        echo.mix          = 50.0;
        const delay_line<2, 4800> line{*delay_design<float>::make(echo, 48000.0)};
        EXPECT_TRUE(catenae_test::reset_ignores_storage(line));
        EXPECT_TRUE(catenae_test::counts_are_exact(line));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(line, true));
        EXPECT_TRUE(catenae_test::chunking_is_bit_exact(line));
        const vco_driven driven{*vco_design<float>::make(vco_defaults, 48000.0)};
        EXPECT_TRUE(catenae_test::reset_ignores_storage(driven));
        EXPECT_TRUE(catenae_test::counts_are_exact(driven));
        EXPECT_TRUE(catenae_test::chunking_is_bit_exact(driven));
        static_assert(catenae::stage_traits<svf<2>>::is_in_place
                          && !catenae::stage_traits<svf_modulated<2>>::is_in_place,
                      "a control channel makes the ports differ, so the stage is not in place");
        static_assert(catenae::generator_traits<vco>::opted_in && catenae::stage_traits<vco_driven>::opted_in,
                      "the oscillator is a generator free-running and a stage when it is driven");
        static_assert(sizeof(vco_design<double>) <= catenae::max_configuration_bytes, "a design is a configuration");
    }

    /// The settled peak of `stage`'s response to a sine at `cycles` a sample, in dB re the input.
    template <typename Stage>
    double response_db(const Stage& stage, double cycles) {
        constexpr std::size_t frames = 48000;
        std::vector<double>   in(frames);
        for (std::size_t n = 0; n < frames; ++n) {
            in[n] = std::sin(2.0 * k_pi * cycles * static_cast<double>(n));
        }
        std::vector<double>   out(frames);
        typename Stage::state st{};
        catenae::no_workspace ws{};
        stage.reset(st);
        static_cast<void>(stage.run(st, ws, catenae::span<const double>(in), catenae::span<double>(out)));
        double peak = 0.0;
        for (std::size_t n = frames / 2; n < frames; ++n) {
            peak = std::fmax(peak, std::fabs(out[n]));
        }
        return 20.0 * std::log10(peak);
    }

    // T2: the filter is the filter: at resonance 0 every order is 3.01 dB down at its cutoff.
    TEST(trial_taptools, TheFilterIsButterworthAtItsCutoff) {
        for (const int order : {2, 4, 8}) {
            svf_params p   = svf_defaults;
            p.order        = order;
            p.frequency_hz = 1000.0;
            const svf_f64<1> low{*svf_design<double>::make(p, 48000.0)};
            EXPECT_NEAR(response_db(low, 1000.0 / 48000.0), -3.0103, 0.01) << order;
            EXPECT_NEAR(response_db(low, 100.0 / 48000.0), 0.0, 0.01) << order;
            p.mode = svf_mode::highpass;
            const svf_f64<1> high{*svf_design<double>::make(p, 48000.0)};
            EXPECT_NEAR(response_db(high, 1000.0 / 48000.0), -3.0103, 0.01) << order;
        }
    }

    // T3: a new design is ramped to from the next call, over the design's ramp time.
    TEST(trial_taptools, ANewDesignIsRampedTo) {
        svf_params            p = svf_defaults;
        svf_f64<1>            filter{*svf_design<double>::make(p, 48000.0)};
        svf_f64<1>::state     st{};
        catenae::no_workspace ws{};
        filter.reset(st);
        EXPECT_EQ(st.parameter[0].current, 1000.0);
        p.frequency_hz = 2000.0;
        filter.set_design(*svf_design<double>::make(p, 48000.0));
        std::vector<double> block(480, 0.0);
        // 20 ms at 48 kHz is 960 frames: half way after 480, there after 960.
        static_cast<void>(filter.run(st, ws, catenae::span<const double>(block), catenae::span<double>(block)));
        EXPECT_NEAR(st.parameter[0].current, 1500.0, 1e-9);
        static_cast<void>(filter.run(st, ws, catenae::span<const double>(block), catenae::span<double>(block)));
        EXPECT_EQ(st.parameter[0].current, 2000.0);
        // A value outside the range is held to it, and a rate that is not one has no design.
        p.frequency_hz = 1.0e6;
        EXPECT_EQ(svf_design<double>::make(p, 48000.0)->target(0), 20000.0);
        EXPECT_EQ(svf_design<double>::make(p, 0.0).error(), catenae::status::out_of_range);
        EXPECT_EQ(svf_design<double>::make(p, std::nan("")).error(), catenae::status::invalid_argument);
    }

    // T5: the delay is the design's, to the frame, and its longest is the type's.
    TEST(trial_taptools, AnImpulseComesBackAtTheDelay) {
        for (const delay_interp interp : {delay_interp::truncated, delay_interp::hermite}) {
            delay_params p = delay_defaults;
            p.time_ms      = 10.0; // 480 frames at 48 kHz
            p.mix          = 100.0;
            p.interp       = interp;
            using line_t   = delay_line_f64<1, 4800>;
            const line_t line{*delay_design<double>::make(p, 48000.0)};
            auto         st = std::make_unique<line_t::state>();
            line.reset(*st);
            catenae::no_workspace ws{};
            std::vector<double>   in(1000, 0.0);
            in[0] = 1.0;
            std::vector<double> out(1000);
            static_cast<void>(line.run(*st, ws, catenae::span<const double>(in), catenae::span<double>(out)));
            for (std::size_t n = 0; n < out.size(); ++n) {
                ASSERT_EQ(out[n], n == 480 ? 1.0 : 0.0) << n;
            }
            // A time beyond the type's longest is held to it: 4800 frames, whatever is asked.
            p.time_ms = 5000.0;
            const line_t long_line{*delay_design<double>::make(p, 48000.0)};
            line.reset(*st);
            std::vector<double> far_in(6000, 0.0);
            far_in[0] = 1.0;
            std::vector<double> far_out(6000);
            static_cast<void>(
                long_line.run(*st, ws, catenae::span<const double>(far_in), catenae::span<double>(far_out)));
            EXPECT_EQ(far_out[4800], 1.0);
        }
        static_assert(sizeof(delay_line_f64<1, 4800>::state) > 4800 * sizeof(double),
                      "the line is in the state: its size is the type's");
    }

    // T6: the oscillator is a generator, so emit puts it at the head of a chain run in place.
    TEST(trial_taptools, TheOscillatorHeadsAChain) {
        constexpr double rate = 48000.0;
        auto             voice =
            catenae::emit{vco{*vco_design<float>::make(vco_defaults, rate)}} | catenae::gain<float, 1>{0.5f, 0};
        using voice_t = std::remove_cv_t<decltype(voice)>;
        auto memory   = std::make_unique<catenae::memory_of<voice_t>>();
        voice.reset(memory->state);
        std::vector<float> out(48000, 7.0f);
        std::size_t        done = 0;
        // A host's vectors of any size, the chain run over the buffer it fills.
        for (const std::size_t n : {std::size_t{64}, std::size_t{1}, std::size_t{511}, std::size_t{47424}}) {
            EXPECT_EQ(voice.process(*memory, catenae::span<const float>(out.data() + done, n),
                                    catenae::span<float>(out.data() + done, n)),
                      n);
            done += n;
        }
        ASSERT_EQ(done, out.size());
        // A saw at 220 Hz: it rises through zero 220 times in a second, within one, and the gain's
        // half is its height.
        std::size_t rises = 0;
        float       peak  = 0.0f;
        for (std::size_t n = 1; n < out.size(); ++n) {
            rises += out[n - 1] < 0.0f && out[n] >= 0.0f ? 1u : 0u;
            peak = std::max(peak, std::fabs(out[n]));
        }
        EXPECT_NEAR(static_cast<double>(rises), 220.0, 1.0);
        EXPECT_GT(peak, 0.45f);
        EXPECT_LT(peak, 0.56f);
    }

    /// A host shaped like a Max external's perform routine: the rate and the channel count are
    /// known when it is set up, the vector size at each call, and each channel is its own vector.
    /// One mono configuration serves every channel's state (D42), and one workspace the thread
    /// (D50); a new design comes from the control thread through a mailbox (D44).
    class host {
      public:
        using filter_t = decltype(catenae::chain(svf<1>{*svf_design<float>::make(svf_defaults, 48000.0)}));

        host(double rate, std::size_t channels)
            : m_filter(catenae::chain(svf<1>{*svf_design<float>::make(svf_defaults, rate)}))
            , m_voices(channels) {
            for (auto& voice : m_voices) {
                m_filter.reset(voice);
            }
        }

        /// The control thread: all of the filter's parameters at once, as one value.
        void set(const svf_design<float>& design) noexcept { m_mail.post(design); }

        /// The audio thread: `frames` frames of each channel, from its own vector to its own.
        void perform(const float* const* in, float* const* out, std::size_t frames) noexcept {
            static_cast<void>(m_mail.take(
                [this](const svf_design<float>& d) noexcept { m_filter.template stage<0>().set_design(d); }));
            for (std::size_t c = 0; c < m_voices.size(); ++c) {
                static_cast<void>(m_filter.process(m_voices[c], m_workspace, catenae::span<const float>(in[c], frames),
                                                   catenae::span<float>(out[c], frames)));
            }
        }

      private:
        filter_t                                 m_filter;
        std::vector<catenae::state_of<filter_t>> m_voices;
        catenae::workspace_of<filter_t>          m_workspace{};
        catenae::mailbox<svf_design<float>>      m_mail;
    };

    // T4: a run-time channel count is one mono configuration over as many states, and it is the
    // compile-time filter of that many channels, bit for bit.
    TEST(trial_taptools, AHostFansOneConfigurationOverItsChannels) {
        constexpr double                rate     = 44100.0;
        constexpr std::size_t           channels = 3;
        constexpr std::size_t           frames   = 4096;
        std::vector<std::vector<float>> in(channels, std::vector<float>(frames));
        std::uint32_t                   word = 0x1234567u;
        for (auto& channel : in) {
            for (float& v : channel) {
                word = word * 1664525u + 1013904223u;
                v    = static_cast<float>(static_cast<double>(word) / 2147483648.0 - 1.0);
            }
        }
        svf_params later        = svf_defaults;
        later.frequency_hz      = 3000.0;
        later.resonance         = 0.6;
        later.mode              = svf_mode::bandpass;
        later.order             = 4;
        const auto later_design = *svf_design<float>::make(later, rate);

        // The host: vectors of 64, then 37, then the rest; the new design posted after the first.
        host                            h(rate, channels);
        std::vector<std::vector<float>> out(channels, std::vector<float>(frames));
        std::size_t                     done = 0;
        for (const std::size_t n : {std::size_t{64}, std::size_t{37}, frames - 101}) {
            const float* ins[channels]  = {in[0].data() + done, in[1].data() + done, in[2].data() + done};
            float*       outs[channels] = {out[0].data() + done, out[1].data() + done, out[2].data() + done};
            h.perform(ins, outs, n);
            if (done == 0) {
                h.set(later_design);
            }
            done += n;
        }

        // The same filter with its channel count in its type, over interleaved frames.
        svf<3>                filter{*svf_design<float>::make(svf_defaults, rate)};
        svf<3>::state         st{};
        catenae::no_workspace ws{};
        filter.reset(st);
        std::vector<float> interleaved(frames * channels);
        for (std::size_t f = 0; f < frames; ++f) {
            for (std::size_t c = 0; c < channels; ++c) {
                interleaved[f * channels + c] = in[c][f];
            }
        }
        std::vector<float> reference(frames * channels);
        static_cast<void>(filter.run(st, ws, catenae::span<const float>(interleaved.data(), 64 * channels),
                                     catenae::span<float>(reference.data(), 64 * channels)));
        filter.set_design(later_design);
        static_cast<void>(
            filter.run(st, ws, catenae::span<const float>(interleaved.data() + 64 * channels, (frames - 64) * channels),
                       catenae::span<float>(reference.data() + 64 * channels, (frames - 64) * channels)));
        for (std::size_t f = 0; f < frames; ++f) {
            for (std::size_t c = 0; c < channels; ++c) {
                ASSERT_EQ(out[c][f], reference[f * channels + c]) << "frame " << f << " channel " << c;
            }
        }
    }

} // namespace
