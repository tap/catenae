/// @file two_clocks.cpp
/// @brief The C ABI's section for notebooks/two_clocks.ipynb: the ring and the asynchronous
/// converter of examples/two_clocks.cpp, stereo, a target of 128 frames and pushes of up to 48,
/// the converter in float and in q15.
//
// Copyright 2026 Timothy Place

#include <cstddef>
#include <cstdint>

#include "catenae/async.h"
#include "catenae/chain.h"
#include "catenae/handoff.h"
#include "catenae_c_definitions.h"

namespace catenae_c_types {

    namespace two_clocks {

        /// The converter's report as words: its phase and its three counts.
        template <typename T>
        void converter_events(const T& c, const catenae::state_of<T>& st, std::uint32_t* out) noexcept {
            const catenae::async_report r = c.report(st);
            out[0]                        = static_cast<std::uint32_t>(r.phase);
            out[1]                        = r.underruns;
            out[2]                        = r.overruns;
            out[3]                        = r.resyncs;
        }

        /// The converter's report as numbers: its estimate in ppm and its smoothed backlog.
        template <typename T>
        void converter_estimate(const T& c, const catenae::state_of<T>& st, float* out) noexcept {
            const catenae::async_report r = c.report(st);
            out[0]                        = r.ppm;
            out[1]                        = r.fill_frames;
        }

        /// The example's ring, with the largest pull its device makes: a handoff serves any pull
        /// its target holds, and states none of its own.
        struct ring_junction : catenae::handoff<float, 2, 1024, 128, 48> {
            static constexpr std::size_t largest_pull = 64; ///< a callback of the device
        };

    } // namespace two_clocks

    /// A ring for one clock between two: `events` is whether it pays out, its fill, its underruns,
    /// its overruns and its resyncs.
    struct ring {
        using type = two_clocks::ring_junction;

        static type shipped() noexcept {
            return type{};
        }

        static void events(const type& c, const catenae::state_of<type>& st, std::uint32_t* out) noexcept {
            const catenae::handoff_report r = c.report(st);
            out[0]                          = r.running;
            out[1]                          = r.fill_frames;
            out[2]                          = r.underruns;
            out[3]                          = r.overruns;
            out[4]                          = r.resyncs;
        }
    };

    /// The asynchronous converter on the balanced bank: `events` is its phase, underruns,
    /// overruns and resyncs, `estimate` its estimate in ppm and its smoothed backlog.
    struct converter {
        using type = catenae::async<float, 2, 1024, 128, 48>;

        static type shipped() noexcept {
            return type{};
        }

        static void events(const type& c, const catenae::state_of<type>& st, std::uint32_t* out) noexcept {
            two_clocks::converter_events(c, st, out);
        }

        static void estimate(const type& c, const catenae::state_of<type>& st, float* out) noexcept {
            two_clocks::converter_estimate(c, st, out);
        }
    };

    /// The same converter in q15.
    struct converter_q15 {
        using type = catenae::async<catenae::q15, 2, 1024, 128, 48>;

        static type shipped() noexcept {
            return type{};
        }

        static void events(const type& c, const catenae::state_of<type>& st, std::uint32_t* out) noexcept {
            two_clocks::converter_events(c, st, out);
        }

        static void estimate(const type& c, const catenae::state_of<type>& st, float* out) noexcept {
            two_clocks::converter_estimate(c, st, out);
        }
    };

} // namespace catenae_c_types


CATENAE_C_DEFINE_SECTION(CATENAE_C_TWO_CLOCKS)
