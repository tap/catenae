// Copyright 2026 Timothy Place

/// @file float_probe.cpp
/// @brief An image that makes a bank in each form and a meter in `float` at run time and runs them, for
/// catenae's link-stage gate to read: it must link no software double.
///
/// Throwaway (docs/sketches/multiband). The rate and the range come through volatiles, so the
/// band lists, the designer, the tails and the meter's coefficient all run on the target. It
/// prints nothing, since the C library's printf brings software double of its own: its result is
/// its exit status, 0 where each design was made, and a checksum left in a volatile.
/// SKETCH_PROBE_DOUBLE=1 makes the bank's design in double as well, the image the gate must refuse
/// where double is software. bank/README.md has the commands.

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "host_thread.h"
#include "sketch/band_meter.h"
#include "sketch/bands.h"
#include "sketch/filter_bank.h"

#ifndef SKETCH_PROBE_DOUBLE
#define SKETCH_PROBE_DOUBLE 0
#endif

namespace {

    volatile float s_low  = 20.0f;
    volatile float s_high = 20000.0f;
    volatile float s_rate = 48000.0f;

    volatile std::uint32_t s_checksum = 0;

    std::uint32_t mixed(std::uint32_t hash, float value) noexcept {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &value, sizeof(float));
        return (hash ^ bits) * 16777619u;
    }

    constexpr std::size_t k_frames = 64;

    std::array<sketch::band_section<float>, 31 * 3> s_bank_table{};
    std::array<sketch::band_section<float>, 31 * 3> s_ramp_table{};
    std::array<sketch::band_section<float>, 31>     s_meter_table{};

} // namespace


int main() {
    bank_host::flush_subnormals_on_this_thread();
    const float rate = s_rate;
    const auto  list = sketch::standard_bands<31>(static_cast<float>(s_low), static_cast<float>(s_high));
    if (!list.has_value()) {
        return 2;
    }
    const auto here = sketch::at_rate<float>(*list, rate);
    if (!here.has_value()) {
        return 3;
    }

    // The bank: 31 third-octave bands of three sections, stereo, its design a view of a table here.
    using bank_t    = sketch::filter_bank<float, 2, 31, 3>;
    const auto bank = bank_t::from_spec({*here, sketch::band_fit::edges}, s_bank_table);
    if (!bank.has_value()) {
        return 4;
    }
    // The ramping form over the same bands, moved to a wider Q while it runs, its ramp 40 frames.
    using ramping_t = sketch::filter_bank<float, 2, 31, 3, sketch::redesign::ramps>;
    auto ramping    = ramping_t::from_spec({*here, sketch::band_fit::edges}, s_ramp_table, 40);
    if (!ramping.has_value()) {
        return 8;
    }
    // The meter: the same bands at one section, time weighting F.
    using meter_t = sketch::band_meter<float, 2, 31, 1, 32>;
    const auto meter =
        meter_t::from_spec({{*here, sketch::band_fit::edges}, sketch::time_weighting_fast<float>(rate)}, s_meter_table);
    if (!meter.has_value()) {
        return 5;
    }

    static std::array<float, k_frames * 2>  in{};
    static std::array<float, k_frames * 62> out{};
    static bank_t::state                    bank_state{};
    static meter_t::state                   meter_state{};
    for (std::size_t f = 0; f < k_frames; ++f) {
        in[f * 2]     = static_cast<float>(f % 7) * 0.125f - 0.375f;
        in[f * 2 + 1] = static_cast<float>(f % 5) * 0.25f - 0.5f;
    }
    catenae::no_workspace workspace{};
    static_cast<void>(bank->run(bank_state, workspace, in, out));
    static ramping_t::state ramping_state{};
    ramping->reset(ramping_state);
    static_cast<void>(ramping->run(ramping_state, workspace, in, out));
    const auto wider =
        ramping_t::design_type::from_spec({here->with_q(3.0f), sketch::band_fit::edges}, s_ramp_table, 40);
    if (!wider.has_value()) {
        return 9;
    }
    ramping->set_design(*wider);
    static_cast<void>(ramping->run(ramping_state, workspace, in, out));
    meter->analyze(meter_state, in);

    std::uint32_t hash = 2166136261u;
    for (const float v : out) {
        hash = mixed(hash, v);
    }
    for (const float v : meter->result(meter_state)) {
        hash = mixed(hash, v);
    }
    hash = mixed(hash, bank->latency().nominal);
    hash = mixed(hash, static_cast<float>(bank->practical_tail_frames()));

#if SKETCH_PROBE_DOUBLE
    // The same bands designed in double: where double is software, this links it.
    const auto wide = sketch::at_rate<double>(*sketch::standard_bands<31>(20.0, 20000.0), static_cast<double>(rate));
    if (!wide.has_value()) {
        return 6;
    }
    static std::array<sketch::band_section<double>, 31> wide_table{};
    const auto in_double = sketch::filter_bank<double, 1, 31>::from_spec({*wide, sketch::band_fit::edges}, wide_table);
    if (!in_double.has_value()) {
        return 7;
    }
    hash = mixed(hash, in_double->latency().nominal);
#endif

    s_checksum = hash;
    return 0;
}
