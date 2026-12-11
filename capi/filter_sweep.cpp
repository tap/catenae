/// @file filter_sweep.cpp
/// @brief The C ABI's section for notebooks/filter_sweep.ipynb: the filter of examples/filter_sweep.h,
/// one section of the state-variable filter in float and in double made from any of its responses,
/// four sections in float, and the direct form's Butterworth beside them.
//
// Copyright 2026 Timothy Place

#include "filter_sweep.h"

#include <cstdint>
#include <utility>

#include "catenae/biquad.h"
#include "catenae/biquad_design.h"
#include "catenae/chain.h"
#include "catenae/expected.h"
#include "catenae/svf.h"
#include "catenae/svf_design.h"
#include "catenae_c_definitions.h"

namespace catenae_c_types {

    namespace filter_sweep {

        template <typename Stage>
        constexpr auto chained(const Stage& s) noexcept {
            return catenae::chain(s);
        }

        template <typename Stage>
        using chained_t = decltype(chained(std::declval<Stage>()));

        /// A response by its number, as svf_response lists them: lowpass 0 to morph 9.
        inline bool response_of(int number, catenae::svf_response& out) noexcept {
            if (number < 0 || number > static_cast<int>(catenae::svf_response::morph)) {
                return false;
            }
            out = static_cast<catenae::svf_response>(number);
            return true;
        }

        /// One section in S from its response's numbers, reached over `ramp_frames`.
        template <typename S>
        catenae::expected<chained_t<catenae::svf<S, 1>>, catenae::status>
        one_section(int response, double frequency, double q, double gain_db, double position,
                    unsigned ramp_frames) noexcept {
            using real = typename catenae::svf_spec<S>::real;
            catenae::svf_response which{};
            if (!response_of(response, which)) {
                return catenae::unexpected(catenae::status::invalid_argument);
            }
            const auto made = catenae::svf<S, 1>::from_spec(catenae::svf_spec<S>{}
                                                                .with_response(which)
                                                                .with_frequency(static_cast<real>(frequency))
                                                                .with_q(static_cast<real>(q))
                                                                .with_gain_db(static_cast<real>(gain_db))
                                                                .with_position(static_cast<real>(position))
                                                                .with_ramp_frames(ramp_frames));
            if (!made) {
                return catenae::unexpected(made.error());
            }
            return chained(*made);
        }

        /// The design a stage in S is at or going to: its first section's five words.
        template <typename Chain, typename S>
        void row_of(const catenae::state_of<Chain>& st, S* out) noexcept {
            const auto& row = Chain::template stage_state<0>(st).goal[0];
            for (std::size_t j = 0; j < row.size(); ++j) {
                out[j] = row[j];
            }
        }

    } // namespace filter_sweep

    /// The example's filter: a low-pass at Q 4 on a stereo bus, from 200 Hz.
    struct sweep {
        using type = filter_sweep::chained_t<example::sweep_filter_t>;

        static type shipped() noexcept {
            return filter_sweep::chained(example::sweep_filter);
        }

        /// The example's spec at another frequency, in cycles per sample, reached over `ramp_frames`:
        /// a state that runs on is ramped to it.
        static catenae::expected<type, catenae::status> from_spec(double frequency, unsigned ramp_frames) noexcept {
            const auto made = example::sweep_filter_t::from_spec(
                example::sweep_spec.with_frequency(static_cast<float>(frequency)).with_ramp_frames(ramp_frames));
            if (!made) {
                return catenae::unexpected(made.error());
            }
            return filter_sweep::chained(*made);
        }
    };

    /// One section in float, of any response; the example's design until one is made.
    struct svf_float {
        using type = filter_sweep::chained_t<catenae::svf<float, 1>>;

        static type shipped() noexcept {
            return filter_sweep::chained(catenae::svf<float, 1>{example::sweep_low});
        }

        /// A design of any response, reached over `ramp_frames`: a state that runs on is ramped to it.
        static catenae::expected<type, catenae::status> from_spec(int response, double frequency, double q,
                                                                  double gain_db, double position,
                                                                  unsigned ramp_frames) noexcept {
            return filter_sweep::one_section<float>(response, frequency, q, gain_db, position, ramp_frames);
        }

        /// The row it is at or going to: g, k, m0, m1, m2.
        static void row(const type&, const catenae::state_of<type>& st, float* out) noexcept {
            filter_sweep::row_of<type>(st, out);
        }
    };

    /// One section in double, of any response; a low-pass at 1e-3 of the rate until one is made.
    struct svf_double {
        using type = filter_sweep::chained_t<catenae::svf<double, 1>>;

        static type shipped() noexcept {
            const auto made = from_spec(0, 1e-3, 0.7071, 0.0, 0.0, 0);
            return *made;
        }

        /// A design of any response, reached over `ramp_frames`: a state that runs on is ramped to it.
        static catenae::expected<type, catenae::status> from_spec(int response, double frequency, double q,
                                                                  double gain_db, double position,
                                                                  unsigned ramp_frames) noexcept {
            return filter_sweep::one_section<double>(response, frequency, q, gain_db, position, ramp_frames);
        }

        /// The row it is at or going to: g, k, m0, m1, m2.
        static void row(const type&, const catenae::state_of<type>& st, double* out) noexcept {
            filter_sweep::row_of<type>(st, out);
        }
    };

    /// Four sections in float, the Butterworth of order 8 at resonance 0.
    struct svf_four_float {
        using type = filter_sweep::chained_t<catenae::svf<float, 1, 4>>;

        static type shipped() noexcept {
            const auto made = from_spec(0, 1e-3, 0.0);
            return *made;
        }

        static catenae::expected<type, catenae::status> from_spec(int response, double frequency,
                                                                  double resonance) noexcept {
            catenae::svf_response which{};
            if (!filter_sweep::response_of(response, which)) {
                return catenae::unexpected(catenae::status::invalid_argument);
            }
            const auto made = catenae::svf<float, 1, 4>::from_spec(catenae::svf_spec<float>{}
                                                                       .with_response(which)
                                                                       .with_frequency(static_cast<float>(frequency))
                                                                       .with_resonance(static_cast<float>(resonance)));
            if (!made) {
                return catenae::unexpected(made.error());
            }
            return filter_sweep::chained(*made);
        }
    };

    /// The direct form beside it: biquad's order-2 Butterworth low-pass, in float.
    struct butterworth_float {
        using type = filter_sweep::chained_t<catenae::butterworth<float, 1, 2>>;

        static type shipped() noexcept {
            const auto made = from_spec(1e-3);
            return *made;
        }

        static catenae::expected<type, catenae::status> from_spec(double frequency) noexcept {
            const auto made = catenae::butterworth_design<float, 2>::from_spec(catenae::butterworth_spec{frequency});
            if (!made) {
                return catenae::unexpected(made.error());
            }
            return filter_sweep::chained(catenae::butterworth<float, 1, 2>{*made});
        }
    };

} // namespace catenae_c_types


CATENAE_C_DEFINE_SECTION(CATENAE_C_FILTER_SWEEP)
