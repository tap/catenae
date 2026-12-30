/// @file band_meter_support.h
/// @brief What the band meter's batteries share: a meter held with its state, and every result it
/// completes over a signal.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_TESTS_BAND_METER_SUPPORT_H
#define CATENAE_TESTS_BAND_METER_SUPPORT_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/band_meter.h"
#include "catenae/bands.h"
#include "catenae/filter_bank_design.h"
#include "filter_bank_support.h"

namespace band_meter_support {

    using catenae::band_meter;
    using catenae::band_meter_design;
    using catenae::band_meter_spec;
    using catenae::meter_channels;

    /// The 1 kHz band of the 31 third-octave bands from 20 Hz.
    constexpr std::size_t k_1k = 17;

    /// Ten decibels to a factor of ten of a power, in a double: a test's own, not the meter's.
    inline double power_decibels(double power) {
        return 10.0 * std::log10(power);
    }

    /// A meter of its spec, however its design holds its bank, which the test expects to be made; one
    /// refused is that one failed expectation, and the test goes on with the default spec's.
    template <typename Meter>
    Meter meter_of(const typename Meter::spec_type&                                          spec,
                   std::array<typename Meter::section_type, Meter::bands * Meter::sections>& rows) {
        const auto made = filter_bank_support::asked_for<Meter>(spec, rows);
        EXPECT_TRUE(made.has_value());
        return made.has_value() ? *made : *filter_bank_support::asked_for<Meter>(typename Meter::spec_type{}, rows);
    }

    /// A meter with its state, whose storage held rubbish before its reset, and the table a design that
    /// views is over.
    template <typename Meter>
    class meter_rig {
      public:
        using sample = typename Meter::input_port::value_type;
        using result = typename Meter::result_type;

        explicit meter_rig(const typename Meter::spec_type& spec)
        : m_meter(meter_of<Meter>(spec, m_rows)) {
            reset();
        }

        meter_rig(const meter_rig&)            = delete; // the meter may view this one's table
        meter_rig& operator=(const meter_rig&) = delete;

        /// The meter, to set a design of.
        Meter& meter() {
            return m_meter;
        }

        const typename Meter::state& state() const {
            return m_state;
        }

        /// All zero, which is at rest, over what the storage held.
        void reset() {
            std::memset(static_cast<void*>(&m_state), 0, sizeof(m_state));
        }

        /// `frames` frames from `in` in one call.
        void show(const sample* in, std::size_t frames) {
            m_meter.analyze(m_state, catenae::span<const sample>(in, frames * Meter::input_port::channels));
        }

        void show(const std::vector<sample>& in) {
            show(in.data(), in.size() / Meter::input_port::channels);
        }

        /// Every result over `in`, in calls of `sizes` taken round, each at most a hop.
        std::vector<result> results(const std::vector<sample>& in, const std::vector<std::size_t>& sizes) {
            const std::size_t   ch    = Meter::input_port::channels;
            const std::size_t   total = in.size() / ch;
            std::vector<result> out;
            std::size_t         call = 0;
            std::uint32_t       seen = m_meter.results_ready(m_state);
            for (std::size_t at = 0; at < total; ++call) {
                const std::size_t n = std::min(sizes[call % sizes.size()], total - at);
                show(in.data() + at * ch, n);
                at += n;
                if (m_meter.results_ready(m_state) != seen) {
                    seen = m_meter.results_ready(m_state);
                    out.push_back(m_meter.result(m_state));
                }
            }
            return out;
        }

        /// The latest result.
        const result& latest() const {
            return m_meter.result(m_state);
        }

      private:
        std::array<typename Meter::section_type, Meter::bands * Meter::sections> m_rows{};
        Meter                                                                    m_meter;
        typename Meter::state                                                    m_state;
    };

    /// A tone of `amplitude` at `f` cycles per sample, `frames` frames of it from phase `phase` turns.
    template <typename S>
    std::vector<S> tone_of(double f, double amplitude, std::size_t frames, double phase = 0.0) {
        std::vector<S> out(frames);
        for (std::size_t n = 0; n < frames; ++n) {
            const double turns = std::fmod(f * static_cast<double>(n) + phase, 1.0);
            out[n]             = static_cast<S>(amplitude * std::sin(2.0 * filter_bank_support::pi * turns));
        }
        return out;
    }

} // namespace band_meter_support

#endif // CATENAE_TESTS_BAND_METER_SUPPORT_H
