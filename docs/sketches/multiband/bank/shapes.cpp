// Copyright 2026 Timothy Place

/// @file shapes.cpp
/// @brief The shapes a workload of the bank or the meter takes: each type the counts are asked of,
/// made from a band list and run over a buffer.
///
/// Throwaway (docs/sketches/multiband). A design of at most 512 bytes is held by value and made by
/// `from_spec(spec)`; a larger one views a table its caller keeps, here a static array, and is made
/// by `from_spec(spec, table)`. The bank is a stage and runs by `run(state, workspace, in, out)`,
/// its output `Bands * Ch` values a frame; the meter is an analyzer and runs by
/// `analyze(state, in)`, read by `result(state)`. A static state is at rest as it stands.

#include <array>
#include <cstddef>
#include <cstdio>

#include "host_thread.h"
#include "sketch/band_meter.h"
#include "sketch/bands.h"
#include "sketch/filter_bank.h"

namespace {

    constexpr std::size_t k_frames = 64;

    /// The buffer every shape reads: a ramp of small values, the same in each channel.
    template <std::size_t Ch>
    std::array<float, k_frames * Ch> input() {
        std::array<float, k_frames * Ch> x{};
        for (std::size_t f = 0; f < k_frames; ++f) {
            for (std::size_t c = 0; c < Ch; ++c) {
                x[f * Ch + c] = static_cast<float>(f % 7) * 0.125f - 0.375f;
            }
        }
        return x;
    }

    template <std::size_t N>
    double sum_of(const std::array<float, N>& values) {
        double sum = 0.0;
        for (const float v : values) {
            sum += static_cast<double>(v);
        }
        return sum;
    }

    // --- The band lists, at 48 kHz --------------------------------------------------------------

    sketch::normalized_bands<float, 10> octaves() {
        return *sketch::at_rate<float>(*sketch::standard_bands<10>(31.5f, 16000.0f), 48000.0f);
    }

    sketch::normalized_bands<float, 31> third_octaves() {
        return *sketch::at_rate<float>(*sketch::standard_bands<31>(20.0f, 20000.0f), 48000.0f);
    }

    sketch::normalized_bands<float, 24> q_20() {
        return *sketch::at_rate<float>(sketch::spaced_bands<24>(50.0f, 12000.0f)->with_q(20.0f), 48000.0f);
    }

    // --- The shapes -----------------------------------------------------------------------------

    /// Ten octave bands, stereo, one section a band: held by value.
    double octave_bank() {
        using bank_t    = sketch::filter_bank<float, 2, 10>;
        const auto bank = bank_t::from_spec({octaves(), sketch::band_fit::edges});
        if (!bank.has_value()) {
            return -1.0;
        }
        static bank_t::state                    state{};
        static std::array<float, k_frames * 20> out{};
        catenae::no_workspace                   workspace{};
        const auto                              in = input<2>();
        static_cast<void>(bank->run(state, workspace, in, out));
        return sum_of(out);
    }

    /// 31 third-octave bands, stereo, `Sections` sections a band: a view of a table kept here.
    template <std::size_t Sections>
    double third_octave_bank() {
        using bank_t = sketch::filter_bank<float, 2, 31, Sections>;
        static std::array<sketch::band_section<float>, 31 * Sections> table{};
        const auto bank = bank_t::from_spec({third_octaves(), sketch::band_fit::edges}, table);
        if (!bank.has_value()) {
            return -1.0;
        }
        static typename bank_t::state           state{};
        static std::array<float, k_frames * 62> out{};
        catenae::no_workspace                   workspace{};
        const auto                              in = input<2>();
        static_cast<void>(bank->run(state, workspace, in, out));
        return sum_of(out);
    }

    /// A vocoder's 24 bands of Q 20, mono, one section a band, the peak on the centre: by value.
    double q_20_bank() {
        using bank_t    = sketch::filter_bank<float, 1, 24>;
        const auto bank = bank_t::from_spec({q_20(), sketch::band_fit::centre});
        if (!bank.has_value()) {
            return -1.0;
        }
        static bank_t::state                    state{};
        static std::array<float, k_frames * 24> out{};
        catenae::no_workspace                   workspace{};
        const auto                              in = input<1>();
        static_cast<void>(bank->run(state, workspace, in, out));
        return sum_of(out);
    }

    /// Ten octave bands, stereo, that ramp over 480 frames: by value, a wider Q set after a buffer and
    /// ramped to. The state is not at rest as it stands and is reset.
    double ramping_octave_bank() {
        using bank_t     = sketch::filter_bank<float, 2, 10, 1, sketch::redesign::ramps>;
        auto       bank  = bank_t::from_spec({octaves(), sketch::band_fit::edges}, 480);
        const auto wider = bank_t::design_type::from_spec({octaves().with_q(1.0f), sketch::band_fit::edges}, 480);
        if (!bank.has_value() || !wider.has_value()) {
            return -1.0;
        }
        static bank_t::state                    state{};
        static std::array<float, k_frames * 20> out{};
        catenae::no_workspace                   workspace{};
        const auto                              in = input<2>();
        bank->reset(state);
        static_cast<void>(bank->run(state, workspace, in, out));
        bank->set_design(*wider);
        static_cast<void>(bank->run(state, workspace, in, out));
        return sum_of(out);
    }

    /// 31 third-octave bands, stereo, `Sections` sections a band, that ramp over 480 frames: a view of a
    /// table kept here, written again between two calls and ramped to from the state's own copy.
    template <std::size_t Sections>
    double ramping_third_octave_bank() {
        using bank_t = sketch::filter_bank<float, 2, 31, Sections, sketch::redesign::ramps>;
        static std::array<sketch::band_section<float>, 31 * Sections> table{};
        auto bank = bank_t::from_spec({third_octaves(), sketch::band_fit::edges}, table, 480);
        if (!bank.has_value()) {
            return -1.0;
        }
        static typename bank_t::state           state{};
        static std::array<float, k_frames * 62> out{};
        catenae::no_workspace                   workspace{};
        const auto                              in = input<2>();
        bank->reset(state);
        static_cast<void>(bank->run(state, workspace, in, out));
        const auto wider =
            bank_t::design_type::from_spec({third_octaves().with_q(3.0f), sketch::band_fit::edges}, table, 480);
        if (!wider.has_value()) {
            return -1.0;
        }
        bank->set_design(*wider);
        static_cast<void>(bank->run(state, workspace, in, out));
        return sum_of(out);
    }

    /// The meter over the 31 third-octave bands, `Ch` channels, time weighting F, a result every
    /// 480 frames: a view of a table kept here.
    template <std::size_t Ch, std::size_t Sections>
    double third_octave_meter() {
        using meter_t = sketch::band_meter<float, Ch, 31, Sections>;
        static std::array<sketch::band_section<float>, 31 * Sections> table{};
        const auto                                                    meter = meter_t::from_spec(
            {{third_octaves(), sketch::band_fit::edges}, sketch::time_weighting_fast<float>(48000)}, table);
        if (!meter.has_value()) {
            return -1.0;
        }
        static typename meter_t::state state{};
        const auto                     in = input<Ch>();
        // 480 frames, so that the hop's result is taken.
        for (std::size_t done = 0; done < 480; done += k_frames / 2) {
            meter->analyze(state, catenae::span<const float>(in.data(), (k_frames / 2) * Ch));
        }
        return sum_of(meter->result(state)) + static_cast<double>(meter->results_ready(state));
    }

} // namespace


int main() {
    bank_host::flush_subnormals_on_this_thread();
    std::printf("[ bank ] shapes: filter_bank<float, 2, 10>: %.9g\n", octave_bank());
    std::printf("[ bank ] shapes: filter_bank<float, 2, 31, 1>: %.9g\n", third_octave_bank<1>());
    std::printf("[ bank ] shapes: filter_bank<float, 2, 31, 3>: %.9g\n", third_octave_bank<3>());
    std::printf("[ bank ] shapes: filter_bank<float, 1, 24>: %.9g\n", q_20_bank());
    std::printf("[ bank ] shapes: filter_bank<float, 2, 10, 1, ramps>: %.9g\n", ramping_octave_bank());
    std::printf("[ bank ] shapes: filter_bank<float, 2, 31, 1, ramps>: %.9g\n", ramping_third_octave_bank<1>());
    std::printf("[ bank ] shapes: filter_bank<float, 2, 31, 3, ramps>: %.9g\n", ramping_third_octave_bank<3>());
    std::printf("[ bank ] shapes: band_meter<float, 1, 31, 1>: %.9g\n", third_octave_meter<1, 1>());
    std::printf("[ bank ] shapes: band_meter<float, 2, 31, 1>: %.9g\n", third_octave_meter<2, 1>());
    std::printf("[ bank ] shapes: band_meter<float, 2, 31, 3>: %.9g\n", third_octave_meter<2, 3>());
    return 0;
}
